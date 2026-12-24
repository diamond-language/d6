# ffi

Call functions in C libraries from d6, without writing or compiling any C.

**Experimental.** It needs a d6 built with `make FFI=1`; release packages are
built without it, and every call there raises a `RuntimeError` saying so.
Build facet with the same flag (`make FFI=1 facet`) to install this cut.
For local development use `tools/install_local_cuts.sh your-project` in a d6
checkout. Its API may change in any release. A
wrong signature or a bad pointer crashes the process instead of raising, as
FFI does in every language. The `--sandbox` mode refuses it unless
`DIAMOND_SANDBOX_ALLOW` names `ffi`.

<!-- doc-check: skip -->
```ruby
require_cut "ffi"

libm = FFI::Library.new("libm.so.6")
cos = libm.function("cos", ["double"], returns: "double")
puts(cos.call(0.0))                  # 1.0

libc = FFI::Library.new()            # the running program, libc included
strlen = libc.function("strlen", ["string"], returns: "size_t")
puts(strlen.call("héllo"))           # 6: C counts bytes
```

`example/notify.d6` shows a desktop notification through libnotify, and
`example/gtk_counter.d6` is a native GTK 4 window, a label and a button, written
entirely in d6.

## Building d6 with FFI

FFI uses dlopen and [libffi](https://sourceware.org/libffi/), which needs its
headers (Fedora: `libffi-devel`; Debian and Ubuntu: `libffi-dev`):

```sh
make FFI=1 release                   # or any other target, with FFI=1
make FFI=1 test-ffi-package          # this cut's tests
```

## Libraries and functions

- `FFI::Library.new(path)` opens a shared library with dlopen;
  `FFI::Library.new()` is the running program and what it links.
- `library.function(name, arguments, returns: type)` declares a function:
  `arguments` lists its parameter types and `returns` its result type
  (`"void"`, the default, for none). For a variadic function such as
  `printf`, `"..."` ends the fixed parameters, and the types after it are the
  ones this declaration passes there; declare the function again for another
  set.
- `function.call(args...)` calls it.
- `library.address(name)` is a symbol's address as an `FFI::Pointer`.
- `library.close()` closes the library.

A missing library or symbol raises `RuntimeError`, an argument of the wrong
kind `TypeError`, the wrong number of arguments `ArgumentError`, and an
integer too large for its C type `RangeError`.

## Types

| Type | d6 value |
| --- | --- |
| `"void"` | results only: `nil` |
| `"bool"` | `true` or `false` |
| `"int8"`, `"int16"`, `"int32"`, `"int64"` and the `"uint"` forms | `Int`, range-checked |
| `"char"`, `"short"`, `"int"`, `"long"`, `"size_t"`, `"ssize_t"` and `"uchar"`, `"ushort"`, `"uint"`, `"ulong"` | `Int`, sized as on this platform |
| `"float"`, `"double"` | `Float` (an `Int` is accepted as an argument) |
| `"pointer"` | an `FFI::Pointer`, an `Int` address or `nil` (NULL); results are `FFI::Pointer` |
| `"string"` | a `String` or `nil`, copied into a NUL-terminated buffer for the call; results are copied out (`nil` for NULL) and never freed |

A `"uint64"` result above `Int`'s largest value raises; declare it `"int64"`
to get the same bits.

## Memory

- `FFI::Pointer.alloc(size)` returns zeroed memory that the GC frees once no
  `FFI::Pointer` into it is left. A pointer made with `+` counts, so
  `alloc(64) + 8` keeps all 64 bytes alive. Keep a Pointer referenced while
  C uses the memory.
- `free()` frees it early. With a block, `alloc` yields the pointer, frees
  the memory when the block ends and returns the block's value.
- `alloc(size, managed: false)` is plain malloc memory that only `free()`,
  or C, frees: use it for memory you hand over to C for keeps.
- `FFI::Pointer.from_string(text)` is a NUL-terminated copy, managed the
  same way (and takes `managed: false` too).
- `pointer.read(type, offset = 0)` and `pointer.write(type, value, offset = 0)`
  read and write one C value. `pointer.read_pointer(offset)` reads a pointer.
- `pointer.bytes(count)` copies bytes out as a String; without a count, up to
  the first NUL. `pointer.string()` is the NUL-terminated text there.
- `pointer.put_bytes(text, offset = 0)` copies a String's bytes in.
- `pointer + offset`, `pointer.address()`, `pointer.null?()` and
  `FFI::Pointer.null()`.
- `FFI.size_of(type)` and `FFI.align_of(type)`.
- `FFI.errno()` is `errno` right after this thread's last FFI call.
- `FFI.arch()` (`"x86_64"`, `"aarch64"`) and `FFI.os()` (`"linux"`, `"macos"`,
  `"freebsd"`) name the platform, for the choices C makes per platform.
- `FFI::Pointer.owned(pointer, release)` ties something C made to the C function at
  `release`, such as `library.address("sqlite3_close_v2")`. That function runs once no
  Pointer to it is left, on `free()`, or when the program ends.

## Reading rows

`FFI::Rows` reads a whole result set in one call, for a library whose statements work like
SQLite's: bind by position, step to each row, then ask each column for its type and value.
Its doc comment lists the functions it takes, and the `sqlite3` cut is the example to follow.

## Callbacks

`FFI::Callback` turns a d6 block into a C function pointer, for `qsort`'s
comparison, GTK's signals, or any "call me back" parameter. Pass it where a
`"pointer"` goes:

<!-- doc-check: skip -->
```ruby
qsort = libc.function("qsort", ["pointer", "size_t", "size_t", "pointer"])
compare = FFI::Callback.new(["pointer", "pointer"], returns: "int") do |a, b|
  a.read("int32") - b.read("int32")
end
qsort.call(numbers, count, 4, compare)
```

- The block gets its arguments as their types say, with `"pointer"` ones as
  `FFI::Pointer` and structs as Hashes; its result converts to `returns:`
  (`"void"` by default). A `"string"` result is refused, since nothing would
  own its memory.
- C may call it during an FFI call on the same thread: the call it was
  passed to, or any later one, such as `g_application_run`, inside which GTK
  calls its signal handlers.
- If the block raises, C gets a zero result, any further callbacks during that
  FFI call are skipped, and the exception is raised from the FFI call once C
  returns.
- Keep the `FFI::Callback` referenced while C may call it, and `free()` it
  when C no longer can. The block may `free()` its own callback during C's
  last call to it: the release waits until that call returns.

### Calls from C's own threads

A library that calls back from a thread it started can't run d6 there. Make
the callback with `any_thread: true`: such a call then waits in a queue until
the thread that made the callback runs it with `FFI.dispatch`, and C gets the
block's result as usual.

<!-- doc-check: skip -->
```ruby
on_done = FFI::Callback.new(["pointer"], any_thread: true) do |job|
  puts("finished #{job}")
end
start_work.call(on_done)
while waiting
  FFI.dispatch(0.5)                  # waits up to 0.5 s for a call, runs what came
end
```

- `FFI.dispatch(timeout = nil)` runs every queued call and returns how many
  ran. It first waits up to `timeout` seconds for one to arrive; with `nil`
  or `0` it doesn't wait.
- A raise in a queued call comes out of `FFI.dispatch`. The C thread that
  made the call gets a zero result, and the calls queued after it wait for
  the next `FFI.dispatch`.
- The C thread is blocked until its call runs. If the d6 thread is itself
  waiting on that C thread (joining it, or holding a lock it needs), neither
  moves: run `FFI.dispatch` before waiting on C.
- Called on the d6 thread outside any FFI call, a callback still only warns
  and returns zero to C, since a queued call would wait for itself.

## Structs

`FFI::Layout` describes a C struct. libffi works out its field offsets with
this platform's alignment rules:

<!-- doc-check: skip -->
```ruby
timeval = FFI::Layout.new([["tv_sec", "long"], ["tv_usec", "long"]])
gettimeofday = libc.function("gettimeofday", ["pointer", "pointer"], returns: "int")
seconds = FFI::Pointer.alloc(timeval.size()) do |tv|
  gettimeofday.call(tv, nil)
  timeval.read(tv, "tv_sec")
end
```

- A field is `[name, type]`, or `[name, type, count]` for a fixed-size array.
  A type may be another `FFI::Layout`, for a struct inside a struct.
- `layout.read(pointer, name)` reads a field: a nested struct as a Hash, an
  array as an Array. `layout.write(pointer, name, value)` takes the same
  shapes.
- `layout.string(pointer, name)` reads a `char` array as text, up to its
  first NUL.
- `layout.to_h(pointer)` reads every field. `layout.fill(pointer, hash)`
  writes the fields the Hash names and leaves the rest alone.
- A bit-field's type is `"type:width"`, such as `["mode", "uint:3"]`. The type is
  `int8` to `int64`, `short`, `int`, `long`, or their `u` forms (not `char`, whose
  signedness differs between platforms). Fields are placed as GCC and Clang place
  them, and reading or writing one masks its bits, raising `RangeError` for a value
  that doesn't fit. A 64-bit field reads and writes the whole range of its C type,
  up to 2⁶⁴ − 1 for `uint64:64`. `layout.offset(name)` of a bit-field is its storage unit's.
- `layout.size()`, `layout.align()`, `layout.offset(name)` and
  `layout.names()`.

`FFI::Union` takes the same fields and works the same way, with every field
at offset 0:

<!-- doc-check: skip -->
```ruby
number = FFI::Union.new([["i", "int64"], ["d", "double"], ["bytes", "uint8", 8]])
```

### Structs by value

A Layout is also a type. Put one in a function's or a callback's signature to
pass or return that struct by value:

<!-- doc-check: skip -->
```ruby
div_t = FFI::Layout.new([["quot", "int"], ["rem", "int"]])
div = libc.function("div", ["int", "int"], returns: div_t)
div.call(17, 5)                      # {"quot" => 3, "rem" => 2}
```

- An argument is a Hash of field values. A field the Hash leaves out is zero.
  An `FFI::Pointer` to the struct's bytes works too.
- A result comes back as a Hash.
- A callback gets struct arguments as Hashes, and returns a struct as a Hash.
- A struct with bit-fields is passed with each bit-field unit as an unsigned
  integer. A struct where that can't give C's layout (a nested struct sharing
  a bit-field's unit) raises `ArgumentError` when passed by value.
- A union passed by value goes as its largest field if all its fields are
  floating-point (on arm64, only if they are all the same floating type), and
  as integers otherwise. That matches both ABIs, except that a union mixing
  floating-point and integer fields of different sizes may not match x86-64's.

## Not yet

- Bit-fields in unions.
- CI tests it on Linux x86-64, Linux arm64 and macOS on Apple silicon. Other
  platforms are untested.
