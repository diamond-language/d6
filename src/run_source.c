#define _DEFAULT_SOURCE
#define _XOPEN_SOURCE 700
#define __BSD_VISIBLE 1
#define _DARWIN_C_SOURCE

#include "run_source.h"

#include "compiled_prelude.h"
#include "compiled_prelude_data.h"
#include "compiler.h"
#include "disassemble.h"
#include "loader.h"
#include "prelude.h"
#include "value.h"
#include "vm.h"

#include "tls_crypto.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <time.h>
#include <sys/stat.h>
#include <unistd.h>
#if defined(__GLIBC__)
#include <malloc.h>
#endif

static constexpr char DIAMOND_USER_LINE_RESET[] = "\n#line 1\n";

/* Sibling-file bytecode cache (see docs/caching.md): SHA-256 of the fully
 * require-expanded bundle.source, and a ".d6c" path derived from `name`.
 * `-e` (name is always the literal string "-e" regardless of what code
 * was actually passed, per main.c's own dispatch) and any path with no
 * stable on-disk identity get no cache path at all -- diamond_run_source
 * checks for exactly this nullptr before ever trying to read or write
 * one. */
static void diamond_hash_source(const char *source, uint8_t out[32]) {
    unsigned int digest_length = 0;
    EVP_Digest(source, strlen(source), out, &digest_length, EVP_sha256(), nullptr);
}

#ifndef __wasi__
/* Creates every missing directory along `path`, each with mode 0700. */
static void make_private_directories(char *path) {
    for (char *slash = strchr(path + 1, '/'); ; slash = strchr(slash + 1, '/')) {
        if (slash != nullptr) *slash = '\0';
        if (path[0] != '\0') (void)mkdir(path, 0700);
        if (slash == nullptr) break;
        *slash = '/';
    }
}
#endif

/* The cache directory (docs/caching.md): DIAMOND_CACHE_DIR, else
 * $XDG_CACHE_HOME/d6, else $HOME/.cache/d6. Caches used to sit beside each
 * script, where anyone who could create a file in the script's directory could
 * plant bytecode that ran in place of the script. Now they live in one place
 * that only this user (or root) controls: the directory must be owned by the
 * effective user or root and not writable by group or others, or there is no
 * caching. `create` makes missing directories (mode 0700); without it, a
 * directory that does not exist yet is still returned. nullptr when there is no
 * usable directory. */
char *diamond_cache_directory(bool create) {
#ifdef __wasi__
    (void)create;
    return nullptr;
#else
    const char *configured = getenv("DIAMOND_CACHE_DIR");
    const char *xdg = getenv("XDG_CACHE_HOME");
    const char *home = getenv("HOME");
    const char *base = nullptr, *suffix = "";
    if (configured != nullptr && configured[0] != '\0') {
        base = configured;
    } else if (xdg != nullptr && xdg[0] == '/') {
        base = xdg; suffix = "/d6";
    } else if (home != nullptr && home[0] == '/') {
        base = home; suffix = "/.cache/d6";
    } else {
        return nullptr;
    }
    const size_t length = strlen(base) + strlen(suffix);
    char *directory = malloc(length + 1);
    if (directory == nullptr) return nullptr;
    (void)snprintf(directory, length + 1, "%s%s", base, suffix);
    if (create) make_private_directories(directory);
    struct stat info;
    if (stat(directory, &info) != 0) {
        /* Not made yet: still where caches will go, for `cache path`. */
        if (!create && errno == ENOENT) return directory;
        free(directory);
        return nullptr;
    }
    if (!S_ISDIR(info.st_mode) || !diamond_cache_owner_trusted(&info)) {
        free(directory);
        return nullptr;
    }
    return directory;
#endif
}

/* DIRECTORY/HASH.d6c, where HASH is the SHA-256 of the script's real path, so
 * each script has one slot however it is named on the command line. nullptr
 * for `-e` (no file), a path that does not resolve, no cache directory, or an
 * allocation failure: every caller treats that as no caching for this run. */
char *diamond_cache_path_for(const char *name, bool create) {
#ifdef __wasi__
    (void)name;
    (void)create;
    return nullptr;
#else
    if (strcmp(name, "-e") == 0) return nullptr;
    char *real = realpath(name, nullptr);
    if (real == nullptr) return nullptr;
    uint8_t digest[32];
    unsigned int digest_length = 0;
    const bool hashed = EVP_Digest(real, strlen(real), digest, &digest_length, EVP_sha256(), nullptr) == 1;
    free(real);
    if (!hashed) return nullptr;
    char *directory = diamond_cache_directory(create);
    if (directory == nullptr) return nullptr;
    const size_t length = strlen(directory) + 1 + 64 + 4;
    char *path = malloc(length + 1);
    if (path != nullptr) {
        int offset = snprintf(path, length + 1, "%s/", directory);
        for (size_t index = 0; index < sizeof digest; index++)
            offset += snprintf(path + offset, length + 1 - (size_t)offset, "%02x", digest[index]);
        memcpy(path + offset, ".d6c", 5);
    }
    free(directory);
    return path;
#endif
}

/* DIAMOND_TRACE_STARTUP=1 reports where process time actually goes,
 * following the DIAMOND_TRACE_GC pattern below (also seconds via
 * CLOCK_MONOTONIC). "load" is diamond_load_program's require expansion,
 * "compile" is lexing/parsing/codegen over the prelude+require+user
 * source combined -- diamond_compile takes one string and doesn't
 * distinguish prelude from user code internally, so this can't further
 * split prelude-only cost without a second, throwaway compile call. Kept
 * as an instrumentation flag rather than always-on output to match every
 * other DIAMOND_TRACE_* knob's opt-in stderr reporting. */
