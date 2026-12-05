# Compatibility

d6 numbers its releases major.minor.patch:

- **Patch releases** (1.4.1, 1.4.2, ...) contain only bug fixes and performance
  improvements. Nothing in a patch release breaks a working program.
- **Minor releases** (1.5, 1.6, ...) add features, and occasionally make a
  breaking change when that fixes a real problem. Each one is marked
  **Breaking** in the
  [changelog](https://github.com/diamond-language/d6/blob/main/CHANGELOG.md)
  and the release notes, with what to change.

Pin the version you build with, as a mise version or a package, and upgrade
when you're ready. Until 1.4.0, minor releases made no breaking changes; the
first was 1.4.0's [character Strings](release-1.4.0.md#breaking-strings-count-characters).

## Language and standard library

Apart from the changes marked **Breaking**, source that compiles and runs on one
release compiles and runs, with the same results, on later releases. Later
releases may add syntax, core methods, classes, modules, cuts and command-line
options.

These are not covered:

- **Bugs.** A fix may change behavior that contradicted this documentation, or
  that crashed, hung or corrupted data.
- **Security fixes,** which may tighten what the sandbox, TLS, the HTTP parser or
  the package installer accept.
- **Names added to the standard library.** A new core class, module, function or
  method can share a name with one an application defines, and the application
  may need a small refactor, usually renaming its own definition.
- **Message text.** Exception classes and the conditions that raise them are
  stable. The wording of error messages, warnings, backtraces and `inspect` output is
  not.
- **Performance and memory use,** which may change in either direction.
- **Interfaces marked experimental,** below.

## Compiled programs

The bytecode cache and the programs `d6 build` produces belong to the exact
build of `d6` that made them; see [caching](caching.md). Another build
treats a cache file as a miss and recompiles the source, so upgrading needs no
action. A standalone executable keeps running as built. To move it to a new
release, run `d6 build` again with that release.

There is no bytecode format to target. Distribute source or executables, not
cache files.

## Projects and packages

Every `facet` reads `Cutfile`, `Cutfile.dev` and `Cutfile.lock` files
written by earlier releases, and installs from them the same versions they
lock. Later releases may add manifest keys. A project that uses a new key needs
a `facet` that knows it, and older releases reject it rather than ignoring it.

Published cut releases are immutable; see the [cut contract](cut-contract.md).
A cut that a breaking change affects can name the d6 versions it works with
(`"d6": ">=1.4.0"` in its Cutfile). facet and the registry then give an older
d6 the cut's last release that works for it, so a project that hasn't upgraded
keeps installing.

## Experimental interfaces

These may change in any release:

- **The C embedding API.** The headers under `src/`, `ProgramBuilder` and the
  VM's native entry points are the implementation, not a library interface.
  No release installs a header or a shared library to embed.
- **Tuning and diagnostic variables,** such as `DIAMOND_JIT_THRESHOLD`,
  `DIAMOND_STRESS_GC` and the `DIAMOND_TRACE_*` family. The one exception is
  `DIAMOND_JIT=1`, which turns the JIT on: that variable is stable.
- **The self-hosted compiler** under `selfhost/`. It is a test oracle for the
  native compiler, not a supported frontend.
- **The debugger and language server protocols** beyond what their editors use:
  [debugging](debugging.md) and [lsp](lsp.md) describe the supported clients.

## Platforms

Supported platforms are listed in [portability](portability.md). A release
may add platforms. It drops one only when its toolchain or vendor support ends,
and the changelog announces the change a release ahead.

## Planned for 2.0

These changes are decided but wait for 2.0, because they would change what a
working program does without an error. Each has a form that means the same in
1.x and 2.0; use it now and the upgrade needs no edits.

- **`HMAC.verify` positional order** becomes `(key, data, signature)`, matching
  `HMAC.sha256(key, data)`; 1.x takes `(data, key, signature)`. A call with the
  old order returns `false` in 2.0 rather than raising, so verification quietly
  fails. Write `HMAC.verify(key: k, data: d, signature: s)`, available since 1.9.
- **`File.delete` and `Dir.delete_tree` return the path**, like every other
  File and Dir call that changes the file system (`Dir.delete`, `Dir.mkdir`,
  `Dir.mkdir_p`, `File.chmod`, `File.copy`, `File.rename`, `File.touch`,
  `File.sync`), and `nil` when nothing was at the path; in 1.x they return
  `true` and `false`. Truthiness is unchanged, so `if File.delete(path)` means
  the same in both. Code that compares the result with `true` or `false`, or
  calls a method on it, changes.
- **`x.class()` returns the class** instead of its name as a String, now that
  classes are values (1.9). Through 1.x a class equals its own name, so
  `x.class() == Author` works in both, but code that treats the result as a
  String (`x.class().downcase()`, interpolating it into a key, a Hash keyed by
  it) changes. Write `x.class().to_s()` where you need the name: String#to_s
  gives it now, and Class#to_s gives it in 2.0.
- **`Int#chr` and `chr(code)` take a code point**, the inverse of `String#ord`:
  `233.chr()` becomes `"é"`, two bytes. In 1.x they build a one-byte String
  from `0..255`, so a code from 128 up gives a different String in 2.0. Write
  `[code].pack("C")` for a byte and `[code].pack("U")` for a character; both
  mean the same in 1.x and 2.0.
- **`Hash#select` with a one-parameter block returns a Hash**, as it does with
  a two-parameter block and as `reject` always does. In 1.x
  `h.select() do |v| ... end` returns an Array of the chosen values. Write
  `h.values().select() do |v| ... end` for the Array, or a two-parameter block
  for the Hash.

### Deprecation warnings

Since 1.9.1, d6 warns about uses that change meaning in 2.0. A warning goes to
stderr and names the file, line and column, like a compile warning:

```
app.d6:12:9: deprecated: HMAC.verify(data, key, signature) becomes HMAC.verify(key, data, signature) in 2.0, and the old order then returns false. Write HMAC.verify(key: k, data: d, signature: s)
```

The compiler reports what it can see in the source. These print when the
program is compiled, and again when it runs from its bytecode cache:

- `HMAC.verify` with positional arguments.
- A method other than `to_s` called directly on `x.class()`, and `x.class()`
  compared with a String literal. Other uses of the String that `class()`
  returns, such as a Hash key, are not reported.
- `File.delete(path)` or `Dir.delete_tree(path)` compared with `true` or
  `false`, or with a method called on the result. A result stored in a variable
  is not followed.

The rest depend on a value, so they are reported while the program runs, once
per call site:

- `chr(code)` and `code.chr()` with a code from 128 up.
- `Hash#select` and `Hash#filter` with a block that does not take
  `|key, value|`.

Code in the core library is never reported, and neither is the spelling each
item above recommends, so `[200].pack("C")` is quiet even though it builds the
byte with `chr`. Code in cuts is reported like your own, with the cut's path.
The File and Directory return values above are not reported until 2.0 decides
what they return.

`DIAMOND_DEPRECATIONS` controls the warnings:

| Value | Effect |
|---|---|
| unset or `warn` | print each warning |
| `off` or `0` | print nothing |
| `error` | the first one is an error: a compile error for a use the compiler sees, a `RuntimeError` for one found while running |

Run your tests with `DIAMOND_DEPRECATIONS=error` to find every use the tests
reach. A program that runs from a cache still fails then, even if the cache was
written with the warnings off.
