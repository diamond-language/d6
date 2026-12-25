#define _XOPEN_SOURCE 700
#include "embed.h"
#include "lexer.h"
#include "loader.h"
#include "manifest_literal.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdckdint.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct Loader {
    DiamondSourceBundle *bundle;
    char *buffer;
    size_t length;
    size_t capacity;
    char loaded[DIAMOND_MAX_LOADED_FILES][DIAMOND_MAX_SOURCE_PATH];
    size_t loaded_count;
    char active[DIAMOND_MAX_REQUIRE_DEPTH][DIAMOND_MAX_SOURCE_PATH];
    size_t active_count;
    char *error;
    size_t error_capacity;
    DiamondSourceOverride override;
    void *override_data;
    /* The entry file's project directory (the nearest ancestor holding a Cutfile),
     * with a trailing slash, or "" when there is none. require_cut looks in a
     * requiring cut's sibling cuts/ first, then cuts/ under this, then under the
     * working directory. */
    char project_root[DIAMOND_MAX_SOURCE_PATH];
} Loader;

static bool append(Loader *loader,const char *text,size_t length) {
    size_t needed;
    if(ckd_add(&needed,loader->length,length)||ckd_add(&needed,needed,1))return false;
    if(needed>loader->capacity) {
        size_t capacity=loader->capacity==0?4096:loader->capacity;
        while(capacity<needed)
            if(ckd_mul(&capacity,capacity,2))return false;
        char *grown=realloc(loader->buffer,capacity);
        if(grown==nullptr)return false;
        loader->buffer=grown;loader->capacity=capacity;
    }
    memcpy(loader->buffer+loader->length,text,length);
    loader->length+=length;loader->buffer[loader->length]='\0';return true;
}

static char *read_source(const char *path) {
    FILE *file=fopen(path,"rb");if(file==nullptr)return nullptr;
    /* fopen(3) succeeds on a directory on Linux; failing cleanly with
     * EISDIR is then left to read(2), which is a filesystem-driver
     * behavior, not a POSIX guarantee (see main.c's read_file, same
     * fix, found via a directory-shaped manifest test failing silently
     * in CI on whatever backs GitLab's runner's build directory --
     * evidently not the same driver as this development machine's).
     * Checking the file type explicitly makes this deterministic. */
    struct stat file_status;
    if(fstat(fileno(file),&file_status)==0&&S_ISDIR(file_status.st_mode)) {
        errno=EISDIR;fclose(file);return nullptr;
    }
    if(fseek(file,0,SEEK_END)!=0){fclose(file);return nullptr;}
    const long size=ftell(file);
    if(size<0||fseek(file,0,SEEK_SET)!=0){fclose(file);return nullptr;}
    char *source=malloc((size_t)size+1);
    if(source==nullptr){fclose(file);return nullptr;}
    if(fread(source,1,(size_t)size,file)!=(size_t)size) {
        free(source);fclose(file);return nullptr;
    }
    if(memchr(source,'\0',(size_t)size)!=nullptr) {
        free(source);fclose(file);errno=EINVAL;return nullptr;
    }
    source[size]='\0';fclose(file);return source;
}

