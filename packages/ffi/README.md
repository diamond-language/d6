# ffi

Call functions in C libraries from d6, without writing or compiling any C.

**Experimental.** It needs a d6 built with `make FFI=1`; release packages are
built without it, and every call there raises a `RuntimeError` saying so. A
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

- `FFI::Pointer.alloc(size)` returns zeroed memory that d6 owns until
  `free()`. With a block, it yields the pointer, frees the memory when the
  block ends and returns the block's value.
- `FFI::Pointer.from_string(text)` is a NUL-terminated copy to free later.
- `pointer.read(type, offset = 0)` and `pointer.write(type, value, offset = 0)`
  read and write one C value. `pointer.read_pointer(offset)` reads a pointer.
- `pointer.bytes(count)` copies bytes out as a String; without a count, up to
  the first NUL. `pointer.string()` is the NUL-terminated text there.
- `pointer.put_bytes(text, offset = 0)` copies a String's bytes in.
- `pointer + offset`, `pointer.address()`, `pointer.null?()` and
  `FFI::Pointer.null()`.
- `FFI.size_of(type)` and `FFI.align_of(type)`.
- `FFI.errno()` is `errno` right after this thread's last FFI call.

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
  `FFI::Pointer`; its result converts to `returns:` (`"void"` by default).
  A `"string"` result is refused, since nothing would own its memory.
- C may call it only during an FFI call on the same thread: the call it was
  passed to, or any later one, such as `g_application_run`, inside which GTK
  calls its signal handlers. Called from anywhere else, it prints a warning
  and C gets a zero result.
- If the block raises, C gets a zero result, any further callbacks during that
  FFI call are skipped, and the exception is raised from the FFI call once C
  returns.
- Keep the `FFI::Callback` referenced while C may call it, and `free()` it
  when C no longer can.

## Structs

`FFI::Layout` works out a C struct's field offsets with C's alignment rules:

<!-- doc-check: skip -->
```ruby
timeval = FFI::Layout.new([["tv_sec", "long"], ["tv_usec", "long"]])
gettimeofday = libc.function("gettimeofday", ["pointer", "pointer"], returns: "int")
seconds = FFI::Pointer.alloc(timeval.size()) do |tv|
  gettimeofday.call(tv, nil)
  timeval.read(tv, "tv_sec")
end
```

`layout.size()`, `layout.align()`, `layout.offset(name)`,
`layout.read(pointer, name)` and `layout.write(pointer, name, value)`.
Structs are passed by pointer; passing or returning one by value is not
supported yet.

## Not yet

- Callbacks on C's own threads, or while no FFI call is running on the d6
  thread (a library that keeps a callback and calls it later from its own event
  loop works only while that loop runs inside an FFI call, as GTK's does).
- Structs by value, arrays inside structs, and unions.
- Finalizers: memory from `alloc` is freed only by `free()`.
- macOS and other platforms are untested; it is built and tested on Linux
  x86-64 only.
