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
 * Experimental. Built in unless NO_FFI, MINIMAL or STATIC is set (-DDIAMOND_FFI,
 * -lffi); elsewhere every kind raises a RuntimeError saying so. */
#include "vm_internal.h"

#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifdef DIAMOND_FFI

#include <errno.h>
#ifdef DIAMOND_FFI_BUILTIN
#include "ffi_builtin.h"
#else
#include <dlfcn.h>
#include <ffi.h>
#endif
#include <pthread.h>
#include <stdatomic.h>
#include <time.h>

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
    /* A C struct passed or returned by value, described as ["struct", fields...]. Its
     * ffi_type is built per signature, so ffi_type_of has none for it. As an argument
     * the d6 value is the address of the struct's bytes; as a result it is the
     * address of a malloc'd copy, which the caller frees. */
    FFI_KIND_STRUCT,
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
        case FFI_KIND_STRUCT: case FFI_KIND_INVALID: break;
    }
    return nullptr;
}

/* Memory a signature owns: built struct types and their element lists, freed
 * with the function or callback they describe. */
typedef struct {
    void **blocks;
    size_t count;
    size_t capacity;
} FfiArena;

static void *ffi_arena_alloc(FfiArena *arena,size_t size) {
    if(arena->count==arena->capacity) {
        const size_t grown=arena->capacity==0?4:arena->capacity*2;
        void **bigger=realloc(arena->blocks,grown*sizeof *bigger);
        if(bigger==nullptr)return nullptr;
        arena->blocks=bigger;
        arena->capacity=grown;
    }
    void *block=calloc(1,size);
    if(block==nullptr)return nullptr;
    arena->blocks[arena->count++]=block;
    return block;
}

static void ffi_arena_free(FfiArena *arena) {
    for(size_t index=0;index<arena->count;index++)free(arena->blocks[index]);
    free(arena->blocks);
    arena->blocks=nullptr;
    arena->count=arena->capacity=0;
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
    FfiArena arena;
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

enum { FFI_STRUCT_NESTING_LIMIT = 16 };

/* A type name, or a struct description ["struct", field types...] whose fields
 * are type names or further descriptions. A struct's ffi_type goes in `arena`;
 * libffi works out its size, alignment and padding when a cif uses it. */
static DiamondVmStatus ffi_type_argument(DiamondVm *vm,DiamondValue value,bool allow_void,
        FfiArena *arena,size_t nesting,FfiKind *kind_out,ffi_type **type_out) {
    if(value_is_string(value)) {
        const DiamondVmStatus status=ffi_kind_argument(vm,value,allow_void,kind_out);
        if(status==DIAMOND_VM_OK)*type_out=ffi_type_of(*kind_out);
        return status;
    }
    if(!value_is_array(value))
        return ffi_type_error(vm,"an FFI type","a type name or a [\"struct\", ...] description",value);
    const DiamondArray *description=(const DiamondArray *)value.as.object;
    if(description->count<2||!value_is_string(description->values[0])||
       strcmp(((const DiamondString *)description->values[0].as.object)->chars,"struct")!=0) {
        snprintf(vm->error,sizeof vm->error,
            "an FFI struct type is [\"struct\", field types...] with at least one field");
        return DIAMOND_VM_ARITY_ERROR;
    }
    if(nesting>=FFI_STRUCT_NESTING_LIMIT) {
        snprintf(vm->error,sizeof vm->error,"FFI structs nest more than %d deep",
            FFI_STRUCT_NESTING_LIMIT);
        return DIAMOND_VM_ARITY_ERROR;
    }
    ffi_type *type=ffi_arena_alloc(arena,sizeof *type);
    ffi_type **elements=ffi_arena_alloc(arena,description->count*sizeof *elements);
    if(type==nullptr||elements==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
    for(size_t index=1;index<description->count;index++) {
        FfiKind field_kind=FFI_KIND_INVALID;
        const DiamondVmStatus status=ffi_type_argument(vm,description->values[index],false,arena,
            nesting+1,&field_kind,&elements[index-1]);
        if(status!=DIAMOND_VM_OK)return status;
    }
    elements[description->count-1]=nullptr;
    type->type=FFI_TYPE_STRUCT;
    type->elements=elements;
    *kind_out=FFI_KIND_STRUCT;
    *type_out=type;
    return DIAMOND_VM_OK;
}

/* Storage for one C value of any scalar kind, aligned for all of them. libffi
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

/* Converts a d6 value into `slot` as a scalar `kind`. A "string" copies the
 * String into *owned, which the caller frees after the call. */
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
        case FFI_KIND_VOID: case FFI_KIND_STRUCT: case FFI_KIND_INVALID: break;
    }
    snprintf(vm->error,sizeof vm->error,"%s has no scalar value type",what);
    return DIAMOND_VM_ARITY_ERROR;
}

/* Reads a C value of a scalar `kind` from `memory` (a result slot, or any address). */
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
        case FFI_KIND_STRUCT: case FFI_KIND_INVALID: break;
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
#ifdef DIAMOND_FFI_BUILTIN
    void *handle=ffi_builtin_open(name);
    if(handle==nullptr) {
        snprintf(vm->error,sizeof vm->error,
            "cannot open library: this build of d6 cannot load one; only SQLite is built in");
        return DIAMOND_VM_PROGRAM_ERROR;
    }
#else
    void *handle=dlopen(name,RTLD_NOW|RTLD_LOCAL);
    if(handle==nullptr) {
        const char *reason=dlerror();
        snprintf(vm->error,sizeof vm->error,"cannot open library: %s",
            reason!=nullptr?reason:"unknown error");
        return DIAMOND_VM_PROGRAM_ERROR;
    }
#endif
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
#ifdef DIAMOND_FFI_BUILTIN
    void *address=ffi_builtin_symbol(symbol->chars);
#else
    (void)dlerror();
    void *address=dlsym(handle,symbol->chars);