/* Manifest metadata is parsed without compiling or running Diamond code. */
static bool validate_cut_manifest(Loader *loader,const char *base,const char *name,
        size_t name_length,const char *including_path,size_t including_line) {
    char directory[DIAMOND_MAX_SOURCE_PATH];
    char manifest_path[DIAMOND_MAX_SOURCE_PATH];
    const int written=snprintf(directory,sizeof directory,"%scuts/%.*s",base,(int)name_length,name);
    if(written<=0||(size_t)written>=sizeof directory)return true;
    const DiamondCutManifestLookup lookup=
        diamond_cut_manifest_find(directory,manifest_path,sizeof manifest_path);
    if(lookup==DIAMOND_CUT_MANIFEST_AMBIGUOUS) {
        (void)snprintf(loader->error,loader->error_capacity,
            "%s:%zu: cut '%.*s' has both " DIAMOND_CUT_MANIFEST " and "
            DIAMOND_LEGACY_CUT_MANIFEST "; keep only " DIAMOND_CUT_MANIFEST,
            including_path,including_line,(int)name_length,name);
        return false;
    }
    char canonical_manifest[DIAMOND_MAX_SOURCE_PATH];
    if(lookup!=DIAMOND_CUT_MANIFEST_FOUND||
       realpath(manifest_path,canonical_manifest)==nullptr)return true;

    char *source=read_source(canonical_manifest);
    if(source==nullptr) {
        (void)snprintf(loader->error,loader->error_capacity,
            "%s:%zu: cannot read cut manifest '%s': %s",
            including_path,including_line,canonical_manifest,strerror(errno));
        return false;
    }
    char detail[160];
    DiamondManifestValue *manifest=diamond_manifest_parse(source,detail,sizeof detail);
    free(source);
    if(manifest==nullptr) {
        (void)snprintf(loader->error,loader->error_capacity,
            "%s:%zu: cut manifest '%s' must be data only: %s",
            including_path,including_line,canonical_manifest,detail);
        return false;
    }
    const DiamondManifestValue *declared=diamond_manifest_get(manifest,"name");
    bool ok=true;
    if(declared==nullptr||declared->kind!=DIAMOND_MANIFEST_STRING) {
        (void)snprintf(loader->error,loader->error_capacity,
            "%s:%zu: cut manifest '%s' must have a String 'name' key",
            including_path,including_line,canonical_manifest);
        ok=false;
    } else if(strlen(declared->string)!=name_length||
              memcmp(declared->string,name,name_length)!=0) {
        (void)snprintf(loader->error,loader->error_capacity,
            "%s:%zu: cut manifest '%s' declares name '%s', expected '%.*s'",
            including_path,including_line,canonical_manifest,
            declared->string,(int)name_length,name);
        ok=false;
    }
    const DiamondManifestValue *version=diamond_manifest_get(manifest,"version");
    if(ok&&version!=nullptr&&version->kind!=DIAMOND_MANIFEST_STRING) {
        (void)snprintf(loader->error,loader->error_capacity,
            "%s:%zu: cut manifest '%s' key 'version' must be a String",
            including_path,including_line,canonical_manifest);
        ok=false;
    }
    diamond_manifest_free(manifest);
    return ok;
}

static bool same_path(const char paths[][DIAMOND_MAX_SOURCE_PATH],size_t count,
                      const char *path) {
    for(size_t index=0;index<count;index++)if(strcmp(paths[index],path)==0)return true;
    return false;
}

static bool record_segment(Loader *loader,const char *path,size_t line,
                           size_t start,size_t end) {
    if(start==end)return true;
    if(end<start) {
        (void)snprintf(loader->error,loader->error_capacity,
                       "%s:%zu: invalid source segment range",path,line);
        return false;
    }
    if(loader->bundle->segment_count==DIAMOND_MAX_SOURCE_SEGMENTS)return false;
    DiamondSourceSegment *segment=
        &loader->bundle->segments[loader->bundle->segment_count++];
    *segment=(DiamondSourceSegment){.start=start,.end=end,.original_line=line};
    const int written=snprintf(segment->path,sizeof segment->path,"%s",path);
    if(written<0||(size_t)written>=sizeof segment->path) {
        (void)snprintf(loader->error,loader->error_capacity,
                       "%s:%zu: source path is too long for mapping",path,line);
        return false;
    }
    return true;
}

/* Appends one segment of `path`: the "#line 1" marker, then `length` bytes of
 * its source that begin on `first_line`. The lexer restarts its line count
 * at every marker, so a segment that resumes after a `require` line starts
 * with first_line-1 blank lines: the line numbers it gives tokens, and so
 * runtime traces and debugger stops, are then the file's own. The segment
 * is recorded from line 1, its padding included, so mapping an offset back
 * to a file line counts the same newlines. `where` is the "path" or
 * "path:line" that prefixes an error. */
static bool append_segment(Loader *loader,const char *path,const char *text,
                           size_t length,size_t first_line,const char *where) {
    /* An installed cut's code is marked for warn_missing_cut (src/compiler_builtins.c). */
    const char *cuts=strncmp(path,"cuts/",5)==0?path:strstr(path,"/cuts/");
    bool appended=cuts==nullptr||append(loader,"\n#cut",5);
    const size_t start=loader->length;
    appended=appended&&append(loader,"\n#line 1\n",9);
    for(size_t line=1;appended&&length>0&&line<first_line;line++)
        appended=append(loader,"\n",1);
    if(!appended||!append(loader,text,length)) {
        (void)snprintf(loader->error,loader->error_capacity,
                       "%s: expanded source is too large",where);
        return false;
    }
    if(!record_segment(loader,path,1,start+9,loader->length)) {
        if(loader->error[0]=='\0')
            (void)snprintf(loader->error,loader->error_capacity,
                           "%s: source-file segment limit reached",where);
        return false;
    }
    return true;
}

/* `__FILE__` and `__DIR__`: the absolute path of the source file they appear in and its
 * directory. `__dir__`, Ruby's spelling, works too. They are replaced here, in each file's own text before it is spliced into the
 * program, because only the loader knows which file a piece of source came from. A token-aware
 * pass (the real lexer) so a comment or a string that merely mentions them is left alone, plus
 * the `#{...}` parts of a string, where `"#{__DIR__}/lib"` is the usual spelling. */
