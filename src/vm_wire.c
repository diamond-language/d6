/* What the database cuts need from C, reached only through private builtins.
 *
 * DIAMOND_OP_DATABASE_ROWS, `__diamond_postgres_rows(buffer, offset, columns, rows)`, reads the rows
 * of a server's reply. The `postgresql` cut speaks the protocol in d6; this is the inner loop of a
 * SELECT, where every value of every row passes, and where d6 code takes several times as long.
 *
 * `columns` is [names, kinds], two Arrays as long as a row: the Hash keys, and how to read each
 * value (a WireKind). Each complete row message from `offset` on is pushed on `rows` as a Hash.
 * Returns the offset of the first message it did not handle, which may be an incomplete one.
 * The buffer came over a network, so every length in it is checked.
 *
 * DIAMOND_OP_STATEMENT_RELEASE, `__diamond_statement_release(handle, number)`, keeps the list of
 * prepared statements a program is done with (DiamondReleases in object.h). */
#include "vm_internal.h"

#include <stdlib.h>
#include <string.h>

typedef enum {
    WIRE_TEXT,
    WIRE_INT,
    WIRE_FLOAT,
    WIRE_BOOL,
} WireKind;

static uint32_t big_endian_32(const unsigned char *bytes) {
    return (uint32_t)bytes[0]<<24|(uint32_t)bytes[1]<<16|(uint32_t)bytes[2]<<8|bytes[3];
}

static bool malformed(DiamondVm *vm) {
    snprintf(vm->error,sizeof vm->error,"malformed row from the database server");
    return false;
}

/* strtod wants a terminated string, and the value sits between two others. */
static bool wire_float(const char *text,size_t length,double *out) {
    char local[128];
    char *copy=length<sizeof local?local:malloc(length+1);
    if(copy==nullptr)return false;
    memcpy(copy,text,length);
    copy[length]='\0';
    *out=strtod(copy,nullptr);
    if(copy!=local)free(copy);
    return true;
}

static int64_t wire_integer(const char *text,size_t length) {
    const bool negative=length>0&&text[0]=='-';
    uint64_t magnitude=0;
    for(size_t index=negative?1:0;index<length;index++) {
        if(text[index]<'0'||text[index]>'9')break;
        magnitude=magnitude*10+(uint64_t)(text[index]-'0');
    }
    return (int64_t)(negative?0-magnitude:magnitude);
}

/* Only allocation can fail, so false means out of memory. */
static bool wire_value(DiamondVm *vm,int64_t kind,const char *text,size_t length,DiamondValue *out) {
    if(kind==WIRE_INT) {*out=DIAMOND_INT(wire_integer(text,length));return true;}
    if(kind==WIRE_BOOL) {*out=DIAMOND_BOOL(length>0&&text[0]=='t');return true;}
    if(kind==WIRE_FLOAT) {
        double number=0;
        if(!wire_float(text,length,&number))return false;
        *out=DIAMOND_FLOAT(number);return true;
    }
    DiamondString *string=allocate_string(vm,text,length);
    if(string==nullptr)return false;
    *out=DIAMOND_OBJECT(string);return true;
}

/* One DataRow: a 16-bit column count, then per column a 32-bit length (-1 for NULL) and the text.
 * The row is on `rows`, a root, before its values allocate, and its keys belong to `names`. */
static DiamondVmStatus postgres_row(DiamondVm *vm,const DiamondString *buffer,size_t at,size_t end,
        const DiamondArray *names,const DiamondArray *kinds,DiamondArray *rows) {
    const unsigned char *bytes=(const unsigned char *)buffer->chars;
    if(end-at<2||((size_t)bytes[at]<<8|bytes[at+1])!=names->count) {
        (void)malformed(vm);return DIAMOND_VM_IO_ERROR;
    }
    at+=2;
    DiamondHash *row=allocate_hash(vm);
    if(row==nullptr||!array_push(vm,rows,DIAMOND_OBJECT(row)))return DIAMOND_VM_OUT_OF_MEMORY;
    for(size_t column=0;column<names->count;column++) {
        if(end-at<4) {(void)malformed(vm);return DIAMOND_VM_IO_ERROR;}
        const uint32_t length=big_endian_32(bytes+at);
        at+=4;
        DiamondValue value=DIAMOND_NIL;
        if(length!=UINT32_MAX) {
            if(length>end-at) {(void)malformed(vm);return DIAMOND_VM_IO_ERROR;}
            if(!wire_value(vm,kinds->values[column].as.integer,buffer->chars+at,length,&value))
                return DIAMOND_VM_OUT_OF_MEMORY;
            at+=length;
        }
        if(!hash_set(vm,row,names->values[column],value))return DIAMOND_VM_OUT_OF_MEMORY;
    }
    return DIAMOND_VM_OK;
}

/* Every PostgreSQL message is a type byte and a 32-bit length that counts itself. Besides rows,
 * this steps over the replies that say only "done": ParseComplete, BindComplete, CloseComplete. */
static DiamondVmStatus postgres_rows(DiamondVm *vm,const DiamondString *buffer,size_t *offset,
        const DiamondArray *names,const DiamondArray *kinds,DiamondArray *rows) {
    size_t at=*offset;
    while(buffer->length-at>=5) {
        const char type=buffer->chars[at];
        if(type!='D'&&type!='1'&&type!='2'&&type!='3')break;
        const uint32_t length=big_endian_32((const unsigned char *)buffer->chars+at+1);
        if(length<4) {(void)malformed(vm);return DIAMOND_VM_IO_ERROR;}
        if(length>buffer->length-at-1)break;
        const size_t end=at+1+length;
        if(type=='D') {
            const DiamondVmStatus status=postgres_row(vm,buffer,at+5,end,names,kinds,rows);
            if(status!=DIAMOND_VM_OK)return status;
        }
        at=end;
    }
    *offset=at;
    return DIAMOND_VM_OK;
}