#endif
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
    ffi_arena_free(&function->arena);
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
    ffi_type *return_type=nullptr;
    status=ffi_type_argument(vm,types->values[0],true,&function->arena,0,&function->return_kind,
        &return_type);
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
        ffi_type *type=nullptr;
        status=ffi_type_argument(vm,entry,false,&function->arena,0,&kind,&type);
        if(status!=DIAMOND_VM_OK) {ffi_function_free(function);return status;}
        /* C passes float and small integers through "..." promoted. */
        if(fixed!=SIZE_MAX) {
            if(kind==FFI_KIND_FLOAT)kind=FFI_KIND_DOUBLE;
            else if(kind==FFI_KIND_BOOL||kind==FFI_KIND_INT8||kind==FFI_KIND_INT16||
                    kind==FFI_KIND_UINT8||kind==FFI_KIND_UINT16)kind=FFI_KIND_INT32;
            if(kind!=FFI_KIND_STRUCT)type=ffi_type_of(kind);
        }
        function->kinds[function->argc]=kind;
        function->types[function->argc]=type;
        function->argc++;
    }
#ifdef DIAMOND_FFI_BUILTIN
    if(fixed!=SIZE_MAX||!ffi_builtin_accepts(address,return_type,function->argc,function->types)) {
        ffi_function_free(function);
        snprintf(vm->error,sizeof vm->error,
            "this build of d6 cannot call that function: it knows only the ones the sqlite3 cut uses, as it declares them");
        return DIAMOND_VM_PROGRAM_ERROR;
    }
    const ffi_status prepared=ffi_prep_cif(&function->cif,FFI_DEFAULT_ABI,(unsigned)function->argc,
        return_type,function->types);
#else
    ffi_status prepared=FFI_OK;
    if(fixed==SIZE_MAX)
        prepared=ffi_prep_cif(&function->cif,FFI_DEFAULT_ABI,(unsigned)function->argc,
            return_type,function->types);
    else
        prepared=ffi_prep_cif_var(&function->cif,FFI_DEFAULT_ABI,(unsigned)fixed,
            (unsigned)function->argc,return_type,function->types);
#endif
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
 * runs d6 code directly only while an FFI call is waiting on the same thread
 * and VM; a failure there is kept here and raised once C returns, since an
 * exception cannot unwind through C's frames. */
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
    FfiArena arena;
    DiamondVm *vm;
    pthread_t owner;
    /* Made with CALLBACK_QUEUED: a call from another thread waits in the VM's
     * queue for FFI.dispatch instead of being refused. */
    bool queued;
    DiamondObject *function;
    struct FfiCallback *next;
    /* Twice the number of C calls inside ffi_callback_entry, plus 1 once
     * CALLBACK_FREE has released it. A release during a call (the block
     * freeing its own callback, say) leaves the freeing to the last call out. */
    atomic_size_t state;
} FfiCallback;

static pthread_mutex_t ffi_callbacks_lock=PTHREAD_MUTEX_INITIALIZER;
static FfiCallback *ffi_callbacks;

/* A call of a queued callback from a thread that cannot run d6: it lives on
 * the calling thread's stack, which waits until a DISPATCH on the VM's own
 * thread has run it, so its argument and result memory stay valid. */
typedef struct FfiRequest {
    const FfiCallback *callback;
    void *ret;
    void **args;
    bool done;
    struct FfiRequest *next;
} FfiRequest;

/* One per VM that has made a queued callback, never freed. `arrived` wakes a
 * waiting DISPATCH, `finished` the threads whose requests ran. */
typedef struct FfiQueue {
    DiamondVm *vm;
    pthread_mutex_t lock;
    pthread_cond_t arrived;
    pthread_cond_t finished;
    FfiRequest *head;
    FfiRequest *tail;
    struct FfiQueue *next;
} FfiQueue;

static pthread_mutex_t ffi_queues_lock=PTHREAD_MUTEX_INITIALIZER;
static FfiQueue *ffi_queues;

static FfiQueue *ffi_queue_for(DiamondVm *vm,bool create) {
    pthread_mutex_lock(&ffi_queues_lock);
    FfiQueue *queue=ffi_queues;
    while(queue!=nullptr&&queue->vm!=vm)queue=queue->next;
    if(queue==nullptr&&create) {
        queue=calloc(1,sizeof *queue);
        if(queue!=nullptr) {
            queue->vm=vm;
            pthread_mutex_init(&queue->lock,nullptr);
            pthread_cond_init(&queue->arrived,nullptr);
            pthread_cond_init(&queue->finished,nullptr);
            queue->next=ffi_queues;
            ffi_queues=queue;
        }
    }
    pthread_mutex_unlock(&ffi_queues_lock);
    return queue;
}

/* A result for C: libffi wants integers narrower than ffi_arg widened to it,
 * a struct at its own size, and everything else at its own size. */
static void ffi_store_result(const FfiCallback *callback,const void *value,void *ret) {
    const FfiSlot *slot=value;
    switch(callback->return_kind) {
        case FFI_KIND_VOID: return;
        case FFI_KIND_BOOL: case FFI_KIND_UINT8: *(ffi_arg *)ret=slot->u8;return;
        case FFI_KIND_INT8: *(ffi_sarg *)ret=slot->i8;return;
        case FFI_KIND_INT16: *(ffi_sarg *)ret=slot->i16;return;
        case FFI_KIND_UINT16: *(ffi_arg *)ret=slot->u16;return;
        case FFI_KIND_INT32: *(ffi_sarg *)ret=slot->i32;return;
        case FFI_KIND_UINT32: *(ffi_arg *)ret=slot->u32;return;
        default: memcpy(ret,value,callback->cif.rtype->size);return;
    }
}

static void ffi_zero_result(const FfiCallback *callback,void *ret) {
    if(callback->return_kind==FFI_KIND_VOID)return;
    const size_t size=callback->cif.rtype->size;
    memset(ret,0,size<sizeof(ffi_arg)?sizeof(ffi_arg):size);
}