static bool path_constant_at(const char *source,size_t at,size_t end,bool *is_dir,size_t *length) {
    static const char dir_name[]="__DIR__";
    static const char ruby_dir_name[]="__dir__";
    static const char file_name[]="__FILE__";
    const bool dir=end-at>=sizeof dir_name-1&&(memcmp(source+at,dir_name,sizeof dir_name-1)==0||
        memcmp(source+at,ruby_dir_name,sizeof ruby_dir_name-1)==0);
    const bool file=end-at>=sizeof file_name-1&&memcmp(source+at,file_name,sizeof file_name-1)==0;
    if(!dir&&!file)return false;
    const size_t name_length=dir?sizeof dir_name-1:sizeof file_name-1;
    const unsigned char before=at>0?(unsigned char)source[at-1]:0;
    const unsigned char after=at+name_length<end?(unsigned char)source[at+name_length]:0;
    const bool word_before=(before>='a'&&before<='z')||(before>='A'&&before<='Z')||
        (before>='0'&&before<='9')||before=='_'||before=='@'||before=='$'||before=='.';
    const bool word_after=(after>='a'&&after<='z')||(after>='A'&&after<='Z')||
        (after>='0'&&after<='9')||after=='_'||after=='?'||after=='!';
    if(word_before||word_after)return false;
    *is_dir=dir;
    *length=name_length;
    return true;
}

typedef struct PathRewrite {
    char *text;
    size_t length;
    size_t capacity;
    bool failed;
} PathRewrite;

static void rewrite_append(PathRewrite *rewrite,const char *text,size_t length) {
    if(rewrite->failed)return;
    size_t needed;
    if(ckd_add(&needed,rewrite->length,length)||ckd_add(&needed,needed,1)) {
        rewrite->failed=true;return;
    }
    if(needed>rewrite->capacity) {
        size_t capacity=rewrite->capacity==0?4096:rewrite->capacity;
        while(capacity<needed) {
            if(ckd_mul(&capacity,capacity,2)) {rewrite->failed=true;return;}
        }
        char *grown=realloc(rewrite->text,capacity);
        if(grown==nullptr) {rewrite->failed=true;return;}
        rewrite->text=grown;rewrite->capacity=capacity;
    }
    memcpy(rewrite->text+rewrite->length,text,length);
    rewrite->length+=length;
    rewrite->text[rewrite->length]='\0';
}

/* The path as a double-quoted Diamond literal, with the characters that would end it or start
 * an interpolation escaped. */
static void rewrite_append_literal(PathRewrite *rewrite,const char *value) {
    rewrite_append(rewrite,"\"",1);
    for(const char *cursor=value;*cursor!='\0';cursor++) {
        if(*cursor=='"'||*cursor=='\\'||*cursor=='#')rewrite_append(rewrite,"\\",1);
        rewrite_append(rewrite,cursor,1);
    }
    rewrite_append(rewrite,"\"",1);
}

static bool rewrite_path_constants(const char *source,const char *path,char **out) {
    *out=nullptr;
    if(strstr(source,"__DIR__")==nullptr&&strstr(source,"__dir__")==nullptr&&
       strstr(source,"__FILE__")==nullptr)return true;
    char absolute[DIAMOND_MAX_SOURCE_PATH];
    char directory[DIAMOND_MAX_SOURCE_PATH];
    if(realpath(path,absolute)==nullptr) {
        /* A source with no file (-e, the REPL): the working directory stands in. */
        if(getcwd(directory,sizeof directory)==nullptr)snprintf(directory,sizeof directory,".");
        snprintf(absolute,sizeof absolute,"%s",path);
    } else {
        snprintf(directory,sizeof directory,"%s",absolute);
        char *slash=strrchr(directory,'/');
        if(slash==nullptr)snprintf(directory,sizeof directory,".");
        else if(slash==directory)directory[1]='\0';
        else *slash='\0';
    }
    PathRewrite rewrite={};
    size_t copied=0;
    DiamondLexer lexer;
    diamond_lexer_init(&lexer,source);
    for(;;) {
        const DiamondToken token=diamond_lexer_next(&lexer);
        if(token.kind==DIAMOND_TOKEN_EOF||token.kind==DIAMOND_TOKEN_ERROR)break;
        const size_t start=token.span.start,end=start+token.span.length;
        bool is_dir=false;
        size_t name_length=0;
        if(token.kind==DIAMOND_TOKEN_IDENTIFIER&&
           path_constant_at(source,start,end,&is_dir,&name_length)&&name_length==token.span.length) {
            rewrite_append(&rewrite,source+copied,start-copied);
            rewrite_append_literal(&rewrite,is_dir?directory:absolute);
            copied=end;
        } else if(token.kind==DIAMOND_TOKEN_STRING&&source[start]!='\'') {
            /* A '...' string never interpolates, so it holds no path constant to rewrite. */
            size_t depth=0;
            for(size_t at=start;at<end;at++) {
                if(depth==0&&source[at]=='\\') {at++;continue;}
                if(depth==0&&source[at]=='#'&&at+1<end&&source[at+1]=='{') {depth=1;at++;continue;}
                if(depth>0) {
                    /* A string inside the interpolation: skip it as the lexer does, so a brace
                     * in it neither changes the depth nor hides the text that follows. */
                    if(source[at]=='"'||source[at]=='\'') {
                        const char quote=source[at];
                        for(at++;at<end&&source[at]!=quote;at++)if(source[at]=='\\')at++;
                    } else if(source[at]=='{')depth++;
                    else if(source[at]=='}')depth--;
                    else if(path_constant_at(source,at,end,&is_dir,&name_length)) {
                        rewrite_append(&rewrite,source+copied,at-copied);
                        rewrite_append_literal(&rewrite,is_dir?directory:absolute);
                        copied=at+name_length;
                        at+=name_length-1;
                    }
                }
            }
        }
    }
    if(rewrite.failed) {free(rewrite.text);return false;}
    if(rewrite.text==nullptr)return true;
    rewrite_append(&rewrite,source+copied,strlen(source+copied));
    if(rewrite.failed) {free(rewrite.text);return false;}
    *out=rewrite.text;
    return true;
}

