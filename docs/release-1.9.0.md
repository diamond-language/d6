# d6 1.9.0

d6 1.9 makes classes values, runs programs in about half the memory, adds packages for
Debian 13 and Ubuntu 24.04, and installs cuts in less than half the time. It has one
breaking change, to the kernel function `pow`.

## Breaking: `pow` returns an `Int` for whole numbers

`pow(base, exponent)` now means `base ** exponent`, as `Int#pow` does: `pow(2, 3)` is `8`, not
`8.0`. An `Int` base with a non-negative `Int` exponent gives an exact `Int`; anything else
still gives a `Float`. If you need a `Float`, write `pow(2.0, 3)` or `pow(2, 3).to_f()`.

## Classes are values

A class name written where a value goes is the class itself, of the new type `Class`:
`kind = Author`, `make(Author)`, `[Cat, Dog]`. Calls on a class value dispatch at run time:
`kind.new(...)`, its class methods (inherited ones too), and `name`, `superclass`, `to_s`,
`inspect` and `respond_to?`. `x.is_a?(kind)` and `when kind` work with the class in a
variable, and class values work as Hash keys. Built-in types are values the same way:
`5.class() == Int` is true.

Through 1.x, `x.class()` still returns a String, and a class equals its own name, so code that
compares `x.class() == "Author"` keeps working. 2.0 makes `class()` return the class.
[Classes as values](api/object.md#classes-as-values)

## Half the memory

A program keeps much less of what the compiler built. Each compiled function used to carry
tables it might never use (editor scope facts, parameter and type-variable names, JIT facts);
they are now sized to what the function holds. The memory compiling frees, and the compiled
standard library the compiler started from, go back to the system before the program starts.

Measured on Linux, an empty script idles at 14 MB instead of 29 MB, and each `Thread` costs
about 1.6 MB instead of 4.6 MB. A GraphQL and WebSocket server with about 2,900 functions
(its own code and its cuts) idles at 51 MB instead of 105 MB. Bytecode cache files written
by earlier versions are rebuilt once.

## Packages for Debian 13 and Ubuntu 24.04

Each release now has a `.deb` for Debian 13 and for Ubuntu 24.04, for x86-64 and 64-bit ARM,
beside the Ubuntu 26.04 and Fedora packages. Their file names carry the release:
`d6-lang_1.9.0-1.debian13_amd64.deb`, `d6-lang_1.9.0-1.ubuntu24.04_arm64.deb`. Ubuntu
24.04's package is built with `gcc-14` and recommends it, and `d6 build` uses it there.

d6 now builds from source with GCC 14. GCC 15 was the minimum.
[Getting started](getting-started.md)

## Faster `facet install`

`facet install` and `facet update` fetch registry metadata and archives in batches over one
connection, instead of one request at a time. A new `facet new web` project (five cuts)
resolves and installs in about 2.5 seconds, down from 6.2, and reinstalls from its lock in
about 1 second, down from 2.8. Each step is reported as it starts, so a slow download no
longer looks like a hang.

## Cuts for GraphQL servers

- `mjolnir` 0.5.0: `Mjolnir::Migrations.run(db, migrations)` applies named migrations once
  each, safely from every worker at start. `Mjolnir.open_sqlite(path)` opens SQLite with
  foreign keys, WAL, a busy timeout and `synchronous = NORMAL`.
- `graphql` 0.4.0: `GraphQL::Endpoint.call(schema, request, context)` serves `POST /graphql`
  with body checks, size limits, a `before` hook and a code on every error.
  `GraphQL::QueryCost.measure` reads a query's size without running it.
- `live` 0.1.0 (new): a WebSocket hub that tells a page when a scope it watches changes,
  across gremlin workers, checking access again before every message.
- `blobs` 0.1.0 (new): content-addressed file storage for uploads, with type sniffing.

Every published cut's API reference now has worked examples, which `make test-docs` runs.

## Deploying web apps

The new `deploy` cut ships a web app to a Linux server from one `deploy.toml`.

- `deploy build` makes a release from a merged commit: the d6 runtime, your app after its build
  steps and tests, and a generated systemd unit, nginx site and backup timer.
- `deploy ship` backs up the database and switches to the new release. If the release fails its
  health check, the previous one comes back by itself. Then it gets a certificate, installs the
  site, and requests your pages over HTTPS to check them.
- `deploy rollback` goes back one release.

[deploy](https://rolld6.codes/docs/cuts/deploy.html)

## Smaller additions

- `reduce() do |memo, x| ... end` and `inject` with no initial value, as in Ruby: the first
  element starts the running value, and an empty collection gives `nil`.
- `Time#minute` and `Time#second`, beside `min` and `sec`, and `Tensor#dup`.
- `HMAC.verify(key: k, data: d, signature: s)` takes its arguments by name, in any order. The
  positional order changes in 2.0 ([compatibility](compatibility.md#planned-for-20)).
- `__DIR__` is the directory of the current file; `__dir__` keeps working.

## Performance

- Block calls on a value of unknown type are fast again. Since 1.5.0 they built an argument
  Array per call; the iterate and nbody benchmarks took 20-30% longer.
- Strings are 8 bytes smaller again, as before 1.4.0. A benchmark that builds and splits
  200,000 small Strings runs about 15% faster.
- The JIT trusts a typed `Int` parameter that is never reassigned: recursive `fib` runs
  about 5% faster.
- Freed objects are kept for reuse up to 4 MB per VM instead of 1 MB: the strings benchmark
  runs about 8% faster.

## Cut versions

| Cut | Version |
|---|---|
| Blobs | 0.1.0 |
| Deploy | 0.1.0 |
| GraphQL | 0.4.0 |
| Live | 0.1.0 |
| Mjolnir | 0.5.0 |

The other cuts have patch releases with the new API examples and README fixes.

## Fixes

- `graphql` refuses a query nested deeper than `schema.max_query_levels()` (default 30)
  before measuring it. A chain of about 80 fragments used to overflow the worker's stack.
- `**` and `pow` raise `TypeError` for a non-numeric exponent: `2 ** "x"` was `1.0`.
- A line printed by `puts` or `warn` is written together with its newline, so another
  thread's output can't land between them.
- `rack` 0.2.7 no longer picks a format the client refused with `q=0`.
- The browser REPL shows what a line printed before it failed.

[Release and downloads](https://github.com/diamond-language/d6/releases/tag/v1.9.0)