/* Runs the callback's d6 closure for one C call, on its VM's thread, with the
 * chunk and depth of an instruction that is waiting there (an FFI call, or a
 * DISPATCH). C's result is left zeroed when this fails. */
static DiamondVmStatus ffi_run_callback(DiamondVm *vm,const DiamondChunk *chunk,size_t depth,
        const FfiCallback *callback,void **args,void *ret) {
    DiamondValue window[DIAMOND_MAX_ARGUMENTS+1];
    const size_t saved=vm->gc_protected_count;
    window[0]=DIAMOND_OBJECT(callback->function);
    DiamondVmStatus status=gc_protect(vm,window[0])?DIAMOND_VM_OK:DIAMOND_VM_OUT_OF_MEMORY;
    for(size_t index=0;status==DIAMOND_VM_OK&&index<callback->argc;index++) {
        /* A struct argument is the address of its bytes, valid during the call. */
        if(callback->kinds[index]==FFI_KIND_STRUCT)
            window[index+1]=DIAMOND_INT((int64_t)(uintptr_t)args[index]);
        else
            status=ffi_from_c(vm,callback->kinds[index],args[index],&window[index+1]);
        if(status==DIAMOND_VM_OK&&!gc_protect(vm,window[index+1]))status=DIAMOND_VM_OUT_OF_MEMORY;
    }
    DiamondValue result=DIAMOND_NIL;
    if(status==DIAMOND_VM_OK)
        status=call_closure_value(vm,chunk,window,0,1,(uint8_t)callback->argc,depth+1,&result);
    gc_unprotect(vm,saved);
    if(status!=DIAMOND_VM_OK||callback->return_kind==FFI_KIND_VOID)return status;
    if(callback->return_kind==FFI_KIND_STRUCT) {
        void *bytes=nullptr;
        status=ffi_address(vm,"FFI callback struct result",result,false,&bytes);
        if(status==DIAMOND_VM_OK)ffi_store_result(callback,bytes,ret);
        return status;
    }
    FfiSlot slot;
    char *owned=nullptr;
    status=ffi_to_c(vm,"FFI callback result",callback->return_kind,result,&slot,&owned);
    if(status==DIAMOND_VM_OK)ffi_store_result(callback,&slot,ret);
    return status;
}

static void ffi_callback_free(FfiCallback *callback);

static void ffi_callback_run_entry(FfiCallback *callback,void *ret,void **args);

/* Counts the call in, so that a release during it (the block freeing its own
 * callback, or another thread freeing it while a queued call waits) frees the
 * callback only once the last call is out. */
static void ffi_callback_entry(ffi_cif *cif,void *ret,void **args,void *user_data) {
    (void)cif;
    FfiCallback *callback=user_data;
    atomic_fetch_add(&callback->state,2);
    ffi_callback_run_entry(callback,ret,args);
    if(atomic_fetch_sub(&callback->state,2)==3)ffi_callback_free(callback);
}

static void ffi_callback_run_entry(FfiCallback *callback,void *ret,void **args) {
    ffi_zero_result(callback,ret);
    FfiCallContext *context=ffi_active_call;
    if(context!=nullptr&&context->vm==callback->vm) {
        if(context->status!=DIAMOND_VM_OK)return;
        const DiamondVmStatus status=ffi_run_callback(context->vm,context->chunk,context->depth,
            callback,args,ret);
        if(status!=DIAMOND_VM_OK)context->status=status;
        return;
    }
    /* On the VM's own thread with no FFI call waiting, a queued call would
     * wait for itself. */
    if(!callback->queued||pthread_equal(pthread_self(),callback->owner)) {
        fprintf(stderr,"d6: an FFI callback was called outside an FFI call on its own thread; "
            "C gets a zero result (make it with any_thread: true to queue such calls)\n");
        return;
    }
    FfiQueue *queue=ffi_queue_for(callback->vm,false);
    if(queue==nullptr)return;
    FfiRequest request={.callback=callback,.ret=ret,.args=args,.done=false,.next=nullptr};
    pthread_mutex_lock(&queue->lock);
    if(queue->tail!=nullptr)queue->tail->next=&request;
    else queue->head=&request;
    queue->tail=&request;
    pthread_cond_broadcast(&queue->arrived);
    while(!request.done)pthread_cond_wait(&queue->finished,&queue->lock);
    pthread_mutex_unlock(&queue->lock);
}

/* DISPATCH(timeout, nil): on the VM's thread, runs the queued callback calls,
 * first waiting up to `timeout` seconds (nil or 0: not at all) for one to
 * arrive. Returns how many ran. A raise in one stops there: its caller gets a
 * zero result, the rest stay queued, and the exception comes out of DISPATCH. */
