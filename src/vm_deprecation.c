#include "vm_internal.h"

#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Deprecation warnings (docs/compatibility.md, "Deprecation warnings"): a use
 * of something that changes meaning in the next major release. The compiler
 * reports the ones it can see in the source (deprecate_at, src/compiler.c);
 * the VM reports the ones that depend on a value, here, once per call site.
 *
 * DIAMOND_DEPRECATIONS picks what happens: unset or "warn" prints a warning
 * on stderr, "off" (or "0") says nothing, and "error" makes each one an error,
 * which is how a test suite finds every remaining use. */

static atomic_int deprecation_mode = -1;

DiamondDeprecationMode diamond_deprecation_mode(void) {
    int mode = atomic_load_explicit(&deprecation_mode, memory_order_relaxed);
    if (mode >= 0) return (DiamondDeprecationMode)mode;
    const char *setting = getenv("DIAMOND_DEPRECATIONS");
    mode = DIAMOND_DEPRECATIONS_WARN;
    if (setting != nullptr) {
        if (strcmp(setting, "off") == 0 || strcmp(setting, "0") == 0)
            mode = DIAMOND_DEPRECATIONS_OFF;
        else if (strcmp(setting, "error") == 0)
            mode = DIAMOND_DEPRECATIONS_ERROR;
    }
    atomic_store_explicit(&deprecation_mode, mode, memory_order_relaxed);
    return (DiamondDeprecationMode)mode;
}

/* The call sites already reported, so a deprecated call in a loop warns once.
 * A site is the code of the function it is in plus the instruction offset,
 * which threads running the same program share. Past the table's size every
 * site is reported again rather than remembered. */
enum { REPORTED_SITE_SLOTS = 512 };
static struct {
    pthread_mutex_t lock;
    size_t count;
    struct { const uint8_t *code; size_t offset; } sites[REPORTED_SITE_SLOTS];
} reported = {.lock = PTHREAD_MUTEX_INITIALIZER};

static bool first_report(const uint8_t *code, size_t offset) {
    pthread_mutex_lock(&reported.lock);
    size_t slot = (((uintptr_t)code >> 4) ^ offset * 31) % REPORTED_SITE_SLOTS;
    bool first = true;
    for (size_t probe = 0; probe < REPORTED_SITE_SLOTS; probe++) {
        if (reported.sites[slot].code == nullptr) {
            if (reported.count < REPORTED_SITE_SLOTS * 3 / 4) {
                reported.sites[slot].code = code;
                reported.sites[slot].offset = offset;
                reported.count++;
            }
            break;
        }
        if (reported.sites[slot].code == code && reported.sites[slot].offset == offset) {
            first = false;
            break;
        }
        slot = (slot + 1) % REPORTED_SITE_SLOTS;
    }
    pthread_mutex_unlock(&reported.lock);
    return first;
}

/* Set by the host that loaded the program (src/run_source.c), which alone
 * knows which file each piece of the bundled source came from. Read by any
 * thread; the host clears it before freeing what `context` points to. */
static _Atomic(DiamondDeprecationLocator) deprecation_locator;
static void *_Atomic deprecation_locator_context;

void diamond_set_deprecation_locator(DiamondDeprecationLocator locator, void *context) {
    atomic_store(&deprecation_locator_context, context);
    atomic_store(&deprecation_locator, locator);
}

/* The function whose code `chunk` runs, or nullptr for the top-level program
 * (which is not in the function table). */
const DiamondFunction *diamond_chunk_function(const DiamondChunk *chunk) {
    for (size_t index = 0; index < chunk->function_count; index++)
        if (chunk->functions[index] != nullptr && chunk->functions[index]->code == chunk->code)
            return chunk->functions[index];
    return nullptr;
}

DiamondVmStatus diamond_deprecated(DiamondVm *vm, const char *message) {
    const DiamondDeprecationMode mode = diamond_deprecation_mode();
    if (mode == DIAMOND_DEPRECATIONS_OFF) return DIAMOND_VM_OK;
    const DiamondFrame *frame = vm->frames;
    while (frame != nullptr && (frame->chunk == nullptr || frame->instruction_offset == nullptr))
        frame = frame->previous;
    if (frame == nullptr) return DIAMOND_VM_OK;
    const DiamondChunk *chunk = frame->chunk;
    const size_t offset = *frame->instruction_offset;
    /* Sites in the prelude are remembered too, so the function lookup below
     * runs once per site rather than on every call. */
    if (!first_report(chunk->code, offset)) return DIAMOND_VM_OK;
    const DiamondFunction *function = diamond_chunk_function(chunk);
    if (function != nullptr && function->prelude) return DIAMOND_VM_OK;
    if (mode == DIAMOND_DEPRECATIONS_ERROR) {
        snprintf(vm->error, sizeof vm->error, "deprecated: %s", message);
        return DIAMOND_VM_PROGRAM_ERROR;
    }
    char location[DIAMOND_MAX_SOURCE_LOCATION];
    const DiamondDeprecationLocator locator = atomic_load(&deprecation_locator);
    if (locator == nullptr ||
        !locator(atomic_load(&deprecation_locator_context), chunk, offset, location, sizeof location)) {
        const bool in_bounds = offset < chunk->code_count;
        snprintf(location, sizeof location, "%s:%u:%u",
            chunk->name != nullptr ? chunk->name : "<chunk>",
            in_bounds && chunk->lines != nullptr ? chunk->lines[offset] : 0,
            in_bounds && chunk->columns != nullptr ? chunk->columns[offset] : 0);
    }
    fprintf(stderr, "%s: deprecated: %s\n", location, message);
    return DIAMOND_VM_OK;
}