static double diamond_monotonic_seconds(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

/* Messages name files the way the user did. The loader resolves every path to its
 * real one, which the debugger, __FILE__ and the bytecode cache key need; for printing,
 * the entry file's real path goes back to `name` as typed, and a path inside the
 * working directory drops that directory. Rewrites every occurrence in `text`, since a
 * loader message can name two files, into `out` and returns it; returns `text` itself
 * when nothing changes or `out` is too small. */
static bool path_boundary(const char *text, const char *at) {
    if (at == text) return true;
    const char before = at[-1];
    return before == ' ' || before == '\'' || before == '"' || before == '(' || before == '\n';
}

static const char *display_paths(const char *name, const char *text, char *out, size_t capacity) {
#ifdef __wasi__
    (void)name;
    (void)out;
    (void)capacity;
    return text;
#else
    char real[DIAMOND_MAX_SOURCE_PATH] = "";
    if (name == nullptr || realpath(name, real) == nullptr) real[0] = '\0';
    char directory[DIAMOND_MAX_SOURCE_PATH + 1] = "";
    if (getcwd(directory, sizeof directory - 1) == nullptr || strcmp(directory, "/") == 0)
        directory[0] = '\0';
    else strcat(directory, "/");
    const size_t real_length = strlen(real), directory_length = strlen(directory);
    size_t written = 0;
    bool changed = false;
    for (const char *at = text; *at != '\0';) {
        const char *piece = at;
        size_t piece_length = 1, skip = 1;
        if (real_length > 0 && strcmp(real, name) != 0 && path_boundary(text, at) &&
            strncmp(at, real, real_length) == 0 && strchr(":' \"\n)", at[real_length]) != nullptr) {
            piece = name;
            piece_length = strlen(name);
            skip = real_length;
            changed = true;
        } else if (directory_length > 0 && path_boundary(text, at) &&
                   strncmp(at, directory, directory_length) == 0 && at[directory_length] != '\0') {
            piece_length = 0;
            skip = directory_length;
            changed = true;
        }
        if (written + piece_length >= capacity) return text;
        memcpy(out + written, piece, piece_length);
        written += piece_length;
        at += skip;
    }
    out[written] = '\0';
    return changed ? out : text;
#endif
}

static void print_load_error(const char *name, const char *error) {
    char shown[1024];
    fprintf(stderr, "d6: %s\n", display_paths(name, error, shown, sizeof shown));
}

static void print_labeled_diagnostic(const char *name, const char *source,
                                     DiamondDiagnostic diagnostic,
                                     const DiamondSourceBundle *bundle,
                                     size_t user_offset, const char *label) {
    const DiamondResolvedLocation resolved=diamond_resolve_diagnostic_location(
        name,source,diagnostic,bundle,user_offset);
    char shown[DIAMOND_MAX_SOURCE_PATH];
    const char *path = display_paths(name, resolved.path, shown, sizeof shown);
    fprintf(stderr, "%s:%zu:%zu: %s: %s\n", path, resolved.line,
            resolved.column, label, diagnostic.message);
    /* A very long line (a big literal, minified code) shows only a window
     * around the caret, marked with ... where it was cut. */
    enum { WINDOW = 160, BEFORE_CARET = 60 };
    const size_t line_length = resolved.line_end - resolved.line_start;
    const size_t caret = resolved.column > 0 ? resolved.column - 1 : 0;
    size_t start = 0, end = line_length;
    if (line_length > WINDOW) {
        start = caret > BEFORE_CARET ? caret - BEFORE_CARET : 0;
        if (start > line_length - WINDOW) start = line_length - WINDOW;
        end = start + WINDOW;
    }
    const char *lead = start > 0 ? "..." : "";
    fprintf(stderr, "%s%.*s%s\n", lead, (int)(end - start),
            source + resolved.line_start + start, end < line_length ? "..." : "");
    for (size_t column = 0; column < strlen(lead) + caret - start; column++) {
        fputc(' ', stderr);
    }
    fputs("^\n", stderr);
}

static void print_diagnostic(const char *name, const char *source,
                             DiamondDiagnostic diagnostic,
                             const DiamondSourceBundle *bundle,
                             size_t user_offset) {
    print_labeled_diagnostic(name,source,diagnostic,bundle,user_offset,"error");
}

/* The warnings a successful compile recorded, in the error format, plus a count
 * of any past the ones the program keeps. Afterwards their spans count from
 * the start of the bundle's own source rather than from `source`, which may
 * have the prelude in front: a bytecode cache written from this program
 * keeps them, and a run that reads that cache prints them against the
 * bundle alone. */
static void print_warnings(const char *name, const char *source,
                           DiamondProgram *program,
                           const DiamondSourceBundle *bundle, size_t user_offset) {
    const size_t kept = program->warning_count < DIAMOND_MAX_WARNINGS
        ? program->warning_count : DIAMOND_MAX_WARNINGS;
    const bool show_deprecations = diamond_deprecation_mode() != DIAMOND_DEPRECATIONS_OFF;
    for (size_t index = 0; index < kept; index++)
        if (show_deprecations || !program->warnings[index].deprecated)
            print_labeled_diagnostic(name,source,program->warnings[index],bundle,user_offset,
                program->warnings[index].deprecated?"deprecated":"warning");
    if (program->warning_count > kept)
        fprintf(stderr, "%s: %zu more warning(s)\n", name, program->warning_count - kept);
    for (size_t index = 0; index < kept; index++)
        if (program->warnings[index].span.start >= user_offset)
            program->warnings[index].span.start -= user_offset;
}

/* Everything shared by diamond_run_source_with_program and
 * diamond_run_source_with_template once compilation has already
 * succeeded: run `chunk`, apply every DIAMOND_*-env-var-driven
 * tracing/stress knob, print the result, and report DIAMOND_TRACE_
 * STARTUP's own summary line -- identical either way, since neither
 * the VM nor any of those knobs know or care how `chunk`'s program got
 * compiled. `owned_buffer` (freed here, may be nullptr) is
 * diamond_run_source_with_program's own concatenated prelude+user
 * text; diamond_run_source_with_template has no equivalent allocation
 * of its own to free, since diamond_compile_incremental compiles
 * `bundle`'s own source directly. `prelude_bytes`/`user_bytes` feed
 * the trace line's byte breakdown. A nonzero prelude size also locates
 * the user-source boundary for targeted dumps; template compiles pass
 * zero there and identify inherited functions by prelude_function_count. */
/* What a running program's deprecation warnings need to name the file a
 * call is in (diamond_set_deprecation_locator, src/vm.h). */
typedef struct DeprecationSource {
    const char *name;
    const char *source;
    const DiamondSourceBundle *bundle;
    size_t user_offset;
} DeprecationSource;

/* A function's file is the one its declaration falls in; its line numbers
 * are already that file's own. Top-level code is named after the entry file,
 * which is right except for top-level statements in a required file. */
static bool locate_deprecation(void *context, const DiamondChunk *chunk, size_t offset,
        char *out, size_t capacity) {
    const DeprecationSource *where = context;
    if (offset >= chunk->code_count || chunk->lines == nullptr || chunk->columns == nullptr)
        return false;
    /* The bundle's last segment is the end of the entry file, spelled as
     * every other resolved path is. */
    const char *path = where->bundle != nullptr && where->bundle->segment_count > 0 ?
        where->bundle->segments[where->bundle->segment_count - 1].path : where->name;
    const DiamondFunction *function = diamond_chunk_function(chunk);
    if (function != nullptr && where->bundle != nullptr && where->source != nullptr) {
        const size_t start = function->declaration_start;
        if (start < where->user_offset || start >= strlen(where->source)) return false;
        DiamondDiagnostic declaration = {.span = {.start = start}};
        path = diamond_resolve_diagnostic_location(where->name, where->source, declaration,
            where->bundle, where->user_offset).path;
    }
    char shown[DIAMOND_MAX_SOURCE_PATH];
    path = display_paths(where->name, path, shown, sizeof shown);
    snprintf(out, capacity, "%s:%u:%u", path, chunk->lines[offset], chunk->columns[offset]);
    return true;
}

static bool print_result_requested;

void diamond_run_source_set_print_result(bool print) {
    print_result_requested = print;
}

bool diamond_run_source_prints_result(void) {
    return print_result_requested || diamond_env_flag("DIAMOND_PRINT_RESULT");
}

static int run_compiled_chunk(const char *name, DiamondChunk chunk, DiamondBytecodeDump dump_bytecode,
        int script_argc, char *const *script_argv,
        bool trace_startup, double start_time, double loaded_time, double compiled_time,
        size_t total_bytes, size_t prelude_bytes, size_t user_bytes,
        char *owned_buffer, DiamondSourceBundle *bundle, size_t prelude_function_count,
        DiamondProgram **release_template) {
    chunk.name = name;
    if (dump_bytecode == DIAMOND_DUMP_USER) {
        const size_t source_start=prelude_bytes==0?0:
            prelude_bytes+sizeof(DIAMOND_USER_LINE_RESET)-1;
        (void)diamond_disassemble_user(stdout,name,&chunk,prelude_function_count,source_start);
    } else if (dump_bytecode) {
        (void)diamond_disassemble(stdout, name, &chunk);
    }
    /* The prelude template only serves compiling and writing the cache, and the
     * program holds its own copies of everything it took from it. */
    if (release_template != nullptr && *release_template != nullptr) {
        diamond_program_free(*release_template);
        free(*release_template);
        *release_template = nullptr;
    }
    /* DIAMOND_DUMP_ONLY: print the bytecode and stop, without running the program
     * (tools/self_host_bytecode_diff.sh compares dumps of every test program). */
    if (dump_bytecode && diamond_env_flag("DIAMOND_DUMP_ONLY")) {
        free(owned_buffer);
        diamond_source_bundle_free(bundle);
        return 0;
    }
#if defined(__GLIBC__)
    /* Compiling frees tens of megabytes (the discovery pass, scratch tables)
     * that glibc keeps mapped below live allocations; hand it back before a
     * long-running program starts. musl returns freed pages on its own. */
    malloc_trim(0);
#endif
    DeprecationSource deprecation_source = {
        .name = name,
        .source = owned_buffer != nullptr ? owned_buffer :
            bundle != nullptr ? bundle->source : nullptr,
        .bundle = bundle,
        .user_offset = prelude_bytes == 0 ? 0 : prelude_bytes + sizeof(DIAMOND_USER_LINE_RESET) - 1,
    };
    diamond_set_deprecation_locator(locate_deprecation, &deprecation_source);
    DiamondVm vm;
    diamond_vm_init(&vm);
    diamond_vm_set_argv(&vm,script_argc,script_argv);
    vm.stress_gc = diamond_env_flag("DIAMOND_STRESS_GC");
    vm.stress_minor_gc = diamond_env_flag("DIAMOND_STRESS_MINOR_GC");
    vm.quickening = diamond_env_flag("DIAMOND_QUICKEN");
    vm.count_opcodes = diamond_env_flag("DIAMOND_TRACE_OPCODES") ||
                       diamond_env_flag("DIAMOND_TRACE_TAIL_CALLS");
    /* The dispatch loop counts opcodes inside its resource-limits block. */
    if (vm.count_opcodes) atomic_store(&vm.resource_limits_active, true);
    const char *quickening_threshold = getenv("DIAMOND_QUICKEN_THRESHOLD");
    if (quickening_threshold != nullptr && quickening_threshold[0] != '\0') {
        char *end = nullptr;
        const unsigned long long parsed = strtoull(quickening_threshold, &end, 10);
        if (end != quickening_threshold && *end == '\0' && parsed > 0 &&
            parsed <= SIZE_MAX) {
            vm.quickening_threshold = (size_t)parsed;
        }
    }
    diamond_vm_configure_jit_from_env(&vm);
    const char *mono_threshold = getenv("DIAMOND_IC_MONO_THRESHOLD");
    if (mono_threshold != nullptr && mono_threshold[0] != '\0') {
        char *end = nullptr;
        const unsigned long long parsed = strtoull(mono_threshold, &end, 10);
        if (end != mono_threshold && *end == '\0' && parsed > 0 &&
            parsed <= SIZE_MAX) {
            vm.monomorphic_threshold = (size_t)parsed;
        }
    }
    DiamondValue result = DIAMOND_NIL;
    size_t repeat_count=1;
    const char *repeat_value=getenv("DIAMOND_REPEAT");
    if(repeat_value!=nullptr&&repeat_value[0]!='\0') {
        char *end=nullptr;
        const unsigned long long parsed=strtoull(repeat_value,&end,10);
        if(end!=repeat_value&&*end=='\0'&&parsed>0&&parsed<=SIZE_MAX)
            repeat_count=(size_t)parsed;
    }
    DiamondVmStatus status=DIAMOND_VM_OK;
    for(size_t iteration=0;iteration<repeat_count;iteration++) {
        if (iteration>0 && diamond_env_flag("DIAMOND_INVALIDATE_IC_EACH_RUN"))
            diamond_vm_invalidate_method_caches(&vm);
        status=diamond_vm_run(&vm,&chunk,&result);
        if (diamond_env_flag("DIAMOND_TRACE_IC_EACH_RUN"))
            fprintf(stderr,"run %zu: inline caches: %zu hits, %zu misses, rewrites: %zu\n",
                    iteration+1,vm.inline_cache_hits,vm.inline_cache_misses,
                    vm.direct_dispatch_rewrites);
        if(status!=DIAMOND_VM_OK)break;
    }
    if (status != DIAMOND_VM_OK) {
        const char *detail=diamond_vm_error(&vm);
        /* Stdout's reader went away (`d6 prog.d6 | head`): end quietly, as SIGPIPE would. */
        const bool pipe_closed=diamond_output_pipe_closed();
        if(!pipe_closed)
            fprintf(stderr, "%s: runtime error: %s\n", name,
                    detail != nullptr ? detail : diamond_vm_status_name(status));
        const int exit_status=pipe_closed?141:70;
        diamond_vm_exit_if_threads_running(exit_status);
        diamond_set_deprecation_locator(nullptr, nullptr);
        diamond_vm_free(&vm);
        free(owned_buffer);
        diamond_source_bundle_free(bundle);
        return exit_status;
    }

    if (diamond_run_source_prints_result()) {
        /* One locked line: a worker still printing as the program shuts down
         * must not split the value from its newline. */
        flockfile(stdout);
        /* Class values print their names, which only the chunk knows. */
        diamond_value_print_in(&chunk, result);
        putchar('\n');
        funlockfile(stdout);
    }
    if (diamond_env_flag("DIAMOND_TRACE_IC")) {
        fprintf(stderr,"inline caches: %zu hits, %zu misses\n",
                vm.inline_cache_hits,vm.inline_cache_misses);
    }
    if (diamond_env_flag("DIAMOND_TRACE_JIT")) {
        fprintf(stderr,"jit: %zu compiled function(s), %zu bailout(s), %zu hard propagation(s)\n",
                vm.jit_compiled_functions,vm.jit_bailouts,vm.jit_hard_propagations);
    }
    if (diamond_env_flag("DIAMOND_TRACE_IC_SITES")) {
        for (size_t index=0;index<DIAMOND_INLINE_CACHE_COUNT;index++) {
            const DiamondMethodCache *cache=&vm.method_caches[index];
            if (cache->site != nullptr)
                fprintf(stderr,"inline cache site[%zu]: %zu hits, %zu misses, %u classes\n",
                        index,cache->hits,cache->misses,cache->entry_count);
        }
    }
    if (diamond_env_flag("DIAMOND_TRACE_IC_FAST"))
        fprintf(stderr,"monomorphic dispatches: %zu\n",vm.monomorphic_dispatches);
    if (diamond_env_flag("DIAMOND_TRACE_IC_PROBES"))
        fprintf(stderr,"method cache probes: %zu\n",vm.method_cache_probes);
    if (diamond_env_flag("DIAMOND_TRACE_IC_REWRITES"))
        fprintf(stderr,"direct dispatch rewrites: %zu\n",vm.direct_dispatch_rewrites);
    if (diamond_env_flag("DIAMOND_TRACE_IC_POLICY"))
        fprintf(stderr,"dispatch policy: quicken threshold %zu, monomorphic threshold %zu\n",
                vm.quickening_threshold,vm.monomorphic_threshold);
    if (diamond_env_flag("DIAMOND_TRACE_SHAPES")) {
        fprintf(stderr,"shape transitions: %zu\n",vm.shape_transitions);
    }
    if (diamond_env_flag("DIAMOND_TRACE_OPCODES")) {
        for (size_t opcode=0;opcode<DIAMOND_OP_COUNT;opcode++)
            if (vm.opcode_counts[opcode]!=0)
                fprintf(stderr,"opcode[%zu]: %zu\n",opcode,
                        vm.opcode_counts[opcode]);
    }
    if (diamond_env_flag("DIAMOND_TRACE_TAIL_CALLS"))
        fprintf(stderr,"tail calls: %zu optimized in place\n",
                vm.opcode_counts[DIAMOND_OP_TAIL_CALL]);
    if (diamond_env_flag("DIAMOND_TRACE_QUICKEN"))
        fprintf(stderr,"quickened sites: %zu, deoptimized sites: %zu\n",
                vm.quickened_sites,vm.deoptimized_sites);
    if (diamond_env_flag("DIAMOND_TRACE_GC"))
        fprintf(stderr,"GC: %zu major (%.6fs), %zu minor (%.6fs)\n",
                vm.gc_major_collection_count,vm.gc_major_total_seconds,
                vm.gc_minor_collection_count,vm.gc_minor_total_seconds);
    if (trace_startup) {
        const double run_time=diamond_monotonic_seconds();
        fprintf(stderr,
            "startup: load %.6fs, compile %.6fs (%zu bytes: %zu prelude + "
            "%zu user), run %.6fs, total %.6fs\n",
            loaded_time-start_time,compiled_time-loaded_time,
            total_bytes,prelude_bytes,user_bytes,run_time-compiled_time,run_time-start_time);
    }
    diamond_set_deprecation_locator(nullptr, nullptr);
    diamond_vm_free(&vm);
    free(owned_buffer);
    diamond_source_bundle_free(bundle);
    return 0;
}

/* The compile+run half of diamond_run_source_with_program, split out so
 * diamond_run_source (the CLI's own auto-dispatch entry point) can load
 * `bundle` exactly once and then pick this or
 * run_source_from_bundle_template below, rather than loading it twice
 * (once to decide, once inside whichever *_with_program/_with_template
 * call it made) -- loading involves real file I/O for every required
 * package, so doing it twice would cost real startup time, not just
 * style. */
static int run_source_from_bundle_program(const char *name, DiamondSourceBundle *bundle,
        DiamondBytecodeDump dump_bytecode, DiamondProgram *program,
        int script_argc, char *const *script_argv,
        bool trace_startup, double start_time, double loaded_time,
        const char *cache_path, const uint8_t *source_hash,
        const DiamondProgram *cache_template, DiamondProgram **release_template) {
    const bool include_json=diamond_prelude_needs_json(bundle->source);
    const size_t prelude_length=diamond_prelude_length(include_json);
    const size_t source_length=strlen(bundle->source);
    const size_t reset_length=sizeof(DIAMOND_USER_LINE_RESET)-1;
    if(source_length > SIZE_MAX - prelude_length - reset_length - 1) {
        fprintf(stderr,"d6: expanded source is too large\n");
        diamond_source_bundle_free(bundle);
        return 74;
    }
    char *combined=malloc(prelude_length+reset_length+source_length+1);
    if(combined==nullptr) {
        fprintf(stderr,"d6: out of memory building expanded source\n");
        diamond_source_bundle_free(bundle);
        return 74;
    }
    size_t offset=diamond_prelude_write(combined,include_json);
    memcpy(combined+offset,DIAMOND_USER_LINE_RESET,reset_length);offset+=reset_length;
    memcpy(combined+offset,bundle->source,source_length+1);
    DiamondDiagnostic diagnostic;
    diamond_program_free(program);
    if (!diamond_compile_with_breakpoints(combined, program, &diagnostic)) {
        print_diagnostic(name,combined,diagnostic,bundle,prelude_length+reset_length);
        free(combined);
        diamond_source_bundle_free(bundle);
        return 65;
    }
    print_warnings(name,combined,program,bundle,prelude_length+reset_length);
    const double compiled_time=trace_startup ? diamond_monotonic_seconds() : 0;
    if (cache_path != nullptr) {
        /* Compiled live, but its prelude prefix is the embedded template's
         * own text, so the cache can leave those functions out too (it
         * falls back to the whole program when they differ). */
        diamond_program_write_cache_file(cache_path, source_hash, program, cache_template);
        if (diamond_env_flag("DIAMOND_TRACE_CACHE"))
            fprintf(stderr, "cache: wrote %s\n", cache_path);
    }

    /* Lets threads share these tables. If memory runs out here, each thread copies them instead. */
    (void)diamond_program_freeze_functions(program);
    return run_compiled_chunk(name, diamond_program_chunk(program), dump_bytecode,
        script_argc, script_argv, trace_startup, start_time, loaded_time, compiled_time,
        prelude_length+reset_length+source_length, prelude_length, source_length,
        combined, bundle, 0, release_template);
}

int diamond_run_source_with_program(const char *name, const char *source,
        DiamondBytecodeDump dump_bytecode, DiamondProgram *program,
        int script_argc, char *const *script_argv) {
    const bool trace_startup=diamond_env_flag("DIAMOND_TRACE_STARTUP");
    const double start_time=trace_startup ? diamond_monotonic_seconds() : 0;
    DiamondSourceBundle bundle;char load_error[768];
    if(!diamond_load_program(name,source,&bundle,load_error,sizeof load_error)) {
        print_load_error(name,load_error);return 74;
    }
    const double loaded_time=trace_startup ? diamond_monotonic_seconds() : 0;
    return run_source_from_bundle_program(name,&bundle,dump_bytecode,program,
        script_argc,script_argv,trace_startup,start_time,loaded_time,
        nullptr,nullptr,nullptr,nullptr);
}

/* Returned by run_source_from_bundle_template (never a real exit status) when
 * its compile failed and it was asked to leave the retry to the caller. */
enum { DIAMOND_TEMPLATE_COMPILE_FAILED = -1 };

/* See run_source_from_bundle_program's own comment -- the same split,
 * for diamond_run_source_with_template. */
static int run_source_from_bundle_template(const char *name, DiamondSourceBundle *bundle,
        DiamondBytecodeDump dump_bytecode, DiamondProgram *program, const DiamondProgram *template,
        int script_argc, char *const *script_argv,
        bool trace_startup, double start_time, double loaded_time,
        const char *cache_path, const uint8_t *source_hash, bool fall_back_on_failure,
        DiamondProgram **release_template) {
    const size_t source_length=strlen(bundle->source);
    DiamondDiagnostic diagnostic;
    diamond_program_free(program);
    if (!diamond_compile_incremental(bundle->source, program, template, &diagnostic)) {
        /* The caller will retry with a live prelude compile and report that
         * attempt's diagnostic, leaving `bundle` untouched. */
        if (fall_back_on_failure) return DIAMOND_TEMPLATE_COMPILE_FAILED;
        print_diagnostic(name,bundle->source,diagnostic,bundle,0);
        diamond_source_bundle_free(bundle);
        return 65;
    }
    print_warnings(name,bundle->source,program,bundle,0);
    const double compiled_time=trace_startup ? diamond_monotonic_seconds() : 0;
    if (cache_path != nullptr) {
        diamond_program_write_cache_file(cache_path, source_hash, program, template);
        if (diamond_env_flag("DIAMOND_TRACE_CACHE"))
            fprintf(stderr, "cache: wrote %s\n", cache_path);
    }

    /* Lets threads share these tables. If memory runs out here, each thread copies them instead. */
    (void)diamond_program_freeze_functions(program);
    return run_compiled_chunk(name, diamond_program_chunk(program), dump_bytecode,
        script_argc, script_argv, trace_startup, start_time, loaded_time, compiled_time,
        source_length, 0, source_length,
        nullptr, bundle, template->function_count, release_template);
}

int diamond_run_source_with_template(const char *name, const char *source,
        DiamondBytecodeDump dump_bytecode, DiamondProgram *program, const DiamondProgram *template,
        int script_argc, char *const *script_argv) {
    const bool trace_startup=diamond_env_flag("DIAMOND_TRACE_STARTUP");
    const double start_time=trace_startup ? diamond_monotonic_seconds() : 0;
    DiamondSourceBundle bundle;char load_error[768];
    if(!diamond_load_program(name,source,&bundle,load_error,sizeof load_error)) {
        print_load_error(name,load_error);return 74;
    }
    const double loaded_time=trace_startup ? diamond_monotonic_seconds() : 0;
    return run_source_from_bundle_template(name,&bundle,dump_bytecode,program,template,
        script_argc,script_argv,trace_startup,start_time,loaded_time,nullptr,nullptr,false,
        nullptr);
}

/* Builds a fresh, independently-owned DiamondProgram from the build-time
 * #embed'd compiled prelude (src/compiled_prelude_data.c) -- the
 * diamond_program_read_compiled deserialize is what replaces a live
 * lex/parse/codegen of the prelude source on every `diamond` CLI
 * invocation (see CHANGELOG.md's "Performance").
 * diamond_program_init_fresh, not diamond_program_init: `template` is
 * freshly calloc'd right here and never reused, so the ordinary
 * function's own memset would just re-zero memory calloc already
 * zeroed (see that function's own comment, src/compiler_program.c) --
 * read_compiled immediately overwrites every field that matters anyway.
 * Returns nullptr (never asserts/aborts) if the embedded blob somehow
 * fails to deserialize -- should never happen for a buffer this same
 * build's own `make` just generated, but diamond_run_source below falls
 * back to an ordinary live compile rather than trust that blindly. */
static DiamondProgram *build_embedded_prelude_template(void) {
    DiamondProgram *template=calloc(1,sizeof *template);
    if (template==nullptr) return nullptr;
    diamond_program_init_fresh(template);
    if (!diamond_program_read_compiled(diamond_compiled_prelude_data(),
            diamond_compiled_prelude_size(), template)) {
        diamond_program_free(template);
        free(template);
        return nullptr;
    }
    return template;
}

/* The ordinary entry point (used by the CLI and everything else that
 * only ever runs one program per process): allocates a fresh
 * DiamondProgram and frees it when done. Loads `bundle` exactly once,
 * then picks one of two compile strategies depending on whether the
 * require-expanded source needs JSON:
 *
 *   - the common case (no JSON) builds a template from the build-time
 *     embedded, already-compiled prelude (see
 *     build_embedded_prelude_template above) and compiles the user
 *     source alone via diamond_compile_incremental against it, skipping
 *     the prelude's own lex/parse/codegen entirely;
 *   - a program that needs JSON (diamond_prelude_needs_json), or the one
 *     where the embedded blob somehow fails to deserialize, falls back
 *     to the exact same live diamond_compile-over-prelude+source path
 *     this function always used before the embedded template existed --
 *     zero behavior change for that case, since the embedded template
 *     is always built with JSON included (tools/gen_compiled_prelude.c)
 *     and would otherwise make a name declared only by lib/core/json.d6
 *     collide with a same-named top-level class/def in a program that
 *     never even mentions JSON.
 *
 * A caller running *many* programs in one process (tests/run_cases.c,
 * the batch test runner) should call diamond_run_source_with_program or
 * diamond_run_source_with_template directly instead, with one
 * DiamondProgram/template reused across every call -- diamond_compile(_
 * incremental) always re-initializes `program` from scratch before
 * compiling, so reuse is safe, and it avoids paying this function's own
 * per-call template-deserialize cost hundreds of times over. */
int diamond_run_source(const char *name, const char *source, DiamondBytecodeDump dump_bytecode,
        int script_argc, char *const *script_argv) {
    DiamondProgram *program=calloc(1,sizeof *program);
    if(program==nullptr) {
        fprintf(stderr,"d6: out of memory allocating program\n");
        return 74;
    }
    const bool trace_startup=diamond_env_flag("DIAMOND_TRACE_STARTUP");
    const double start_time=trace_startup ? diamond_monotonic_seconds() : 0;
    DiamondSourceBundle bundle;char load_error[768];
    if(!diamond_load_program(name,source,&bundle,load_error,sizeof load_error)) {
        print_load_error(name,load_error);
        free(program);
        return 74;
    }
    const double loaded_time=trace_startup ? diamond_monotonic_seconds() : 0;

    /* A debug session always takes the ordinary live prelude+source
     * compile below, never the embedded-template fast path:
     * diamond_compile_with_breakpoints only has a no-template overload
     * (see its own doc comment, compiler.h), and a debug launch isn't
     * the startup-time-sensitive case this optimization exists for --
     * see build_embedded_prelude_template's own comment. dap/main.c's
     * own breakpoint-position resolution (setBreakpoints) assumes this
     * exact combined-buffer layout (prelude+reset+bundle source, the
     * same one run_source_from_bundle_program builds below) whenever it
     * launches a debuggee, so the two sides must keep agreeing on which
     * path runs -- forcing it here, unconditionally, is what keeps that
     * true regardless of diamond_prelude_needs_json.
     *
     * Triggered by DIAMOND_DEBUG_BREAKPOINTS *or* DIAMOND_DEBUG_FD being
     * present, not just the former: a DAP session that starts with zero
     * breakpoints selected (attach and run first, decide where to break
     * later -- a real, common workflow) still needs every statement
     * instrumented with DIAMOND_OP_BREAKPOINT_CHECK, or there would be
     * nothing for a later live `setBreakpoints` command to arm at all --
     * see DiamondVm.debug_active_lines's own comment (src/vm.h) and
     * docs/debugging.md's "live breakpoints" section. dap/main.c already
     * sets DIAMOND_DEBUG_FD unconditionally for every spawned child, so
     * this reaches every real DAP session regardless of its initial
     * breakpoint set; DIAMOND_DEBUG_BREAKPOINTS alone (no DAP client at
     * all) remains supported too, for direct manual testing. */
    const bool debug_mode = getenv("DIAMOND_DEBUG_BREAKPOINTS")!=nullptr ||
        getenv("DIAMOND_DEBUG_BREAKPOINT_OFFSETS")!=nullptr ||
        getenv("DIAMOND_DEBUG_FD")!=nullptr;

    /* Bytecode cache (docs/caching.md): only for this auto-dispatch entry
     * point, never diamond_run_source_with_program/_with_template (those
     * two are for a caller -- tests/run_cases.c -- running many programs
     * against one already-loaded template in one process, where a
     * per-run disk cache buys nothing and risks masking the very
     * regressions that harness exists to catch). Skipped entirely for
     * `-e` (diamond_cache_path_for's own nullptr return), a debug
     * session (must not interfere with dap/main.c's own combined-buffer
     * assumptions, same reason the embedded-template fast path above is
     * already skipped for one), and whenever DIAMOND_NO_CACHE is on. */
    /* A targeted dump needs the compile path's prelude boundary. Recompile
     * instead of guessing whether a cached program came from a template. */
    char *cache_path = (dump_bytecode != DIAMOND_DUMP_USER &&
        !debug_mode && !diamond_env_flag("DIAMOND_NO_CACHE")) ?
        diamond_cache_path_for(name, true) : nullptr;
    uint8_t source_hash[32];
    bool used_cache = false;
    /* The embedded prelude, built once: a cache file leaves the prelude's own
     * functions out and rebuilds them from this, and a cache miss compiles
     * against it. */
    DiamondProgram *template=nullptr;
    if (!debug_mode)
        template=build_embedded_prelude_template();
    /* A program that mentions JSON is compiled against the same embedded
     * prelude (which already includes JSON) and only falls back to a live
     * prelude+source compile if that fails -- the rare program that
     * declares a name of its own that collides with JSON's. */
    const bool mentions_json=diamond_prelude_needs_json(bundle.source);
    if (cache_path != nullptr) {
        diamond_hash_source(bundle.source, source_hash);
        used_cache = diamond_program_read_cache_file(cache_path, source_hash, program, template);
        if (diamond_env_flag("DIAMOND_TRACE_CACHE"))
            fprintf(stderr, "cache: %s %s\n", used_cache ? "hit" : "miss", cache_path);
    }

    int status;
    /* A cached program's compile warnings print again, as a fresh compile's
     * would. With DIAMOND_DEPRECATIONS=error a deprecated use is a compile
     * error, so compile it again to report one. */
    if (used_cache && diamond_deprecation_mode() == DIAMOND_DEPRECATIONS_ERROR) {
        const size_t kept = program->warning_count < DIAMOND_MAX_WARNINGS
            ? program->warning_count : DIAMOND_MAX_WARNINGS;
        for (size_t index = 0; index < kept; index++)
            if (program->warnings[index].deprecated) used_cache = false;
        /* Warnings past the kept ones are only counted, so any could be one. */
        if (program->warning_count > kept) used_cache = false;
    }
    if (used_cache) {
        print_warnings(name, bundle.source, program, &bundle, 0);
        const double compiled_time=trace_startup ? diamond_monotonic_seconds() : 0;
        const size_t user_bytes=strlen(bundle.source);
        status=run_compiled_chunk(name, diamond_program_chunk(program), dump_bytecode,
            script_argc, script_argv, trace_startup, start_time, loaded_time, compiled_time,
            user_bytes, 0, user_bytes, nullptr, &bundle, 0, &template);
    } else {
        status=DIAMOND_TEMPLATE_COMPILE_FAILED;
        if (template != nullptr)
            status=run_source_from_bundle_template(name,&bundle,dump_bytecode,program,template,
                script_argc,script_argv,trace_startup,start_time,loaded_time,
                cache_path,source_hash,mentions_json,&template);
        if (status==DIAMOND_TEMPLATE_COMPILE_FAILED)
            status=run_source_from_bundle_program(name,&bundle,dump_bytecode,program,
                script_argc,script_argv,trace_startup,start_time,loaded_time,
                cache_path,source_hash,template,&template);
    }
    if (template != nullptr) {
        diamond_program_free(template);
        free(template);
    }
    free(cache_path);
    diamond_program_free(program);
    free(program);
    return status;
}

/* Compiles `source` the same way diamond_run_source's own auto-dispatch
 * does (the embedded-prelude-template fast path when the require-
 * expanded source doesn't need JSON, the ordinary live prelude+source
 * compile otherwise) -- for a caller (diamond build, src/main.c) that
 * wants the finished DiamondProgram itself, not a running result. A
 * deliberately separate function rather than a refactor of
 * diamond_run_source into a shared "compile" half: that function's own
 * run_compiled_chunk call needs `combined`/`bundle`/the prelude-vs-user
 * byte breakdown for DIAMOND_TRACE_STARTUP's own reporting, none of
 * which a caller that never runs anything needs -- reusing the same
 * underlying helpers (diamond_load_program, build_embedded_prelude_
 * template, diamond_prelude_needs_json/length/write, diamond_compile(_
 * incremental)) keeps the two paths behaviorally identical without
 * risking diamond_run_source's own already-proven shape. Prints its own
 * diagnostic on a load/compile failure (print_diagnostic, the same
 * function run_source_from_bundle_program/_template already call
 * internally) and returns false -- the caller doesn't need its own
 * diagnostic-formatting path at all. No debug-breakpoint support (see
 * diamond_compile_with_breakpoints): a standalone AOT binary has no
 * DAP client to pause for. */
/* Compiles `bundle` the way diamond_run_source does: against the embedded
 * prelude `template` when there is one, and only a program that mentions JSON
 * and fails that falls back to a live prelude+source compile (the rare one
 * declaring names that collide with JSON's). Prints the diagnostic of the
 * attempt that decided the outcome; the caller still owns `bundle`. */
static bool compile_bundle_for_run(const char *name, const DiamondSourceBundle *bundle,
        DiamondProgram *program, const DiamondProgram *template) {
    const bool mentions_json=diamond_prelude_needs_json(bundle->source);
    DiamondDiagnostic diagnostic;
    if(template!=nullptr) {
        diamond_program_free(program);
        if(diamond_compile_incremental(bundle->source,program,template,&diagnostic)) {
            print_warnings(name,bundle->source,program,bundle,0);
            return true;
        }
        if(!mentions_json) {
            print_diagnostic(name,bundle->source,diagnostic,bundle,0);
            return false;
        }
    }
    const size_t prelude_length=diamond_prelude_length(mentions_json);
    const size_t source_length=strlen(bundle->source);
    const size_t reset_length=sizeof(DIAMOND_USER_LINE_RESET)-1;
    char *combined=malloc(prelude_length+reset_length+source_length+1);
    if(combined==nullptr) {
        fprintf(stderr,"d6: out of memory building expanded source\n");
        return false;
    }
    size_t offset=diamond_prelude_write(combined,mentions_json);
    memcpy(combined+offset,DIAMOND_USER_LINE_RESET,reset_length);offset+=reset_length;
    memcpy(combined+offset,bundle->source,source_length+1);
    diamond_program_free(program);
    const bool ok=diamond_compile(combined,program,&diagnostic);
    if(ok)print_warnings(name,combined,program,bundle,prelude_length+reset_length);
    else print_diagnostic(name,combined,diagnostic,bundle,prelude_length+reset_length);
    free(combined);
    return ok;
}

bool diamond_compile_source(const char *name, const char *source, DiamondProgram *program) {
    DiamondSourceBundle bundle;char load_error[768];
    if(!diamond_load_program(name,source,&bundle,load_error,sizeof load_error)) {
        print_load_error(name,load_error);
        return false;
    }
    DiamondProgram *template=build_embedded_prelude_template();
    const bool ok=compile_bundle_for_run(name,&bundle,program,template);
    if(template!=nullptr) {
        diamond_program_free(template);
        free(template);
    }
    diamond_source_bundle_free(&bundle);
    return ok;
}

int diamond_warm_cache(const char *name, const char *source) {
    char *cache_path=diamond_cache_path_for(name,true);
    if(cache_path==nullptr) {
        fprintf(stderr,"d6: cannot cache '%s': no cache directory owned by you or root that only its owner can write (see DIAMOND_CACHE_DIR in docs/caching.md)\n",name);
        return 73;
    }
    DiamondSourceBundle bundle;char load_error[768];
    if(!diamond_load_program(name,source,&bundle,load_error,sizeof load_error)) {
        print_load_error(name,load_error);
        free(cache_path);
        return 74;
    }
    DiamondProgram *program=calloc(1,sizeof *program);
    DiamondProgram *template=build_embedded_prelude_template();
    if(program==nullptr||template==nullptr) {
        fprintf(stderr,"d6: out of memory\n");
        free(program);
        if(template!=nullptr) {diamond_program_free(template);free(template);}
        diamond_source_bundle_free(&bundle);
        free(cache_path);
        return 74;
    }
    uint8_t source_hash[32];
    diamond_hash_source(bundle.source,source_hash);
    int status=0;
    if(diamond_program_read_cache_file(cache_path,source_hash,program,template)) {
        printf("up to date %s\n",cache_path);
    } else if(!compile_bundle_for_run(name,&bundle,program,template)) {
        status=65;
    } else {
        diamond_program_write_cache_file(cache_path,source_hash,program,template);
        /* The write is best effort; confirm it landed instead of reporting
         * success for a read-only directory. */
        DiamondProgram *check=calloc(1,sizeof *check);
        const bool written=check!=nullptr&&
            diamond_program_read_cache_file(cache_path,source_hash,check,template);
        if(check!=nullptr) {diamond_program_free(check);free(check);}
        if(written) {
            printf("cached %s\n",cache_path);
        } else {
            fprintf(stderr,"d6: cannot write %s\n",cache_path);
            status=73;
        }
    }
    diamond_program_free(program);
    free(program);
    diamond_program_free(template);
    free(template);
    diamond_source_bundle_free(&bundle);
    free(cache_path);
    return status;
}
