# FFI (experimental)

Calls from d6 into C libraries with no C to write: the `ffi` cut on top of one opcode.
It is only in builds made with `make FFI=1`. This note records how it is built and what is
open before it could be on by default.

## Shape

- **One opcode, one private builtin.** `__diamond_ffi(kind, a, b)` compiles to
  `DIAMOND_OP_FFI dest, a, b, kind`, the same "opcode + selector byte" form as `FILE_PATH`
  and `SEMVER`. The kinds (`DiamondFfiFunction`, src/vm.h) are open, symbol, close,
  prepare, call, alloc, free, read, write, bytes, put_bytes, layout and errno. The opcode
  is appended after `INVOKE_BLOCK`, so no existing opcode number moves. The body is
  `outlined_ffi` (src/vm_outlined.c, which holds the sandbox guard) calling `ffi_helper`
  (src/vm_ffi.c), so the JIT runs it through `diamond_jit_outlined` like other outlined
  opcodes.
- **The public API is d6.** `packages/ffi/lib/ffi.d6` defines `FFI::Library`,
  `FFI::Function`, `FFI::Pointer` and `FFI::Layout` on top of the builtin, the way
  `lib/core.d6` wraps `__diamond_terminal`.
- **Calls go through libffi.** `prepare` builds an `ffi_cif` once per declared function and
  keeps it in a process-wide table (ids are 1-based Ints, valid on every thread, never
  freed). Variadic functions use `ffi_prep_cif_var`, with C's default promotions applied
  to the types after `"..."`.
- **Pointers are Ints.** A d6 Int is 64 bits, so an address fits. The cut wraps them in
  `FFI::Pointer` for reading and writing; the opcode itself only sees Ints.
- **Types are names**, converted both ways in `ffi_to_c`/`ffi_from_c`. Narrow integers are
  range-checked (`RangeError`), and `"string"` copies in and out, so C never keeps a pointer
  into d6's heap that the GC could free behind it.
- **Sandbox.** Every kind is denied under `--sandbox` unless `DIAMOND_SANDBOX_ALLOW` names
  `ffi`.
- **Opt-in.** `FFI=1` adds `-DDIAMOND_FFI` and libffi's flags; without it `ffi_helper`
  raises a `RuntimeError` naming the switch. No CI image, release package or `MINIMAL`
  build changes. CI's `test-ffi` job builds with `FFI=1` in the `window` image (which has
  libffi's headers through GLib, GTK 4 and xvfb) and runs `make test-ffi-package`
  interpreted, with the JIT and under ASan/UBSan, plus `make test-ffi-gtk`.

## Cost

A debug (`-O0`) build on the development laptop: about 400 ns for a raw
`__diamond_ffi(4, ...)` call to `labs`, 660 ns through `FFI::Function#call` interpreted and
440 ns with `DIAMOND_JIT=1`. Each call allocates its argument slots; a per-function scratch
area, or a JIT fast path for all-scalar signatures, would remove most of that if it ever
matters.

## Open before it could be on by default

1. **Callbacks on other threads or outside an FFI call.** Callbacks (`FFI::Callback`, kinds
   13 and 14) are libffi closures whose handler, `ffi_callback_entry`, runs the d6 closure
   through `call_closure_value`. They run only while an FFI call is waiting on C on the same
   thread and VM: `ffi_call_function` pushes a thread-local context (VM, chunk, depth) for
   the handler to use. The chunk comes from that waiting call, not from where the callback
   was made, because a chunk can be a per-call view on the stack (AddressSanitizer caught the
   first version keeping one). A raise is kept in the context and returned once C does,
   since it cannot unwind through C frames. Anything else (a thread C started, a library
   calling back from its own event loop with no FFI call running) prints a warning and
   returns zero to C. Supporting those would need a queue that the d6 thread drains, like
   the window helper's pipe.
2. **Structs by value** (libffi supports them with `FFI_TYPE_STRUCT` descriptions built
   from an `FFI::Layout`), arrays in structs, and unions.
3. **Memory ownership.** `alloc` memory is freed only by `free()`; there are no
   finalizers.
4. **Platforms.** Built and tested on Linux x86-64 only. The WebAssembly and static musl
   builds have no working dlopen, so they would keep it off; arm64, macOS and FreeBSD are
   untried.
5. **Default builds** would need libffi-dev in every CI image and the release packages'
   dependencies, `d6 build --link` hints, and the self-hosted compiler
   (`selfhost/parser.d6`) to know `__diamond_ffi`; the self-host survey compiles only
   `tests/cases`, so it is unaffected while FFI stays out of them.
6. **Safety story.** FFI turns any bug into a crash. Whether cuts on the registry may use it,
   and how a program shows that it does, is a policy question, not a technical one.
