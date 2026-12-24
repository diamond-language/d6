# FFI (experimental)

Calls from d6 into C libraries with no C to write: the `ffi` cut on top of one opcode.
From d6 3.0 every build has it except `MINIMAL` ones; 2.x needs `make FFI=1`. This note
records how it is built and what is still open.

## Shape

- **One opcode, one private builtin.** `__diamond_ffi(kind, a, b)` compiles to
  `DIAMOND_OP_FFI dest, a, b, kind`, the same "opcode + selector byte" form as `FILE_PATH`
  and `SEMVER`. The kinds (`DiamondFfiFunction`, src/vm.h) are open, symbol, close,
  prepare, call, alloc, free, read, write, bytes, put_bytes, layout, errno, callback,
  callback_free, callback_queued, dispatch, memory, memory_address, platform, rows_prepare, rows and own. The opcode
  is appended after `INVOKE_BLOCK`, so no existing opcode number moves. The body is
  `outlined_ffi` (src/vm_outlined.c, which holds the sandbox guard) calling `ffi_helper`
  (src/vm_ffi.c), so the JIT runs it through `diamond_jit_outlined` like other outlined
  opcodes.
- **The public API is d6.** `packages/ffi/lib/ffi.d6` defines `FFI::Library`,
  `FFI::Function`, `FFI::Pointer`, `FFI::Callback` and `FFI::Layout` on top of the builtin, the way
  `lib/core.d6` wraps `__diamond_terminal`.
- **Calls go through libffi.** `prepare` builds an `ffi_cif` once per declared function and
  keeps it in a process-wide table (ids are 1-based Ints, valid on every thread, never
  freed). Variadic functions use `ffi_prep_cif_var`, with C's default promotions applied
  to the types after `"..."`.
- **Pointers are Ints.** A d6 Int is 64 bits, so an address fits. The cut wraps them in
  `FFI::Pointer` for reading and writing; the opcode itself only sees Ints.
- **Types are names** (or struct descriptions, below), converted both ways in `ffi_to_c`/`ffi_from_c`. Narrow integers are
  range-checked (`RangeError`), and `"string"` copies in and out, so C never keeps a pointer
  into d6's heap that the GC could free behind it.
- **Sandbox.** Every kind is denied under `--sandbox` unless `DIAMOND_SANDBOX_ALLOW` names
  `ffi`.
- **On by default (3.0).** The Makefile adds `-DDIAMOND_FFI` and libffi's flags unless `NO_FFI`
  or `MINIMAL` is set; without them `ffi_helper` raises a `RuntimeError` saying so. The
  fuzzers are built without it, since a program that may read any address would crash by design.
  CI jobs are listed under Platforms below.

## Builds that can't load libraries

A static musl d6 has no working dlopen, and WebAssembly has neither dlopen nor libffi. Both have
SQLite linked in, so `FFI_BUILTIN` (implied by `STATIC`, and set by `tools/build_portable_inside.sh`
and `wasm/build.sh`) swaps libffi and dlopen for `src/ffi_builtin.h`: a table of the functions the
`sqlite3` cut uses, each with its exact C signature.

- Opening any `libsqlite3.*` finds the table. Any other library, and the program itself, raises.
- `prepare` accepts only a function of the table declared with its own signature, so a wrong
  declaration raises here instead of crashing. Callbacks raise.
- WebAssembly traps when a function is called as a type it isn't, so `sqlite3_close_v2` and
  `sqlite3_finalize`, which `FFI::Pointer.owned` calls as returning nothing, have wrappers.
- A cut that needs another SQLite function needs a line in the table, and a new shape if no
  function has its signature yet.

`make test-ffi-builtin` checks it with ordinary glibc, `make test-wasm` in the module, and
`tools/test_portable_distros.sh` in the release tarball.

## Cost

A debug (`-O0`) build on the development laptop: about 400 ns for a raw
`__diamond_ffi(4, ...)` call to `labs`, 660 ns through `FFI::Function#call` interpreted and
440 ns with `DIAMOND_JIT=1`. Each call allocates its argument slots; a per-function scratch
area, or a JIT fast path for all-scalar signatures, would remove most of that if it ever
matters.

## Callbacks

`FFI::Callback` (kinds 13 and 14) is a libffi closure whose handler, `ffi_callback_entry`,
runs the d6 closure through `call_closure_value`.

- **On the d6 thread.** A callback runs directly while an FFI call is waiting on C on the
  same thread and VM: `ffi_call_function` pushes a thread-local context (VM, chunk, depth)
  for the handler. The chunk comes from that waiting call, not from where the callback was
  made, because a chunk can be a per-call view on the stack (AddressSanitizer caught the
  first version keeping one). A raise is kept in the context and returned once C does,
  since it cannot unwind through C frames.
- **From C's own threads.** A callback made with kind 15 (`any_thread: true`) is queued
  instead of refused when another thread calls it. The calling thread puts a request (on
  its own stack: callback, argument and result pointers) on the VM's queue and blocks on a
  condition variable. Kind 16 (`FFI.dispatch(timeout)`) runs on the d6 thread: it waits up
  to the timeout for a request, then runs each queued one with the dispatch instruction's
  chunk and depth, and wakes its thread. A raise stops the dispatch there and comes out of
  it; that call's C thread gets zero. The queue is one per VM, kept for the process's life.
- **Anywhere else** (the d6 thread with no FFI call waiting, or a callback without
  `any_thread`) prints a warning and returns zero to C.

The deadlock to document, not prevent: a C thread blocked in a queued call never finishes
if the d6 thread waits on it (`pthread_join`, a lock) without dispatching first.

## Structs by value

