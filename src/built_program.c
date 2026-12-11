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
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Appending needs the platform's own way to find the running executable: everything below
 * that uses these headers is compiled only on Linux and FreeBSD (also not for WebAssembly). */
#if defined(__linux__) || defined(__FreeBSD__)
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
 * flag byte after it, which it sets to 1. volatile keeps the compiler from folding the
 * flag to its initial 0. The text appears nowhere else in the source, so it should appear
 * once in the binary; diamond_append_program refuses a binary where it doesn't. It is
 * written out here rather than as a macro, since a -g3 build records macro bodies in its
 * debug information, which would put a second copy in the file. The flag is the literal's
 * terminating NUL. */
[[gnu::used]] static volatile const unsigned char appended_marker[] =
    "d6 appended-program marker 5b1e9c07a4d2f836";
enum { MARKER_TEXT_LENGTH = sizeof appended_marker - 1 };

bool diamond_appended_marked(void) {
    return appended_marker[MARKER_TEXT_LENGTH] != 0;
}

bool diamond_append_supported(void) {
#if defined(__linux__) || defined(__FreeBSD__)
    return true;
#else
    return false;
#endif
}

#if defined(__linux__) || defined(__FreeBSD__)

static constexpr unsigned char TRAILER_MAGIC[8] = {'d', '6', 'a', 'p', 'p', 'e', 'n', 'd'};
enum { TRAILER_SIZE = 40, TRAILER_FORMAT = 1 };

static void put_u64(unsigned char *out, uint64_t value) {
    for (int index = 0; index < 8; index++) out[index] = (unsigned char)(value >> (8 * index));
}

static void put_u32(unsigned char *out, uint32_t value) {
    for (int index = 0; index < 4; index++) out[index] = (unsigned char)(value >> (8 * index));
}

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

/* Reads the whole running executable into memory. */
static unsigned char *read_self_executable(size_t *size_out) {
    const int fd = open_self_executable();
    if (fd < 0) {
        fprintf(stderr, "d6: cannot open the d6 executable to copy it: %s\n", strerror(errno));
        return nullptr;
    }
    struct stat status;
    if (fstat(fd, &status) != 0 || status.st_size <= 0) {
        fprintf(stderr, "d6: cannot read the d6 executable to copy it\n");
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
        fprintf(stderr, "d6: cannot read the d6 executable to copy it\n");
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
    for (size_t index = 0; index < MARKER_TEXT_LENGTH; index++) text[index] = appended_marker[index];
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

bool diamond_append_program(const char *output_path, const uint8_t *image, size_t image_size,
                            const DiamondBuiltIdentity *identity) {
    size_t base_size = 0;
    unsigned char *base = read_self_executable(&base_size);
    if (base == nullptr) return false;
    const size_t flag = find_marker_flag(base, base_size);
    if (flag == base_size || base[flag] != 0) {
        fprintf(stderr, "d6: cannot find a unique program marker in the d6 executable; "
            "build with --link instead\n");
        free(base);
        return false;
    }
    base[flag] = 1;

    const size_t name_size = strlen(identity->name) + 1;
    const size_t version_size = strlen(identity->version) + 1;
    const size_t d6_version_size = strlen(identity->d6_version) + 1;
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
          write_all(fd, identity->d6_version, d6_version_size) &&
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

/* No appending here: d6 builds link, and the marker flag is never set in a binary for this
 * platform, so main() never calls diamond_appended_main. */
int diamond_appended_main(int argc, char **argv) {
    fprintf(stderr, "%s: appended d6 programs are not supported on this platform\n",
        argc > 0 ? argv[0] : "program");
    return 74;
}

bool diamond_append_program(const char *output_path, const uint8_t *image, size_t image_size,
                            const DiamondBuiltIdentity *identity) {
    (void)output_path;
    (void)image;
    (void)image_size;
    (void)identity;
    fprintf(stderr, "d6: appending a program to d6 is not supported on this platform\n");
    return false;
}

#endif
