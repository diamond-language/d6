/* Running a program `d6 build` produced, and appending one to a copy of `d6` (see
 * built_program.h).
 *
 * The layout of an appended build:
 *
 *     [ d6, with its marker flag set ][ image ][ name\0 version\0 d6_version\0 ][ trailer ]
 *
 * The trailer is TRAILER_SIZE bytes, little-endian:
 *
 *     u64 image_offset   u64 image_size   u64 identity_size   u32 format   u32 reserved
 *     8-byte magic
 *
 * The marker flag is set in the copy only, so a plain `d6` never reads its own file. When
 * the flag is set but the trailer is missing (`strip` drops data that follows the last ELF
 * section), the binary says so instead of starting the d6 CLI under the program's name. */
#define _DEFAULT_SOURCE
#define _XOPEN_SOURCE 700
#define __BSD_VISIBLE 1
#define _DARWIN_C_SOURCE

#include "built_program.h"

#include "compiled_prelude.h"
#include "compiler.h"
#include "value.h"
#include "vm.h"

#include <errno.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Files and mappings: everything below that uses these headers is left out of WebAssembly
 * builds (see APPEND_WRITE). */
#if !defined(__wasi__) && !defined(__EMSCRIPTEN__)
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
#if defined(__FreeBSD__)
#include <sys/types.h>
#include <sys/sysctl.h>
#endif

int diamond_built_program_run(const uint8_t *image, size_t image_size,
                              const DiamondBuiltIdentity *identity, int argc, char **argv) {
    /* `--version` as the only argument names the binary instead of running it:
     * "NAME VERSION (d6 D6_VERSION)", as recorded by `d6 build`. Any other
     * arguments, including `--version` among others, go to the program. */
    if (argc == 2 && strcmp(argv[1], "--version") == 0) {
        if (identity->version[0] != '\0') {
            printf("%s %s (d6 %s)\n", identity->name, identity->version, identity->d6_version);
        } else {
            printf("%s (d6 %s)\n", identity->name, identity->d6_version);
        }
        return fflush(stdout) == 0 ? 0 : 74;
    }
    DiamondProgram *program = calloc(1, sizeof *program);
    if (program == nullptr) {
        fprintf(stderr, "%s: out of memory\n", argv[0]);
        return 74;
    }
    diamond_program_init_fresh(program);
    if (!diamond_program_read_compiled(image, image_size, program)) {
        fprintf(stderr, "%s: internal error: corrupt embedded program\n", argv[0]);
        free(program);
        return 74;
    }

    diamond_vm_set_exit_on_threaded_failure(true);
    DiamondVm vm;
    diamond_vm_init(&vm);
    diamond_vm_configure_jit_from_env(&vm);
    diamond_vm_set_argv(&vm, argc > 1 ? argc - 1 : 0, argc > 1 ? argv + 1 : nullptr);
    const DiamondChunk chunk = diamond_program_chunk(program);
    DiamondValue result = DIAMOND_NIL;
    const DiamondVmStatus status = diamond_vm_run(&vm, &chunk, &result);
    if (status != DIAMOND_VM_OK) {
        /* Stdout's reader went away (`prog | head`): end quietly, as SIGPIPE would. */
        const bool pipe_closed = diamond_output_pipe_closed();
        if (!pipe_closed)
            fprintf(stderr, "%s: %s\n", argv[0],
                vm.error[0] != '\0' ? vm.error : diamond_vm_status_name(status));
        const int exit_status = pipe_closed ? 141 : 70;
        diamond_vm_exit_if_threads_running(exit_status);
        diamond_vm_free(&vm);
        diamond_program_free(program);
        free(program);
        return exit_status;
    }
    if (diamond_env_flag("DIAMOND_PRINT_RESULT")) {
        diamond_value_print(result);
        putchar('\n');
    }
    if (diamond_env_flag("DIAMOND_TRACE_JIT")) {
        fprintf(stderr, "jit: %zu compiled function(s), %zu bailout(s), %zu hard propagation(s)\n",
            vm.jit_compiled_functions, vm.jit_bailouts, vm.jit_hard_propagations);
    }
    diamond_vm_free(&vm);
    diamond_program_free(program);
    free(program);
    return 0;
}

