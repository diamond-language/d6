/* What the database cuts need from C, reached only through private builtins.
 *
 * DIAMOND_OP_POSTGRES_ROWS, `__diamond_postgres_rows(buffer, offset, columns, rows)`, and
 * DIAMOND_OP_MYSQL_ROWS, `__diamond_mysql_rows` with the same arguments, read the rows
 * of a server's reply. The cuts speak their protocols in d6; this is the inner loop of a
 * SELECT, where every value of every row passes, and where d6 code takes several times as long.
 *
 * `columns` is [names, kinds], two Arrays as long as a row: the Hash keys, and how to read each
 * value (a WireKind, or for MySQL see MYSQL_KIND_UNSIGNED). Each complete row message from
 * `offset` on is pushed on `rows` as a Hash.
 * Returns the offset of the first message it did not handle, which may be an incomplete one.
 * The buffer came over a network, so every length in it is checked.
 *
 * DIAMOND_OP_STATEMENT_RELEASE, `__diamond_statement_release(handle, number)`, keeps the list of
 * prepared statements a program is done with (DiamondReleases in object.h). */
#include "vm_internal.h"
#include "bignum.h"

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

static uint32_t little_endian_24(const unsigned char *bytes) {
    return bytes[0]|(uint32_t)bytes[1]<<8|(uint32_t)bytes[2]<<16;
}

