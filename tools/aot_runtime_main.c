/* The `main()` linked into every linked `d6 build` binary (see src/main.c's
 * "build" subcommand). Deliberately not under src/: like tools/gen_compiled_prelude.c,
 * this is a build-time-only artifact, never part of the ordinary `d6` binary itself.
 *
 * The program comes from the generated embed-data file (diamond_aot_program_data/_size,
 * following src/compiled_prelude_data.c's #embed-plus-accessor-function shape; see
 * main.c's write_embed_data_file). diamond_built_program_run (src/built_program.c) runs it,
 * the same code an appended build runs, so both kinds of binary behave alike: ARGV, the
 * `--version` identity, DIAMOND_PRINT_RESULT, DIAMOND_JIT and DIAMOND_TRACE_JIT. Like the
 * CLI, it runs on a large stack (diamond_run_on_large_stack), so built programs recurse
 * as deep as interpreted ones. */
#define _DEFAULT_SOURCE
#define _XOPEN_SOURCE 700
#define __BSD_VISIBLE 1
#define _DARWIN_C_SOURCE

#include "built_program.h"
#include "vm.h"

const uint8_t *diamond_aot_program_data(void);
size_t diamond_aot_program_size(void);
const char *diamond_aot_app_name(void);
const char *diamond_aot_app_version(void);
const char *diamond_aot_d6_version(void);

static int run_program(int argc, char **argv) {
    const DiamondBuiltIdentity identity = {
        .name = diamond_aot_app_name(),
        .version = diamond_aot_app_version(),
        .d6_version = diamond_aot_d6_version(),
    };
    return diamond_built_program_run(diamond_aot_program_data(), diamond_aot_program_size(),
        &identity, argc, argv);
}

int main(int argc, char **argv) {
    return diamond_run_on_large_stack(run_program, argc, argv);
}