/* The marker: a fixed text that `d6 build` finds in the copy of the executable, then the
 * flag byte after it, which it sets to 1, then what `d6 build --runtime` checks before it
 * appends to another d6: the image fingerprint (compiled_prelude.h), which must equal
 * this d6's for the other one to read its images, and the version, for messages and for
 * the built program's --version. volatile keeps the compiler from folding the flag to its
 * initial 0. The text appears nowhere else in the source, so it should appear once in the
 * binary; diamond_append_program refuses a binary where it doesn't. It is written out
 * here rather than as a macro, since a -g3 build records macro bodies in its debug
 * information, which would put a second copy in the file. The flag is the text's
 * terminating NUL. */
#if __has_include("version_suffix.h")
#include "version_suffix.h"
#endif
#ifndef DIAMOND_RELEASE_VERSION
#define DIAMOND_RELEASE_VERSION "unknown"
#endif
#ifndef DIAMOND_VERSION_SUFFIX
#define DIAMOND_VERSION_SUFFIX ""
#endif

typedef struct AppendedMarker {
    unsigned char text[44];
    DiamondCacheFingerprint fingerprint;
    char version[64];
} AppendedMarker;

[[gnu::used]] static volatile const AppendedMarker appended_marker = {
    .text = "d6 appended-program marker 5b1e9c07a4d2f836",
    .fingerprint = DIAMOND_CACHE_FINGERPRINT_INITIALIZER,
    .version = DIAMOND_RELEASE_VERSION DIAMOND_VERSION_SUFFIX,
};
enum { MARKER_TEXT_LENGTH = sizeof appended_marker.text - 1 };
static_assert(offsetof(AppendedMarker, fingerprint) == sizeof appended_marker.text,
              "the fingerprint follows the flag directly");

bool diamond_appended_marked(void) {
    return appended_marker.text[MARKER_TEXT_LENGTH] != 0;
}

/* Reading the running executable needs the platform's own way to find it. Writing a copy
 * of a d6 with a program appended needs only POSIX files, so a macOS d6 can append to a
 * Linux one with --runtime; WebAssembly has neither. */
#if defined(__linux__) || defined(__FreeBSD__)
#define APPEND_SELF 1
#endif
#if !defined(__wasi__) && !defined(__EMSCRIPTEN__)
#define APPEND_WRITE 1
#endif

bool diamond_append_supported(void) {
#ifdef APPEND_SELF
    return true;
#else
    return false;
#endif
}

bool diamond_append_runtime_supported(void) {
#ifdef APPEND_WRITE
    return true;
#else
    return false;
#endif
}

#ifdef APPEND_WRITE

static constexpr unsigned char TRAILER_MAGIC[8] = {'d', '6', 'a', 'p', 'p', 'e', 'n', 'd'};
enum { TRAILER_SIZE = 40, TRAILER_FORMAT = 1 };

static bool read_exactly(int fd, void *buffer, size_t size, off_t offset) {
    unsigned char *out = buffer;
    while (size > 0) {
        const ssize_t count = pread(fd, out, size, offset);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) return false;
        out += count;
        size -= (size_t)count;
        offset += count;
    }
    return true;
}

#endif

#ifdef APPEND_SELF

static uint64_t get_u64(const unsigned char *in) {
    uint64_t value = 0;
    for (int index = 7; index >= 0; index--) value = (value << 8) | in[index];
    return value;
}

static uint32_t get_u32(const unsigned char *in) {
    uint32_t value = 0;
    for (int index = 3; index >= 0; index--) value = (value << 8) | in[index];
    return value;
}

/* Opens the running executable's own file for reading, or returns -1. On Linux
 * /proc/self/exe opens the file itself, even if it was renamed after it started. */
static int open_self_executable(void) {
#if defined(__linux__)
    return open("/proc/self/exe", O_RDONLY | O_CLOEXEC);
#else
    int mib[4] = {CTL_KERN, KERN_PROC, KERN_PROC_PATHNAME, -1};
    char path[4096];
    size_t length = sizeof path;
    if (sysctl(mib, 4, path, &length, nullptr, 0) != 0) return -1;
    return open(path, O_RDONLY | O_CLOEXEC);
#endif
}

