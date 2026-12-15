/* Calls into C libraries: DIAMOND_OP_FFI, reached only through the private
 * `__diamond_ffi(kind, a, b)` builtin that the `ffi` cut wraps (packages/ffi).
 *
 * Libraries come from dlopen, functions from dlsym, and calls go through
 * libffi, so any C signature made of the scalar types below can be called
 * without compiling anything. Pointers are plain Ints (a d6 Int is 64 bits);
 * nothing here checks that an address is valid, which is the nature of FFI:
 * a wrong signature or a bad pointer crashes the process. The sandbox denies
 * every kind unless DIAMOND_SANDBOX_ALLOW names `ffi`.
 *
 * Experimental, and only in builds made with `make FFI=1` (-DDIAMOND_FFI,
 * -lffi); elsewhere every kind raises a RuntimeError saying so. */
#include "vm_internal.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifdef DIAMOND_FFI

#include <dlfcn.h>
#include <errno.h>
#include <ffi.h>
#include <pthread.h>

typedef enum {
    FFI_KIND_VOID,
    FFI_KIND_BOOL,
    FFI_KIND_INT8,
    FFI_KIND_UINT8,
    FFI_KIND_INT16,
    FFI_KIND_UINT16,
    FFI_KIND_INT32,
    FFI_KIND_UINT32,
    FFI_KIND_INT64,
    FFI_KIND_UINT64,
    FFI_KIND_FLOAT,
    FFI_KIND_DOUBLE,
    /* An address, as an Int; nil passes NULL. */
    FFI_KIND_POINTER,
    /* A NUL-terminated char *: a d6 String is copied in for the call, and a
     * returned one is copied out (nil for NULL). Never freed by d6. */
    FFI_KIND_STRING,
    FFI_KIND_INVALID,
} FfiKind;

/* C's own names map to the fixed-width kind of this platform's size. */
#define FFI_SIGNED_KIND(type_) \
    (sizeof(type_)==8?FFI_KIND_INT64:sizeof(type_)==4?FFI_KIND_INT32:FFI_KIND_INT16)
#define FFI_UNSIGNED_KIND(type_) \
    (sizeof(type_)==8?FFI_KIND_UINT64:sizeof(type_)==4?FFI_KIND_UINT32:FFI_KIND_UINT16)

static FfiKind ffi_kind_named(const DiamondString *name) {
    static const struct { const char *name; FfiKind kind; } fixed[]={
        {"void",FFI_KIND_VOID},{"bool",FFI_KIND_BOOL},
        {"int8",FFI_KIND_INT8},{"uint8",FFI_KIND_UINT8},
        {"int16",FFI_KIND_INT16},{"uint16",FFI_KIND_UINT16},
        {"int32",FFI_KIND_INT32},{"uint32",FFI_KIND_UINT32},
        {"int64",FFI_KIND_INT64},{"uint64",FFI_KIND_UINT64},
        {"float",FFI_KIND_FLOAT},{"double",FFI_KIND_DOUBLE},
        {"pointer",FFI_KIND_POINTER},{"string",FFI_KIND_STRING},
        {"char",FFI_KIND_INT8},{"uchar",FFI_KIND_UINT8},
    };
    for(size_t index=0;index<sizeof fixed/sizeof fixed[0];index++)
        if(strcmp(name->chars,fixed[index].name)==0)return fixed[index].kind;
    const struct { const char *name; FfiKind kind; } sized[]={
        {"short",FFI_SIGNED_KIND(short)},{"ushort",FFI_UNSIGNED_KIND(unsigned short)},
        {"int",FFI_SIGNED_KIND(int)},{"uint",FFI_UNSIGNED_KIND(unsigned int)},
        {"long",FFI_SIGNED_KIND(long)},{"ulong",FFI_UNSIGNED_KIND(unsigned long)},
        {"size_t",FFI_UNSIGNED_KIND(size_t)},{"ssize_t",FFI_SIGNED_KIND(ptrdiff_t)},
    };
    for(size_t index=0;index<sizeof sized/sizeof sized[0];index++)
        if(strcmp(name->chars,sized[index].name)==0)return sized[index].kind;
    return FFI_KIND_INVALID;
}

static ffi_type *ffi_type_of(FfiKind kind) {
    switch(kind) {
        case FFI_KIND_VOID: return &ffi_type_void;
        case FFI_KIND_BOOL: return &ffi_type_uint8;
        case FFI_KIND_INT8: return &ffi_type_sint8;
        case FFI_KIND_UINT8: return &ffi_type_uint8;
        case FFI_KIND_INT16: return &ffi_type_sint16;
        case FFI_KIND_UINT16: return &ffi_type_uint16;
        case FFI_KIND_INT32: return &ffi_type_sint32;
        case FFI_KIND_UINT32: return &ffi_type_uint32;
        case FFI_KIND_INT64: return &ffi_type_sint64;
        case FFI_KIND_UINT64: return &ffi_type_uint64;
        case FFI_KIND_FLOAT: return &ffi_type_float;
        case FFI_KIND_DOUBLE: return &ffi_type_double;
        case FFI_KIND_POINTER: case FFI_KIND_STRING: return &ffi_type_pointer;
        case FFI_KIND_INVALID: break;
    }
    return nullptr;
}

