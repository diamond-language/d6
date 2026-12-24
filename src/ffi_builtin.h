/* A stand-in for libffi and dlopen in builds that can't load libraries: a static musl d6, and
 * the browser one. SQLite is linked into those, and this is a table of the functions the
 * `sqlite3` cut calls, each with its exact C signature. FFI finds them under SQLite's usual
 * library names, so the same cut works everywhere. Anything else raises: there is no way to
 * call a function whose signature this file doesn't know.
 *
 * The first half has the few names of <ffi.h> that src/vm_ffi.c uses. Included only there. */
#ifndef DIAMOND_FFI_BUILTIN_H
#define DIAMOND_FFI_BUILTIN_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>
#ifndef DIAMOND_NO_SQLITE
#include <sqlite3.h>
#endif

typedef struct ffi_type {
    size_t size;
    unsigned short alignment;
    unsigned short type;
    struct ffi_type **elements;
} ffi_type;
typedef uint64_t ffi_arg;
typedef int64_t ffi_sarg;
typedef enum { FFI_OK = 0, FFI_BAD_TYPEDEF } ffi_status;
enum { FFI_DEFAULT_ABI = 0, FFI_TYPE_SCALAR = 0, FFI_TYPE_STRUCT = 13 };
typedef struct {
    unsigned nargs;
    ffi_type *rtype;
    ffi_type **arg_types;
} ffi_cif;
typedef struct { char unused; } ffi_closure;
#define FFI_FN(address_) (__extension__ (void (*)(void))(address_))

#define FFI_BUILTIN_SCALAR(name_,ctype_) \
    static ffi_type ffi_type_##name_={sizeof(ctype_),alignof(ctype_),FFI_TYPE_SCALAR,nullptr}
FFI_BUILTIN_SCALAR(sint8,int8_t);
FFI_BUILTIN_SCALAR(uint8,uint8_t);
FFI_BUILTIN_SCALAR(sint16,int16_t);
FFI_BUILTIN_SCALAR(uint16,uint16_t);
FFI_BUILTIN_SCALAR(sint32,int32_t);
FFI_BUILTIN_SCALAR(uint32,uint32_t);
FFI_BUILTIN_SCALAR(sint64,int64_t);
FFI_BUILTIN_SCALAR(uint64,uint64_t);
FFI_BUILTIN_SCALAR(float,float);
FFI_BUILTIN_SCALAR(double,double);
FFI_BUILTIN_SCALAR(pointer,void *);
static ffi_type ffi_type_void={1,1,FFI_TYPE_SCALAR,nullptr};

/* C's layout for a struct: each field at the next multiple of its alignment. `offsets` may be
 * null, for a struct inside another. */
static ffi_status ffi_get_struct_offsets(int abi,ffi_type *type,size_t *offsets) {
    size_t offset=0;
    unsigned short alignment=1;
    for(size_t index=0;type->elements[index]!=nullptr;index++) {
        ffi_type *field=type->elements[index];
        if(field->type==FFI_TYPE_STRUCT&&field->size==0&&
           ffi_get_struct_offsets(abi,field,nullptr)!=FFI_OK)return FFI_BAD_TYPEDEF;
        if(field->alignment>alignment)alignment=field->alignment;
        offset=(offset+field->alignment-1)/field->alignment*field->alignment;
        if(offsets!=nullptr)offsets[index]=offset;
        offset+=field->size;
    }
    if(offset==0)return FFI_BAD_TYPEDEF;
    type->alignment=alignment;
    type->size=(offset+alignment-1)/alignment*alignment;
    return FFI_OK;
}

/* Every shape the table's functions have, named result first: i int, l int64, p pointer or
 * string, v void. */
typedef enum {
    /* Only for FFI::Rows, FFI::Pointer.owned and the like, which call it directly. */
    FFI_SHAPE_NONE,
    FFI_SHAPE_I_P,
    FFI_SHAPE_L_P,
    FFI_SHAPE_P_P,
    FFI_SHAPE_I_PPIP,
    FFI_SHAPE_I_PPIPP,
} FfiShape;