static DiamondVmStatus ffi_dispatch(DiamondVm *vm,const DiamondChunk *chunk,size_t depth,
        DiamondValue timeout,DiamondValue *out) {
    double seconds=0;
    if(timeout.kind==DIAMOND_VALUE_INT)seconds=(double)timeout.as.integer;
    else if(timeout.kind==DIAMOND_VALUE_FLOAT)seconds=timeout.as.real;
    else if(timeout.kind!=DIAMOND_VALUE_NIL)
        return ffi_type_error(vm,"FFI.dispatch timeout","a number of seconds or nil",timeout);
    *out=DIAMOND_INT(0);
    FfiQueue *queue=ffi_queue_for(vm,seconds>0);
    if(queue==nullptr)return DIAMOND_VM_OK;
    int64_t ran=0;
    pthread_mutex_lock(&queue->lock);
    if(queue->head==nullptr&&seconds>0) {
        struct timespec deadline;
        clock_gettime(CLOCK_REALTIME,&deadline);
        const double whole=(double)(int64_t)seconds;
        deadline.tv_sec+=(time_t)whole;
        deadline.tv_nsec+=(long)((seconds-whole)*1e9);
        if(deadline.tv_nsec>=1000000000L) {deadline.tv_sec++;deadline.tv_nsec-=1000000000L;}
        while(queue->head==nullptr)
            if(pthread_cond_timedwait(&queue->arrived,&queue->lock,&deadline)!=0)break;
    }
    DiamondVmStatus status=DIAMOND_VM_OK;
    while(queue->head!=nullptr&&status==DIAMOND_VM_OK) {
        FfiRequest *request=queue->head;
        queue->head=request->next;
        if(queue->head==nullptr)queue->tail=nullptr;
        /* The d6 code may make queued calls of its own, or wait: run it unlocked. */
        pthread_mutex_unlock(&queue->lock);
        FfiCallContext context={.vm=vm,.chunk=chunk,.depth=depth,.status=DIAMOND_VM_OK,
            .outer=ffi_active_call};
        ffi_active_call=&context;
        status=ffi_run_callback(vm,chunk,depth,request->callback,request->args,request->ret);
        ffi_active_call=context.outer;
        if(status==DIAMOND_VM_OK&&context.status!=DIAMOND_VM_OK)status=context.status;
        ran++;
        pthread_mutex_lock(&queue->lock);
        request->done=true;
        pthread_cond_broadcast(&queue->finished);
    }
    pthread_mutex_unlock(&queue->lock);
    if(status==DIAMOND_VM_OK)*out=DIAMOND_INT(ran);
    return status;
}

static void ffi_callback_free(FfiCallback *callback) {
    if(callback==nullptr)return;
    if(callback->closure!=nullptr)ffi_closure_free(callback->closure);
    ffi_arena_free(&callback->arena);
    free(callback->kinds);
    free(callback->types);
    free(callback);
}

/* CALLBACK(closure, [return_type, argument types...]) and CALLBACK_QUEUED: a
 * C function pointer that calls the closure. "string" arguments arrive as
 * Strings (nil for NULL); a "string" result is refused, since nothing would
 * own its memory. Struct arguments arrive as addresses, and a struct result
 * is the address of its bytes. */
