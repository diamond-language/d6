#ifndef DIAMOND_BUILT_PROGRAM_H
#define DIAMOND_BUILT_PROGRAM_H

#include <stddef.h>
#include <stdint.h>

/* A program `d6 build` produced: its compiled image (diamond_program_write_compiled's
 * bytes) and what it answers for a lone `--version`. Two kinds of binary carry one:
 *
 * - a linked build, which a C compiler made from the AOT kit; tools/aot_runtime_main.c
 *   gets the image from the generated embed-data file;
 * - an appended build, which is a copy of `d6` itself with the image added to the end of
 *   the file. src/main.c checks diamond_appended_marked() before it parses anything, and
 *   runs diamond_appended_main() when the flag is set.
 *
 * docs/deployment.md describes both from the user's side. */
typedef struct DiamondBuiltIdentity {
    const char *name;
    const char *version;    /* "" when there is none */
    const char *d6_version; /* the d6 that built it */
} DiamondBuiltIdentity;

/* Runs the program the way the CLI runs a script. ARGV is argv[1..]. A lone
 * `--version` prints the identity instead and exits. Returns the process exit status. */
int diamond_built_program_run(const uint8_t *image, size_t image_size,
                              const DiamondBuiltIdentity *identity, int argc, char **argv);

/* True when this executable was produced by an appended build. The answer comes from a
 * flag byte compiled into the binary, so a plain `d6` checks it without any I/O. */
bool diamond_appended_marked(void);

/* main() for an appended build: reads the image from the end of this executable and
 * runs it. Fails with exit status 74 when the image is gone, for example after `strip`. */
int diamond_appended_main(int argc, char **argv);

/* Whether this platform can append to the running executable: Linux and FreeBSD. On
 * other platforms the build links instead. */
bool diamond_append_supported(void);

/* Writes OUTPUT_PATH as a copy of the running executable with the program appended, then
 * renames it into place. On failure it prints a "d6: ..." message, leaves nothing at
 * OUTPUT_PATH and returns false. */
bool diamond_append_program(const char *output_path, const uint8_t *image, size_t image_size,
                            const DiamondBuiltIdentity *identity);

#endif