typedef struct {
    const char *name;
    void *address;
    FfiShape shape;
} FfiBuiltin;

#ifndef DIAMOND_NO_SQLITE
/* FFI::Pointer.owned calls its release function as returning nothing. WebAssembly traps when a
 * function is called as a type it isn't, so these two are. */
static void ffi_sqlite3_close(void *connection) { (void)sqlite3_close_v2(connection); }
static void ffi_sqlite3_finalize(void *statement) { (void)sqlite3_finalize(statement); }
#endif

/* What dlopen returned is a handle to this. */
static const FfiBuiltin ffi_builtins[]={
#ifndef DIAMOND_NO_SQLITE
#define FFI_BUILTIN(name_,shape_) {#name_,__extension__ (void *)name_,shape_}
    FFI_BUILTIN(sqlite3_open_v2,FFI_SHAPE_I_PPIP),
    FFI_BUILTIN(sqlite3_prepare_v2,FFI_SHAPE_I_PPIPP),
    FFI_BUILTIN(sqlite3_errmsg,FFI_SHAPE_P_P),
    FFI_BUILTIN(sqlite3_last_insert_rowid,FFI_SHAPE_L_P),
    FFI_BUILTIN(sqlite3_column_count,FFI_SHAPE_I_P),
    FFI_BUILTIN(sqlite3_reset,FFI_SHAPE_I_P),
    FFI_BUILTIN(sqlite3_step,FFI_SHAPE_I_P),
    FFI_BUILTIN(sqlite3_changes,FFI_SHAPE_I_P),
    FFI_BUILTIN(sqlite3_clear_bindings,FFI_SHAPE_I_P),
    FFI_BUILTIN(sqlite3_bind_parameter_count,FFI_SHAPE_I_P),
    {"sqlite3_close_v2",__extension__ (void *)ffi_sqlite3_close,FFI_SHAPE_NONE},
    {"sqlite3_finalize",__extension__ (void *)ffi_sqlite3_finalize,FFI_SHAPE_NONE},
    FFI_BUILTIN(sqlite3_bind_parameter_index,FFI_SHAPE_NONE),
    FFI_BUILTIN(sqlite3_bind_null,FFI_SHAPE_NONE),
    FFI_BUILTIN(sqlite3_bind_int64,FFI_SHAPE_NONE),
    FFI_BUILTIN(sqlite3_bind_double,FFI_SHAPE_NONE),
    FFI_BUILTIN(sqlite3_bind_text,FFI_SHAPE_NONE),
    FFI_BUILTIN(sqlite3_column_name,FFI_SHAPE_NONE),
    FFI_BUILTIN(sqlite3_column_type,FFI_SHAPE_NONE),
    FFI_BUILTIN(sqlite3_column_int64,FFI_SHAPE_NONE),
    FFI_BUILTIN(sqlite3_column_double,FFI_SHAPE_NONE),
    FFI_BUILTIN(sqlite3_column_blob,FFI_SHAPE_NONE),
    FFI_BUILTIN(sqlite3_column_bytes,FFI_SHAPE_NONE),
    FFI_BUILTIN(sqlite3_interrupt,FFI_SHAPE_NONE),
#undef FFI_BUILTIN
#endif
    {nullptr,nullptr,FFI_SHAPE_NONE},
};

/* SQLite by any of its names: a path to it, `libsqlite3.so.0`, `libsqlite3.dylib`. */
static void *ffi_builtin_open(const char *name) {
    if(ffi_builtins[0].name==nullptr||name==nullptr)return nullptr;
    const char *slash=strrchr(name,'/');
    const char *file=slash==nullptr?name:slash+1;
    static const char expected[]="libsqlite3.";
    if(strncmp(file,expected,sizeof expected-1)!=0)return nullptr;
    return (void *)(uintptr_t)ffi_builtins;
}