/* `File.embed("schema.graphql")` becomes `File.embed("/abs/schema.graphql", "<sha256 hex>")`:
 * the path is resolved against the directory of the file the call is written in (the working
 * directory for -e and the REPL), and the digest puts the embedded file's contents into the
 * expanded source and so into the bytecode cache key. See src/embed.h. Sets loader->error and
 * returns false on a malformed call or an unreadable file. */
static bool rewrite_embeds(Loader *loader,const char *source,const char *path,char **out) {
    *out=nullptr;
    if(strstr(source,"embed")==nullptr)return true;
    char directory[DIAMOND_MAX_SOURCE_PATH];
    char absolute[DIAMOND_MAX_SOURCE_PATH];
    if(realpath(path,absolute)==nullptr) {
        if(getcwd(directory,sizeof directory)==nullptr)snprintf(directory,sizeof directory,".");
    } else {
        snprintf(directory,sizeof directory,"%s",absolute);
        char *slash=strrchr(directory,'/');
        if(slash==nullptr)snprintf(directory,sizeof directory,".");
        else if(slash==directory)directory[1]='\0';
        else *slash='\0';
    }
    PathRewrite rewrite={};
    size_t copied=0;
    DiamondLexer lexer;
    diamond_lexer_init(&lexer,source);
    DiamondTokenKind previous=DIAMOND_TOKEN_NEWLINE;
    for(;;) {
        DiamondToken token=diamond_lexer_next(&lexer);
        if(token.kind==DIAMOND_TOKEN_EOF||token.kind==DIAMOND_TOKEN_ERROR)break;
        const bool receiver=token.kind==DIAMOND_TOKEN_IDENTIFIER&&token.span.length==4&&
            memcmp(source+token.span.start,"File",4)==0&&previous!=DIAMOND_TOKEN_DOT&&
            previous!=DIAMOND_TOKEN_DOUBLE_COLON&&previous!=DIAMOND_TOKEN_AMPERSAND_DOT;
        previous=token.kind;
        if(!receiver)continue;
        DiamondToken dot=diamond_lexer_next(&lexer);
        previous=dot.kind;
        if(dot.kind!=DIAMOND_TOKEN_DOT)continue;
        DiamondToken name=diamond_lexer_next(&lexer);
        previous=name.kind;
        if(name.kind!=DIAMOND_TOKEN_IDENTIFIER||name.span.length!=5||
           memcmp(source+name.span.start,"embed",5)!=0)continue;
        const size_t line=token.span.line;
        DiamondToken open=diamond_lexer_next(&lexer);
        DiamondToken literal=diamond_lexer_next(&lexer);
        DiamondToken close=diamond_lexer_next(&lexer);
        previous=close.kind;
        const char *text=source+literal.span.start;
        const size_t text_length=literal.span.length;
        bool plain=open.kind==DIAMOND_TOKEN_LEFT_PAREN&&literal.kind==DIAMOND_TOKEN_STRING&&
            close.kind==DIAMOND_TOKEN_RIGHT_PAREN&&text_length>=3&&text[0]=='"'&&
            text[text_length-1]=='"';
        for(size_t at=1;plain&&at+1<text_length;at++)
            if(text[at]=='\\'||(text[at]=='#'&&text[at+1]=='{'))plain=false;
        if(!plain) {
            (void)snprintf(loader->error,loader->error_capacity,
                "%s:%zu: File.embed takes one plain string literal, the path of the file to "
                "embed: File.embed(\"schema.graphql\")",path,line);
            free(rewrite.text);return false;
        }
        char requested[DIAMOND_MAX_SOURCE_PATH];
        char canonical[DIAMOND_MAX_SOURCE_PATH];
        const int inner=(int)(text_length-2);
        const int written=text[1]=='/'?
            snprintf(requested,sizeof requested,"%.*s",inner,text+1):
            snprintf(requested,sizeof requested,"%s/%.*s",directory,inner,text+1);
        if(written<0||(size_t)written>=sizeof requested) {
            (void)snprintf(loader->error,loader->error_capacity,
                "%s:%zu: File.embed path is too long",path,line);
            free(rewrite.text);return false;
        }
        char reason[256];
        char digest[DIAMOND_EMBED_DIGEST_HEX+1];
        if(!diamond_embed_allowed()) {
            (void)snprintf(loader->error,loader->error_capacity,
                "%s:%zu: sandbox denies File.embed (it reads a file; allow the filesystem "
                "category to permit it)",path,line);
            free(rewrite.text);return false;
        }
        if(realpath(requested,canonical)==nullptr) {
            snprintf(reason,sizeof reason,"%s",strerror(errno));
        } else if(diamond_embed_read(canonical,nullptr,nullptr,digest,reason,sizeof reason)) {
            rewrite_append(&rewrite,source+copied,literal.span.start-copied);
            rewrite_append_literal(&rewrite,canonical);
            rewrite_append(&rewrite,", \"",3);
            rewrite_append(&rewrite,digest,DIAMOND_EMBED_DIGEST_HEX);
            rewrite_append(&rewrite,"\"",1);
            copied=literal.span.start+text_length;
            continue;
        }
        (void)snprintf(loader->error,loader->error_capacity,
            "%s:%zu: cannot embed '%s': %s",path,line,requested,reason);
        free(rewrite.text);return false;
    }
    if(rewrite.text==nullptr&&!rewrite.failed)return true;
    rewrite_append(&rewrite,source+copied,strlen(source+copied));
    if(rewrite.failed) {
        free(rewrite.text);
        (void)snprintf(loader->error,loader->error_capacity,"%s: out of memory resolving File.embed",path);
        return false;
    }
    *out=rewrite.text;
    return true;
}

