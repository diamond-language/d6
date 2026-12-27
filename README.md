# d6

[![Version](https://img.shields.io/github/v/tag/diamond-language/d6?label=version&color=blue)](https://github.com/diamond-language/d6/tags)
[![Build status](https://github.com/diamond-language/d6/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/diamond-language/d6/actions/workflows/ci.yml)

d6 is an object-oriented language with blocks, mixins and types you can add where you want
them checked. It compiles to bytecode for a small VM written in C23, with an optional x86-64
JIT, and `d6 build` turns a program into one executable. Try it in your browser at
[rolld6.codes](https://rolld6.codes). It used to be called Diamond.

The latest release is [2.6.1](docs/release-2.6.1.md). `main` is on its way to
[3.0](https://github.com/diamond-language/d6/blob/main/docs/release-3.0.0.md), which moves the database drivers into cuts and lets every build
call C libraries. The [changelog](CHANGELOG.md) has the rest.

```ruby
class Counter
  include Comparable

  def initialize(value: Int)
    @value = value
  end

  def <=>(other: Counter) = @value <=> other.value()
  def value() = @value
end

values = [Counter.new(3), Counter.new(1), Counter.new(2)]
sorted = values.sort_by() do |counter| counter.value() end
sorted.map() do |counter| counter.value() end   # => [1, 2, 3]
```

## Familiar syntax

Blocks, `end`-delimited bodies, classes/modules/mixins, `rescue`/`ensure`,
Enumerable-style methods, string interpolation, and symbols will look
familiar if you have written scripting languages. The language is its own: it
is not a compatibility project for any other, and its standard library and
package ecosystem are its own.

## Where it actually differs

- **Every call needs parentheses.** `puts("x")`, not `puts "x"`; `Foo.new()`,
  not `Foo.new`. There is no bare-call form.
- **Types are optional but real.** Annotations, union types with nil
  narrowing, generics, and structural interfaces (no `implements` -- any
  class with a matching method satisfies one). A mismatch the compiler can prove is a
  compile error, and the rest is checked when the program runs.
- **One file to deploy.** `d6 build` makes a standalone executable, without a C
  compiler, that needs no interpreter or `.d6` file on the machine it runs on. It can
  build for another CPU, and into a fully static binary.
- **Concurrency doesn't share mutable state.** Threads use isolated heaps;
  values are copied across boundaries instead of shared. A `Channel` gives
  threads an ongoing mailbox, and a `Supervisor` restarts a worker that crashes.
- **A sandbox.** `d6 --sandbox` runs a program without access to files, the network,
  other programs or C libraries.
- **No general `eval`.** `ClassName.compile_method` compiles a capture-free
  method body from a source string; there's no arbitrary code evaluation in
  the calling scope.

## Build and run

New to d6? The [getting-started guide](docs/getting-started.md) goes from
installing it to a tested project built into a standalone executable. Each
[release](https://github.com/diamond-language/d6/releases) has `.deb`
(Ubuntu 26.04 and 24.04, Debian 13) and `.rpm` (Fedora 44 and 45) packages and a static tarball for mise or unpacking
on any Linux, each for x86-64 and arm64.

To build it from source, install the [dependencies](CONTRIBUTING.md#build-and-test), then:

```sh
make
./build/d6 -e '20 + 22'
./build/d6 program.d6
./build/d6              # REPL, when stdin is a terminal
```

Build a standalone binary (from the repo root; see
[docs/deployment.md](docs/deployment.md) for cross-compiling and static
builds):

```sh
./build/d6 build app.d6 -o app
./app
```

Source files end in `.d6`. The older `.di` still works
([source files and imports](docs/core-syntax.md#source-files-and-imports)).

## Repository layout

- `src/`: loader, lexer, compiler, bytecode, VM, GC, and native primitives
- `lib/core.d6`: embedded d6 prelude
- `selfhost/`: d6 lexer/compiler and bootstrap programs
- `tests/`: executable cases and native/differential harnesses
- `lsp/`: language server; `dap/`: Debug Adapter Protocol server
- `editors/vscode/`: editor extension
- `packages/`: the cuts published from this repository: web servers and clients, GraphQL,
  databases, SQL and data mapping, sign-in, jobs, terminal and desktop programs, and more
- [`examples/`](examples/README.md): applications and short programs to run and read
- `applications/`: the cut registry, and an example GraphQL application
- `fuzz/`: compiler, bytecode-execution and differential (interpreter vs JIT)
  fuzz targets
- `wasm/`: WebAssembly build script, REPL driver and browser module
- `bench/`: performance and GC evidence

## Learn more

- [rolld6.codes/docs](https://rolld6.codes/docs/) -- the guide and reference below as a
  searchable site
- [Getting started](docs/getting-started.md) -- install, the REPL, a first
  project with `facet new`, tests, dependencies and `d6 build`, then a
  reading order for the rest of `docs/`
- [CHANGELOG.md](CHANGELOG.md) -- completed capability milestones
- [Compatibility](docs/compatibility.md) -- what patch, minor and major releases may change, and [upgrading to 2.0](docs/release-2.0.0.md)
- [docs/roadmap.md](docs/roadmap.md) -- potential directions (not promises),
  explicitly deferred work, and known limitations
- [Language reference](docs/syntax.md) -- [core syntax](docs/core-syntax.md),
  [callables](docs/callables.md),
  [classes and modules](docs/classes-and-modules.md),
  [types and errors](docs/types-and-errors.md),
  [collections](docs/collections.md)
- [Object model](docs/object-model.md), [Fibers](docs/fibers.md),
  [Threads](docs/threads.md), [Cancellation](docs/cancellation.md),
  [Time and calendar](docs/time.md)
- [I/O and native services](docs/io.md) -- [local I/O](docs/local-io.md),
  [networking](docs/networking.md), [databases](docs/databases.md),
  [processes](docs/processes.md)
- [Packages](docs/packages.md), [Language Server](docs/lsp.md),
  [Debugging](docs/debugging.md), [REPL](docs/repl.md)
- [Deployment](docs/deployment.md), [Sandbox](docs/sandbox.md),
  [Bytecode caching](docs/caching.md), [Portability](docs/portability.md)

Implementation notes and maintainer tooling (VM/GC internals, fuzzing) live
under [`docs/internal/`](docs/internal/README.md) -- not needed to write or
run d6 programs, but useful background if you're contributing.

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md) for build/test workflow, code style,
and commit and documentation conventions.

## License

[MIT](LICENSE)