static void *ffi_builtin_symbol(const char *name) {
    for(const FfiBuiltin *entry=ffi_builtins;entry->name!=nullptr;entry++)
        if(strcmp(entry->name,name)==0)return entry->address;
    return nullptr;
}

static FfiShape ffi_builtin_shape(const void *address) {
    for(const FfiBuiltin *entry=ffi_builtins;entry->name!=nullptr;entry++)
        if(entry->address==address)return entry->shape;
    return FFI_SHAPE_NONE;
}

/* Whether `address` is a function of the table declared with its own signature. */
static bool ffi_builtin_accepts(const void *address,const ffi_type *result,size_t count,
        ffi_type *const *arguments) {
    static const char *const shapes[]={[FFI_SHAPE_NONE]="",[FFI_SHAPE_I_P]="ip",
        [FFI_SHAPE_L_P]="lp",[FFI_SHAPE_P_P]="pp",[FFI_SHAPE_I_PPIP]="ippip",
        [FFI_SHAPE_I_PPIPP]="ippipp"};
    const char *shape=shapes[ffi_builtin_shape(address)];
    if(strlen(shape)!=count+1)return false;
    for(size_t index=0;index<=count;index++) {
        const ffi_type *given=index==0?result:arguments[index-1];
        const ffi_type *wanted=shape[index]=='i'?&ffi_type_sint32:
            shape[index]=='l'?&ffi_type_sint64:&ffi_type_pointer;
        if(given!=wanted)return false;
    }
    return true;
}

static ffi_status ffi_prep_cif(ffi_cif *cif,int abi,unsigned count,ffi_type *result,
        ffi_type **arguments) {
    (void)abi;
    *cif=(ffi_cif){.nargs=count,.rtype=result,.arg_types=arguments};
    return FFI_OK;
}

/* ffi_prepare let through only signatures ffi_builtin_accepts, so these casts are exact. */
static void ffi_call(ffi_cif *cif,void (*function)(void),void *result,void **arguments) {
    (void)cif;
    void *const address=__extension__ (void *)function;
#define FFI_POINTER(index_) (*(void **)arguments[index_])
#define FFI_INT(index_) (*(int *)arguments[index_])
    switch(ffi_builtin_shape(address)) {
        case FFI_SHAPE_NONE: break;
        case FFI_SHAPE_I_P:
            *(ffi_sarg *)result=((int (*)(void *))function)(FFI_POINTER(0));
            break;
        case FFI_SHAPE_L_P:
            *(int64_t *)result=((int64_t (*)(void *))function)(FFI_POINTER(0));
            break;
        case FFI_SHAPE_P_P:
            *(void **)result=((void *(*)(void *))function)(FFI_POINTER(0));
            break;
        case FFI_SHAPE_I_PPIP:
            *(ffi_sarg *)result=((int (*)(void *,void *,int,void *))function)(
                FFI_POINTER(0),FFI_POINTER(1),FFI_INT(2),FFI_POINTER(3));
            break;
        case FFI_SHAPE_I_PPIPP:
            *(ffi_sarg *)result=((int (*)(void *,void *,int,void *,void *))function)(
                FFI_POINTER(0),FFI_POINTER(1),FFI_INT(2),FFI_POINTER(3),FFI_POINTER(4));
            break;
    }
#undef FFI_POINTER
#undef FFI_INT
}

/* No callbacks: src/vm_ffi.c refuses to make one before it gets here. */
static ffi_closure *ffi_closure_alloc(size_t size,void **code) {
    (void)size;*code=nullptr;
    return nullptr;
}
static void ffi_closure_free(ffi_closure *closure) { (void)closure; }
static ffi_status ffi_prep_closure_loc(ffi_closure *closure,ffi_cif *cif,
        void (*handler)(ffi_cif *,void *,void **,void *),void *context,void *code) {
    (void)closure;(void)cif;(void)handler;(void)context;(void)code;
    return FFI_BAD_TYPEDEF;
}

#endif
