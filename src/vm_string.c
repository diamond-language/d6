#define _GNU_SOURCE

#include "vm_internal.h"
#include "bignum.h"

#include <ctype.h>
#include <inttypes.h>
#include <limits.h>
#include <stdarg.h>
#include <stdckdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* String#tr's from/to specs: c1-c2 ranges and, for the from-spec only, a
 * leading ^ that negates the set. A backslash escapes the very next byte
 * (so \\, \^, and \- can appear as literal data instead of triggering
 * their special meaning) -- the same convention the caller already uses
 * to build both specs from ordinary Diamond string literals. `negate` is
 * only ever set true when interpret_negation is true and the spec is at
 * least two bytes starting with an unescaped '^'; the to-spec call passes
 * interpret_negation=false so a leading '^' there is just a literal byte,
 * matching Ruby's own tr. */
static DiamondVmStatus tr_expand_spec(const DiamondString *spec,
        bool interpret_negation,bool *negate,ByteBuffer *out) {
    /* `out` gets the expanded set as uint32_t code points (a malformed byte is its
     * own value, as everywhere else in String). */
    size_t start=0;
    *negate=false;
    if(interpret_negation&&spec->length>1&&spec->chars[0]=='^') {
        *negate=true;start=1;
    }
    const size_t remaining=spec->length-start;
    uint32_t *literal=remaining>0?malloc(remaining*sizeof *literal):nullptr;
    bool *escaped=remaining>0?malloc(remaining):nullptr;
    if(remaining>0&&(literal==nullptr||escaped==nullptr)) {
        free(literal);free(escaped);return DIAMOND_VM_OUT_OF_MEMORY;
    }
    size_t count=0;
    size_t index=start;
    while(index<spec->length) {
        bool is_escaped=false;
        if(spec->chars[index]=='\\'&&index+1<spec->length) {
            index++;is_escaped=true;
        }
        literal[count]=utf8_code_point(spec->chars,spec->length,index);
        escaped[count]=is_escaped;count++;
        index+=utf8_char_size(spec->chars,spec->length,index);
    }
    bool ok=true;
    index=0;
    while(index<count&&ok) {
        if(!escaped[index]&&index+2<count&&
           !escaped[index+1]&&literal[index+1]=='-') {
            const uint32_t low=literal[index];
            const uint32_t high=literal[index+2];
            if(low<=high) {
                for(uint32_t code=low;code<=high&&ok;code++)
                    ok=byte_buffer_append(out,(const char *)&code,sizeof code);
                index+=3;continue;
            }
        }
        ok=byte_buffer_append(out,(const char *)&literal[index],sizeof literal[index]);
        index++;
    }
    free(literal);free(escaped);
    if(!ok) {
        free(out->data);out->data=nullptr;out->length=0;out->capacity=0;
        return DIAMOND_VM_OUT_OF_MEMORY;
    }
    return DIAMOND_VM_OK;
}

/* The longest String the methods that take a size build: repeat, ljust, rjust, center and
 * format. A bigger one is a mistake, or a number somebody else chose, and not a machine out
 * of memory, so it raises a RangeError the program can rescue. DIAMOND_VM_OUT_OF_MEMORY ends
 * the whole program, such as a server with other requests to answer. The same goes for an
 * allocation of that size that fails. */
#define STRING_MAX_BUILT ((size_t)1<<31)
enum { STRING_MAX_FORMAT_WIDTH=100000000 };

static DiamondVmStatus string_too_large(DiamondVm *vm,const char *method) {
    snprintf(vm->error,sizeof vm->error,"String#%s result is too large",method);
    return DIAMOND_VM_INTEGER_OVERFLOW;
}

/* The digits at *index as a width or precision, or -1 past STRING_MAX_FORMAT_WIDTH. */
static int format_directive_number(const DiamondString *format,size_t *index) {
    int number=0;
    while(*index<format->length&&isdigit((unsigned char)format->chars[*index])) {
        number=number*10+(format->chars[*index]-'0');
        if(number>STRING_MAX_FORMAT_WIDTH)return -1;
        (*index)++;
    }
    return number;
}

/* Appends one printf conversion, however wide. False when memory ran out. */
__attribute__((format(printf,2,3)))
static bool builder_append_format(StringBuilder *builder,const char *spec,...) {
    char piece[512];
    va_list args;
    va_start(args,spec);
    const int length=vsnprintf(piece,sizeof piece,spec,args);
    va_end(args);
    if(length<0)return false;
    if((size_t)length<sizeof piece)return builder_append(builder,piece,(size_t)length);
    char *wide=malloc((size_t)length+1);
    if(wide==nullptr)return false;
    va_start(args,spec);
    (void)vsnprintf(wide,(size_t)length+1,spec,args);
    va_end(args);
    const bool ok=builder_append(builder,wide,(size_t)length);
    free(wide);
    return ok;
}

/* String#format's real body -- kept out of run_chunk's own INVOKE case
 * for the same stack-frame-budget reason array_join_helper/
 * time_dispatch_helper already are (see array_join_helper's own
 * comment): the flag/width/precision parsing state below is real stack
 * weight this switch doesn't need baked into every call's frame.
 *
 * A %-directive's flags/width/precision are parsed and bounds-checked
 * here, then used to build a small, internally-constructed conversion
 * string (e.g. "%-05lld") handed to a real snprintf alongside exactly
 * one correctly-typed C argument -- never the caller's own format
 * string forwarded into printf-family varargs directly (that would be
 * a real format-string vulnerability, since a Diamond value's runtime
 * type has no relationship to whatever C conversion a matching printf
 * call site expects; every conversion here is chosen by this function
 * from a fixed, closed set, not from caller-controlled text).
 *
 * `args_value` is either the single value to format, or an Array of
 * them (`"%d-%s".format([1, "x"])`) -- matching Ruby's String#%,
 * without needing variadic/splat call support Diamond doesn't have. */