/* A prepared function: an address and the libffi call interface for one
 * signature. Prepared functions live as long as the process (a program
 * declares each once), so an id stays valid on every thread. */
typedef struct {
    void *address;
    ffi_cif cif;
    size_t argc;
    FfiKind return_kind;
    FfiKind *kinds;
    ffi_type **types;
} FfiFunction;

static pthread_mutex_t ffi_functions_lock=PTHREAD_MUTEX_INITIALIZER;
static FfiFunction **ffi_functions;
static size_t ffi_function_count;
static size_t ffi_function_capacity;
static thread_local int ffi_last_errno;

static bool value_is_string(DiamondValue value) {
    return value.kind==DIAMOND_VALUE_OBJECT&&value.as.object->kind==DIAMOND_OBJECT_STRING;
}

static bool value_is_array(DiamondValue value) {
    return value.kind==DIAMOND_VALUE_OBJECT&&value.as.object->kind==DIAMOND_OBJECT_ARRAY;
}

static DiamondVmStatus ffi_type_error(DiamondVm *vm,const char *what,const char *expected,
        DiamondValue actual_value) {
    char actual[80];
    diamond_format_value_type(actual,sizeof actual,actual_value);
    snprintf(vm->error,sizeof vm->error,"%s must be %s, got %s",what,expected,actual);
    return DIAMOND_VM_TYPE_ERROR;
}

static DiamondVmStatus ffi_address(DiamondVm *vm,const char *what,DiamondValue value,
        bool allow_null,void **out) {
    if(value.kind==DIAMOND_VALUE_NIL&&allow_null) {*out=nullptr;return DIAMOND_VM_OK;}
    if(value.kind!=DIAMOND_VALUE_INT)
        return ffi_type_error(vm,what,allow_null?"an Int address or nil":"an Int address",value);
    if(value.as.integer==0&&!allow_null) {
        snprintf(vm->error,sizeof vm->error,"%s is a null pointer",what);
        return DIAMOND_VM_ARITY_ERROR;
    }
    *out=(void *)(uintptr_t)value.as.integer;
    return DIAMOND_VM_OK;
}

static DiamondVmStatus ffi_kind_argument(DiamondVm *vm,DiamondValue value,bool allow_void,
        FfiKind *out) {
    if(!value_is_string(value))return ffi_type_error(vm,"an FFI type","a String",value);
    const DiamondString *name=(const DiamondString *)value.as.object;
    const FfiKind kind=ffi_kind_named(name);
    if(kind==FFI_KIND_INVALID||(kind==FFI_KIND_VOID&&!allow_void)) {
        snprintf(vm->error,sizeof vm->error,"unknown FFI type '%.*s'%s",
            (int)(name->length>40?40:name->length),name->chars,
            kind==FFI_KIND_VOID?" for a value":"");
        return DIAMOND_VM_ARITY_ERROR;
    }
    *out=kind;
    return DIAMOND_VM_OK;
}

/* Storage for one C value of any kind, aligned for all of them. libffi
 * widens small integer results to ffi_arg, so a result needs that much. */
typedef union {
    int8_t i8;uint8_t u8;int16_t i16;uint16_t u16;int32_t i32;uint32_t u32;
    int64_t i64;uint64_t u64;float f32;double f64;void *pointer;ffi_arg widened;
} FfiSlot;

static DiamondVmStatus ffi_integer_in_range(DiamondVm *vm,const char *what,DiamondValue value,
        int64_t minimum,int64_t maximum,int64_t *out) {
    if(value.kind!=DIAMOND_VALUE_INT)return ffi_type_error(vm,what,"an Int",value);
    if(value.as.integer<minimum||value.as.integer>maximum) {
        snprintf(vm->error,sizeof vm->error,"%s %lld does not fit its C type",what,
            (long long)value.as.integer);
        return DIAMOND_VM_INTEGER_OVERFLOW;
    }
    *out=value.as.integer;
    return DIAMOND_VM_OK;
}

/* Converts a d6 value into `slot` as `kind`. A "string" copies the String
 * into *owned, which the caller frees after the call. */