/* Splits IDENTITY_SIZE bytes into exactly three NUL-terminated strings. */
static bool split_identity(const char *bytes, size_t size, DiamondBuiltIdentity *identity) {
    const char *fields[3];
    size_t start = 0;
    for (int field = 0; field < 3; field++) {
        const char *end = start < size ? memchr(bytes + start, '\0', size - start) : nullptr;
        if (end == nullptr) return false;
        fields[field] = bytes + start;
        start = (size_t)(end - bytes) + 1;
    }
    if (start != size) return false;
    identity->name = fields[0];
    identity->version = fields[1];
    identity->d6_version = fields[2];
    return true;
}

int diamond_appended_main(int argc, char **argv) {
    const char *self = argc > 0 ? argv[0] : "program";
    const int fd = open_self_executable();
    if (fd < 0) {
        fprintf(stderr, "%s: cannot open this executable to read its program: %s\n", self,
            strerror(errno));
        return 74;
    }
    struct stat status;
    unsigned char trailer[TRAILER_SIZE];
    bool found = fstat(fd, &status) == 0 && status.st_size >= TRAILER_SIZE &&
        read_exactly(fd, trailer, TRAILER_SIZE, status.st_size - TRAILER_SIZE) &&
        memcmp(trailer + 32, TRAILER_MAGIC, sizeof TRAILER_MAGIC) == 0;
    uint64_t image_offset = 0, image_size = 0, identity_size = 0;
    if (found) {
        image_offset = get_u64(trailer);
        image_size = get_u64(trailer + 8);
        identity_size = get_u64(trailer + 16);
        const uint64_t file_size = (uint64_t)status.st_size;
        found = get_u32(trailer + 24) == TRAILER_FORMAT && image_offset > 0 &&
            image_size > 0 && image_size <= file_size && identity_size <= file_size &&
            image_offset <= file_size - TRAILER_SIZE - image_size - identity_size &&
            image_offset + image_size + identity_size + TRAILER_SIZE == file_size;
    }
    if (!found) {
        close(fd);
        fprintf(stderr, "%s: the d6 program at the end of this executable is missing or "
            "damaged (stripping the binary removes it); build it again with d6 build\n", self);
        return 74;
    }
    /* Map the file rather than copy the image: the reader touches only the pages it needs,
     * and a rebuild that renames a new binary over this one leaves the mapping intact. */
    const size_t mapped_size = (size_t)status.st_size;
    void *mapping = mmap(nullptr, mapped_size, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    if (mapping == MAP_FAILED) {
        fprintf(stderr, "%s: cannot map this executable to read its program: %s\n", self,
            strerror(errno));
        return 74;
    }
    const unsigned char *image = (const unsigned char *)mapping + image_offset;
    DiamondBuiltIdentity identity;
    if (!split_identity((const char *)image + image_size, (size_t)identity_size, &identity)) {
        munmap(mapping, mapped_size);
        fprintf(stderr, "%s: the d6 program at the end of this executable is damaged; "
            "build it again with d6 build\n", self);
        return 74;
    }
    /* The program may refer into the image while it runs, so the mapping lives until then. */
    const int exit_status = diamond_built_program_run(image, (size_t)image_size, &identity,
        argc, argv);
    munmap(mapping, mapped_size);
    return exit_status;
}

#else

/* No appending to this executable here, and so no reading from it: the marker flag is
 * never set in a d6 for this platform, so main() never calls diamond_appended_main. */
int diamond_appended_main(int argc, char **argv) {
    fprintf(stderr, "%s: appended d6 programs are not supported on this platform\n",
        argc > 0 ? argv[0] : "program");
    return 74;
}

#endif

#ifdef APPEND_WRITE

static void put_u64(unsigned char *out, uint64_t value) {
    for (int index = 0; index < 8; index++) out[index] = (unsigned char)(value >> (8 * index));
}

static void put_u32(unsigned char *out, uint32_t value) {
    for (int index = 0; index < 4; index++) out[index] = (unsigned char)(value >> (8 * index));
}

static bool write_all(int fd, const void *buffer, size_t size) {
    const unsigned char *in = buffer;
    while (size > 0) {
        const ssize_t count = write(fd, in, size);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) return false;
        in += count;
        size -= (size_t)count;
    }
    return true;
}