A struct type is the Array `["struct", field types...]`, nesting allowed (16 levels),
which `ffi_type_argument` turns into an `FFI_TYPE_STRUCT` `ffi_type`. The types and their
element lists live in an arena on the function or callback they belong to. libffi lays the
struct out when the cif is prepared; `LAYOUT` returns `[size, alignment, offsets...]` from
`ffi_get_struct_offsets` (libffi 3.3 or later), so `FFI::Layout` reads offsets from libffi
instead of working them out itself. Array fields are expanded into repeated elements, the
usual libffi idiom, which gives C's layout for them.

At the opcode, a struct value is always an address: an argument is a pointer to its bytes
(libffi copies them), a result is a fresh `calloc` the caller frees, a callback argument
arrives as the address libffi gives, and a callback result is copied from the address the
block returns. The cut converts between those and Hashes.

## Managed memory

`FFI::Pointer.alloc` memory is owned by a GC object, `DIAMOND_OBJECT_FFI_MEMORY` (kinds 17
and 18): a handle holding the malloc'd block and its size. The Pointer keeps the handle in
`@owner`, and a pointer made with `+` copies it, so the block lives while any pointer into
it does. The sweep (and VM teardown) frees the block, and its size counts toward
`bytes_allocated`, so a loop of large allocations triggers collections. `free()` on the
handle frees early and leaves the handle to be swept. `managed: false` is plain malloc, for
memory C takes over.

`own` (kind 22, `FFI::Pointer.owned`) makes the same kind of handle for an address C made,
with the C function that disposes of it: `sqlite3_close_v2` for a connection. The sweep runs
that function on the VM's own thread, in no particular order between handles, so it must
tolerate that (which is what `_v2` is for).

## Rows

One FFI call costs around a microsecond through `FFI::Function#call`, and reading a five-column
row from SQLite takes about 15 calls. `FFI::Rows` (kinds 20 and 21) does the whole statement in
one: bind the parameters, step to the end, build the Hashes. It takes a table of C functions
whose signatures are fixed here (`FfiRowFunctions` in `src/vm_ffi.c`), so it calls them directly
and libffi isn't involved. The shape is SQLite's own statement API; nothing else uses it.

- The column names are read after the first step, because a step can recompile the statement
  after a schema change. Every row shares the key Strings.
- The statement is always left reset with its bindings cleared, so a cached one holds no lock.
- A C error comes back as `[code]`, for the cut to turn into its own exception.
- `Supervisor#stop` reaches a running step through `DIAMOND_BLOCKING_FFI`, which holds the
  library's interrupt function and connection. Other FFI calls can't be interrupted yet.

Measured 2026-12-24 on the development laptop, `-O3`, the `sqlite3` cut against the built-in
driver in the same binary, best of 5, five-column rows, microseconds:

| | built-in | cut |
|---|---|---|
| point read, prepared, WAL file | 3.3 | 4.2 |
| point read, one-off, WAL file | 5.5 | 4.5 |
| point read, prepared, in memory | 1.6 | 2.2 |
| 20-row range | 12.0 | 9.5 |
| one row of a full scan | 0.84 | 0.52 |
| update | 33.7 | 32.6 |
| open and close | 23 | 31 |

One-off statements win because the cut keeps them compiled; the built-in driver compiles each
time.

## Unions

`FFI::Union` is an `FFI::Layout` subclass with every offset 0. libffi has no union type, so
for passing by value it is described as a struct: its largest field when every field is
floating-point, otherwise a run of unsigned integers of the union's alignment. On arm64 the
floating case applies only when every field has the same floating type: AAPCS64 treats
`union { float f; double d; }` as a plain composite, passed in general registers, not as a
homogeneous floating-point aggregate (the C ABI check caught this on arm64 Linux and
macOS). The cut asks the core which platform it is on (kind 19, `FFI.arch`). A union mixing
floating-point and integer fields of different sizes can differ per eightbyte on x86-64; it
is passed as integers. A floating union whose largest field is not its most aligned is
refused.

## Bit-fields

libffi has no bit-field type, so `FFI::Layout` places them itself when a struct has any
(`place_with_bits`), with the rule GCC and Clang share on x86-64 and arm64: a bit-field
takes the next free bits unless that would straddle a unit of its type's size, and then
starts the next unit. Bits fill a unit from the least significant end, so reads and writes
are a shift and a mask on that unit. For passing by value, each unit goes to libffi as an
unsigned integer of its size, a unit covering earlier integer storage replaces it, an
integer field inside a unit's spare bytes goes as part of the unit, and
bytes fill the gaps. The result is checked against libffi's layout of it before use.
Units of 64-bit types work the same way; d6's Ints grow past 64 bits, so the masks need
no special case, and a `uint64:64` field reads its full range.

`test/abi_helper.c`, built by `test.sh` with the platform's compiler when there is one,
checks bit-fields, structs and unions by value against C itself, including a struct passed
to a d6 callback by C.

## Open

1. **Bit-fields in unions** are refused.
2. **Union classification.** See Unions above: a union mixing floating-point and integer
   fields of different sizes is passed as integers.
3. **Platforms.** CI runs it on Linux x86-64 (`test-ffi`, with the JIT, ASan/UBSan and a
   GTK 4 window), Linux arm64 (`test-ffi-arm64`, interpreter and ASan/UBSan) and macOS on
   Apple silicon (`test-ffi-macos` in `ffi-macos.yml`, Homebrew libffi: on pull requests that
   touch FFI, weekly and by hand, since macOS runners are scarce). The WebAssembly and static musl
   builds have no working dlopen, so they would keep it off; FreeBSD is untried.
4. **Safety story.** FFI turns any bug into a crash. Whether cuts on the registry may use it,
   and how a program shows that it does, is a policy question, not a technical one.