static const DiamondArray *array_value(DiamondValue value) {
    if(value.kind!=DIAMOND_VALUE_OBJECT||value.as.object->kind!=DIAMOND_OBJECT_ARRAY)return nullptr;
    return (const DiamondArray *)value.as.object;
}

DiamondVmStatus database_rows_helper(DiamondVm *vm,DiamondValue buffer_value,DiamondValue offset_value,
        DiamondValue columns_value,DiamondValue rows_value,DiamondValue *result) {
    const DiamondArray *columns=array_value(columns_value);
    const DiamondArray *names=columns!=nullptr&&columns->count==2?array_value(columns->values[0]):nullptr;
    const DiamondArray *kinds=names!=nullptr?array_value(columns->values[1]):nullptr;
    const DiamondArray *rows=array_value(rows_value);
    bool valid=buffer_value.kind==DIAMOND_VALUE_OBJECT&&
        buffer_value.as.object->kind==DIAMOND_OBJECT_STRING&&offset_value.kind==DIAMOND_VALUE_INT&&
        kinds!=nullptr&&rows!=nullptr&&names->count==kinds->count;
    for(size_t index=0;valid&&index<names->count;index++)
        valid=kinds->values[index].kind==DIAMOND_VALUE_INT&&
            names->values[index].kind==DIAMOND_VALUE_OBJECT&&
            names->values[index].as.object->kind==DIAMOND_OBJECT_STRING;
    const DiamondString *buffer=valid?(const DiamondString *)buffer_value.as.object:nullptr;
    if(!valid||offset_value.as.integer<0||(uint64_t)offset_value.as.integer>buffer->length) {
        snprintf(vm->error,sizeof vm->error,
            "expected a buffer, an offset in it, [names, kinds] and an Array for the rows");
        return DIAMOND_VM_TYPE_ERROR;
    }
    size_t offset=(size_t)offset_value.as.integer;
    const DiamondVmStatus status=postgres_rows(vm,buffer,&offset,names,kinds,
        (DiamondArray *)rows_value.as.object);
    if(status==DIAMOND_VM_OK)*result=DIAMOND_INT((int64_t)offset);
    return status;
}

static DiamondVmStatus new_statement_release(DiamondVm *vm,DiamondReleases *shared,int64_t number,
        DiamondValue *result) {
    if(!maybe_collect(vm))return DIAMOND_VM_OUT_OF_MEMORY;
    const bool connection=shared==nullptr;
    DiamondStatementRelease *handle=malloc(sizeof *handle);
    DiamondReleaseNode *node=connection?nullptr:malloc(sizeof *node);
    DiamondReleases *releases=connection?calloc(1,sizeof *releases):shared;
    if(handle==nullptr||releases==nullptr||(node==nullptr&&!connection)) {
        free(handle);free(node);
        if(connection)free(releases);
        return DIAMOND_VM_OUT_OF_MEMORY;
    }
    if(node!=nullptr)*node=(DiamondReleaseNode){.number=number};
    releases->references++;
    *handle=(DiamondStatementRelease){
        .object={.next=vm->young_objects,.kind=DIAMOND_OBJECT_STATEMENT_RELEASE},
        .releases=releases,.node=node,.connection=connection};
    vm->young_objects=&handle->object;
    vm->bytes_allocated+=sizeof *handle;
    *result=DIAMOND_OBJECT(handle);
    return DIAMOND_VM_OK;
}

/* The numbers on a connection's list, which this empties. */
static DiamondVmStatus take_released(DiamondVm *vm,DiamondReleases *releases,DiamondValue *result) {
    DiamondArray *numbers=allocate_array(vm,nullptr,0);
    if(numbers==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
    *result=DIAMOND_OBJECT(numbers);
    while(releases->pending!=nullptr) {
        DiamondReleaseNode *node=releases->pending;
        if(!array_push(vm,numbers,DIAMOND_INT(node->number)))return DIAMOND_VM_OUT_OF_MEMORY;
        releases->pending=node->next;
        free(node);
    }
    return DIAMOND_VM_OK;
}

/* `__diamond_statement_release(handle, number)`, by what it is given:
 *   (nil, nil)            a handle for a new connection
 *   (connection, number)  a handle for a statement of that connection
 *   (connection, nil)     the numbers of the statements released since the last call
 *   (statement, nil)      releases the statement now rather than when it is collected */
DiamondVmStatus statement_release_helper(DiamondVm *vm,DiamondValue handle_value,DiamondValue number,
        DiamondValue *result) {
    if(handle_value.kind==DIAMOND_VALUE_NIL&&number.kind==DIAMOND_VALUE_NIL)
        return new_statement_release(vm,nullptr,0,result);
    if(handle_value.kind==DIAMOND_VALUE_OBJECT&&
       handle_value.as.object->kind==DIAMOND_OBJECT_STATEMENT_RELEASE) {
        DiamondStatementRelease *handle=(DiamondStatementRelease *)handle_value.as.object;
        if(handle->connection&&number.kind==DIAMOND_VALUE_INT)
            return new_statement_release(vm,handle->releases,number.as.integer,result);
        if(number.kind==DIAMOND_VALUE_NIL) {
            if(handle->connection)return take_released(vm,handle->releases,result);
            statement_release_now(handle);
            *result=DIAMOND_NIL;
            return DIAMOND_VM_OK;
        }
    }
    snprintf(vm->error,sizeof vm->error,"expected a release handle, and a statement's number or nil");
    return DIAMOND_VM_TYPE_ERROR;
}