/* Reads all of the open file FD into memory; DESCRIPTION names it in messages. Closes FD. */
static unsigned char *read_whole_file(int fd, const char *description, size_t *size_out) {
    struct stat status;
    if (fstat(fd, &status) != 0 || !S_ISREG(status.st_mode) || status.st_size <= 0) {
        fprintf(stderr, "d6: cannot read %s: not a regular file\n", description);
        close(fd);
        return nullptr;
    }
    const size_t size = (size_t)status.st_size;
    unsigned char *bytes = malloc(size);
    if (bytes == nullptr) {
        fprintf(stderr, "d6: out of memory\n");
        close(fd);
        return nullptr;
    }
    if (!read_exactly(fd, bytes, size, 0)) {
        fprintf(stderr, "d6: cannot read %s\n", description);
        free(bytes);
        close(fd);
        return nullptr;
    }
    close(fd);
    *size_out = size;
    return bytes;
}

/* The offset of the marker's flag byte in BYTES, or SIZE when the marker text is missing
 * or occurs more than once (a second copy could be in data rather than the real marker). */
static size_t find_marker_flag(const unsigned char *bytes, size_t size) {
    unsigned char text[MARKER_TEXT_LENGTH];
    for (size_t index = 0; index < MARKER_TEXT_LENGTH; index++) {
        text[index] = appended_marker.text[index];
    }
    size_t found = size;
    size_t matches = 0;
    for (size_t index = 0; index + MARKER_TEXT_LENGTH < size; index++) {
        const unsigned char *at = memchr(bytes + index, text[0], size - MARKER_TEXT_LENGTH - index);
        if (at == nullptr) break;
        index = (size_t)(at - bytes);
        if (memcmp(at, text, MARKER_TEXT_LENGTH) == 0) {
            found = index + MARKER_TEXT_LENGTH;
            matches++;
        }
    }
    return matches == 1 ? found : size;
}

/* Checks that BYTES, read from RUNTIME_PATH, is a d6 this d6's images can be appended to:
 * a Linux or FreeBSD executable (ELF) whose marker, at FLAG, is unset and carries the same
 * fingerprint. Copies its version into VERSION. Prints why not and returns false. */
static bool check_runtime(const char *runtime_path, const unsigned char *bytes, size_t size,
                          size_t flag, char version[static sizeof appended_marker.version]) {
    static constexpr unsigned char ELF_MAGIC[4] = {0x7f, 'E', 'L', 'F'};
    if (size < sizeof ELF_MAGIC || memcmp(bytes, ELF_MAGIC, sizeof ELF_MAGIC) != 0) {
        fprintf(stderr, "d6: '%s' is not a Linux or FreeBSD executable; --runtime needs a "
            "d6 for one of those\n", runtime_path);
        return false;
    }
    if (flag == size || size - (flag - MARKER_TEXT_LENGTH) < sizeof(AppendedMarker)) {
        fprintf(stderr, "d6: '%s' is not a d6 that programs can be appended to "
            "(d6 2.3.0 or later)\n", runtime_path);
        return false;
    }
    const size_t marker_start = flag - MARKER_TEXT_LENGTH;
    if (bytes[flag] != 0) {
        fprintf(stderr, "d6: '%s' is a program built by d6 build, not d6 itself\n",
            runtime_path);
        return false;
    }
    const unsigned char *marker_version =
        bytes + marker_start + offsetof(AppendedMarker, version);
    if (memchr(marker_version, '\0', sizeof appended_marker.version) == nullptr) {
        fprintf(stderr, "d6: '%s' has a damaged d6 marker\n", runtime_path);
        return false;
    }
    memcpy(version, marker_version, sizeof appended_marker.version);
    DiamondCacheFingerprint own;
    unsigned char *own_bytes = (unsigned char *)&own;
    const volatile unsigned char *own_marker =
        (const volatile unsigned char *)&appended_marker.fingerprint;
    for (size_t index = 0; index < sizeof own; index++) own_bytes[index] = own_marker[index];
    if (memcmp(bytes + marker_start + offsetof(AppendedMarker, fingerprint), &own,
               sizeof own) != 0) {
        char own_version[sizeof appended_marker.version];
        for (size_t index = 0; index < sizeof own_version; index++) {
            own_version[index] = appended_marker.version[index];
        }
        if (strcmp(version, own_version) != 0) {
            fprintf(stderr, "d6: '%s' is d6 %s, but this is d6 %s: --runtime needs a d6 of "
                "the same version\n", runtime_path, version, own_version);
        } else {
            fprintf(stderr, "d6: '%s' was built from different sources than this d6 (both "
                "say %s), so it can't read this d6's programs\n", runtime_path, version);
        }
        return false;
    }
    return true;
}