static bool expand(Loader *loader,const char *path,const char *source,
                   const char *including_path,size_t including_line);

static bool expand_source(Loader *loader,const char *path,const char *source,
                          const char *including_path,size_t including_line) {
    if(same_path(loader->active,loader->active_count,path)) {
        (void)snprintf(loader->error,loader->error_capacity,
                       "circular require involving '%s' (required from %s:%zu)",
                       path,including_path!=nullptr?including_path:"<root>",
                       including_line);return false;
    }
    if(same_path(loader->loaded,loader->loaded_count,path))return true;
    if(loader->active_count==DIAMOND_MAX_REQUIRE_DEPTH) {
        (void)snprintf(loader->error,loader->error_capacity,
                       "%s: require nesting limit reached",path);
        return false;
    }
    if(loader->loaded_count==DIAMOND_MAX_LOADED_FILES) {
        (void)snprintf(loader->error,loader->error_capacity,
                       "%s: loaded-file limit reached",path);
        return false;
    }
    (void)snprintf(loader->active[loader->active_count++],DIAMOND_MAX_SOURCE_PATH,
                   "%s",path);
    (void)snprintf(loader->loaded[loader->loaded_count++],DIAMOND_MAX_SOURCE_PATH,
                   "%s",path);
    size_t offset=0,line=1,chunk=0,chunk_line=1;
    while(source[offset]!='\0') {
        const size_t line_start=offset;
        while(source[offset]!='\0'&&source[offset]!='\n')offset++;
        size_t line_end=offset;
        if(line_end>line_start&&source[line_end-1]=='\r')line_end--;
        if(source[offset]=='\n')offset++;
        size_t cursor=line_start;
        while(cursor<line_end&&(source[cursor]==' '||source[cursor]=='\t'))cursor++;
        const char keyword_cut[]="require_cut";
        const char keyword_plain[]="require";
        const bool is_cut=line_end-cursor>=sizeof keyword_cut-1&&
            memcmp(source+cursor,keyword_cut,sizeof keyword_cut-1)==0;
        const size_t keyword_length=is_cut?sizeof keyword_cut-1:sizeof keyword_plain-1;
        bool required=is_cut||
            (line_end-cursor>=sizeof keyword_plain-1&&
             memcmp(source+cursor,keyword_plain,sizeof keyword_plain-1)==0);
        const size_t keyword_end=cursor+keyword_length;
        const bool require_candidate=required &&
            (keyword_end==line_end||source[keyword_end]==' '||
             source[keyword_end]=='\t'||source[keyword_end]=='"'||source[keyword_end]=='\'');
        required=require_candidate;
        size_t quote=cursor+keyword_length;
        while(required&&quote<line_end&&(source[quote]==' '||source[quote]=='\t'))quote++;
        /* Either quote works; the path between them is taken as written. */
        required=required&&quote<line_end&&(source[quote]=='"'||source[quote]=='\'');
        size_t close=required?quote+1:quote;
        while(required&&close<line_end&&source[close]!=source[quote])close++;
        required=required&&close<line_end;
        size_t tail=close+1;
        while(required&&tail<line_end&&(source[tail]==' '||source[tail]=='\t'))tail++;
        if(required && tail<line_end && source[tail]!='#') {
            (void)snprintf(loader->error,loader->error_capacity,
                "%s:%zu: require directive cannot have trailing syntax",
                path,line);
            return false;
        }
        required=required&&(tail==line_end||source[tail]=='#');
        if(required) {
            char where[DIAMOND_MAX_SOURCE_PATH+24];
            (void)snprintf(where,sizeof where,"%s:%zu",path,line);
            if(!append_segment(loader,path,source+chunk,line_start-chunk,chunk_line,where))
                return false;
            char requested[DIAMOND_MAX_SOURCE_PATH];
            const size_t request_length=close-(quote+1);
            if(request_length+4>=sizeof requested) {
                (void)snprintf(loader->error,loader->error_capacity,
                    "%s:%zu: required path is too long",path,line);
                return false;
            }
            memcpy(requested,source+quote+1,request_length);requested[request_length]='\0';
            char canonical[DIAMOND_MAX_SOURCE_PATH];
            if(is_cut) {
                if(memchr(requested,'/',request_length)!=nullptr) {
                    (void)snprintf(loader->error,loader->error_capacity,
                        "%s:%zu: require_cut path must be a bare cut name, not '%s'",
                        path,line,requested);
                    return false;
                }
                /* Heap-allocated rather than a stack buffer: expand() recurses
                 * once per require depth (up to DIAMOND_MAX_REQUIRE_DEPTH), and
                 * a fixed-size path buffer in every frame is enough to overflow
                 * the stack at that depth. */
                char *cut_path=malloc(DIAMOND_MAX_SOURCE_PATH);
                char *sibling_base=calloc(1,DIAMOND_MAX_SOURCE_PATH);
                if(cut_path==nullptr||sibling_base==nullptr) {
                    free(cut_path);
                    free(sibling_base);
                    (void)snprintf(loader->error,loader->error_capacity,
                        "%s:%zu: out of memory resolving require_cut '%s'",
                        path,line,requested);
                    return false;
                }
                const char *entries[]={"%scuts/%.*s/lib/%.*s.d6","%scuts/%.*s/%.*s.d6",
                    "%scuts/%.*s/lib/%.*s.di","%scuts/%.*s/%.*s.di"};
                /* Nearest first. When the requiring file is itself inside an installed cut, PREFIX/cuts/NAME/..., PREFIX/cuts/
                 * holds the dependencies facet resolved for it, so a cut's tool finds them wherever it is run from. Then the
                 * entry file's project (the nearest ancestor holding a Cutfile). The working directory comes last, for -e
                 * and for a script whose project has no cuts installed (a package's tests run from a scratch project): it
                 * can add a cut neither of the others has, but never replace one, so running a tool from inside a
                 * downloaded directory cannot swap its dependencies for that directory's. */
                const char *cuts_segment=nullptr;
                if(strncmp(path,"cuts/",5)==0)cuts_segment=path;
                for(const char *at=strstr(path,"/cuts/");at!=nullptr;at=strstr(at+1,"/cuts/"))
                    cuts_segment=at+1;
                /* Only a file below cuts/NAME/, not cuts/ itself. The prefix is shorter than path, so it fits. */
                const bool inside_cut=cuts_segment!=nullptr&&strchr(cuts_segment+5,'/')!=nullptr;
                if(inside_cut)memcpy(sibling_base,path,(size_t)(cuts_segment-path));
                const char *bases[3]={nullptr};
                size_t base_count=0;
                if(inside_cut)bases[base_count++]=sibling_base;
                if(loader->project_root[0]!='\0')bases[base_count++]=loader->project_root;
                bases[base_count++]="";
                const char *base="";
                bool resolved=false;
                for(size_t which=0;which<base_count&&!resolved;which++) {
                    base=bases[which];
                    for(size_t index=0;index<sizeof entries/sizeof entries[0]&&!resolved;index++) {
                        const int written=snprintf(cut_path,DIAMOND_MAX_SOURCE_PATH,entries[index],
                            base,(int)request_length,requested,(int)request_length,requested);
                        resolved=written>0&&(size_t)written<DIAMOND_MAX_SOURCE_PATH&&
                            realpath(cut_path,canonical)!=nullptr;
                    }
                }
                free(cut_path);
                if(!resolved) {
                    const bool rooted=loader->project_root[0]!='\0';
                    /* Where it looked, nearest first: "in A, B or the working directory". */
                    (void)snprintf(loader->error,loader->error_capacity,
                        "%s:%zu: cannot require_cut '%s': no cuts/%.*s/lib/%.*s.d6 in %s%s%s%s%sthe working directory",
                        path,line,requested,
                        (int)request_length,requested,(int)request_length,requested,
                        inside_cut?sibling_base:"",inside_cut&&rooted?", ":inside_cut?" or ":"",
                        rooted?loader->project_root:"",rooted?" (run facet install there)":"",
                        rooted?" or ":"");
                    free(sibling_base);
                    return false;
                }
                const bool cut_manifest_valid=validate_cut_manifest(loader,base,requested,request_length,path,line);
                free(sibling_base);
                if(!cut_manifest_valid)return false;
                /* A comment that says the program loads this database cut, for warn_missing_cut
                 * (src/compiler_builtins.c). The cut itself has no code on d6 2.x. */
                static const char *const databases[]={"sqlite3","postgresql","mysql"};
                for(size_t index=0;index<sizeof databases/sizeof *databases;index++)
                    if(strcmp(requested,databases[index])==0&&
                       (!append(loader,"\n#require_cut ",14)||
                        !append(loader,requested,request_length))) {
                        (void)snprintf(loader->error,loader->error_capacity,
                            "%s:%zu: expanded source is too large",path,line);
                        return false;
                    }
            } else {
                const bool implicit_extension=request_length<3||
                    (strcmp(requested+request_length-3,".d6")!=0&&
                     strcmp(requested+request_length-3,".di")!=0);
                if(implicit_extension)
                    memcpy(requested+request_length,".d6",4);
                char joined[DIAMOND_MAX_SOURCE_PATH];
                const char *slash=strrchr(path,'/');
                const size_t directory=slash==nullptr?0:(size_t)(slash-path)+1;
                if(requested[0]=='/') {
                    if(strlen(requested)+1>sizeof joined) {
                        (void)snprintf(loader->error,loader->error_capacity,
                            "%s:%zu: resolved required path is too long",path,line);
                        return false;
                    }
                    strcpy(joined,requested);
                } else {
                    if(directory+strlen(requested)+1>sizeof joined) {
                        (void)snprintf(loader->error,loader->error_capacity,
                            "%s:%zu: resolved required path is too long",path,line);
                        return false;
                    }
                    memcpy(joined,path,directory);strcpy(joined+directory,requested);
                }
                bool resolved=realpath(joined,canonical)!=nullptr;
                if(!resolved&&implicit_extension&&(errno==ENOENT||errno==ENOTDIR)) {
                    const size_t joined_length=strlen(joined);
                    memcpy(joined+joined_length-3,".di",4);
                    resolved=realpath(joined,canonical)!=nullptr;
                    memcpy(joined+joined_length-3,".d6",4);
                }
                if(!resolved) {
                    (void)snprintf(loader->error,loader->error_capacity,
                        "%s:%zu: cannot require '%s': %s",path,line,joined,
                        strerror(errno));
                    return false;
                }
            }
            char *dependency=loader->override!=nullptr?
                loader->override(canonical,loader->override_data):nullptr;
            if(dependency==nullptr)dependency=read_source(canonical);
            if(dependency==nullptr) {
                (void)snprintf(loader->error,loader->error_capacity,
                    "%s:%zu: cannot read required file '%s': %s",
                    path,line,canonical,strerror(errno));
                return false;
            }
            const bool ok=expand(loader,canonical,dependency,path,line);
            free(dependency);
            if(!ok)return false;
            chunk=offset;chunk_line=line+1;
        }
        line++;
    }
    if(!append_segment(loader,path,source+chunk,offset-chunk,chunk_line,path))return false;
    loader->active_count--;return true;
}