static DiamondVmStatus ffi_to_c(DiamondVm *vm,const char *what,FfiKind kind,DiamondValue value,
        FfiSlot *slot,char **owned) {
    int64_t integer=0;
    DiamondVmStatus status=DIAMOND_VM_OK;
    memset(slot,0,sizeof *slot);
    switch(kind) {
        case FFI_KIND_BOOL:
            if(value.kind!=DIAMOND_VALUE_BOOL)return ffi_type_error(vm,what,"true or false",value);
            slot->u8=value.as.boolean?1:0;
            return DIAMOND_VM_OK;
        case FFI_KIND_INT8:
            status=ffi_integer_in_range(vm,what,value,INT8_MIN,INT8_MAX,&integer);
            slot->i8=(int8_t)integer;return status;
        case FFI_KIND_UINT8:
            status=ffi_integer_in_range(vm,what,value,0,UINT8_MAX,&integer);
            slot->u8=(uint8_t)integer;return status;
        case FFI_KIND_INT16:
            status=ffi_integer_in_range(vm,what,value,INT16_MIN,INT16_MAX,&integer);
            slot->i16=(int16_t)integer;return status;
        case FFI_KIND_UINT16:
            status=ffi_integer_in_range(vm,what,value,0,UINT16_MAX,&integer);
            slot->u16=(uint16_t)integer;return status;
        case FFI_KIND_INT32:
            status=ffi_integer_in_range(vm,what,value,INT32_MIN,INT32_MAX,&integer);
            slot->i32=(int32_t)integer;return status;
        case FFI_KIND_UINT32:
            status=ffi_integer_in_range(vm,what,value,0,UINT32_MAX,&integer);
            slot->u32=(uint32_t)integer;return status;
        case FFI_KIND_INT64:
            status=ffi_integer_in_range(vm,what,value,INT64_MIN,INT64_MAX,&integer);
            slot->i64=integer;return status;
        case FFI_KIND_UINT64:
            status=ffi_integer_in_range(vm,what,value,0,INT64_MAX,&integer);
            slot->u64=(uint64_t)integer;return status;
        case FFI_KIND_FLOAT: case FFI_KIND_DOUBLE: {
            double real=0;
            if(value.kind==DIAMOND_VALUE_FLOAT)real=value.as.real;
            else if(value.kind==DIAMOND_VALUE_INT)real=(double)value.as.integer;
            else return ffi_type_error(vm,what,"a Float or Int",value);
            if(kind==FFI_KIND_FLOAT)slot->f32=(float)real;
            else slot->f64=real;
            return DIAMOND_VM_OK;
        }
        case FFI_KIND_POINTER:
            return ffi_address(vm,what,value,true,&slot->pointer);
        case FFI_KIND_STRING: {
            if(value.kind==DIAMOND_VALUE_NIL) {slot->pointer=nullptr;return DIAMOND_VM_OK;}
            if(!value_is_string(value))return ffi_type_error(vm,what,"a String or nil",value);
            const DiamondString *text=(const DiamondString *)value.as.object;
            if(memchr(text->chars,'\0',text->length)!=nullptr) {
                snprintf(vm->error,sizeof vm->error,"%s contains a NUL byte",what);
                return DIAMOND_VM_ARITY_ERROR;
            }
            char *copy=malloc(text->length+1);
            if(copy==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
            memcpy(copy,text->chars,text->length+1);
            *owned=copy;
            slot->pointer=copy;
            return DIAMOND_VM_OK;
        }
        case FFI_KIND_VOID: case FFI_KIND_INVALID: break;
    }
    snprintf(vm->error,sizeof vm->error,"%s has no value type",what);
    return DIAMOND_VM_ARITY_ERROR;
}

/* Reads a C value of `kind` from `memory` (a result slot, or any address). */
static DiamondVmStatus ffi_from_c(DiamondVm *vm,FfiKind kind,const void *memory,
        DiamondValue *out) {
    switch(kind) {
        case FFI_KIND_VOID: *out=DIAMOND_NIL;return DIAMOND_VM_OK;
        case FFI_KIND_BOOL: *out=DIAMOND_BOOL(*(const uint8_t *)memory!=0);return DIAMOND_VM_OK;
        case FFI_KIND_INT8: *out=DIAMOND_INT(*(const int8_t *)memory);return DIAMOND_VM_OK;
        case FFI_KIND_UINT8: *out=DIAMOND_INT(*(const uint8_t *)memory);return DIAMOND_VM_OK;
        case FFI_KIND_INT16: *out=DIAMOND_INT(*(const int16_t *)memory);return DIAMOND_VM_OK;
        case FFI_KIND_UINT16: *out=DIAMOND_INT(*(const uint16_t *)memory);return DIAMOND_VM_OK;
        case FFI_KIND_INT32: *out=DIAMOND_INT(*(const int32_t *)memory);return DIAMOND_VM_OK;
        case FFI_KIND_UINT32: *out=DIAMOND_INT(*(const uint32_t *)memory);return DIAMOND_VM_OK;
        case FFI_KIND_INT64: *out=DIAMOND_INT(*(const int64_t *)memory);return DIAMOND_VM_OK;
        case FFI_KIND_UINT64: {
            const uint64_t value=*(const uint64_t *)memory;
            if(value>(uint64_t)INT64_MAX) {
                snprintf(vm->error,sizeof vm->error,
                    "uint64 %llu is larger than an Int holds; declare it int64 to get the same bits",
                    (unsigned long long)value);
                return DIAMOND_VM_INTEGER_OVERFLOW;
            }
            *out=DIAMOND_INT((int64_t)value);return DIAMOND_VM_OK;
        }
        case FFI_KIND_FLOAT: *out=DIAMOND_FLOAT((double)*(const float *)memory);return DIAMOND_VM_OK;
        case FFI_KIND_DOUBLE: *out=DIAMOND_FLOAT(*(const double *)memory);return DIAMOND_VM_OK;
        case FFI_KIND_POINTER:
            *out=DIAMOND_INT((int64_t)(uintptr_t)*(void *const *)memory);return DIAMOND_VM_OK;
        case FFI_KIND_STRING: {
            const char *text=*(const char *const *)memory;
            if(text==nullptr) {*out=DIAMOND_NIL;return DIAMOND_VM_OK;}
            DiamondString *copy=allocate_string(vm,text,strlen(text));
            if(copy==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
            *out=DIAMOND_OBJECT(copy);
            return DIAMOND_VM_OK;
        }
        case FFI_KIND_INVALID: break;
    }
    snprintf(vm->error,sizeof vm->error,"invalid FFI type");
    return DIAMOND_VM_ARITY_ERROR;
}

/* A result slot holds a small integer widened to ffi_arg; read it back at
 * its own width. Little- and big-endian both keep the value in the low bits
 * of the widened integer, so convert through it rather than reading bytes. */
static void ffi_narrow_result(FfiKind kind,FfiSlot *slot) {
    const ffi_arg widened=slot->widened;
    switch(kind) {
        case FFI_KIND_BOOL: case FFI_KIND_UINT8: slot->u8=(uint8_t)widened;break;
        case FFI_KIND_INT8: slot->i8=(int8_t)widened;break;
        case FFI_KIND_INT16: slot->i16=(int16_t)widened;break;
        case FFI_KIND_UINT16: slot->u16=(uint16_t)widened;break;
        case FFI_KIND_INT32: slot->i32=(int32_t)widened;break;
        case FFI_KIND_UINT32: slot->u32=(uint32_t)widened;break;
        default: break;
    }
}

static DiamondVmStatus ffi_open(DiamondVm *vm,DiamondValue path,DiamondValue *out) {
    const char *name=nullptr;
    if(path.kind!=DIAMOND_VALUE_NIL) {
        if(!value_is_string(path))return ffi_type_error(vm,"FFI library path","a String or nil",path);
        name=((const DiamondString *)path.as.object)->chars;
    }
    void *handle=dlopen(name,RTLD_NOW|RTLD_LOCAL);
    if(handle==nullptr) {
        const char *reason=dlerror();
        snprintf(vm->error,sizeof vm->error,"cannot open library: %s",
            reason!=nullptr?reason:"unknown error");
        return DIAMOND_VM_PROGRAM_ERROR;
    }
    *out=DIAMOND_INT((int64_t)(uintptr_t)handle);
    return DIAMOND_VM_OK;
}

static DiamondVmStatus ffi_symbol(DiamondVm *vm,DiamondValue library,DiamondValue name,
        DiamondValue *out) {
    void *handle=nullptr;
    DiamondVmStatus status=ffi_address(vm,"FFI library",library,false,&handle);
    if(status!=DIAMOND_VM_OK)return status;
    if(!value_is_string(name))return ffi_type_error(vm,"FFI symbol name","a String",name);
    const DiamondString *symbol=(const DiamondString *)name.as.object;
    (void)dlerror();
    void *address=dlsym(handle,symbol->chars);
    if(address==nullptr) {
        snprintf(vm->error,sizeof vm->error,"no symbol '%.*s' in the library",
            (int)(symbol->length>80?80:symbol->length),symbol->chars);
        return DIAMOND_VM_PROGRAM_ERROR;
    }
    *out=DIAMOND_INT((int64_t)(uintptr_t)address);
    return DIAMOND_VM_OK;
}

static void ffi_function_free(FfiFunction *function) {
    if(function==nullptr)return;
    free(function->kinds);
    free(function->types);
    free(function);
}

/* PREPARE(address, [return_type, argument types...]): a "..." among the
 * argument types ends the fixed arguments of a variadic function, and the
 * types after it are the ones this declaration passes there. */
static DiamondVmStatus ffi_prepare(DiamondVm *vm,DiamondValue address_value,DiamondValue signature,
        DiamondValue *out) {
    void *address=nullptr;
    DiamondVmStatus status=ffi_address(vm,"FFI function address",address_value,false,&address);
    if(status!=DIAMOND_VM_OK)return status;
    if(!value_is_array(signature))
        return ffi_type_error(vm,"FFI signature","an Array of type names",signature);
    const DiamondArray *types=(const DiamondArray *)signature.as.object;
    if(types->count==0) {
        snprintf(vm->error,sizeof vm->error,"FFI signature needs a return type");
        return DIAMOND_VM_ARITY_ERROR;
    }
    FfiFunction *function=calloc(1,sizeof *function);
    if(function==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
    function->address=address;
    const size_t slots=types->count;
    function->kinds=calloc(slots,sizeof *function->kinds);
    function->types=calloc(slots,sizeof *function->types);
    if(function->kinds==nullptr||function->types==nullptr) {
        ffi_function_free(function);
        return DIAMOND_VM_OUT_OF_MEMORY;
    }
    status=ffi_kind_argument(vm,types->values[0],true,&function->return_kind);
    if(status!=DIAMOND_VM_OK) {ffi_function_free(function);return status;}
    size_t fixed=SIZE_MAX;
    for(size_t index=1;index<types->count;index++) {
        const DiamondValue entry=types->values[index];
        if(value_is_string(entry)&&strcmp(((const DiamondString *)entry.as.object)->chars,"...")==0) {
            if(fixed!=SIZE_MAX) {
                ffi_function_free(function);
                snprintf(vm->error,sizeof vm->error,"FFI signature has more than one \"...\"");
                return DIAMOND_VM_ARITY_ERROR;
            }
            fixed=function->argc;
            continue;
        }
        FfiKind kind=FFI_KIND_INVALID;
        status=ffi_kind_argument(vm,entry,false,&kind);
        if(status!=DIAMOND_VM_OK) {ffi_function_free(function);return status;}
        /* C passes float and small integers through "..." promoted. */
        if(fixed!=SIZE_MAX) {
            if(kind==FFI_KIND_FLOAT)kind=FFI_KIND_DOUBLE;
            else if(kind==FFI_KIND_BOOL||kind==FFI_KIND_INT8||kind==FFI_KIND_INT16||
                    kind==FFI_KIND_UINT8||kind==FFI_KIND_UINT16)kind=FFI_KIND_INT32;
        }
        function->kinds[function->argc]=kind;
        function->types[function->argc]=ffi_type_of(kind);
        function->argc++;
    }
    ffi_status prepared=FFI_OK;
    if(fixed==SIZE_MAX)
        prepared=ffi_prep_cif(&function->cif,FFI_DEFAULT_ABI,(unsigned)function->argc,
            ffi_type_of(function->return_kind),function->types);
    else
        prepared=ffi_prep_cif_var(&function->cif,FFI_DEFAULT_ABI,(unsigned)fixed,
            (unsigned)function->argc,ffi_type_of(function->return_kind),function->types);
    if(prepared!=FFI_OK) {
        ffi_function_free(function);
        snprintf(vm->error,sizeof vm->error,"libffi cannot call that signature (status %d)",
            (int)prepared);
        return DIAMOND_VM_ARITY_ERROR;
    }
    pthread_mutex_lock(&ffi_functions_lock);
    if(ffi_function_count==ffi_function_capacity) {
        const size_t grown=ffi_function_capacity==0?16:ffi_function_capacity*2;
        FfiFunction **bigger=realloc(ffi_functions,grown*sizeof *bigger);
        if(bigger==nullptr) {
            pthread_mutex_unlock(&ffi_functions_lock);
            ffi_function_free(function);
            return DIAMOND_VM_OUT_OF_MEMORY;
        }
        ffi_functions=bigger;
        ffi_function_capacity=grown;
    }
    ffi_functions[ffi_function_count++]=function;
    const size_t id=ffi_function_count;
    pthread_mutex_unlock(&ffi_functions_lock);
    *out=DIAMOND_INT((int64_t)id);
    return DIAMOND_VM_OK;
}

/* The FFI calls waiting on C on this thread, innermost first. A callback
 * runs d6 code only while the call it was passed to is in progress, on the
 * same thread and VM; a failure there is kept here and raised once C returns,
 * since an exception cannot unwind through C's frames. */
typedef struct FfiCallContext {
    DiamondVm *vm;
    /* The chunk of the waiting FFI instruction. A chunk can be a view built on
     * the stack for one call (function_call_chunk), so a callback cannot keep
     * the one it was made in; this one is live until C returns, and every view
     * shares the program's function table. */
    const DiamondChunk *chunk;
    size_t depth;
    DiamondVmStatus status;
    struct FfiCallContext *outer;
} FfiCallContext;

static thread_local FfiCallContext *ffi_active_call;

/* A C function pointer that calls a d6 closure: a libffi closure whose
 * handler is ffi_callback_entry. The d6 closure is not rooted here: the
 * FFI::Callback object holding it must stay alive while C may call it. */
typedef struct FfiCallback {
    ffi_closure *closure;
    void *code;
    ffi_cif cif;
    size_t argc;
    FfiKind return_kind;
    FfiKind *kinds;
    ffi_type **types;
    DiamondVm *vm;
    DiamondObject *function;
    struct FfiCallback *next;
} FfiCallback;

static pthread_mutex_t ffi_callbacks_lock=PTHREAD_MUTEX_INITIALIZER;
static FfiCallback *ffi_callbacks;

/* A result slot for C: libffi wants integers narrower than ffi_arg widened
 * to it, and everything else at its own size. */
static void ffi_store_result(FfiKind kind,const FfiSlot *slot,void *ret) {
    switch(kind) {
        case FFI_KIND_VOID: return;
        case FFI_KIND_BOOL: case FFI_KIND_UINT8: *(ffi_arg *)ret=slot->u8;return;
        case FFI_KIND_INT8: *(ffi_sarg *)ret=slot->i8;return;
        case FFI_KIND_INT16: *(ffi_sarg *)ret=slot->i16;return;
        case FFI_KIND_UINT16: *(ffi_arg *)ret=slot->u16;return;
        case FFI_KIND_INT32: *(ffi_sarg *)ret=slot->i32;return;
        case FFI_KIND_UINT32: *(ffi_arg *)ret=slot->u32;return;
        default: memcpy(ret,slot,ffi_type_of(kind)->size);return;
    }
}

static void ffi_callback_entry(ffi_cif *cif,void *ret,void **args,void *user_data) {
    (void)cif;
    const FfiCallback *callback=user_data;
    FfiSlot zero;
    memset(&zero,0,sizeof zero);
    ffi_store_result(callback->return_kind,&zero,ret);
    FfiCallContext *context=ffi_active_call;
    if(context==nullptr||context->vm!=callback->vm) {
        fprintf(stderr,"d6: an FFI callback was called outside the FFI call it was passed to, "
            "or on another thread; C gets a zero result\n");
        return;
    }
    if(context->status!=DIAMOND_VM_OK)return;
    DiamondVm *vm=context->vm;
    DiamondValue window[DIAMOND_MAX_ARGUMENTS+1];
    const size_t saved=vm->gc_protected_count;
    window[0]=DIAMOND_OBJECT(callback->function);
    DiamondVmStatus status=gc_protect(vm,window[0])?DIAMOND_VM_OK:DIAMOND_VM_OUT_OF_MEMORY;
    for(size_t index=0;status==DIAMOND_VM_OK&&index<callback->argc;index++) {
        status=ffi_from_c(vm,callback->kinds[index],args[index],&window[index+1]);
        if(status==DIAMOND_VM_OK&&!gc_protect(vm,window[index+1]))status=DIAMOND_VM_OUT_OF_MEMORY;
    }
    DiamondValue result=DIAMOND_NIL;
    if(status==DIAMOND_VM_OK)
        status=call_closure_value(vm,context->chunk,window,0,1,(uint8_t)callback->argc,
            context->depth+1,&result);
    gc_unprotect(vm,saved);
    if(status==DIAMOND_VM_OK&&callback->return_kind!=FFI_KIND_VOID) {
        FfiSlot slot;
        char *owned=nullptr;
        status=ffi_to_c(vm,"FFI callback result",callback->return_kind,result,&slot,&owned);
        if(status==DIAMOND_VM_OK)ffi_store_result(callback->return_kind,&slot,ret);
    }
    if(status!=DIAMOND_VM_OK)context->status=status;
}

static void ffi_callback_free(FfiCallback *callback) {
    if(callback==nullptr)return;
    if(callback->closure!=nullptr)ffi_closure_free(callback->closure);
    free(callback->kinds);
    free(callback->types);
    free(callback);
}

/* CALLBACK(closure, [return_type, argument types...]): a C function pointer
 * that calls the closure. "string" arguments arrive as Strings (nil for
 * NULL); a "string" result is refused, since nothing would own its memory. */
static DiamondVmStatus ffi_callback_new(DiamondVm *vm,DiamondValue function,DiamondValue signature,DiamondValue *out) {
    if(function.kind!=DIAMOND_VALUE_OBJECT||function.as.object->kind!=DIAMOND_OBJECT_CLOSURE)
        return ffi_type_error(vm,"FFI callback","a function or block",function);
    if(!value_is_array(signature))
        return ffi_type_error(vm,"FFI callback signature","an Array of type names",signature);
    const DiamondArray *types=(const DiamondArray *)signature.as.object;
    if(types->count==0||types->count>DIAMOND_MAX_ARGUMENTS+1) {
        snprintf(vm->error,sizeof vm->error,"FFI callback signature needs a return type and at most %d arguments",
            DIAMOND_MAX_ARGUMENTS);
        return DIAMOND_VM_ARITY_ERROR;
    }
    FfiCallback *callback=calloc(1,sizeof *callback);
    if(callback==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
    callback->vm=vm;
    callback->function=function.as.object;
    callback->kinds=calloc(types->count,sizeof *callback->kinds);
    callback->types=calloc(types->count,sizeof *callback->types);
    if(callback->kinds==nullptr||callback->types==nullptr) {
        ffi_callback_free(callback);
        return DIAMOND_VM_OUT_OF_MEMORY;
    }
    DiamondVmStatus status=ffi_kind_argument(vm,types->values[0],true,&callback->return_kind);
    if(status==DIAMOND_VM_OK&&callback->return_kind==FFI_KIND_STRING) {
        snprintf(vm->error,sizeof vm->error,
            "an FFI callback cannot return a \"string\": return a \"pointer\" to memory C may keep");
        status=DIAMOND_VM_ARITY_ERROR;
    }
    for(size_t index=1;status==DIAMOND_VM_OK&&index<types->count;index++) {
        status=ffi_kind_argument(vm,types->values[index],false,&callback->kinds[callback->argc]);
        if(status==DIAMOND_VM_OK)
            callback->types[callback->argc]=ffi_type_of(callback->kinds[callback->argc]);
        callback->argc++;
    }
    if(status!=DIAMOND_VM_OK) {ffi_callback_free(callback);return status;}
    callback->closure=ffi_closure_alloc(sizeof(ffi_closure),&callback->code);
    if(callback->closure==nullptr) {ffi_callback_free(callback);return DIAMOND_VM_OUT_OF_MEMORY;}
    if(ffi_prep_cif(&callback->cif,FFI_DEFAULT_ABI,(unsigned)callback->argc,
            ffi_type_of(callback->return_kind),callback->types)!=FFI_OK||
       ffi_prep_closure_loc(callback->closure,&callback->cif,ffi_callback_entry,callback,
            callback->code)!=FFI_OK) {
        ffi_callback_free(callback);
        snprintf(vm->error,sizeof vm->error,"libffi cannot make a callback with that signature");
        return DIAMOND_VM_ARITY_ERROR;
    }
    pthread_mutex_lock(&ffi_callbacks_lock);
    callback->next=ffi_callbacks;
    ffi_callbacks=callback;
    pthread_mutex_unlock(&ffi_callbacks_lock);
    *out=DIAMOND_INT((int64_t)(uintptr_t)callback->code);
    return DIAMOND_VM_OK;
}

/* CALLBACK_FREE(code): releases a callback made by this VM. */
static DiamondVmStatus ffi_callback_release(DiamondVm *vm,DiamondValue code_value) {
    void *code=nullptr;
    DiamondVmStatus status=ffi_address(vm,"FFI callback",code_value,false,&code);
    if(status!=DIAMOND_VM_OK)return status;
    pthread_mutex_lock(&ffi_callbacks_lock);
    FfiCallback **link=&ffi_callbacks;
    while(*link!=nullptr&&!((*link)->code==code&&(*link)->vm==vm))link=&(*link)->next;
    FfiCallback *found=*link;
    if(found!=nullptr)*link=found->next;
    pthread_mutex_unlock(&ffi_callbacks_lock);
    if(found==nullptr) {
        snprintf(vm->error,sizeof vm->error,"no FFI callback at that address");
        return DIAMOND_VM_ARITY_ERROR;
    }
    ffi_callback_free(found);
    return DIAMOND_VM_OK;
}

static DiamondVmStatus ffi_call_function(DiamondVm *vm,const DiamondChunk *chunk,size_t depth,
        DiamondValue id,
        DiamondValue arguments,DiamondValue *out) {
    if(id.kind!=DIAMOND_VALUE_INT)return ffi_type_error(vm,"FFI function","a prepared function id",id);
    pthread_mutex_lock(&ffi_functions_lock);
    FfiFunction *function=id.as.integer>=1&&(uint64_t)id.as.integer<=ffi_function_count?
        ffi_functions[id.as.integer-1]:nullptr;
    pthread_mutex_unlock(&ffi_functions_lock);
    if(function==nullptr) {
        snprintf(vm->error,sizeof vm->error,"no prepared FFI function %lld",(long long)id.as.integer);
        return DIAMOND_VM_ARITY_ERROR;
    }
    if(!value_is_array(arguments))
        return ffi_type_error(vm,"FFI call arguments","an Array",arguments);
    const DiamondArray *values=(const DiamondArray *)arguments.as.object;
    if(values->count!=function->argc) {
        snprintf(vm->error,sizeof vm->error,"FFI function takes %zu argument%s, got %zu",
            function->argc,function->argc==1?"":"s",values->count);
        return DIAMOND_VM_ARITY_ERROR;
    }
    const size_t count=function->argc==0?1:function->argc;
    FfiSlot *slots=calloc(count,sizeof *slots);
    void **pointers=calloc(count,sizeof *pointers);
    char **owned=calloc(count,sizeof *owned);
    DiamondVmStatus status=DIAMOND_VM_OK;
    if(slots==nullptr||pointers==nullptr||owned==nullptr)status=DIAMOND_VM_OUT_OF_MEMORY;
    for(size_t index=0;status==DIAMOND_VM_OK&&index<function->argc;index++) {
        char what[48];
        snprintf(what,sizeof what,"FFI argument %zu",index+1);
        status=ffi_to_c(vm,what,function->kinds[index],values->values[index],&slots[index],
            &owned[index]);
        pointers[index]=&slots[index];
    }
    if(status==DIAMOND_VM_OK) {
        FfiSlot result;
        memset(&result,0,sizeof result);
        FfiCallContext context={.vm=vm,.chunk=chunk,.depth=depth,.status=DIAMOND_VM_OK,.outer=ffi_active_call};
        ffi_active_call=&context;
        errno=0;
        ffi_call(&function->cif,FFI_FN(function->address),&result,pointers);
        ffi_last_errno=errno;
        ffi_active_call=context.outer;
        if(context.status!=DIAMOND_VM_OK)status=context.status;
        else {
            ffi_narrow_result(function->return_kind,&result);
            status=ffi_from_c(vm,function->return_kind,&result,out);
        }
    }
    if(owned!=nullptr)
        for(size_t index=0;index<function->argc;index++)free(owned[index]);
    free(owned);
    free(pointers);
    free(slots);
    return status;
}

static DiamondVmStatus ffi_size_argument(DiamondVm *vm,const char *what,DiamondValue value,
        size_t *out) {
    if(value.kind!=DIAMOND_VALUE_INT)return ffi_type_error(vm,what,"an Int",value);
    if(value.as.integer<0) {
        snprintf(vm->error,sizeof vm->error,"%s must not be negative",what);
        return DIAMOND_VM_ARITY_ERROR;
    }
    *out=(size_t)value.as.integer;
    return DIAMOND_VM_OK;
}

DiamondVmStatus ffi_helper(DiamondVm *vm,const DiamondChunk *chunk,size_t depth,uint8_t selector,
        DiamondValue first,DiamondValue second,DiamondValue *out) {
    *out=DIAMOND_NIL;
    DiamondVmStatus status=DIAMOND_VM_OK;
    switch((DiamondFfiFunction)selector) {
        case DIAMOND_FFI_OPEN: return ffi_open(vm,first,out);
        case DIAMOND_FFI_SYMBOL: return ffi_symbol(vm,first,second,out);
        case DIAMOND_FFI_CLOSE: {
            void *handle=nullptr;
            status=ffi_address(vm,"FFI library",first,false,&handle);
            if(status==DIAMOND_VM_OK)dlclose(handle);
            return status;
        }
        case DIAMOND_FFI_PREPARE: return ffi_prepare(vm,first,second,out);
        case DIAMOND_FFI_CALL: return ffi_call_function(vm,chunk,depth,first,second,out);
        case DIAMOND_FFI_ALLOC: {
            size_t size=0;
            status=ffi_size_argument(vm,"FFI allocation size",first,&size);
            if(status!=DIAMOND_VM_OK)return status;
            void *memory=calloc(1,size==0?1:size);
            if(memory==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
            *out=DIAMOND_INT((int64_t)(uintptr_t)memory);
            return DIAMOND_VM_OK;
        }
        case DIAMOND_FFI_FREE: {
            void *memory=nullptr;
            status=ffi_address(vm,"FFI memory",first,true,&memory);
            if(status==DIAMOND_VM_OK)free(memory);
            return status;
        }
        case DIAMOND_FFI_READ: {
            void *memory=nullptr;
            FfiKind kind=FFI_KIND_INVALID;
            status=ffi_address(vm,"FFI read address",first,false,&memory);
            if(status==DIAMOND_VM_OK)status=ffi_kind_argument(vm,second,false,&kind);
            if(status!=DIAMOND_VM_OK)return status;
            return ffi_from_c(vm,kind,memory,out);
        }
        case DIAMOND_FFI_WRITE: {
            /* second is [type, value]: the opcode has two operands. */
            void *memory=nullptr;
            FfiKind kind=FFI_KIND_INVALID;
            status=ffi_address(vm,"FFI write address",first,false,&memory);
            if(status!=DIAMOND_VM_OK)return status;
            if(!value_is_array(second)||((const DiamondArray *)second.as.object)->count!=2)
                return ffi_type_error(vm,"FFI write","[type, value]",second);
            const DiamondArray *pair=(const DiamondArray *)second.as.object;
            status=ffi_kind_argument(vm,pair->values[0],false,&kind);
            if(status!=DIAMOND_VM_OK)return status;
            if(kind==FFI_KIND_STRING) {
                snprintf(vm->error,sizeof vm->error,
                    "cannot write a \"string\": d6 does not own C memory for it; "
                    "copy the bytes into allocated memory and write a \"pointer\"");
                return DIAMOND_VM_ARITY_ERROR;
            }
            FfiSlot slot;
            char *owned=nullptr;
            status=ffi_to_c(vm,"FFI write value",kind,pair->values[1],&slot,&owned);
            if(status!=DIAMOND_VM_OK)return status;
            memcpy(memory,&slot,ffi_type_of(kind)->size);
            return DIAMOND_VM_OK;
        }
        case DIAMOND_FFI_BYTES: {
            void *memory=nullptr;
            status=ffi_address(vm,"FFI read address",first,false,&memory);
            if(status!=DIAMOND_VM_OK)return status;
            size_t length=0;
            if(second.kind==DIAMOND_VALUE_NIL)length=strlen(memory);
            else {
                status=ffi_size_argument(vm,"FFI byte count",second,&length);
                if(status!=DIAMOND_VM_OK)return status;
            }
            DiamondString *copy=allocate_string(vm,memory,length);
            if(copy==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
            *out=DIAMOND_OBJECT(copy);
            return DIAMOND_VM_OK;
        }
        case DIAMOND_FFI_PUT_BYTES: {
            void *memory=nullptr;
            status=ffi_address(vm,"FFI write address",first,false,&memory);
            if(status!=DIAMOND_VM_OK)return status;
            if(!value_is_string(second))return ffi_type_error(vm,"FFI bytes","a String",second);
            const DiamondString *bytes=(const DiamondString *)second.as.object;
            memcpy(memory,bytes->chars,bytes->length);
            *out=DIAMOND_INT((int64_t)bytes->length);
            return DIAMOND_VM_OK;
        }
        case DIAMOND_FFI_LAYOUT: {
            FfiKind kind=FFI_KIND_INVALID;
            status=ffi_kind_argument(vm,first,false,&kind);
            if(status!=DIAMOND_VM_OK)return status;
            const ffi_type *type=ffi_type_of(kind);
            const DiamondValue pair[2]={DIAMOND_INT((int64_t)type->size),
                DIAMOND_INT((int64_t)type->alignment)};
            DiamondArray *result=allocate_array(vm,pair,2);
            if(result==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
            *out=DIAMOND_OBJECT(result);
            return DIAMOND_VM_OK;
        }
        case DIAMOND_FFI_ERRNO:
            *out=DIAMOND_INT(ffi_last_errno);
            return DIAMOND_VM_OK;
        case DIAMOND_FFI_CALLBACK: return ffi_callback_new(vm,first,second,out);
        case DIAMOND_FFI_CALLBACK_FREE: return ffi_callback_release(vm,first);
        case DIAMOND_FFI_KIND_COUNT: break;
    }
    snprintf(vm->error,sizeof vm->error,"invalid FFI operation %u",(unsigned)selector);
    return DIAMOND_VM_INVALID_BYTECODE;
}

#else

DiamondVmStatus ffi_helper(DiamondVm *vm,const DiamondChunk *chunk,size_t depth,uint8_t selector,
        DiamondValue first,DiamondValue second,DiamondValue *out) {
    (void)chunk;(void)depth;(void)selector;(void)first;(void)second;
    *out=DIAMOND_NIL;
    snprintf(vm->error,sizeof vm->error,
        "FFI is not compiled into this build of d6 (it is experimental: build with make FFI=1)");
    return DIAMOND_VM_PROGRAM_ERROR;
}

#endif