bool diamond_append_program(const char *output_path, const char *runtime_path,
                            const uint8_t *image, size_t image_size,
                            const DiamondBuiltIdentity *identity) {
    size_t base_size = 0;
    unsigned char *base = nullptr;
    char description[4200];
    if (runtime_path != nullptr) {
        const int fd = open(runtime_path, O_RDONLY | O_CLOEXEC);
        if (fd < 0) {
            fprintf(stderr, "d6: cannot open runtime '%s': %s\n", runtime_path,
                strerror(errno));
            return false;
        }
        snprintf(description, sizeof description, "runtime '%s'", runtime_path);
        base = read_whole_file(fd, description, &base_size);
    } else {
#ifdef APPEND_SELF
        const int fd = open_self_executable();
        if (fd < 0) {
            fprintf(stderr, "d6: cannot open the d6 executable to copy it: %s\n",
                strerror(errno));
            return false;
        }
        base = read_whole_file(fd, "the d6 executable", &base_size);
#else
        fprintf(stderr, "d6: appending a program to this d6 is not supported on this "
            "platform; give another d6 with --runtime\n");
        return false;
#endif
    }
    if (base == nullptr) return false;
    const size_t flag = find_marker_flag(base, base_size);
    char runtime_version[sizeof appended_marker.version];
    if (runtime_path != nullptr) {
        if (!check_runtime(runtime_path, base, base_size, flag, runtime_version)) {
            free(base);
            return false;
        }
    } else if (flag == base_size || base[flag] != 0) {
        fprintf(stderr, "d6: cannot find a unique program marker in the d6 executable; "
            "build with --link instead\n");
        free(base);
        return false;
    }
    base[flag] = 1;

    const char *d6_version = runtime_path != nullptr ? runtime_version : identity->d6_version;
    const size_t name_size = strlen(identity->name) + 1;
    const size_t version_size = strlen(identity->version) + 1;
    const size_t d6_version_size = strlen(d6_version) + 1;
    const size_t identity_size = name_size + version_size + d6_version_size;
    unsigned char trailer[TRAILER_SIZE] = {0};
    put_u64(trailer, base_size);
    put_u64(trailer + 8, image_size);
    put_u64(trailer + 16, identity_size);
    put_u32(trailer + 24, TRAILER_FORMAT);
    memcpy(trailer + 32, TRAILER_MAGIC, sizeof TRAILER_MAGIC);

    /* Write beside OUTPUT and rename, so a failed build never leaves half a binary and a
     * running copy of the old one keeps its file. */
    const size_t temp_length = strlen(output_path) + sizeof ".d6-build-XXXXXX";
    char *temp_path = malloc(temp_length);
    if (temp_path == nullptr) {
        fprintf(stderr, "d6: out of memory\n");
        free(base);
        return false;
    }
    snprintf(temp_path, temp_length, "%s.d6-build-XXXXXX", output_path);
    const int fd = mkstemp(temp_path);
    if (fd < 0) {
        fprintf(stderr, "d6: cannot create '%s': %s\n", output_path, strerror(errno));
        free(temp_path);
        free(base);
        return false;
    }
    const mode_t mask = umask(0);
    umask(mask);
    errno = 0;
    int error = 0;
    if (!(write_all(fd, base, base_size) && write_all(fd, image, image_size) &&
          write_all(fd, identity->name, name_size) &&
          write_all(fd, identity->version, version_size) &&
          write_all(fd, d6_version, d6_version_size) &&
          write_all(fd, trailer, sizeof trailer) && fchmod(fd, 0777 & ~mask) == 0))
        error = errno != 0 ? errno : EIO;
    if (close(fd) != 0 && error == 0) error = errno;
    free(base);
    if (error == 0 && rename(temp_path, output_path) != 0) error = errno;
    if (error != 0) {
        fprintf(stderr, "d6: cannot write '%s': %s\n", output_path, strerror(error));
        unlink(temp_path);
    }
    free(temp_path);
    return error == 0;
}

#else

bool diamond_append_program(const char *output_path, const char *runtime_path,
                            const uint8_t *image, size_t image_size,
                            const DiamondBuiltIdentity *identity) {
    (void)output_path;
    (void)runtime_path;
    (void)image;
    (void)image_size;
    (void)identity;
    fprintf(stderr, "d6: appending a program to d6 is not supported on this platform\n");
    return false;
}

#endif