static bool expand(Loader *loader,const char *path,const char *source,
                   const char *including_path,size_t including_line) {
    char *rewritten=nullptr;
    if(!rewrite_path_constants(source,path,&rewritten)) {
        (void)snprintf(loader->error,loader->error_capacity,
                       "%s: out of memory resolving __DIR__",path);
        return false;
    }
    char *embedded=nullptr;
    if(!rewrite_embeds(loader,rewritten!=nullptr?rewritten:source,path,&embedded)) {
        free(rewritten);
        return false;
    }
    const char *text=embedded!=nullptr?embedded:rewritten!=nullptr?rewritten:source;
    const bool ok=expand_source(loader,path,text,including_path,including_line);
    free(embedded);
    free(rewritten);
    return ok;
}

/* The directory of the nearest ancestor of `entry` (a file path) that holds a
 * Cutfile, with a trailing slash, or "" when none does or `entry` is not a
 * real file (`-e`, stdin). */
static void find_project_root(const char *entry,char *root,size_t capacity) {
    root[0]='\0';
    char directory[DIAMOND_MAX_SOURCE_PATH];
    if(entry[0]!='/'||access(entry,F_OK)!=0)return;
    const int copied=snprintf(directory,sizeof directory,"%s",entry);
    if(copied<=0||(size_t)copied>=sizeof directory)return;
    char *slash=strrchr(directory,'/');
    while(slash!=nullptr) {
        slash[1]='\0';
        char manifest[DIAMOND_MAX_SOURCE_PATH];
        const int written=snprintf(manifest,sizeof manifest,"%s" DIAMOND_CUT_MANIFEST,directory);
        if(written>0&&(size_t)written<sizeof manifest&&access(manifest,F_OK)==0) {
            (void)snprintf(root,capacity,"%s",directory);
            return;
        }
        if(slash==directory)return;
        slash[0]='\0';
        slash=strrchr(directory,'/');
    }
}