static uint32_t little_endian_32(const unsigned char *bytes) {
    return little_endian_24(bytes)|(uint32_t)bytes[3]<<24;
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

/* MySQL's rows, in the binary form prepared statements get. A column's kind here is its type on the
 * wire, plus MYSQL_KIND_UNSIGNED, plus its number of decimals from bit 16 up. */
enum {
    MYSQL_KIND_DECIMAL=0,MYSQL_KIND_TINY=1,MYSQL_KIND_SHORT=2,MYSQL_KIND_LONG=3,MYSQL_KIND_FLOAT=4,
    MYSQL_KIND_DOUBLE=5,MYSQL_KIND_TIMESTAMP=7,MYSQL_KIND_LONGLONG=8,MYSQL_KIND_INT24=9,
    MYSQL_KIND_DATE=10,MYSQL_KIND_TIME=11,MYSQL_KIND_DATETIME=12,MYSQL_KIND_YEAR=13,
    MYSQL_KIND_NEWDECIMAL=246,
    MYSQL_KIND_UNSIGNED=0x100,
    /* The longest packet. One of exactly this length goes on in the next. */
    MYSQL_PACKET_MAX=0xFFFFFF,
};

/* The unread part of one row. */
typedef struct {
    const unsigned char *at;
    size_t left;
} WireReader;

/* `width` bytes, least significant first. */
static bool read_little_endian(WireReader *reader,size_t width,uint64_t *out) {
    if(reader->left<width)return false;
    uint64_t value=0;
    for(size_t index=0;index<width;index++)value|=(uint64_t)reader->at[index]<<(8*index);
    reader->at+=width;reader->left-=width;
    *out=value;
    return true;
}

/* A length: one byte, or 0xFC, 0xFD or 0xFE and two, three or eight more. */
static bool read_length(WireReader *reader,size_t *out) {
    uint64_t value=0;
    if(!read_little_endian(reader,1,&value))return false;
    if(value>=0xFB) {
        const size_t width=value==0xFC?2:value==0xFD?3:value==0xFE?8:0;
        if(width==0||!read_little_endian(reader,width,&value))return false;
    }
    if(value>reader->left)return false;
    *out=(size_t)value;
    return true;
}

/* ".123" for `decimals` digits of a second's fraction; 31 stands for as many as are needed. */
static void write_fraction(char *text,size_t size,uint32_t microseconds,unsigned int decimals) {
    text[0]='\0';
    if(decimals>6)decimals=microseconds==0?0:6;
    if(decimals==0)return;
    snprintf(text,size,".%06u",microseconds%1000000);
    text[decimals+1]='\0';
}

/* Dates and times travel as numbers, cut short after the last part that isn't 0. */
static bool read_mysql_time(WireReader *reader,int type,unsigned int decimals,char *text,size_t size) {
    uint64_t length=0;
    unsigned char part[12]={};
    if(!read_little_endian(reader,1,&length)||length>sizeof part||length>reader->left)return false;
    memcpy(part,reader->at,(size_t)length);
    reader->at+=length;reader->left-=(size_t)length;
    char fraction[16];
    if(type==MYSQL_KIND_TIME) {
        /* Sign, days, hours, minutes, seconds, microseconds. */
        const uint32_t days=little_endian_32(part+1);
        write_fraction(fraction,sizeof fraction,little_endian_32(part+8),decimals);
        snprintf(text,size,"%s%02llu:%02u:%02u%s",part[0]!=0?"-":"",
            (unsigned long long)days*24+part[5],part[6],part[7],fraction);
        return true;
    }
    const unsigned int year=part[0]|(unsigned int)part[1]<<8;
    if(type==MYSQL_KIND_DATE) {
        snprintf(text,size,"%04u-%02u-%02u",year,part[2],part[3]);
        return true;
    }
    write_fraction(fraction,sizeof fraction,little_endian_32(part+7),decimals);
    snprintf(text,size,"%04u-%02u-%02u %02u:%02u:%02u%s",year,part[2],part[3],part[4],part[5],part[6],
        fraction);
    return true;
}

static size_t mysql_integer_width(int type) {
    switch(type) {
        case MYSQL_KIND_TINY: return 1;
        case MYSQL_KIND_SHORT: case MYSQL_KIND_YEAR: return 2;
        case MYSQL_KIND_LONG: case MYSQL_KIND_INT24: return 4;
        case MYSQL_KIND_LONGLONG: return 8;
        default: return 0;
    }
}

static DiamondVmStatus mysql_integer(DiamondVm *vm,uint64_t raw,size_t width,bool is_unsigned,
        DiamondValue *out) {
    if(is_unsigned&&raw>INT64_MAX) {
        char digits[24];
        const int count=snprintf(digits,sizeof digits,"%llu",(unsigned long long)raw);
        *out=diamond_bignum_from_decimal_digits(vm,digits,(size_t)count,false);
        return out->kind==DIAMOND_VALUE_NIL?DIAMOND_VM_OUT_OF_MEMORY:DIAMOND_VM_OK;
    }
    if(!is_unsigned&&width<8&&(raw>>(8*width-1)&1)!=0)raw|=UINT64_MAX<<(8*width);
    *out=DIAMOND_INT((int64_t)raw);
    return DIAMOND_VM_OK;
}

/* A FLOAT has about six digits, and the server prints no more, so neither does this: 1.1 stays 1.1
 * instead of turning into 1.10000002384186. */
static double mysql_float(uint32_t bits,unsigned int decimals) {
    float value=0;
    memcpy(&value,&bits,sizeof value);
    char text[64];
    if(decimals<31)snprintf(text,sizeof text,"%.*f",(int)decimals,(double)value);
    else snprintf(text,sizeof text,"%.6g",(double)value);
    return strtod(text,nullptr);
}

static DiamondVmStatus mysql_value(DiamondVm *vm,int64_t kind,WireReader *reader,DiamondValue *out) {
    const int type=(int)(kind&0xFF);
    const unsigned int decimals=(unsigned int)(kind>>16)&0xFF;
    const size_t width=mysql_integer_width(type);
    uint64_t raw=0;
    if(width>0) {
        if(!read_little_endian(reader,width,&raw)) {(void)malformed(vm);return DIAMOND_VM_IO_ERROR;}
        return mysql_integer(vm,raw,width,(kind&MYSQL_KIND_UNSIGNED)!=0,out);
    }
    if(type==MYSQL_KIND_FLOAT||type==MYSQL_KIND_DOUBLE) {
        if(!read_little_endian(reader,type==MYSQL_KIND_FLOAT?4:8,&raw)) {
            (void)malformed(vm);return DIAMOND_VM_IO_ERROR;
        }
        double number=0;
        if(type==MYSQL_KIND_FLOAT)number=mysql_float((uint32_t)raw,decimals);
        else memcpy(&number,&raw,sizeof number);
        *out=DIAMOND_FLOAT(number);
        return DIAMOND_VM_OK;
    }
    char text[64];
    size_t length=0;
    if(type==MYSQL_KIND_DATE||type==MYSQL_KIND_DATETIME||type==MYSQL_KIND_TIMESTAMP||
       type==MYSQL_KIND_TIME) {
        if(!read_mysql_time(reader,type,decimals,text,sizeof text)) {
            (void)malformed(vm);return DIAMOND_VM_IO_ERROR;
        }
        return wire_value(vm,WIRE_TEXT,text,strlen(text),out)?DIAMOND_VM_OK:DIAMOND_VM_OUT_OF_MEMORY;
    }
    if(!read_length(reader,&length)) {(void)malformed(vm);return DIAMOND_VM_IO_ERROR;}
    const bool decimal=type==MYSQL_KIND_DECIMAL||type==MYSQL_KIND_NEWDECIMAL;
    const char *chars=(const char *)reader->at;
    reader->at+=length;reader->left-=length;
    return wire_value(vm,decimal?WIRE_FLOAT:WIRE_TEXT,chars,length,out)?
        DIAMOND_VM_OK:DIAMOND_VM_OUT_OF_MEMORY;
}

/* A row: a 0, a bit per column (from the third bit on) for the NULLs, then the other values. */
static DiamondVmStatus mysql_row(DiamondVm *vm,WireReader reader,const DiamondArray *names,
        const DiamondArray *kinds,DiamondArray *rows) {
    const size_t bitmap=(names->count+9)/8;
    if(reader.left<1+bitmap) {(void)malformed(vm);return DIAMOND_VM_IO_ERROR;}
    const unsigned char *nulls=reader.at+1;
    reader.at+=1+bitmap;reader.left-=1+bitmap;
    DiamondHash *row=allocate_hash(vm);
    if(row==nullptr||!array_push(vm,rows,DIAMOND_OBJECT(row)))return DIAMOND_VM_OUT_OF_MEMORY;
    for(size_t column=0;column<names->count;column++) {
        const size_t bit=column+2;
        DiamondValue value=DIAMOND_NIL;
        if((nulls[bit/8]>>(bit%8)&1)==0) {
            const DiamondVmStatus status=
                mysql_value(vm,kinds->values[column].as.integer,&reader,&value);
            if(status!=DIAMOND_VM_OK)return status;
        }
        if(!hash_set(vm,row,names->values[column],value))return DIAMOND_VM_OUT_OF_MEMORY;
    }
    return DIAMOND_VM_OK;
}

/* A row over 16 MB, which came in several packets, as one piece. */
static DiamondVmStatus mysql_long_row(DiamondVm *vm,const unsigned char *packets,size_t end,
        const DiamondArray *names,const DiamondArray *kinds,DiamondArray *rows) {
    unsigned char *whole=malloc(end);
    if(whole==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
    size_t length=0;
    for(size_t at=0;at<end;) {
        const size_t part=little_endian_24(packets+at);
        memcpy(whole+length,packets+at+4,part);
        length+=part;at+=4+part;
    }
    const DiamondVmStatus status=
        mysql_row(vm,(WireReader){.at=whole,.left=length},names,kinds,rows);
    free(whole);
    return status;
}

/* Where the packet at `at` ends, with the ones that continue it. False when that isn't here yet. */
static bool mysql_packet_end(const unsigned char *bytes,size_t size,size_t at,size_t *end) {
    for(;;) {
        if(size-at<4)return false;
        const size_t length=little_endian_24(bytes+at);
        if(length>size-at-4)return false;
        at+=4+length;
        if(length<MYSQL_PACKET_MAX) {*end=at;return true;}
    }
}

/* Every packet is a 24-bit length, a sequence number and that many bytes. A row starts with 0; the
 * end of the rows and an error don't. */
static DiamondVmStatus mysql_rows(DiamondVm *vm,const DiamondString *buffer,size_t *offset,
        const DiamondArray *names,const DiamondArray *kinds,DiamondArray *rows) {
    const unsigned char *bytes=(const unsigned char *)buffer->chars;
    size_t at=*offset,end=0;
    while(buffer->length-at>=5&&bytes[at+4]==0&&mysql_packet_end(bytes,buffer->length,at,&end)) {
        const size_t first=little_endian_24(bytes+at);
        const DiamondVmStatus status=first<MYSQL_PACKET_MAX?
            mysql_row(vm,(WireReader){.at=bytes+at+4,.left=first},names,kinds,rows):
            mysql_long_row(vm,bytes+at,end-at,names,kinds,rows);
        if(status!=DIAMOND_VM_OK)return status;
        at=end;
    }
    *offset=at;
    return DIAMOND_VM_OK;
}

static const DiamondArray *array_value(DiamondValue value) {
    if(value.kind!=DIAMOND_VALUE_OBJECT||value.as.object->kind!=DIAMOND_OBJECT_ARRAY)return nullptr;
    return (const DiamondArray *)value.as.object;
}

/* `__diamond_mysql_rows(buffer, offset, count, nil)`: where the next `count` packets end, or -1 while
 * they aren't all here. */
static DiamondVmStatus mysql_skip(DiamondVm *vm,DiamondValue buffer_value,DiamondValue offset_value,
        int64_t count,DiamondValue *result) {
    const DiamondString *buffer=buffer_value.kind==DIAMOND_VALUE_OBJECT&&
        buffer_value.as.object->kind==DIAMOND_OBJECT_STRING?
        (const DiamondString *)buffer_value.as.object:nullptr;
    if(buffer==nullptr||offset_value.kind!=DIAMOND_VALUE_INT||offset_value.as.integer<0||
       (uint64_t)offset_value.as.integer>buffer->length||count<0) {
        snprintf(vm->error,sizeof vm->error,"expected a buffer, an offset in it and a packet count");
        return DIAMOND_VM_TYPE_ERROR;
    }
    size_t at=(size_t)offset_value.as.integer;
    bool whole=true;
    for(int64_t index=0;whole&&index<count;index++)
        whole=mysql_packet_end((const unsigned char *)buffer->chars,buffer->length,at,&at);
    *result=DIAMOND_INT(whole?(int64_t)at:-1);
    return DIAMOND_VM_OK;
}

DiamondVmStatus database_rows_helper(DiamondVm *vm,bool mysql,DiamondValue buffer_value,DiamondValue offset_value,
        DiamondValue columns_value,DiamondValue rows_value,DiamondValue *result) {
    if(mysql&&columns_value.kind==DIAMOND_VALUE_INT&&rows_value.kind==DIAMOND_VALUE_NIL)
        return mysql_skip(vm,buffer_value,offset_value,columns_value.as.integer,result);
    const DiamondArray *columns=array_value(columns_value);
    const DiamondArray *names=columns!=nullptr&&columns->count==2?array_value(columns->values[0]):nullptr;
    const DiamondArray *kinds=names!=nullptr?array_value(columns->values[1]):nullptr;
    const DiamondArray *rows=array_value(rows_value);
    bool valid=buffer_value.kind==DIAMOND_VALUE_OBJECT&&
        buffer_value.as.object->kind==DIAMOND_OBJECT_STRING&&offset_value.kind==DIAMOND_VALUE_INT&&
        kinds!=nullptr&&rows!=nullptr&&names->count==kinds->count&&
        /* Rows are pushed while names and kinds are read. */
        rows!=names&&rows!=kinds&&rows!=columns&&!rows->object.frozen;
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
    const DiamondVmStatus status=(mysql?mysql_rows:postgres_rows)(vm,buffer,&offset,names,kinds,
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
