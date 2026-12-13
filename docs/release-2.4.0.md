# d6 2.4.0

2.4.0 adds syntax people bring from Ruby, reopenable generic classes, named time zones, and
static musl binaries that link MySQL and BCrypt. Nothing in it is **Breaking** under the
[compatibility policy](compatibility.md).

## Language

- **Match operators.** `text =~ /re/` gives the start index of the first match, or `nil`.
  `!~` is its negation. See [regexps](api/regexp.md).
- **Block comments.** Lines between `=begin` and `=end` are a comment.
- **Loops that run their body first.** `begin ... end while cond` and `begin ... end until
  cond` run the body once before the first test. See
  [core syntax](core-syntax.md#loops-that-run-their-body-first).
- **Reopening generic classes.** `class Box[T]` can be opened again, with the brackets or
  without them. A `def` or `closure` nested in a generic method or function can name the
  enclosing type variables, and a nested callable that is returned keeps their bindings. See
  [types](types-and-errors.md#reopening-a-generic-class).

## Library

- **pack and unpack** read and write floats (`e E f F d D g G`) and `i I j J`. They take the
  `_ ! < >` modifiers for native sizes and byte order. See
  [collections](collections.md#binary-data-with-pack-and-unpack).
- **Named time zones** come with builds made with `make TZ=1`: `Time#in_zone("Europe/Paris")`,
  `Time.zoned(zone, year, ...)` and `Time#zone_name`. They read the system's zoneinfo,
  including daylight saving and `%Z` abbreviations. Builds without `TZ=1` raise an error
  saying so. See [time](time.md#named-time-zones).

## Diagnostics

Compile errors, warnings and `require` failures name files the way you typed them.
`d6 app/main.d6` reports `app/main.d6:3:1` rather than the full path. A file outside the
working directory still prints in full. `__FILE__`, the debugger and the bytecode cache still
use real paths.

## Building and deploying

- **Static musl kits link MySQL and BCrypt.** `tools/musl_sysroot.sh` writes a sysroot in
  which every library is a static archive, so `make aot-kit-cross ... STATIC=1` no longer
  needs `NO_MYSQL=1`. With `--arch aarch64`, an x86-64 machine can build a static arm64 kit.
  See [deployment](deployment.md#static-musl-binaries).
- **setup-d6 for apps' CI.** `uses: diamond-language/d6/.github/actions/setup-d6@main`
  installs the d6 `.deb` that `deploy.toml` names, checked against committed digests, so CI
  tests on the d6 that production builds with. See [CI](ci.md#the-setup-d6-action).
- **SHA256SUMS.** Releases attach a `SHA256SUMS` file.
- **Packages no longer pull in a C toolchain.** The .deb and .rpm suggest `gcc` and the
  development packages rather than recommending them. Only `d6 build --link` needs them.

## Self-hosted compiler

The self-hosted compiler matches the native one on every test case again.
`tools/self_host_bytecode_diff.sh` compares the bytecode the two emit, function by function.

## Cut releases

Published since 2.3.0, before this release:

- `heimdall` 0.2.0: `Heimdall::RequestLimits`, per-address and per-account request limits
  that answer `429` with `Retry-After`.
- `graphql` 0.4.2: `GraphQL::Endpoint.log_fields` for request logs.
- `deploy` 0.5.1: a `[binary]` build from a d6 2.3.0 or newer package installs no compiler.

## Installing

[Getting started](getting-started.md#1-install) compares the ways to install d6. Packages
and tarballs are on the [release page](https://github.com/diamond-language/d6/releases/tag/v2.4.0).
The extension is `rolld6.d6` on the Visual Studio Marketplace.