static DiamondVmStatus ffi_callback_new(DiamondVm *vm,DiamondValue function,DiamondValue signature,
        bool queued,DiamondValue *out) {
#ifdef DIAMOND_FFI_BUILTIN
    (void)queued;
    snprintf(vm->error,sizeof vm->error,"this build of d6 cannot make FFI callbacks");
    return DIAMOND_VM_PROGRAM_ERROR;
#endif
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
    if(queued&&ffi_queue_for(vm,true)==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
    FfiCallback *callback=calloc(1,sizeof *callback);
    if(callback==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
    callback->vm=vm;
    callback->owner=pthread_self();
    callback->queued=queued;
    callback->function=function.as.object;
    callback->kinds=calloc(types->count,sizeof *callback->kinds);
    callback->types=calloc(types->count,sizeof *callback->types);
    if(callback->kinds==nullptr||callback->types==nullptr) {
        ffi_callback_free(callback);
        return DIAMOND_VM_OUT_OF_MEMORY;
    }
    ffi_type *return_type=nullptr;
    DiamondVmStatus status=ffi_type_argument(vm,types->values[0],true,&callback->arena,0,
        &callback->return_kind,&return_type);
    if(status==DIAMOND_VM_OK&&callback->return_kind==FFI_KIND_STRING) {
        snprintf(vm->error,sizeof vm->error,
            "an FFI callback cannot return a \"string\": return a \"pointer\" to memory C may keep");
        status=DIAMOND_VM_ARITY_ERROR;
    }
    for(size_t index=1;status==DIAMOND_VM_OK&&index<types->count;index++) {
        status=ffi_type_argument(vm,types->values[index],false,&callback->arena,0,
            &callback->kinds[callback->argc],&callback->types[callback->argc]);
        callback->argc++;
    }
    if(status!=DIAMOND_VM_OK) {ffi_callback_free(callback);return status;}
    callback->closure=ffi_closure_alloc(sizeof(ffi_closure),&callback->code);
    if(callback->closure==nullptr) {ffi_callback_free(callback);return DIAMOND_VM_OUT_OF_MEMORY;}
    if(ffi_prep_cif(&callback->cif,FFI_DEFAULT_ABI,(unsigned)callback->argc,return_type,
            callback->types)!=FFI_OK||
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
    /* Unlinked, so it can't be released twice; a call still inside frees it on the way out. */
    if(atomic_fetch_or(&found->state,1)==0)ffi_callback_free(found);
    return DIAMOND_VM_OK;
}

static DiamondVmStatus ffi_call_function(DiamondVm *vm,const DiamondChunk *chunk,size_t depth,
        DiamondValue id,DiamondValue arguments,DiamondValue *out) {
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
        /* A struct argument is the address of its bytes, which libffi copies. */
        if(function->kinds[index]==FFI_KIND_STRUCT)
            status=ffi_address(vm,what,values->values[index],false,&pointers[index]);
        else {
            status=ffi_to_c(vm,what,function->kinds[index],values->values[index],&slots[index],
                &owned[index]);
            pointers[index]=&slots[index];
        }
    }
    /* A struct result goes to fresh memory that the caller frees. */
    void *struct_result=nullptr;
    if(status==DIAMOND_VM_OK&&function->return_kind==FFI_KIND_STRUCT) {
        const size_t size=function->cif.rtype->size;
        struct_result=calloc(1,size<sizeof(FfiSlot)?sizeof(FfiSlot):size);
        if(struct_result==nullptr)status=DIAMOND_VM_OUT_OF_MEMORY;
    }
    if(status==DIAMOND_VM_OK) {
        FfiSlot result;
        memset(&result,0,sizeof result);
        FfiCallContext context={.vm=vm,.chunk=chunk,.depth=depth,.status=DIAMOND_VM_OK,
            .outer=ffi_active_call};
        ffi_active_call=&context;
        errno=0;
        ffi_call(&function->cif,FFI_FN(function->address),
            struct_result!=nullptr?struct_result:(void *)&result,pointers);
        ffi_last_errno=errno;
        ffi_active_call=context.outer;
        if(context.status!=DIAMOND_VM_OK)status=context.status;
        else if(struct_result!=nullptr) {
            *out=DIAMOND_INT((int64_t)(uintptr_t)struct_result);
            struct_result=nullptr;
        } else {
            ffi_narrow_result(function->return_kind,&result);
            status=ffi_from_c(vm,function->return_kind,&result,out);
        }
    }
    free(struct_result);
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

/* LAYOUT(type): [size, alignment] of a type name; for a struct description,
 * [size, alignment, offset of each field...] as libffi lays it out. */
static DiamondVmStatus ffi_layout(DiamondVm *vm,DiamondValue description,DiamondValue *out) {
    FfiArena arena={0};
    FfiKind kind=FFI_KIND_INVALID;
    ffi_type *type=nullptr;
    DiamondVmStatus status=ffi_type_argument(vm,description,false,&arena,0,&kind,&type);
    if(status!=DIAMOND_VM_OK) {ffi_arena_free(&arena);return status;}
    size_t fields=0;
    size_t *offsets=nullptr;
    if(kind==FFI_KIND_STRUCT) {
        while(type->elements[fields]!=nullptr)fields++;
        offsets=calloc(fields,sizeof *offsets);
        if(offsets==nullptr) {ffi_arena_free(&arena);return DIAMOND_VM_OUT_OF_MEMORY;}
        if(ffi_get_struct_offsets(FFI_DEFAULT_ABI,type,offsets)!=FFI_OK) {
            free(offsets);
            ffi_arena_free(&arena);
            snprintf(vm->error,sizeof vm->error,"libffi cannot lay out that struct");
            return DIAMOND_VM_ARITY_ERROR;
        }
    }
    DiamondValue *numbers=calloc(fields+2,sizeof *numbers);
    if(numbers==nullptr)status=DIAMOND_VM_OUT_OF_MEMORY;
    else {
        numbers[0]=DIAMOND_INT((int64_t)type->size);
        numbers[1]=DIAMOND_INT((int64_t)type->alignment);
        for(size_t index=0;index<fields;index++)numbers[index+2]=DIAMOND_INT((int64_t)offsets[index]);
        DiamondArray *result=allocate_array(vm,numbers,fields+2);
        if(result==nullptr)status=DIAMOND_VM_OUT_OF_MEMORY;
        else *out=DIAMOND_OBJECT(result);
        free(numbers);
    }
    free(offsets);
    ffi_arena_free(&arena);
    return status;
}

static bool value_is_ffi_memory(DiamondValue value) {
    return value.kind==DIAMOND_VALUE_OBJECT&&value.as.object->kind==DIAMOND_OBJECT_FFI_MEMORY;
}

/* MEMORY(size): zeroed memory owned by a GC object, freed when the object is swept
 * (or early, by FREE on it). Its size counts toward the next collection. */
static DiamondVmStatus ffi_memory_new(DiamondVm *vm,DiamondValue size_value,DiamondValue *out) {
    size_t size=0;
    DiamondVmStatus status=ffi_size_argument(vm,"FFI allocation size",size_value,&size);
    if(status!=DIAMOND_VM_OK)return status;
    if(!maybe_collect(vm))return DIAMOND_VM_OUT_OF_MEMORY;
    DiamondFfiMemory *handle=malloc(sizeof *handle);
    void *memory=calloc(1,size==0?1:size);
    if(handle==nullptr||memory==nullptr) {free(handle);free(memory);return DIAMOND_VM_OUT_OF_MEMORY;}
    *handle=(DiamondFfiMemory){.object={.next=vm->young_objects,.kind=DIAMOND_OBJECT_FFI_MEMORY},
        .memory=memory,.size=size};
    vm->young_objects=&handle->object;
    vm->bytes_allocated+=sizeof *handle+size;
    *out=DIAMOND_OBJECT(handle);
    return DIAMOND_VM_OK;
}

/* Reading many rows without a d6-level call per column: a ROWS_PREPARE'd table of C
 * functions with a fixed shape, which ROWS then calls directly (their signatures are known
 * here, so libffi is not involved). The shape is the one SQLite's statements have: bind by
 * position, step, then ask each column for its type and value. The `sqlite3` cut is its user.
 *
 * The slots are in this order in ROWS_PREPARE's Array. */
enum { FFI_ROWS_FUNCTIONS = 18, FFI_ROWS_CODES = 6 };
typedef union {
    void *functions[FFI_ROWS_FUNCTIONS];
    struct {
        int (*reset)(void *);
        int (*clear)(void *);
        int (*parameter_count)(void *);
        int (*parameter_index)(void *,const char *);
        int (*bind_null)(void *,int);
        int (*bind_integer)(void *,int,int64_t);
        int (*bind_real)(void *,int,double);
        int (*bind_text)(void *,int,const char *,int,void (*)(void *));
        int (*step)(void *);
        int (*column_count)(void *);
        const char *(*column_name)(void *,int);
        int (*column_type)(void *,int);
        int64_t (*column_integer)(void *,int);
        double (*column_real)(void *,int);
        const void *(*column_text)(void *,int);
        int (*column_bytes)(void *,int);
        /* These two take the connection the statement belongs to. */
        int (*changes)(void *);
        void (*interrupt)(void *);
    } call;
} FfiRowFunctions;

typedef struct {
    FfiRowFunctions c;
    /* What step returns for a row and at the end, and column_type's codes; any other
     * column type is read as text. */
    int64_t row,done,interrupted,integer,real,null;
} FfiRows;

/* Prepared like functions: kept for the process's life, one per distinct table. */
static FfiRows **ffi_rows_tables;
static size_t ffi_rows_count;

/* ROWS_PREPARE([18 function addresses, then the 6 codes]) -> id */
static DiamondVmStatus ffi_rows_prepare(DiamondVm *vm,DiamondValue description,DiamondValue *out) {
    if(!value_is_array(description)||((const DiamondArray *)description.as.object)->count!=
            FFI_ROWS_FUNCTIONS+FFI_ROWS_CODES)
        return ffi_type_error(vm,"FFI row functions","an Array of 24 Ints",description);
    const DiamondArray *entries=(const DiamondArray *)description.as.object;
    FfiRows table;
    memset(&table,0,sizeof table);
    for(size_t index=0;index<FFI_ROWS_FUNCTIONS;index++) {
        const DiamondVmStatus status=ffi_address(vm,"FFI row function",entries->values[index],false,
            &table.c.functions[index]);
        if(status!=DIAMOND_VM_OK)return status;
    }
    int64_t *const codes[FFI_ROWS_CODES]={&table.row,&table.done,&table.interrupted,
        &table.integer,&table.real,&table.null};
    for(size_t index=0;index<FFI_ROWS_CODES;index++) {
        const DiamondValue code=entries->values[FFI_ROWS_FUNCTIONS+index];
        if(code.kind!=DIAMOND_VALUE_INT)return ffi_type_error(vm,"FFI row code","an Int",code);
        *codes[index]=code.as.integer;
    }
    DiamondVmStatus status=DIAMOND_VM_OK;
    pthread_mutex_lock(&ffi_functions_lock);
    size_t id=0;
    while(id<ffi_rows_count&&memcmp(ffi_rows_tables[id],&table,sizeof table)!=0)id++;
    if(id==ffi_rows_count) {
        FfiRows **bigger=realloc(ffi_rows_tables,(ffi_rows_count+1)*sizeof *bigger);
        if(bigger!=nullptr)ffi_rows_tables=bigger;
        FfiRows *kept=malloc(sizeof *kept);
        if(bigger==nullptr||kept==nullptr) {free(kept);status=DIAMOND_VM_OUT_OF_MEMORY;}
        else {*kept=table;ffi_rows_tables[ffi_rows_count++]=kept;}
    }
    pthread_mutex_unlock(&ffi_functions_lock);
    if(status==DIAMOND_VM_OK)*out=DIAMOND_INT((int64_t)id+1);
    return status;
}

/* Binds one value; *code is what C returned. */
static DiamondVmStatus ffi_rows_bind(DiamondVm *vm,const FfiRows *table,void *statement,int position,
        DiamondValue value,int *code) {
    switch(value.kind) {
        case DIAMOND_VALUE_NIL: *code=table->c.call.bind_null(statement,position);return DIAMOND_VM_OK;
        case DIAMOND_VALUE_INT:
            *code=table->c.call.bind_integer(statement,position,value.as.integer);return DIAMOND_VM_OK;
        case DIAMOND_VALUE_BOOL:
            *code=table->c.call.bind_integer(statement,position,value.as.boolean?1:0);return DIAMOND_VM_OK;
        case DIAMOND_VALUE_FLOAT:
            *code=table->c.call.bind_real(statement,position,value.as.real);return DIAMOND_VM_OK;
        default: break;
    }
    if(!value_is_string(value)) {
        snprintf(vm->error,sizeof vm->error,"unsupported parameter type at position %d",position);
        return DIAMOND_VM_TYPE_ERROR;
    }
    const DiamondString *text=(const DiamondString *)value.as.object;
    if(text->length>INT_MAX) {
        snprintf(vm->error,sizeof vm->error,"the parameter at position %d is too long",position);
        return DIAMOND_VM_ARITY_ERROR;
    }
    /* The destructor (void (*)(void *))-1 asks the library to copy the bytes. */
    *code=table->c.call.bind_text(statement,position,text->chars,(int)text->length,
        (void (*)(void *))(intptr_t)-1);
    return DIAMOND_VM_OK;
}

static DiamondVmStatus ffi_rows_bind_all(DiamondVm *vm,const FfiRows *table,void *statement,
        DiamondValue parameters,int *code) {
    const int expected=table->c.call.parameter_count(statement);
    const bool named=parameters.kind==DIAMOND_VALUE_OBJECT&&
        parameters.as.object->kind==DIAMOND_OBJECT_HASH;
    if(!named&&parameters.kind!=DIAMOND_VALUE_NIL&&!value_is_array(parameters)) {
        snprintf(vm->error,sizeof vm->error,"params must be an Array or a Hash");
        return DIAMOND_VM_TYPE_ERROR;
    }
    const size_t count=named?((const DiamondHash *)parameters.as.object)->count:
        parameters.kind==DIAMOND_VALUE_NIL?0:((const DiamondArray *)parameters.as.object)->count;
    if(count!=(size_t)expected) {
        snprintf(vm->error,sizeof vm->error,"the statement takes %d parameter%s, got %zu",
            expected,expected==1?"":"s",count);
        return DIAMOND_VM_ARITY_ERROR;
    }
    for(size_t index=0;index<count;index++) {
        int position=(int)index+1;
        DiamondValue value;
        if(named) {
            const DiamondHash *hash=(const DiamondHash *)parameters.as.object;
            const DiamondValue key=hash->entries[index].key;
            value=hash->entries[index].value;
            if(!value_is_string(key)) {
                snprintf(vm->error,sizeof vm->error,"a named parameter's key must be a String");
                return DIAMOND_VM_TYPE_ERROR;
            }
            const DiamondString *name=(const DiamondString *)key.as.object;
            char *placeholder=malloc(name->length+2);
            if(placeholder==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
            placeholder[0]=':';
            memcpy(placeholder+1,name->chars,name->length);
            placeholder[name->length+1]='\0';
            position=table->c.call.parameter_index(statement,placeholder);
            free(placeholder);
            if(position==0) {
                snprintf(vm->error,sizeof vm->error,"the statement has no parameter named ':%.*s'",
                    (int)(name->length>80?80:name->length),name->chars);
                return DIAMOND_VM_ARITY_ERROR;
            }
        } else value=((const DiamondArray *)parameters.as.object)->values[index];
        const DiamondVmStatus status=ffi_rows_bind(vm,table,statement,position,value,code);
        if(status!=DIAMOND_VM_OK||*code!=0)return status;
    }
    return DIAMOND_VM_OK;
}

static DiamondVmStatus ffi_rows_column(DiamondVm *vm,const FfiRows *table,void *statement,int column,
        DiamondValue *out) {
    const int64_t type=table->c.call.column_type(statement,column);
    if(type==table->integer)*out=DIAMOND_INT(table->c.call.column_integer(statement,column));
    else if(type==table->real)*out=DIAMOND_FLOAT(table->c.call.column_real(statement,column));
    else if(type==table->null)*out=DIAMOND_NIL;
    else {
        const char *text=table->c.call.column_text(statement,column);
        const int length=table->c.call.column_bytes(statement,column);
        DiamondString *copy=allocate_string(vm,text!=nullptr?text:"",
            text!=nullptr&&length>0?(size_t)length:0);
        if(copy==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
        *out=DIAMOND_OBJECT(copy);
    }
    return DIAMOND_VM_OK;
}

/* Adds the statement's current row to `rows`. The column names are read once, after the
 * first step (a schema change can make a step recompile the statement), and every row
 * shares those key Strings. The caller has both Arrays protected from the GC. */
static DiamondVmStatus ffi_rows_append(DiamondVm *vm,const FfiRows *table,void *statement,
        DiamondArray *rows,DiamondArray *names) {
    if(rows->count==0) {
        const int columns=table->c.call.column_count(statement);
        for(int column=0;column<columns;column++) {
            const char *name=table->c.call.column_name(statement,column);
            if(name==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
            DiamondString *key=allocate_string(vm,name,strlen(name));
            if(key==nullptr||!array_push(vm,names,DIAMOND_OBJECT(key)))return DIAMOND_VM_OUT_OF_MEMORY;
        }
    }
    DiamondHash *row=allocate_hash(vm);
    if(row==nullptr||!array_push(vm,rows,DIAMOND_OBJECT(row)))return DIAMOND_VM_OUT_OF_MEMORY;
    for(size_t column=0;column<names->count;column++) {
        DiamondValue value=DIAMOND_NIL;
        const DiamondVmStatus status=ffi_rows_column(vm,table,statement,(int)column,&value);
        if(status!=DIAMOND_VM_OK)return status;
        /* hash_set collects nothing, so `value` needs no protection of its own. */
        if(!hash_set(vm,row,names->values[column],value))return DIAMOND_VM_OUT_OF_MEMORY;
    }
    return DIAMOND_VM_OK;
}

/* ROWS(id, [statement, connection, parameters, collect]) binds the parameters and steps the
 * statement to its end. Returns the rows as an Array of Hashes, or without `collect` the
 * number of changed rows. When C reports an error, returns its code as [code]. The statement
 * is always left reset, with no bindings, so it holds no lock. */
static DiamondVmStatus ffi_rows_run(DiamondVm *vm,const DiamondChunk *chunk,size_t depth,
        DiamondValue id,DiamondValue request_value,DiamondValue *out) {
    pthread_mutex_lock(&ffi_functions_lock);
    const FfiRows *table=id.kind==DIAMOND_VALUE_INT&&id.as.integer>=1&&
        (uint64_t)id.as.integer<=ffi_rows_count?ffi_rows_tables[id.as.integer-1]:nullptr;
    pthread_mutex_unlock(&ffi_functions_lock);
    if(table==nullptr)return ffi_type_error(vm,"FFI row functions","a prepared id",id);
    if(!value_is_array(request_value)||((const DiamondArray *)request_value.as.object)->count!=4)
        return ffi_type_error(vm,"FFI rows","[statement, connection, parameters, collect]",request_value);
    const DiamondArray *request=(const DiamondArray *)request_value.as.object;
    void *statement=nullptr,*connection=nullptr;
    DiamondVmStatus status=ffi_address(vm,"FFI statement",request->values[0],false,&statement);
    if(status==DIAMOND_VM_OK)
        status=ffi_address(vm,"FFI connection",request->values[1],false,&connection);
    if(status!=DIAMOND_VM_OK)return status;
    const DiamondValue parameters=request->values[2];
    const bool collect=request->values[3].kind==DIAMOND_VALUE_BOOL&&request->values[3].as.boolean;

    const size_t protected_count=vm->gc_protected_count;
    DiamondArray *rows=nullptr,*names=nullptr;
    if(collect) {
        rows=allocate_array(vm,nullptr,0);
        if(rows==nullptr||!gc_protect(vm,DIAMOND_OBJECT(rows)))return DIAMOND_VM_OUT_OF_MEMORY;
        names=allocate_array(vm,nullptr,0);
        if(names==nullptr||!gc_protect(vm,DIAMOND_OBJECT(names))) {
            gc_unprotect(vm,protected_count);
            return DIAMOND_VM_OUT_OF_MEMORY;
        }
    }
    /* A function the library calls back during a step runs as in any FFI call. */
    FfiCallContext context={.vm=vm,.chunk=chunk,.depth=depth,.status=DIAMOND_VM_OK,
        .outer=ffi_active_call};
    ffi_active_call=&context;
    FfiInterrupt interrupt={.call=table->c.call.interrupt,.argument=connection};
    int bound=0;
    int64_t code=table->done;
    status=ffi_rows_bind_all(vm,table,statement,parameters,&bound);
    if(status==DIAMOND_VM_OK&&bound!=0)code=bound;
    else while(status==DIAMOND_VM_OK) {
        if(!vm_blocking_call_begin(vm,DIAMOND_BLOCKING_FFI,&interrupt)) {
            status=DIAMOND_VM_INTERRUPTED;
            break;
        }
        code=table->c.call.step(statement);
        vm_blocking_call_end(vm);
        if(context.status!=DIAMOND_VM_OK)status=context.status;
        else if(code==table->interrupted&&vm_interrupt_requested(vm))status=DIAMOND_VM_INTERRUPTED;
        else if(code!=table->row)break;
        else if(collect)status=ffi_rows_append(vm,table,statement,rows,names);
    }
    const bool finished=status==DIAMOND_VM_OK&&code==table->done;
    const int changed=finished&&!collect?table->c.call.changes(connection):0;
    (void)table->c.call.reset(statement);
    (void)table->c.call.clear(statement);
    ffi_active_call=context.outer;
    if(status==DIAMOND_VM_OK) {
        if(finished)*out=collect?DIAMOND_OBJECT(rows):DIAMOND_INT(changed);
        else {
            const DiamondValue failure=DIAMOND_INT(code);
            DiamondArray *wrapped=allocate_array(vm,&failure,1);
            if(wrapped==nullptr)status=DIAMOND_VM_OUT_OF_MEMORY;
            else *out=DIAMOND_OBJECT(wrapped);
        }
    }
    gc_unprotect(vm,protected_count);
    return status;
}

/* OWN(address, release function's address): a handle like MEMORY's for something C made,
 * which `release` disposes of when the handle is swept, freed early or the VM ends. */
static DiamondVmStatus ffi_own(DiamondVm *vm,DiamondValue address,DiamondValue release,
        DiamondValue *out) {
    void *memory=nullptr,*function=nullptr;
    DiamondVmStatus status=ffi_address(vm,"FFI owned address",address,false,&memory);
    if(status==DIAMOND_VM_OK)
        status=ffi_address(vm,"FFI release function",release,false,&function);
    if(status!=DIAMOND_VM_OK)return status;
    if(!maybe_collect(vm))return DIAMOND_VM_OUT_OF_MEMORY;
    DiamondFfiMemory *handle=malloc(sizeof *handle);
    if(handle==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
    *handle=(DiamondFfiMemory){.object={.next=vm->young_objects,.kind=DIAMOND_OBJECT_FFI_MEMORY},
        .memory=memory,.release=(void (*)(void *))FFI_FN(function)};
    vm->young_objects=&handle->object;
    vm->bytes_allocated+=sizeof *handle;
    *out=DIAMOND_OBJECT(handle);
    return DIAMOND_VM_OK;
}

/* PLATFORM: [architecture, operating system], for choices the C ABI makes per platform. */
static DiamondVmStatus ffi_platform(DiamondVm *vm,DiamondValue *out) {
#if defined(__x86_64__)
    const char *arch="x86_64";
#elif defined(__aarch64__)
    const char *arch="aarch64";
#else
    const char *arch="unknown";
#endif
#if defined(__APPLE__)
    const char *os="macos";
#elif defined(__linux__)
    const char *os="linux";
#elif defined(__FreeBSD__)
    const char *os="freebsd";
#else
    const char *os="unknown";
#endif
    DiamondString *arch_string=allocate_string(vm,arch,strlen(arch));
    if(arch_string==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
    DiamondValue names[2]={DIAMOND_OBJECT(arch_string),DIAMOND_NIL};
    const size_t saved=vm->gc_protected_count;
    if(!gc_protect(vm,names[0]))return DIAMOND_VM_OUT_OF_MEMORY;
    DiamondString *os_string=allocate_string(vm,os,strlen(os));
    DiamondArray *pair=nullptr;
    if(os_string!=nullptr) {
        names[1]=DIAMOND_OBJECT(os_string);
        if(gc_protect(vm,names[1]))pair=allocate_array(vm,names,2);
    }
    gc_unprotect(vm,saved);
    if(pair==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
    *out=DIAMOND_OBJECT(pair);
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
#ifndef DIAMOND_FFI_BUILTIN
            if(status==DIAMOND_VM_OK)dlclose(handle);
#endif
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
            if(value_is_ffi_memory(first)) {
                DiamondFfiMemory *handle=(DiamondFfiMemory *)first.as.object;
                ffi_memory_release(handle);
                return DIAMOND_VM_OK;
            }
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
        case DIAMOND_FFI_LAYOUT: return ffi_layout(vm,first,out);
        case DIAMOND_FFI_ERRNO:
            *out=DIAMOND_INT(ffi_last_errno);
            return DIAMOND_VM_OK;
        case DIAMOND_FFI_CALLBACK: return ffi_callback_new(vm,first,second,false,out);
        case DIAMOND_FFI_CALLBACK_FREE: return ffi_callback_release(vm,first);
        case DIAMOND_FFI_CALLBACK_QUEUED: return ffi_callback_new(vm,first,second,true,out);
        case DIAMOND_FFI_DISPATCH: return ffi_dispatch(vm,chunk,depth,first,out);
        case DIAMOND_FFI_MEMORY: return ffi_memory_new(vm,first,out);
        case DIAMOND_FFI_PLATFORM: return ffi_platform(vm,out);
        case DIAMOND_FFI_ROWS_PREPARE: return ffi_rows_prepare(vm,first,out);
        case DIAMOND_FFI_ROWS: return ffi_rows_run(vm,chunk,depth,first,second,out);
        case DIAMOND_FFI_OWN: return ffi_own(vm,first,second,out);
        case DIAMOND_FFI_MEMORY_ADDRESS:
            if(!value_is_ffi_memory(first))return ffi_type_error(vm,"FFI memory","an FFI memory handle",first);
            *out=DIAMOND_INT((int64_t)(uintptr_t)((DiamondFfiMemory *)first.as.object)->memory);
            return DIAMOND_VM_OK;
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
        "FFI is not compiled into this build of d6 (it was built with NO_FFI or MINIMAL)");
    return DIAMOND_VM_PROGRAM_ERROR;
}

#endif