bool diamond_load_program_with_override(const char *name,const char *source,
                          DiamondSourceOverride override,void *user_data,
                          DiamondSourceBundle *bundle,char *error,
                          size_t error_capacity) {
    /* Heap-allocated, not a local -- Loader's own `loaded`/`active`
     * arrays (DIAMOND_MAX_LOADED_FILES/DIAMOND_MAX_REQUIRE_DEPTH, each
     * DIAMOND_MAX_SOURCE_PATH bytes wide) are several MiB combined, and
     * this function's own frame sits underneath every recursive
     * `expand()` call a deeply-nested require chain makes (nesting
     * itself bounded by DIAMOND_MAX_REQUIRE_DEPTH, but each level still
     * adds its own frame on top of this one) -- confirmed directly as
     * a real stack overflow (SIGSEGV) once DIAMOND_MAX_LOADED_FILES
     * grew past its original, much smaller value: a local `Loader`
     * here plus a near-max-depth require chain together exceeded a
     * normal 8MiB thread stack. `expand` already takes `Loader *`, so
     * nothing about the recursive calls themselves needed to change --
     * only where the struct itself lives. */
    Loader *loader=malloc(sizeof *loader);
    if(loader==nullptr) {
        (void)snprintf(error,error_capacity,"out of memory loading program sources");
        return false;
    }
    /* Heap-allocated for the same reason Loader itself just above is --
     * see DiamondSourceBundle's own `segments` field (src/loader.h) for
     * the exact stack-overflow history this replaced. */
    DiamondSourceSegment *segments=malloc(DIAMOND_MAX_SOURCE_SEGMENTS*sizeof *segments);
    if(segments==nullptr) {
        (void)snprintf(error,error_capacity,"out of memory loading program sources");
        free(loader);
        return false;
    }
    *bundle=(DiamondSourceBundle){.segments=segments};
    *loader=(Loader){.bundle=bundle,.error=error,
        .error_capacity=error_capacity,.override=override,.override_data=user_data};
    error[0]='\0';
    char path[DIAMOND_MAX_SOURCE_PATH];
    if(realpath(name,path)==nullptr) {
        const int written=snprintf(path,sizeof path,"%s",name);
        if(written<0||(size_t)written>=sizeof path) {
            (void)snprintf(error,error_capacity,
                           "source path is too long: '%s'",name);
            free(loader);free(segments);*bundle=(DiamondSourceBundle){};return false;
        }
    }
    find_project_root(path,loader->project_root,sizeof loader->project_root);
    if(!expand(loader,path,source,nullptr,0)) {
        if(error[0]=='\0')snprintf(error,error_capacity,"unable to expand program sources");
        free(loader->buffer);free(loader);free(segments);*bundle=(DiamondSourceBundle){};
        return false;
    }
    bundle->source=loader->buffer;free(loader);return true;
}

bool diamond_load_program(const char *name,const char *source,
                          DiamondSourceBundle *bundle,char *error,
                          size_t error_capacity) {
    return diamond_load_program_with_override(name,source,nullptr,nullptr,
        bundle,error,error_capacity);
}

void diamond_source_bundle_free(DiamondSourceBundle *bundle) {
    free(bundle->source);
    free(bundle->segments);
    *bundle=(DiamondSourceBundle){};
}