static DiamondVmStatus string_format_helper(DiamondVm *vm,const DiamondChunk *chunk,
        size_t depth,const DiamondString *format,DiamondValue args_value,
        DiamondValue *out) {
    const DiamondValue *args=&args_value;
    size_t arg_count=1;
    if(args_value.kind==DIAMOND_VALUE_OBJECT&&
       args_value.as.object->kind==DIAMOND_OBJECT_ARRAY) {
        const DiamondArray *array=(const DiamondArray *)args_value.as.object;
        args=array->values;arg_count=array->count;
    }
    StringBuilder builder={};
    size_t arg_index=0;
    DiamondVmStatus status=DIAMOND_VM_OK;
    for(size_t index=0;index<format->length;index++) {
        const char ch=format->chars[index];
        if(ch!='%') {
            if(!builder_append(&builder,&ch,1)){status=DIAMOND_VM_OUT_OF_MEMORY;break;}
            continue;
        }
        index++;
        if(index>=format->length) {
            snprintf(vm->error,sizeof vm->error,
                "String#format: trailing '%%' with no directive");
            status=DIAMOND_VM_TYPE_ERROR;break;
        }
        if(format->chars[index]=='%') {
            if(!builder_append(&builder,"%",1)){status=DIAMOND_VM_OUT_OF_MEMORY;break;}
            continue;
        }
        bool left_justify=false,zero_pad=false;
        while(index<format->length&&
              (format->chars[index]=='-'||format->chars[index]=='0')) {
            if(format->chars[index]=='-')left_justify=true;else zero_pad=true;
            index++;
        }
        const int width=format_directive_number(format,&index);
        int precision=-1;
        if(index<format->length&&format->chars[index]=='.') {
            index++;precision=format_directive_number(format,&index);
            if(precision<0) {status=string_too_large(vm,"format");break;}
        }
        if(width<0) {status=string_too_large(vm,"format");break;}
        if(index>=format->length) {
            snprintf(vm->error,sizeof vm->error,
                "String#format: incomplete directive at end of format string");
            status=DIAMOND_VM_TYPE_ERROR;break;
        }
        const char conversion=format->chars[index];
        if(arg_index>=arg_count) {
            snprintf(vm->error,sizeof vm->error,
                "String#format: too few arguments for format string");
            status=DIAMOND_VM_ARITY_ERROR;break;
        }
        const DiamondValue arg=args[arg_index++];
        bool appended=false;
        if(conversion=='d'||conversion=='i') {
            if(arg.kind!=DIAMOND_VALUE_INT&&arg.kind!=DIAMOND_VALUE_FLOAT) {
                snprintf(vm->error,sizeof vm->error,
                    "String#format: %%%c needs an Int or Float argument",conversion);
                status=DIAMOND_VM_TYPE_ERROR;break;
            }
            const int64_t value=arg.kind==DIAMOND_VALUE_FLOAT?
                (int64_t)arg.as.real:arg.as.integer;
            char spec[32];
            snprintf(spec,sizeof spec,"%%%s%s%dlld",
                left_justify?"-":"",zero_pad?"0":"",width);
            appended=builder_append_format(&builder,spec,(long long)value);
        } else if(conversion=='f') {
            if(arg.kind!=DIAMOND_VALUE_INT&&arg.kind!=DIAMOND_VALUE_FLOAT) {
                snprintf(vm->error,sizeof vm->error,
                    "String#format: %%f needs an Int or Float argument");
                status=DIAMOND_VM_TYPE_ERROR;break;
            }
            const double value=arg.kind==DIAMOND_VALUE_FLOAT?
                arg.as.real:(double)arg.as.integer;
            char spec[48];
            snprintf(spec,sizeof spec,"%%%s%s%d.%df",
                left_justify?"-":"",zero_pad?"0":"",width,precision<0?6:precision);
            appended=builder_append_format(&builder,spec,value);
        } else if(conversion=='x'||conversion=='X'||conversion=='o'||conversion=='b') {
            if(arg.kind!=DIAMOND_VALUE_INT) {
                snprintf(vm->error,sizeof vm->error,
                    "String#format: %%%c needs an Int argument",conversion);
                status=DIAMOND_VM_TYPE_ERROR;break;
            }
            if(conversion=='b') {
                char digits[65];size_t digit_count=0;
                uint64_t bits=(uint64_t)arg.as.integer;
                do {digits[digit_count++]=(char)('0'+(bits&1));bits>>=1;}
                while(bits!=0&&digit_count<sizeof digits);
                char reversed[65];
                for(size_t i=0;i<digit_count;i++)reversed[i]=digits[digit_count-1-i];
                reversed[digit_count]='\0';
                char spec[32];
                snprintf(spec,sizeof spec,"%%%s%s%ds",
                    left_justify?"-":"",zero_pad?"0":"",width);
                appended=builder_append_format(&builder,spec,reversed);
            } else {
                char spec[32];
                snprintf(spec,sizeof spec,"%%%s%s%d%c",
                    left_justify?"-":"",zero_pad?"0":"",width,conversion);
                appended=builder_append_format(&builder,spec,
                    (unsigned long long)arg.as.integer);
            }
        } else if(conversion=='s') {
            DiamondValue stringified=DIAMOND_NIL;
            status=stringify_value(vm,chunk,depth,arg,&stringified);
            if(status!=DIAMOND_VM_OK)break;
            const DiamondString *piece_string=
                (const DiamondString *)stringified.as.object;
            /* Width and precision count characters, as in Ruby: %.3s keeps the first
             * three, %-8s pads to eight. */
            size_t shown_chars=string_char_count(piece_string);
            size_t shown_bytes=piece_string->length;
            if(precision>=0&&(size_t)precision<shown_chars) {
                shown_chars=(size_t)precision;
                shown_bytes=string_byte_offset(piece_string,shown_chars);
            }
            const size_t pad=width>0&&(size_t)width>shown_chars?
                (size_t)width-shown_chars:0;
            bool ok=true;
            if(pad>0&&!left_justify)
                for(size_t i=0;i<pad&&ok;i++)ok=builder_append(&builder," ",1);
            if(ok)ok=builder_append(&builder,piece_string->chars,shown_bytes);
            if(pad>0&&left_justify)
                for(size_t i=0;i<pad&&ok;i++)ok=builder_append(&builder," ",1);
            if(!ok){status=DIAMOND_VM_OUT_OF_MEMORY;break;}
            if(builder.length>STRING_MAX_BUILT) {status=string_too_large(vm,"format");break;}
            continue;
        } else {
            snprintf(vm->error,sizeof vm->error,
                "String#format: unknown directive '%%%c'",conversion);
            status=DIAMOND_VM_TYPE_ERROR;break;
        }
        if(!appended) {status=DIAMOND_VM_OUT_OF_MEMORY;break;}
        if(builder.length>STRING_MAX_BUILT) {status=string_too_large(vm,"format");break;}
    }
    if(status!=DIAMOND_VM_OK) {free(builder.chars);return status;}
    DiamondString *formatted=allocate_string(vm,
        builder.chars?builder.chars:"",builder.length);
    free(builder.chars);
    if(formatted==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
    *out=DIAMOND_OBJECT(formatted);
    return DIAMOND_VM_OK;
}

/* `format % values`, Ruby's spelling of `format.format(values)`: the `%`
 * operator with a String on the left. Outlined from run_chunk's MODULO
 * case to keep its locals out of run_chunk's frame. */
__attribute__((noinline))
DiamondVmStatus string_percent_helper(DiamondVm *vm,const DiamondChunk *chunk,size_t depth,
        DiamondValue *registers,uint16_t left,uint16_t right,uint16_t dest) {
    DiamondValue formatted=DIAMOND_NIL;
    const DiamondVmStatus status=string_format_helper(vm,chunk,depth,
        (const DiamondString *)registers[left].as.object,registers[right],&formatted);
    if(status!=DIAMOND_VM_OK)return status;
    registers[dest]=formatted;
    return DIAMOND_VM_OK;
}

/* The first occurrence of needle[0..needle_length) in haystack, or nullptr:
 * memchr for the first byte, then memcmp. needle_length is at least 1. A
 * portable stand-in for memmem, which not every libc here declares. */
static const char *find_bytes(const char *haystack,size_t haystack_length,
        const char *needle,size_t needle_length) {
    while(haystack_length>=needle_length) {
        const char *candidate=memchr(haystack,needle[0],haystack_length-needle_length+1);
        if(candidate==nullptr)return nullptr;
        if(memcmp(candidate,needle,needle_length)==0)return candidate;
        haystack_length-=(size_t)(candidate-haystack)+1;
        haystack=candidate+1;
    }
    return nullptr;
}

/* sub/gsub/scan's pattern: a Regexp, or a String matched literally. A
 * String becomes a Regexp parked in registers[dest], which keeps it alive
 * until the method writes its result there. */
static DiamondVmStatus string_pattern_argument(DiamondVm *vm,DiamondValue *registers,uint16_t base,
        uint16_t dest,const char *method,const DiamondRegexp **pattern) {
    const DiamondValue argument=registers[base];
    if(argument.kind==DIAMOND_VALUE_OBJECT&&argument.as.object->kind==DIAMOND_OBJECT_REGEXP) {
        *pattern=(const DiamondRegexp *)argument.as.object;
        return DIAMOND_VM_OK;
    }
    if(argument.kind!=DIAMOND_VALUE_OBJECT||argument.as.object->kind!=DIAMOND_OBJECT_STRING) {
        snprintf(vm->error,sizeof vm->error,
            "String#%s pattern must be a Regexp or a String",method);
        return DIAMOND_VM_TYPE_ERROR;
    }
    DiamondValue literal=DIAMOND_NIL;
    const DiamondVmStatus status=regexp_literal_helper(vm,
        (const DiamondString *)argument.as.object,&literal);
    if(status!=DIAMOND_VM_OK)return status;
    registers[dest]=literal;
    *pattern=(const DiamondRegexp *)literal.as.object;
    return DIAMOND_VM_OK;
}

__attribute__((noinline))
static DiamondVmStatus string_substitute_method(DiamondVm *vm,const DiamondChunk *chunk,size_t depth,DiamondValue *registers,uint16_t base,uint8_t argc,uint16_t dest,const DiamondString *source,const bool gsub_method) {
    if(argc!=2)return DIAMOND_VM_ARITY_ERROR;
    /* A String pattern with a String replacement that has no backslash
     * escapes is a plain substring replace: no Regexp to compile per call.
     * An empty pattern (a match between every byte) and escaped
     * replacements keep the Regexp path and its exact semantics. */
    if(registers[base].kind==DIAMOND_VALUE_OBJECT&&
       registers[base].as.object->kind==DIAMOND_OBJECT_STRING&&
       registers[(size_t)base+1].kind==DIAMOND_VALUE_OBJECT&&
       registers[(size_t)base+1].as.object->kind==DIAMOND_OBJECT_STRING) {
        const DiamondString *needle=(const DiamondString *)registers[base].as.object;
        const DiamondString *replacement=
            (const DiamondString *)registers[(size_t)base+1].as.object;
        if(needle->length>0&&
           memchr(replacement->chars,'\\',replacement->length)==nullptr) {
            ByteBuffer output={0};
            size_t cursor=0;
            bool ok=true;
            while(ok&&cursor+needle->length<=source->length) {
                const char *found=find_bytes(source->chars+cursor,source->length-cursor,
                    needle->chars,needle->length);
                if(found==nullptr)break;
                const size_t at=(size_t)(found-source->chars);
                ok=byte_buffer_append(&output,source->chars+cursor,at-cursor)&&
                   byte_buffer_append(&output,replacement->chars,replacement->length);
                cursor=at+needle->length;
                if(!gsub_method)break;
            }
            if(ok&&cursor<source->length)
                ok=byte_buffer_append(&output,source->chars+cursor,source->length-cursor);
            if(!ok) {free(output.data);return DIAMOND_VM_OUT_OF_MEMORY;}
            DiamondString *replaced=allocate_string(vm,
                output.data!=nullptr?output.data:"",output.length);
            free(output.data);
            if(replaced==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
            registers[dest]=DIAMOND_OBJECT(replaced);return DIAMOND_VM_OK;
        }
    }
    const DiamondRegexp *pattern=nullptr;
    const DiamondVmStatus pattern_status=string_pattern_argument(vm,registers,base,dest,
        gsub_method?"gsub":"sub",&pattern);
    if(pattern_status!=DIAMOND_VM_OK)return pattern_status;
    if(registers[(size_t)base+1].kind==DIAMOND_VALUE_OBJECT&&
       registers[(size_t)base+1].as.object->kind==DIAMOND_OBJECT_CLOSURE) {
        DiamondValue replace_result=DIAMOND_NIL;
        const DiamondVmStatus replace_status=
            regexp_replace_block_helper(vm,chunk,depth,
            pattern,source,
            (const DiamondClosure *)registers[(size_t)base+1].as.object,
            gsub_method,&replace_result);
        if(replace_status!=DIAMOND_VM_OK)return replace_status;
        registers[dest]=replace_result;return DIAMOND_VM_OK;
    }
    if(registers[(size_t)base+1].kind!=DIAMOND_VALUE_OBJECT||
       registers[(size_t)base+1].as.object->kind!=DIAMOND_OBJECT_STRING) {
        snprintf(vm->error,sizeof vm->error,
            "String#%s replacement must be a String or a block",
            gsub_method?"gsub":"sub");
        return DIAMOND_VM_TYPE_ERROR;
    }
    DiamondValue replace_result=DIAMOND_NIL;
    const DiamondVmStatus replace_status=regexp_replace_helper(vm,
        pattern,source,
        (const DiamondString *)registers[(size_t)base+1].as.object,
        gsub_method,&replace_result);
    if(replace_status!=DIAMOND_VM_OK)return replace_status;
    registers[dest]=replace_result;return DIAMOND_VM_OK;
}

__attribute__((noinline))
static DiamondVmStatus string_scan_method(DiamondVm *vm,DiamondValue *registers,uint16_t base,uint8_t argc,uint16_t dest,const DiamondString *source) {
    if(argc!=1)return DIAMOND_VM_ARITY_ERROR;
    const DiamondRegexp *pattern=nullptr;
    const DiamondVmStatus pattern_status=string_pattern_argument(vm,registers,base,dest,
        "scan",&pattern);
    if(pattern_status!=DIAMOND_VM_OK)return pattern_status;
    /* A String pattern's compiled Regexp is rooted only in registers[dest],
     * which regexp_scan_helper overwrites with its result Array before it
     * allocates the matches, so it is protected for the scan. */
    const size_t protect_mark=vm->gc_protected_count;
    if(!gc_protect(vm,DIAMOND_OBJECT((DiamondRegexp *)pattern)))
        return DIAMOND_VM_OUT_OF_MEMORY;
    const DiamondVmStatus scan_status=regexp_scan_helper(vm,pattern,source,
        registers,dest);
    gc_unprotect(vm,protect_mark);
    return scan_status;
}

__attribute__((noinline))
static DiamondVmStatus string_repeat_method(DiamondVm *vm,DiamondValue *registers,uint16_t base,uint8_t argc,uint16_t dest,const DiamondString *source) {
    if(argc!=1)return DIAMOND_VM_ARITY_ERROR;
    if(registers[base].kind!=DIAMOND_VALUE_INT) {
        snprintf(vm->error,sizeof vm->error,
            "String#repeat argument must be an Int");
        return DIAMOND_VM_TYPE_ERROR;
    }
    const int64_t count=registers[base].as.integer;
    if(count<0) {
        snprintf(vm->error,sizeof vm->error,
            "String#repeat argument must be a non-negative Int");
        return DIAMOND_VM_INTEGER_OVERFLOW;
    }
    size_t total_length=0;
    if(ckd_mul(&total_length,source->length,(size_t)count)||total_length>STRING_MAX_BUILT)
        return string_too_large(vm,"repeat");
    char *buffer=malloc(total_length+1);
    if(buffer==nullptr)return string_too_large(vm,"repeat");
    for(size_t copy=0;total_length>0&&copy<(size_t)count;copy++)
        memcpy(buffer+copy*source->length,source->chars,
               source->length);
    DiamondString *repeated=
        allocate_string(vm,buffer,total_length);
    free(buffer);
    if(repeated==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
    registers[dest]=DIAMOND_OBJECT(repeated);return DIAMOND_VM_OK;
}

/* getbyte(i): the byte at i (0-255), counting from
 * the end when negative, or nil past either end --
 * byte access without copying the String, as in
 * Ruby. */
__attribute__((noinline))
static DiamondVmStatus string_getbyte_method(DiamondVm *vm,DiamondValue *registers,uint16_t base,uint8_t argc,uint16_t dest,const DiamondString *source) {
    if(argc!=1)return DIAMOND_VM_ARITY_ERROR;
    if(registers[base].kind!=DIAMOND_VALUE_INT) {
        snprintf(vm->error,sizeof vm->error,
            "String#getbyte index must be an Int");
        return DIAMOND_VM_TYPE_ERROR;
    }
    int64_t at=registers[base].as.integer;
    if(at<0)at+=(int64_t)source->length;
    registers[dest]=at<0||(uint64_t)at>=source->length?DIAMOND_NIL:
        DIAMOND_INT((unsigned char)source->chars[at]);
    return DIAMOND_VM_OK;
}

/* lines(): each line keeps its "\n"; the last may not have one. */
__attribute__((noinline))
static DiamondVmStatus string_lines_method(DiamondVm *vm,DiamondValue *registers,uint8_t argc,uint16_t dest,const DiamondString *source) {
    if(argc!=0)return DIAMOND_VM_ARITY_ERROR;
    DiamondArray *lines=allocate_array(vm,nullptr,0);
    if(lines==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
    registers[dest]=DIAMOND_OBJECT(lines);
    size_t start=0;
    while(start<source->length) {
        const char *newline=memchr(source->chars+start,'\n',source->length-start);
        const size_t stop=newline==nullptr?source->length:(size_t)(newline-source->chars)+1;
        DiamondString *line=allocate_string(vm,source->chars+start,stop-start);
        if(line==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
        if(!array_push(vm,lines,DIAMOND_OBJECT(line)))return DIAMOND_VM_OUT_OF_MEMORY;
        start=stop;
    }
    return DIAMOND_VM_OK;
}

/* byteslice(start, length): bytes, where slice counts characters. Same bounds rules
 * as slice; the piece may cut a character in half. */
__attribute__((noinline))
static DiamondVmStatus string_byteslice_method(DiamondVm *vm,DiamondValue *registers,uint16_t base,uint8_t argc,uint16_t dest,const DiamondString *source) {
    if(argc!=2)return DIAMOND_VM_ARITY_ERROR;
    if(registers[base].kind!=DIAMOND_VALUE_INT||
       registers[(size_t)base+1].kind!=DIAMOND_VALUE_INT) {
        snprintf(vm->error,sizeof vm->error,"String#byteslice arguments must be Int");
        return DIAMOND_VM_TYPE_ERROR;
    }
    const int64_t start=registers[base].as.integer;
    const int64_t requested_length=registers[(size_t)base+1].as.integer;
    if(start<0||(uint64_t)start>source->length||requested_length<0) {
        snprintf(vm->error,sizeof vm->error,
            "index %" PRId64 " out of bounds for String of %zu bytes",start,source->length);
        return DIAMOND_VM_INDEX_ERROR;
    }
    const size_t available=source->length-(size_t)start;
    const size_t take=(uint64_t)requested_length<available?(size_t)requested_length:available;
    DiamondString *sliced=allocate_string(vm,source->chars+(size_t)start,take);
    if(sliced==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
    registers[dest]=DIAMOND_OBJECT(sliced);
    return DIAMOND_VM_OK;
}

__attribute__((noinline))
static DiamondVmStatus string_split_method(DiamondVm *vm,DiamondValue *registers,uint16_t base,uint8_t argc,uint16_t dest,const DiamondString *source) {
    if(argc!=1)return DIAMOND_VM_ARITY_ERROR;
    if(registers[base].kind==DIAMOND_VALUE_OBJECT&&
       registers[base].as.object->kind==DIAMOND_OBJECT_REGEXP) {
        const DiamondVmStatus split_status=regexp_split_helper(vm,
            (const DiamondRegexp *)registers[base].as.object,
            source,registers,dest);
        if(split_status!=DIAMOND_VM_OK)return split_status;
        return DIAMOND_VM_OK;
    }
    if(registers[base].kind!=DIAMOND_VALUE_OBJECT||
       registers[base].as.object->kind!=DIAMOND_OBJECT_STRING) {
        snprintf(vm->error,sizeof vm->error,
            "String#split argument must be a String or Regexp");
        return DIAMOND_VM_TYPE_ERROR;
    }
    const DiamondString *separator=
        (const DiamondString *)registers[base].as.object;
    DiamondArray *pieces=allocate_array(vm,nullptr,0);
    if(pieces==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
    /* Root the result array in registers[dest] before any
     * further allocation (each piece below) can trigger a
     * GC collection - registers are the VM's root set. */
    registers[dest]=DIAMOND_OBJECT(pieces);
    if(separator->length==0) {
        /* One String per character, as chars() gives. */
        size_t index=0;
        while(index<source->length) {
            const size_t size=utf8_char_size(source->chars,source->length,index);
            DiamondString *piece=
                allocate_string(vm,source->chars+index,size);
            if(piece==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
            if(!array_push(vm,pieces,DIAMOND_OBJECT(piece)))
                return DIAMOND_VM_OUT_OF_MEMORY;
            index+=size;
        }
    } else {
        size_t start=0,cursor=0;
        while(cursor+separator->length<=source->length) {
            if(memcmp(source->chars+cursor,separator->chars,
                      separator->length)==0) {
                DiamondString *piece=allocate_string(vm,
                    source->chars+start,cursor-start);
                if(piece==nullptr)
                    return DIAMOND_VM_OUT_OF_MEMORY;
                if(!array_push(vm,pieces,DIAMOND_OBJECT(piece)))
                    return DIAMOND_VM_OUT_OF_MEMORY;
                cursor+=separator->length;start=cursor;
            } else {
                cursor++;
            }
        }
        DiamondString *piece=allocate_string(vm,
            source->chars+start,source->length-start);
        if(piece==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
        if(!array_push(vm,pieces,DIAMOND_OBJECT(piece)))
            return DIAMOND_VM_OUT_OF_MEMORY;
    }
    return DIAMOND_VM_OK;
}

__attribute__((noinline))
static DiamondVmStatus string_strip_method(DiamondVm *vm,DiamondValue *registers,uint8_t argc,uint16_t dest,const DiamondString *source,const bool lstrip_method,const bool rstrip_method) {
    if(argc!=0)return DIAMOND_VM_ARITY_ERROR;
    size_t start=0;
    if(!rstrip_method)
        while(start<source->length&&
              isspace((unsigned char)source->chars[start]))start++;
    size_t end=source->length;
    if(!lstrip_method)
        while(end>start&&
              isspace((unsigned char)source->chars[end-1]))end--;
    DiamondString *stripped=
        allocate_string(vm,source->chars+start,end-start);
    if(stripped==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
    registers[dest]=DIAMOND_OBJECT(stripped);return DIAMOND_VM_OK;
}

__attribute__((noinline))
static DiamondVmStatus string_reverse_method(DiamondVm *vm,DiamondValue *registers,uint8_t argc,uint16_t dest,const DiamondString *source) {
    if(argc!=0)return DIAMOND_VM_ARITY_ERROR;
    DiamondString *reversed=
        allocate_string(vm,source->chars,source->length);
    if(reversed==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
    if(string_is_ascii(source)) {
        for(size_t index=0;index<reversed->length/2;index++) {
            const char swap=reversed->chars[index];
            reversed->chars[index]=
                reversed->chars[reversed->length-1-index];
            reversed->chars[reversed->length-1-index]=swap;
        }
    } else {
        /* Each character's bytes keep their order; the characters swap ends. */
        size_t at=0;
        while(at<source->length) {
            const size_t size=utf8_char_size(source->chars,source->length,at);
            memcpy(reversed->chars+source->length-at-size,source->chars+at,size);
            at+=size;
        }
        /* The same characters, so the same shape and count (relaxed, as in
         * string_char_count: the source may be read by another thread). */
        reversed->object.text_shape=
            __atomic_load_n(&source->object.text_shape,__ATOMIC_RELAXED);
        reversed->object.text_count=
            __atomic_load_n(&source->object.text_count,__ATOMIC_RELAXED);
    }
    registers[dest]=DIAMOND_OBJECT(reversed);return DIAMOND_VM_OK;
}

/* to_i(base): digits in base 2..36 (either case, `_`
 * separators allowed) after an optional sign, up to
 * the first character that isn't one -- 0 if there
 * are none, as with to_i(). */
__attribute__((noinline))
static DiamondVmStatus string_to_i_radix_method(DiamondVm *vm,DiamondValue *registers,uint16_t base,uint16_t dest,const DiamondString *source) {
    if(registers[base].kind!=DIAMOND_VALUE_INT||
       registers[base].as.integer<2||registers[base].as.integer>36) {
        snprintf(vm->error,sizeof vm->error,
            "String#to_i base must be an Int from 2 to 36");
        return DIAMOND_VM_ARITY_ERROR;
    }
    const int64_t radix=registers[base].as.integer;
    size_t position=0;bool negative=false;
    while(position<source->length&&
          (source->chars[position]==' '||source->chars[position]=='\t'))
        position++;
    if(position<source->length&&
       (source->chars[position]=='-'||source->chars[position]=='+')) {
        negative=source->chars[position]=='-';position++;
    }
    int64_t value=0;bool overflowed=false;
    const size_t digits_start=position;
    for(;position<source->length;position++) {
        const char c=source->chars[position];
        if(c=='_')continue;
        const int digit=c>='0'&&c<='9'?c-'0':
            c>='a'&&c<='z'?c-'a'+10:c>='A'&&c<='Z'?c-'A'+10:99;
        if(digit>=radix)break;
        if(!overflowed&&
           (ckd_mul(&value,value,radix)||ckd_add(&value,value,(int64_t)digit)))
            overflowed=true;
    }
    if(overflowed) {
        /* Past 64 bits: parse the digits again into a bignum. */
        char *clean=malloc(position-digits_start+1);
        if(clean==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
        size_t clean_length=0;
        for(size_t index=digits_start;index<position;index++)
            if(source->chars[index]!='_')clean[clean_length++]=source->chars[index];
        const DiamondValue big=diamond_bignum_from_radix_digits(vm,clean,
            clean_length,(int)radix,negative);
        free(clean);
        if(big.kind==DIAMOND_VALUE_NIL)return DIAMOND_VM_OUT_OF_MEMORY;
        registers[dest]=big;return DIAMOND_VM_OK;
    }
    registers[dest]=DIAMOND_INT(negative?-value:value);return DIAMOND_VM_OK;
}

__attribute__((noinline))
static DiamondVmStatus string_to_i_method(DiamondVm *vm,DiamondValue *registers,uint8_t argc,uint16_t dest,const DiamondString *source) {
    if(argc!=0)return DIAMOND_VM_ARITY_ERROR;
    size_t position=0;bool negative=false;
    if(position<source->length&&
       (source->chars[position]=='-'||source->chars[position]=='+')) {
        negative=source->chars[position]=='-';position++;
    }
    const size_t digit_start=position;
    int64_t value=0;bool saw_digit=false;bool overflowed=false;
    while(position<source->length&&
          source->chars[position]>='0'&&source->chars[position]<='9') {
        saw_digit=true;
        if(!overflowed) {
            int64_t widened=0;
            if(ckd_mul(&widened,value,(int64_t)10)||
               ckd_add(&value,widened,
                       (int64_t)(source->chars[position]-'0')))
                overflowed=true;
        }
        position++;
    }
    if(!saw_digit) {
        registers[dest]=DIAMOND_INT(0);
        return DIAMOND_VM_OK;
    }
    if(overflowed) {
        /* Wider than int64_t: promote instead of
         * raising, matching every other overflow
         * site now that Int auto-promotes. */
        const DiamondValue bignum_result=
            diamond_bignum_from_decimal_digits(vm,
                source->chars+digit_start,
                position-digit_start,negative);
        if(bignum_result.kind==DIAMOND_VALUE_NIL)
            return DIAMOND_VM_OUT_OF_MEMORY;
        registers[dest]=bignum_result;
        return DIAMOND_VM_OK;
    }
    registers[dest]=DIAMOND_INT(negative?-value:value);
    return DIAMOND_VM_OK;
}

__attribute__((noinline))
static DiamondVmStatus string_to_f_method(DiamondValue *registers,uint8_t argc,uint16_t dest,const DiamondString *source) {
    if(argc!=0)return DIAMOND_VM_ARITY_ERROR;
    /* No leading-whitespace skip, matching to_i's
     * convention -- strtod's own grammar would
     * otherwise skip it. Overflow is allowed to
     * become Infinity (unlike to_i, which must
     * reject out-of-range values): Float already
     * has a well-defined way to represent "too
     * large", Int does not. */
    double value=0.0;
    if(source->length>0) {
        const char first=source->chars[0];
        if((first>='0'&&first<='9')||
           first=='+'||first=='-'||first=='.') {
            char *end=nullptr;
            const double parsed=strtod(source->chars,&end);
            if(end!=source->chars)value=parsed;
        }
    }
    registers[dest]=DIAMOND_FLOAT(value);
    return DIAMOND_VM_OK;
}

__attribute__((noinline))
static DiamondVmStatus string_index_of_method(DiamondVm *vm,DiamondValue *registers,uint16_t base,uint8_t argc,uint16_t dest,const DiamondString *source) {
    if(argc!=1&&argc!=2)return DIAMOND_VM_ARITY_ERROR;
    if(registers[base].kind!=DIAMOND_VALUE_OBJECT||
       registers[base].as.object->kind!=DIAMOND_OBJECT_STRING) {
        snprintf(vm->error,sizeof vm->error,
            "String#index_of argument must be a String");
        return DIAMOND_VM_TYPE_ERROR;
    }
    /* index_of(needle, start) searches from character `start` in place, so a
     * scanner stepping through a long String doesn't copy the rest of it
     * for every search. Positions are characters; the search itself is on bytes,
     * which finds the same match since UTF-8 sequences can't start mid-character. */
    size_t start=0;
    if(argc==2) {
        const DiamondValue from=registers[(size_t)base+1];
        if(from.kind!=DIAMOND_VALUE_INT) {
            snprintf(vm->error,sizeof vm->error,
                "String#index_of start must be an Int");
            return DIAMOND_VM_TYPE_ERROR;
        }
        registers[dest]=DIAMOND_NIL;
        if(from.as.integer<0||(uint64_t)from.as.integer>string_char_count(source))
            return DIAMOND_VM_OK;
        start=string_byte_offset(source,(size_t)from.as.integer);
    }
    const DiamondString *needle=
        (const DiamondString *)registers[base].as.object;
    registers[dest]=DIAMOND_NIL;
    if(needle->length==0) {
        registers[dest]=DIAMOND_INT((int64_t)string_char_index(source,start));
    } else {
        const char *found=find_bytes(source->chars+start,source->length-start,
            needle->chars,needle->length);
        if(found!=nullptr) {
            const size_t offset=(size_t)(found-source->chars);
            registers[dest]=DIAMOND_INT((int64_t)string_char_index(source,offset));
        }
    }
    return DIAMOND_VM_OK;
}

__attribute__((noinline))
static DiamondVmStatus string_slice_method(DiamondVm *vm,DiamondValue *registers,uint16_t base,uint8_t argc,uint16_t dest,const DiamondString *source) {
    if(argc!=2)return DIAMOND_VM_ARITY_ERROR;
    if(registers[base].kind!=DIAMOND_VALUE_INT||
       registers[(size_t)base+1].kind!=DIAMOND_VALUE_INT) {
        snprintf(vm->error,sizeof vm->error,
            "String#slice arguments must be Int");
        return DIAMOND_VM_TYPE_ERROR;
    }
    return string_char_slice(vm,source,registers[base].as.integer,
        registers[(size_t)base+1].as.integer,&registers[dest]);
}

__attribute__((noinline))
static DiamondVmStatus string_affix_test_method(DiamondVm *vm,DiamondValue *registers,uint16_t base,uint8_t argc,uint16_t dest,const DiamondString *source,const bool start_with_method) {
    /* Several candidates, as in Ruby: true if any of them matches. */
    if(argc==0)return DIAMOND_VM_ARITY_ERROR;
    bool matches=false;
    for(uint8_t index=0;index<argc;index++) {
        const DiamondValue argument=registers[(size_t)base+index];
        if(argument.kind!=DIAMOND_VALUE_OBJECT||
           argument.as.object->kind!=DIAMOND_OBJECT_STRING) {
            snprintf(vm->error,sizeof vm->error,
                "String#%s argument must be a String",
                start_with_method?"start_with?":"end_with?");
            return DIAMOND_VM_TYPE_ERROR;
        }
        const DiamondString *needle=(const DiamondString *)argument.as.object;
        matches=matches||(needle->length<=source->length&&
            memcmp(start_with_method?source->chars:
                   source->chars+source->length-needle->length,
                   needle->chars,needle->length)==0);
    }
    registers[dest]=DIAMOND_BOOL(matches);return DIAMOND_VM_OK;
}

__attribute__((noinline))
static DiamondVmStatus string_includes_method(DiamondVm *vm,DiamondValue *registers,uint16_t base,uint8_t argc,uint16_t dest,const DiamondString *source) {
    if(argc!=1)return DIAMOND_VM_ARITY_ERROR;
    if(registers[base].kind!=DIAMOND_VALUE_OBJECT||
       registers[base].as.object->kind!=DIAMOND_OBJECT_STRING) {
        snprintf(vm->error,sizeof vm->error,
            "String#include? argument must be a String");
        return DIAMOND_VM_TYPE_ERROR;
    }
    const DiamondString *needle=
        (const DiamondString *)registers[base].as.object;
    bool found=needle->length==0;
    for(size_t start=0;
        !found&&needle->length>0&&
        start+needle->length<=source->length;start++) {
        if(memcmp(source->chars+start,needle->chars,
                  needle->length)==0)found=true;
    }
    registers[dest]=DIAMOND_BOOL(found);return DIAMOND_VM_OK;
}

__attribute__((noinline))
static DiamondVmStatus string_capitalize_method(DiamondVm *vm,DiamondValue *registers,uint8_t argc,uint16_t dest,const DiamondString *source) {
    if(argc!=0)return DIAMOND_VM_ARITY_ERROR;
    DiamondString *capitalized=
        allocate_string(vm,source->chars,source->length);
    if(capitalized==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
    for(size_t index=0;index<capitalized->length;index++)
        capitalized->chars[index]=
            (char)tolower((unsigned char)capitalized->chars[index]);
    if(capitalized->length>0)
        capitalized->chars[0]=
            (char)toupper((unsigned char)capitalized->chars[0]);
    registers[dest]=DIAMOND_OBJECT(capitalized);return DIAMOND_VM_OK;
}

__attribute__((noinline))
static DiamondVmStatus string_chars_method(DiamondVm *vm,DiamondValue *registers,uint8_t argc,uint16_t dest,const DiamondString *source) {
    if(argc!=0)return DIAMOND_VM_ARITY_ERROR;
    DiamondArray *pieces=allocate_array(vm,nullptr,0);
    if(pieces==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
    registers[dest]=DIAMOND_OBJECT(pieces);
    size_t at=0;
    while(at<source->length) {
        const size_t size=utf8_char_size(source->chars,source->length,at);
        DiamondString *piece=allocate_string(vm,source->chars+at,size);
        if(piece==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
        if(!array_push(vm,pieces,DIAMOND_OBJECT(piece)))
            return DIAMOND_VM_OUT_OF_MEMORY;
        at+=size;
    }
    return DIAMOND_VM_OK;
}

__attribute__((noinline))
static DiamondVmStatus string_bytes_method(DiamondVm *vm,DiamondValue *registers,uint8_t argc,uint16_t dest,const DiamondString *source) {
    if(argc!=0)return DIAMOND_VM_ARITY_ERROR;
    DiamondArray *values=allocate_array(vm,nullptr,0);
    if(values==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
    registers[dest]=DIAMOND_OBJECT(values);
    for(size_t index=0;index<source->length;index++) {
        const DiamondValue byte_value=
            DIAMOND_INT((unsigned char)source->chars[index]);
        if(!array_push(vm,values,byte_value))
            return DIAMOND_VM_OUT_OF_MEMORY;
    }
    return DIAMOND_VM_OK;
}

__attribute__((noinline))
static DiamondVmStatus string_chomp_method(DiamondVm *vm,DiamondValue *registers,uint16_t base,uint8_t argc,uint16_t dest,const DiamondString *source) {
    if(argc>1)return DIAMOND_VM_ARITY_ERROR;
    size_t end=source->length;
    if(argc==1) {
        /* chomp(suffix) removes that suffix when the string ends with it. */
        if(registers[base].kind!=DIAMOND_VALUE_OBJECT||
           registers[base].as.object->kind!=DIAMOND_OBJECT_STRING) {
            snprintf(vm->error,sizeof vm->error,
                "String#chomp argument must be a String");
            return DIAMOND_VM_TYPE_ERROR;
        }
        const DiamondString *suffix=(const DiamondString *)registers[base].as.object;
        /* chomp("") removes every trailing "\n" and "\r\n" (but not a
         * lone "\r"), as in Ruby. */
        if(suffix->length==0) {
            for(;;) {
                if(end>=2&&source->chars[end-2]=='\r'&&source->chars[end-1]=='\n')end-=2;
                else if(end>=1&&source->chars[end-1]=='\n')end-=1;
                else break;
            }
        } else if(suffix->length<=end&&
           memcmp(source->chars+end-suffix->length,suffix->chars,suffix->length)==0)
            end-=suffix->length;
    } else if(end>=2&&source->chars[end-2]=='\r'&&
       source->chars[end-1]=='\n')
        end-=2;
    else if(end>=1&&(source->chars[end-1]=='\n'||
                      source->chars[end-1]=='\r'))
        end-=1;
    DiamondString *chomped=
        allocate_string(vm,source->chars,end);
    if(chomped==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
    registers[dest]=DIAMOND_OBJECT(chomped);return DIAMOND_VM_OK;
}

__attribute__((noinline))
static DiamondVmStatus string_justify_method(DiamondVm *vm,DiamondValue *registers,uint16_t base,uint8_t argc,uint16_t dest,const DiamondString *source,const bool ljust_method) {
    /* The padding defaults to one space, as in Ruby. */
    if(argc!=2&&argc!=1)return DIAMOND_VM_ARITY_ERROR;
    if(registers[base].kind!=DIAMOND_VALUE_INT) {
        snprintf(vm->error,sizeof vm->error,
            "String#%s width argument must be an Int",
            ljust_method?"ljust":"rjust");
        return DIAMOND_VM_TYPE_ERROR;
    }
    if(argc==2&&(registers[(size_t)base+1].kind!=DIAMOND_VALUE_OBJECT||
       registers[(size_t)base+1].as.object->kind!=
           DIAMOND_OBJECT_STRING)) {
        snprintf(vm->error,sizeof vm->error,
            "String#%s padding argument must be a String",
            ljust_method?"ljust":"rjust");
        return DIAMOND_VM_TYPE_ERROR;
    }
    const int64_t width=registers[base].as.integer;
    if(width<0) {
        snprintf(vm->error,sizeof vm->error,
            "String#%s width argument must be a non-negative Int",
            ljust_method?"ljust":"rjust");
        return DIAMOND_VM_ARITY_ERROR;
    }
    DiamondString *default_pad=nullptr;
    if(argc==1) {
        default_pad=allocate_string(vm," ",1);
        if(default_pad==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
    }
    const DiamondString *pad=argc==1?default_pad:(const DiamondString *)
        registers[(size_t)base+1].as.object;
    const size_t source_chars=string_char_count(source);
    if((uint64_t)width<=source_chars) {
        DiamondString *unchanged=
            allocate_string(vm,source->chars,source->length);
        if(unchanged==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
        registers[dest]=DIAMOND_OBJECT(unchanged);return DIAMOND_VM_OK;
    }
    if(pad->length==0) {
        snprintf(vm->error,sizeof vm->error,
            "String#%s padding string must not be empty",
            ljust_method?"ljust":"rjust");
        return DIAMOND_VM_ARITY_ERROR;
    }
    /* The padding in bytes: `pad_needed` characters of `pad`, repeated and cut
     * on a character boundary. */
    const size_t pad_needed=(size_t)width-source_chars;
    const size_t pad_chars=string_char_count(pad);
    const size_t whole=pad_needed/pad_chars;
    const size_t partial=string_byte_offset(pad,pad_needed%pad_chars);
    const char *method=ljust_method?"ljust":"rjust";
    size_t pad_bytes=0,total_length=0;
    if(ckd_mul(&pad_bytes,whole,pad->length)||ckd_add(&pad_bytes,pad_bytes,partial)||
       ckd_add(&total_length,source->length,pad_bytes)||total_length>STRING_MAX_BUILT)
        return string_too_large(vm,method);
    char *buffer=malloc(total_length+1);
    if(buffer==nullptr)return string_too_large(vm,method);
    char *padding=ljust_method?buffer+source->length:buffer;
    for(size_t index=0;index<whole;index++)
        memcpy(padding+index*pad->length,pad->chars,pad->length);
    memcpy(padding+whole*pad->length,pad->chars,partial);
    memcpy(ljust_method?buffer:buffer+pad_bytes,source->chars,source->length);
    DiamondString *justified=
        allocate_string(vm,buffer,source->length+pad_bytes);
    free(buffer);
    if(justified==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
    registers[dest]=DIAMOND_OBJECT(justified);return DIAMOND_VM_OK;
}

__attribute__((noinline))
static DiamondVmStatus string_tr_method(DiamondVm *vm,DiamondValue *registers,uint16_t base,uint8_t argc,uint16_t dest,const DiamondString *source) {
    if(argc!=2)return DIAMOND_VM_ARITY_ERROR;
    if(registers[base].kind!=DIAMOND_VALUE_OBJECT||
       registers[base].as.object->kind!=DIAMOND_OBJECT_STRING||
       registers[(size_t)base+1].kind!=DIAMOND_VALUE_OBJECT||
       registers[(size_t)base+1].as.object->kind!=
           DIAMOND_OBJECT_STRING) {
        snprintf(vm->error,sizeof vm->error,
            "String#tr arguments must be Strings");
        return DIAMOND_VM_TYPE_ERROR;
    }
    const DiamondString *from_spec=(const DiamondString *)
        registers[base].as.object;
    const DiamondString *to_spec=(const DiamondString *)
        registers[(size_t)base+1].as.object;
    if(from_spec->length==0) {
        snprintf(vm->error,sizeof vm->error,
            "String#tr from-string must not be empty");
        return DIAMOND_VM_ARITY_ERROR;
    }
    bool from_negate=false;
    ByteBuffer from_buffer={0};
    DiamondVmStatus tr_status=
        tr_expand_spec(from_spec,true,&from_negate,&from_buffer);
    if(tr_status!=DIAMOND_VM_OK)return tr_status;
    bool to_negate_ignored=false;
    ByteBuffer to_buffer={0};
    tr_status=
        tr_expand_spec(to_spec,false,&to_negate_ignored,&to_buffer);
    if(tr_status!=DIAMOND_VM_OK) {
        free(from_buffer.data);
        return tr_status;
    }
    const uint32_t *from=(const uint32_t *)(const void *)from_buffer.data;
    const uint32_t *to=(const uint32_t *)(const void *)to_buffer.data;
    const size_t from_count=from_buffer.length/sizeof(uint32_t);
    const size_t to_count=to_buffer.length/sizeof(uint32_t);
    /* -1 keeps the character, -2 deletes it (an empty to-string), else the
     * replacement code point. */
    const int64_t negate_replacement=to_count==0?-2:(int64_t)to[to_count-1];
    ByteBuffer result_buffer={0};
    bool ok=true;
    size_t at=0;
    while(at<source->length&&ok) {
        const size_t size=utf8_char_size(source->chars,source->length,at);
        const uint32_t code=utf8_code_point(source->chars,source->length,at);
        /* The last listing of a character wins, as in Ruby. */
        ptrdiff_t found=-1;
        for(size_t index=0;index<from_count;index++)
            if(from[index]==code)found=(ptrdiff_t)index;
        int64_t replacement=-1;
        if(from_negate)replacement=found>=0?-1:negate_replacement;
        else if(found>=0)
            replacement=to_count==0?-2:
                (int64_t)to[(size_t)found<to_count?(size_t)found:to_count-1];
        if(replacement==-1)
            ok=byte_buffer_append(&result_buffer,source->chars+at,size);
        else if(replacement!=-2) {
            char encoded[4];
            const size_t encoded_length=utf8_encode((uint32_t)replacement,encoded);
            ok=byte_buffer_append(&result_buffer,encoded,encoded_length);
        }
        at+=size;
    }
    free(from_buffer.data);free(to_buffer.data);
    if(!ok) {
        free(result_buffer.data);
        return DIAMOND_VM_OUT_OF_MEMORY;
    }
    DiamondString *translated=allocate_string(vm,
        result_buffer.data!=nullptr?result_buffer.data:"",
        result_buffer.length);
    free(result_buffer.data);
    if(translated==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
    registers[dest]=DIAMOND_OBJECT(translated);return DIAMOND_VM_OK;
}

/* String receivers of collection_invoke_helper: the native String methods, then the
 * prelude's string_ extensions. Kept out of that function so its frame, which every
 * Array and Hash method call pays for, does not carry this block's locals. */
__attribute__((noinline))
DiamondVmStatus string_invoke_helper(DiamondVm *vm,const DiamondChunk *chunk,size_t depth,DiamondValue *registers,uint16_t recv,uint16_t base,uint8_t argc,uint16_t dest,const DiamondStringConstant *method_name) {
    const bool index_of_method=method_name->length==8&&
        memcmp(method_name->chars,"index_of",8)==0;
    const bool slice_method=method_name->length==5&&
        memcmp(method_name->chars,"slice",5)==0;
    const bool to_i_method=method_name->length==4&&
        memcmp(method_name->chars,"to_i",4)==0;
    const bool to_f_method=method_name->length==4&&
        memcmp(method_name->chars,"to_f",4)==0;
    const bool downcase_method=method_name->length==8&&
        memcmp(method_name->chars,"downcase",8)==0;
    const bool upcase_method=method_name->length==6&&
        memcmp(method_name->chars,"upcase",6)==0;
    const bool reverse_method=method_name->length==7&&
        memcmp(method_name->chars,"reverse",7)==0;
    const bool strip_method=method_name->length==5&&
        memcmp(method_name->chars,"strip",5)==0;
    const bool split_method=method_name->length==5&&
        memcmp(method_name->chars,"split",5)==0;
    const bool ord_method=method_name->length==3&&
        memcmp(method_name->chars,"ord",3)==0;
    const bool repeat_method=method_name->length==6&&
        memcmp(method_name->chars,"repeat",6)==0;
    const bool gsub_method=method_name->length==4&&
        memcmp(method_name->chars,"gsub",4)==0;
    const bool sub_method=method_name->length==3&&
        memcmp(method_name->chars,"sub",3)==0;
    const bool scan_method=method_name->length==4&&
        memcmp(method_name->chars,"scan",4)==0;
    const bool start_with_method=method_name->length==11&&
        memcmp(method_name->chars,"start_with?",11)==0;
    const bool end_with_method=method_name->length==9&&
        memcmp(method_name->chars,"end_with?",9)==0;
    const bool includes_method=method_name->length==8&&
        memcmp(method_name->chars,"include?",8)==0;
    const bool capitalize_method=method_name->length==10&&
        memcmp(method_name->chars,"capitalize",10)==0;
    const bool chars_method=method_name->length==5&&
        memcmp(method_name->chars,"chars",5)==0;
    const bool bytes_method=method_name->length==5&&
        memcmp(method_name->chars,"bytes",5)==0;
    const bool chomp_method=method_name->length==5&&
        memcmp(method_name->chars,"chomp",5)==0;
    const bool ljust_method=method_name->length==5&&
        memcmp(method_name->chars,"ljust",5)==0;
    const bool rjust_method=method_name->length==5&&
        memcmp(method_name->chars,"rjust",5)==0;
    const bool tr_method=method_name->length==2&&
        memcmp(method_name->chars,"tr",2)==0;
    const bool format_method=method_name->length==6&&
        memcmp(method_name->chars,"format",6)==0;
    const bool parse_json_method=method_name->length==10&&
        memcmp(method_name->chars,"parse_json",10)==0;
    const DiamondString *source=
        (const DiamondString *)registers[recv].as.object;
    /* Same name and meaning as Array#empty?/Hash#empty?. */
    if(method_name->length==6&&
       memcmp(method_name->chars,"empty?",6)==0) {
        if(argc!=0)return DIAMOND_VM_ARITY_ERROR;
        registers[dest]=DIAMOND_BOOL(source->length==0);return DIAMOND_VM_OK;
    }
    if(parse_json_method) {
        if(argc!=0)return DIAMOND_VM_ARITY_ERROR;
        const size_t protect_mark=vm->gc_protected_count;
        DiamondValue parsed=DIAMOND_NIL;
        const DiamondVmStatus parse_status=json_parse_document(
            vm,source->chars,source->length,depth,&parsed);
        gc_unprotect(vm,protect_mark);
        if(parse_status!=DIAMOND_VM_OK)return parse_status;
        registers[dest]=parsed;return DIAMOND_VM_OK;
    }
    /* parse_json_at(byte_offset): JSON.each's step through a stream. */
    if(method_name->length==13&&memcmp(method_name->chars,"parse_json_at",13)==0) {
        if(argc!=1)return DIAMOND_VM_ARITY_ERROR;
        const DiamondValue offset=registers[base];
        if(offset.kind!=DIAMOND_VALUE_INT||offset.as.integer<0||
           (size_t)offset.as.integer>source->length)return DIAMOND_VM_TYPE_ERROR;
        const size_t protect_mark=vm->gc_protected_count;
        DiamondValue step=DIAMOND_NIL;
        const DiamondVmStatus parse_status=json_parse_next(vm,source->chars,
            source->length,(size_t)offset.as.integer,depth,&step);
        gc_unprotect(vm,protect_mark);
        if(parse_status!=DIAMOND_VM_OK)return parse_status;
        registers[dest]=step;return DIAMOND_VM_OK;
    }
    if(gsub_method||sub_method)
        return string_substitute_method(vm,chunk,depth,registers,base,argc,dest,source,gsub_method);
    if(scan_method)
        return string_scan_method(vm,registers,base,argc,dest,source);
    if(repeat_method)
        return string_repeat_method(vm,registers,base,argc,dest,source);
    if(method_name->length==8&&memcmp(method_name->chars,"bytesize",8)==0) {
        if(argc!=0)return DIAMOND_VM_ARITY_ERROR;
        registers[dest]=DIAMOND_INT((int64_t)source->length);return DIAMOND_VM_OK;
    }
    if(method_name->length==5&&memcmp(method_name->chars,"lines",5)==0)
        return string_lines_method(vm,registers,argc,dest,source);
    if(method_name->length==9&&memcmp(method_name->chars,"byteslice",9)==0)
        return string_byteslice_method(vm,registers,base,argc,dest,source);
    /* Terminal cells: wide characters take two, combining marks none. */
    if(method_name->length==13&&memcmp(method_name->chars,"display_width",13)==0) {
        if(argc!=0)return DIAMOND_VM_ARITY_ERROR;
        registers[dest]=DIAMOND_INT((int64_t)string_display_width(source));
        return DIAMOND_VM_OK;
    }
    if(method_name->length==7&&memcmp(method_name->chars,"getbyte",7)==0)
        return string_getbyte_method(vm,registers,base,argc,dest,source);
    if(ord_method) {
        if(argc!=0)return DIAMOND_VM_ARITY_ERROR;
        if(source->length==0) {
            snprintf(vm->error,sizeof vm->error,
                "cannot take ord of an empty String");
            return DIAMOND_VM_INDEX_ERROR;
        }
        registers[dest]=
            DIAMOND_INT(utf8_code_point(source->chars,source->length,0));
        return DIAMOND_VM_OK;
    }
    /* split() on whitespace, and split(separator, limit):
     * in the prelude (diamond_string_split_extended). */
    if(split_method&&argc!=1) {
        const DiamondFunction *extended=find_top_level_function(
            chunk,"diamond_string_split_extended",29);
        if(extended==nullptr)return DIAMOND_VM_ARITY_ERROR;
        DiamondValue split_result=DIAMOND_NIL;
        const DiamondVmStatus split_status=forward_to_top_level_helper(vm,
            chunk,extended,registers,recv,base,argc,depth,&split_result);
        if(split_status!=DIAMOND_VM_OK)return split_status;
        registers[dest]=split_result;return DIAMOND_VM_OK;
    }
    if(split_method)
        return string_split_method(vm,registers,base,argc,dest,source);
    /* lstrip/rstrip trim one side only, the same ASCII
     * whitespace strip removes. */
    const bool lstrip_method=method_name->length==6&&
        memcmp(method_name->chars,"lstrip",6)==0;
    const bool rstrip_method=method_name->length==6&&
        memcmp(method_name->chars,"rstrip",6)==0;
    if(strip_method||lstrip_method||rstrip_method)
        return string_strip_method(vm,registers,argc,dest,source,lstrip_method,rstrip_method);
    if(reverse_method)
        return string_reverse_method(vm,registers,argc,dest,source);
    if(downcase_method) {
        if(argc!=0)return DIAMOND_VM_ARITY_ERROR;
        DiamondString *lowered=
            allocate_string(vm,source->chars,source->length);
        if(lowered==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
        for(size_t index=0;index<lowered->length;index++)
            lowered->chars[index]=
                (char)tolower((unsigned char)lowered->chars[index]);
        registers[dest]=DIAMOND_OBJECT(lowered);return DIAMOND_VM_OK;
    }
    if(upcase_method) {
        if(argc!=0)return DIAMOND_VM_ARITY_ERROR;
        DiamondString *raised=
            allocate_string(vm,source->chars,source->length);
        if(raised==nullptr)return DIAMOND_VM_OUT_OF_MEMORY;
        for(size_t index=0;index<raised->length;index++)
            raised->chars[index]=
                (char)toupper((unsigned char)raised->chars[index]);
        registers[dest]=DIAMOND_OBJECT(raised);return DIAMOND_VM_OK;
    }
    if(to_i_method&&argc==1)
        return string_to_i_radix_method(vm,registers,base,dest,source);
    if(to_i_method)
        return string_to_i_method(vm,registers,argc,dest,source);
    if(to_f_method)
        return string_to_f_method(registers,argc,dest,source);
    if(index_of_method)
        return string_index_of_method(vm,registers,base,argc,dest,source);
    if(slice_method)
        return string_slice_method(vm,registers,base,argc,dest,source);
    if(start_with_method||end_with_method)
        return string_affix_test_method(vm,registers,base,argc,dest,source,start_with_method);
    if(includes_method)
        return string_includes_method(vm,registers,base,argc,dest,source);
    if(capitalize_method)
        return string_capitalize_method(vm,registers,argc,dest,source);
    if(chars_method)
        return string_chars_method(vm,registers,argc,dest,source);
    if(bytes_method)
        return string_bytes_method(vm,registers,argc,dest,source);
    if(chomp_method)
        return string_chomp_method(vm,registers,base,argc,dest,source);
    if(ljust_method||rjust_method)
        return string_justify_method(vm,registers,base,argc,dest,source,ljust_method);
    if(tr_method)
        return string_tr_method(vm,registers,base,argc,dest,source);
    if(format_method) {
        if(argc!=1)return DIAMOND_VM_ARITY_ERROR;
        DiamondValue formatted=DIAMOND_NIL;
        const DiamondVmStatus format_status=string_format_helper(
            vm,chunk,depth,source,registers[base],&formatted);
        if(format_status!=DIAMOND_VM_OK)return format_status;
        registers[dest]=formatted;return DIAMOND_VM_OK;
    }
    /* Not chunk->code+instruction_offset (an ordinary call site's
     * own would be stable, but the native-spread synthetic re-entry
     * just above builds its own tiny bytecode buffer fresh on the C
     * stack every time -- a different logical call site, same reused
     * stack address, which collided two unrelated method names onto
     * one cache entry and returned the wrong function). method_name
     * itself is a pointer into the calling function's own permanent,
     * never-reallocated string-constant table (fn->strings, set at
     * compile time), stable and correctly distinct per method name
     * regardless of which of the several dispatch paths reaches it. */
    const uint8_t *extension_site=(const uint8_t *)(const void *)method_name;
    const DiamondFunction *extension=nullptr;
    if(!cached_extension_lookup(vm,extension_site,
            DIAMOND_EXTENSION_KIND_STRING,&extension)) {
        static const char *const string_prefixes[]={"string_"};
        extension=find_value_extension(chunk,
            string_prefixes,1,method_name->chars,method_name->length);
        store_extension_lookup(vm,extension_site,
            DIAMOND_EXTENSION_KIND_STRING,extension);
    }
    if(extension!=nullptr) {
        DiamondValue call_result=DIAMOND_NIL;
        const DiamondVmStatus status=forward_to_top_level_helper(vm,
            chunk,extension,registers,recv,base,argc,depth,&call_result);
        if(status!=DIAMOND_VM_OK)return status;
        registers[dest]=call_result;return DIAMOND_VM_OK;
    }
    snprintf(vm->error,sizeof vm->error,"undefined method '%.*s' for %s",
        (int)method_name->length,method_name->chars,"String");
    static const char *const suggestion_prefixes[]={"string_"};
    diamond_append_method_suggestion(vm,chunk,DIAMOND_TYPE_STRING,suggestion_prefixes,1,
        nullptr,method_name->chars,method_name->length);
    return DIAMOND_VM_TYPE_ERROR;
}
