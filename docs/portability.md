# Portability

This page records which OS, libc, kernel and toolchain assumptions d6's native code depends
on, where each lives, and what has been verified rather than assumed. "Should build on
Linux" isn't worth claiming without knowing which parts of "Linux" matter: glibc and musl
alone disagree on enough of the POSIX surface to break a build.

## Summary

| Platform | libc | Compiler | Checked by | Excluded or missing |
|---|---|---|---|---|
| Fedora 44 and Ubuntu 26.04, x86-64 | glibc | GCC and Clang | CI, every pull request (`test-all`) | nothing |
| Ubuntu 26.04, arm64 | glibc | GCC | CI (`test-arm64*`) | the x86-64-only JIT fixtures |
| Debian 13, x86-64 | glibc | GCC 14 | CI (`test-gcc14`: the suite; `test-packages`: the .deb, also on arm64) | nothing |
| Ubuntu 24.04, x86-64 and arm64 | glibc | GCC 14 (`gcc-14`) | CI (`test-packages`: the .deb, built and smoke-tested) | not the full suite |
| Alpine 3.23, x86-64 | musl | GCC | CI (`test-musl`) | `BCrypt.hash` |
| FreeBSD 15.1, x86-64 | FreeBSD libc | Clang | CI in a QEMU VM (`test-freebsd`) | `BCrypt.hash`; two last-bit math cases |
| macOS, Apple Silicon | libSystem | Clang | CI (`test-macos`) | `BCrypt.hash` |
| Static musl ("portable"), x86-64 and aarch64 | musl | GCC | CI smoke tests in six distributions' containers (`test-portable`) | not the full suite; libxcrypt and Connector/C are bundled |
| wasm32-wasip1 | wasi-libc | Clang (wasi-sdk) | CI under Node (`test-wasm`) | fibers, threads, sockets, TLS, subprocesses, PostgreSQL, MySQL |
| OpenBSD 7.9 | OpenBSD libc | Clang | a manual probe only | blocked: no `<ucontext.h>` |

Claims shouldn't go past what has been checked; see "Explicitly deferred" in
`docs/roadmap.md`.

## Validated platforms

### Fedora and Ubuntu on x86-64

CI runs the full suite (`make test-all`) across Fedora and Ubuntu 26.04 with GCC and Clang,
split into `test-builds`, `test-integration` and `test-fuzz` jobs with their own time
budgets (`.github/workflows/ci.yml`). It runs on every pull-request update, and can be
dispatched by hand for any branch (see [CI operation](ci.md)).

### Ubuntu on ARM64

On native GitHub-hosted arm64 hardware, with GCC, CI runs what the x86-64 GCC leg runs:

- `make test` and `make test-release` (`test-arm64`);
- the whole `test-integration` target with a live `redis-server` (`test-arm64-integration`);
- ASan/UBSan (`test-arm64-sanitize`) and TSan (`test-arm64-tsan`);
- the MariaDB, MySQL and PostgreSQL dialect tests against arm64 server images
  (`test-database-dialects`);
- the pinned Thread/Channel/Supervisor stress loop (`test-stress-threads-arm64`).

The x86-64-only JIT fixtures are left out; other checks measure whether the JIT compiled
anything. Clang, Fedora and fuzzing aren't in the arm64 matrix.

### Alpine on x86-64

`test-musl` runs `make test` plus a curated set of focused targets on Alpine 3.23, using a
prebuilt image (`tools/ci_images/musl_test/`) so the job doesn't depend on Alpine's
mirrors. It leaves out `bcrypt.d6` and `active_record_secure_password.d6`, which need the
BCrypt support described under [musl-specific findings](#musl-specific-findings).

Not yet validated on musl: Clang, sanitizer and ThreadSanitizer builds, and package tests
such as database, HTTP and GraphQL.

### FreeBSD on x86-64

`test-freebsd` runs `make test` plus the musl job's focused targets in a real QEMU-booted
FreeBSD 15.1 VM (`vmactions/freebsd-vm`), with Clang, FreeBSD's base compiler. It leaves
out four cases:

- `bcrypt.d6` and `active_record_secure_password.d6`, because FreeBSD has no libxcrypt
  `<crypt.h>` (see [FreeBSD](#freebsd));
- the exp/log and tanh math cases, whose results differ from glibc's libm in the last
  bit. That is expected between math libraries: IEEE 754 requires correct rounding only
  for `+`, `-`, `*`, `/` and `sqrt`.

Not yet validated on FreeBSD: GCC, sanitizer and ThreadSanitizer builds, and package tests.

### macOS on Apple Silicon

`test-macos` runs `make test` on a `macos-latest` GitHub-hosted runner, with GNU
coreutils, GNU sed and bash 5+ from Homebrew placed ahead of the system tools on `PATH`
(see [macOS](#macos) for why). It leaves out the BCrypt case. It uses Clang, which is also
what `gcc` runs on macOS. Sanitizer and ThreadSanitizer builds and package tests aren't
validated there yet.

### Thread stacks

- Language-level threads ask for an 8 MiB stack on every platform, the size the
  interpreter's recursion guard is calibrated against. The libc defaults (about 128 KiB on
  musl and 512 KiB on Darwin) are too small for `run_chunk`'s native frame and could fault
  before d6 can raise `SystemStackError`.
- The program's main thread, in `d6` and in `d6 build` binaries, runs on a 512 MiB pthread
  stack (`DIAMOND_MAIN_STACK_MB`), with the call-depth limit scaled to match. If that
  allocation fails it halves the request, and finally falls back to the process stack.

### Cross-target builds

- **aarch64-linux-gnu**: `make aot-kit-cross` with Clang and a Fedora aarch64 sysroot,
  then `d6 build --target=...`. The binaries ran under `qemu-aarch64` (classes, SQLite3,
  threads, Regexp, JSON, fibers, deep recursion, supervised workers), and the run caught
  an aarch64-only failure before CI did. CI cross-builds the kit and runs its binary under
  qemu on every pull request (`test-cross-aarch64`). See
  [deployment](deployment.md#cross-compilation).
- **x86-64 Linux musl, fully static**: the same kit with `STATIC=1 NO_MYSQL=1` against an
  Alpine sysroot. The static binary ran TLS, SQLite3, threads, Regexp, JSON and fibers on
  a glibc host; `MySQL.open` raises there. The separate
  [portable d6](deployment.md#the-portable-d6) is static musl too, but bundles libxcrypt
  and MariaDB Connector/C, so `BCrypt` and `MySQL` work in it.
- **wasm32-wasip1**: `wasm/build.sh` with wasi-sdk. The module runs the interpreter and
  the REPL under Node's WASI and in Firefox, with SQLite in memory only. `test-wasm` builds
  it with wasi-sdk 34 and tests it under Node; Firefox is checked by hand. See
  [WebAssembly build](internal/wasm.md).

## Toolchain assumptions

- **C23** (`-std=c23`): `nullptr`, `constexpr`, `typeof`, `<stdckdint.h>`, and `thread_local`
  as a keyword. That needs GCC 14+ or Clang 19+.
- **`#embed` when available.** `src/prelude.c`, `src/compiled_prelude_data.c`,
  `tools/facet_new.c` and the file `d6 build` generates use `#embed` (GCC 15+, Clang 19+).
  A compiler without it, such as GCC 14, includes a byte list instead: the Makefile generates
  them in `build/embed/` with `od`, and `d6 build` writes one beside its generated file. The
  `test-gcc14` CI job builds and tests with GCC 14 on Debian 13.
- **`-fPIE` is explicit** in `CFLAGS_COMMON`. Fedora's and Ubuntu's GCC pair `-fPIE` at
  compile time with `-pie` at link time either way, but Alpine's musl GCC links `-pie` by
  default without compiling `-fPIE`, so an object built without it fails to link
  (`relocation R_X86_64_32 against '.rodata' can not be used when making a PIE object`).
  Forcing the flag makes every toolchain agree.
- **`reginold/libreginold.a` needs `-fPIC`** (`reginold/Makefile`), found on Ubuntu: the
  same "PIC/PIE defaults vary by toolchain" problem.

## Feature-test macros

glibc and musl both hide POSIX declarations beyond C23 behind feature-test macros
(`_DEFAULT_SOURCE`, `_POSIX_C_SOURCE`, `_XOPEN_SOURCE`, `_GNU_SOURCE`), but their defaults
differ in the case that matters here:

- glibc, with no macro defined, still exposes a workable set under any `-std=cNN`.
- musl falls back to a working set (`_BSD_SOURCE` plus `_XOPEN_SOURCE=700`) only when
  `__STRICT_ANSI__` is undefined. GCC and Clang define it for strict modes such as
  `-std=c23`, which this project uses, so a file with no macro gets nothing, and POSIX
  declarations such as `ucontext_t` are missing.

So every `.c` file that reaches `vm.h` (which includes `<ucontext.h>`) defines its own
macros **before its first `#include`**. They can't be centralized in `vm.h`: a macro
affects a libc header only the first time that header is processed, so defining it after
an earlier include has no effect.

Each such file defines four macros together, and each is ignored where its libc doesn't
know it:

| Macro | Needed by |
|---|---|
| `_DEFAULT_SOURCE` | glibc and musl |
| `_XOPEN_SOURCE 700` | macOS: Apple's `<ucontext.h>` has an `#error` without it |
| `__BSD_VISIBLE 1` | FreeBSD: defining `_XOPEN_SOURCE` hides BSD declarations otherwise |
| `_DARWIN_C_SOURCE` | macOS: the same for Apple's headers, plus `timegm`, `NI_MAXHOST`, `NI_MAXSERV` |

`_XOPEN_SOURCE` alone landed on `main` once and broke `test-freebsd` at once
(`MAP_ANONYMOUS`, `SO_REUSEPORT`, `_SC_NPROCESSORS_ONLN`, `crypt_r` and `struct crypt_data`
all became undeclared); it was reverted the same day, then reapplied with `__BSD_VISIBLE`.

## OS-specific code

d6 avoids branching on the OS name and prefers feature tests. The exceptions are places
where no feature test exists:

- **The running executable's path** (`Process.executable`, and how `d6` finds its own
  install): `/proc/self/exe` on Linux, `_NSGetExecutablePath` on macOS, and a `sysctl`
  `KERN_PROC_PATHNAME` query on FreeBSD (`src/vm_outlined.c`, `src/main.c`). Elsewhere
  the path is worked out from `argv[0]` and `PATH`, and `Process.executable` may be `nil`.
- **File modification times**: macOS names the field `st_mtimespec` where POSIX says
  `st_mtim` (`src/vm_outlined.c`).
- **`BCrypt.verify` on macOS**: `struct crypt_data` and `crypt_r` aren't declared there
  at all, and no header test predicts it (FreeBSD also lacks `<crypt.h>` yet declares both
  in `<unistd.h>`). `src/vm_crypto.c` gates them on `__APPLE__`.
- **`_DARWIN_C_SOURCE`** in the facet sources is defined under `__APPLE__`.
- **A test probe**: `tests/fiber_run.c` skips its `mincore`-after-`munmap` check on macOS
  (see [macOS](#macos)).

Other platform conditionals are the JIT's x86-64/glibc gate, and `__wasm__` in `src/vm.h`
(fiber stubs) and `src/run_source.c` (a portable SHA-256). The vendored
`reginold/vendor/onigmo/` regex engine has its own.

## musl-specific findings

Beyond the feature-test macros, Alpine surfaced four issues:

1. **musl declares `getcontext`, `makecontext` and `swapcontext` but Alpine's `libc.so`
   doesn't implement them** (`nm -D` shows none). Fibers are built on that API, and
   `run_chunk` references it unconditionally, so the whole binary failed to link. The fix
   is to link `libucontext` (`apk add libucontext libucontext-dev`, then `-lucontext`), a
   small library that provides them under their standard names. A real yield/resume
   program runs correctly with it.
2. **musl's `crypt_r` doesn't implement bcrypt** (`$2b$`): `crypt_r("x", "$2b$04$...")`
   returns `"*"`, the unsupported-algorithm signal, while `$6$` (SHA-512) works. musl also
   lacks libxcrypt's `crypt_gensalt_rn` and `CRYPT_GENSALT_OUTPUT_SIZE`, which
   `BCrypt.hash` uses for a salt.
   - `BCrypt.hash` checks for `CRYPT_GENSALT_IMPLEMENTS_AUTO_ENTROPY` (defined by
     libxcrypt's `crypt.h`) at compile time, and without it raises
     "BCrypt.hash is not supported on this platform's crypt() implementation".
   - `BCrypt.verify` treats any `crypt_r` failure as a non-match, so it reports no match
     instead of raising.
   - A fully portable BCrypt would have to bundle its own algorithm; that isn't planned
     (see `docs/roadmap.md`). The [portable d6](deployment.md#the-portable-d6) gets bcrypt
     by linking libxcrypt statically.
3. **The REPL reassigned the global `stdout`** to capture output while evaluating
   candidates. glibc's `stdout` is an assignable variable, but POSIX only promises some
   `FILE *` expression, and musl's is a macro, so it didn't compile. The REPL now
   redirects file descriptor 1 with `dup2(fileno(capture), STDOUT_FILENO)` and restores it
   the same way, which works everywhere.
4. **Alpine's base image lacks tools the tests need**: `tzdata`, GNU `sed` (BusyBox `sed`
   fails on this project's `{...}` blocks with "unterminated {"), `bash`, `coreutils` and
   `procps`. Install them with `apk add tzdata sed bash coreutils procps`.

In a container with no init process to reap orphans, the "zombie processes left behind"
test can fail for reasons unrelated to d6 or musl. Run such containers with
`podman run --init` or `docker run --init`.

## macOS

Checked against a GitHub-hosted `macos-latest` runner (arm64, Xcode 26.6, Darwin 25).

### Build changes

- `CFLAGS_RELEASE`'s `-march=x86-64` is x86-only, and GCC and Clang reject it on arm64. It
  is now guarded by `uname -m`, which also matters on arm64 Linux.
- `-lcrypt` doesn't link on macOS: `crypt()` is in libSystem. `-ldl` does link (an earlier
  version of this page said otherwise without checking). Both are overridable
  (`LDLIBS_CRYPT`, `LDLIBS_DL`), next to `CPPFLAGS_EXTRA` and `LDFLAGS_EXTRA` for
  Homebrew's keg-only OpenSSL, libpq and Connector/C under `/opt/homebrew`.
- `<ucontext.h>` exists but has an `#error` unless `_XOPEN_SOURCE` is defined; see
  [Feature-test macros](#feature-test-macros). The routines compile with deprecation
  warnings, which aren't fatal.
- `struct crypt_data` and `crypt_r` don't exist (see [OS-specific code](#os-specific-code)).
  `BCrypt.hash` never reaches that code there, because without `<crypt.h>`
  `CRYPT_GENSALT_IMPLEMENTS_AUTO_ENTROPY` is never defined.
- Plain `crypt()` given a bcrypt salt returns a 13-character DES-style string instead of
  failing. That is harmless to `BCrypt.verify` (the length can't match a 60-character
  digest), but anything calling raw `crypt()` on macOS can't rely on a clean failure.

### Runtime bugs found

- A fixed-offset `Time`'s `%z` printed `+0000` whatever its offset. d6 patched
  `tm_gmtoff` into a `gmtime_r` result, which glibc's `strftime` honours and Darwin's
  doesn't. d6 now substitutes `%z` itself before the format reaches `strftime(3)`
  (`substitute_fixed_offset_z`), on every platform. See [Time](time.md).

### Test harness changes

The tests (mostly `tests/run.sh`) lean on GNU tools much more than the build does:

- `timeout` (28 call sites, some relying on GNU's relay-then-child-status behavior) isn't
  in macOS's base system, and neither is `gtimeout` without Homebrew's coreutils.
- `nproc` (6 uses) is missing. `getconf _NPROCESSORS_ONLN` works on macOS and on every
  Linux and BSD checked, so it is the portable replacement.
- There is no `/proc/cpuinfo`, which the Thread parallelism check reads; the guard written
  for FreeBSD covers it.
- `$EPOCHREALTIME` needs bash 5+. macOS's `/bin/bash` is 3.2, and the runner's `PATH`
  finds that one, so installing Homebrew's bash isn't enough: the job puts a directory of
  links ahead on `PATH`, as it does for FreeBSD's `gsed`.
- `bc` is present and works.
- `sed` is BSD sed. With GNU sed shadowing it, `tests/collection_relay_contracts.sh`'s
  `:label`/`n`/`p`/`b` loop runs. `grep` isn't shadowed, and that script's
  `grep -oE '\{"...'` silently matched nothing on macOS, because a literal `\{` under `-E`
  is a GNU extension; it now uses `[{]`. The same script needs `rg`, which the job now
  installs too.
- `tests/lsp_test.sh` compared a diagnostic's `uri` with a path built from `mktemp -d`.
  The loader canonicalizes paths, and on macOS `/var` is a link to `/private/var`, so they
  differed. The test now `realpath`s its work directory first.
- `tests/fiber_run.c` checks that a freed fiber stack is really unmapped by calling
  `mincore()` on it and expecting `ENOMEM`. That is reliable on Linux but not on Darwin,
  most likely because another allocation reuses the range first, so the check is skipped
  there. (`mincore`'s `vec` is `unsigned char *` on Linux and `char *` on Darwin; a
  `(void *)` cast silences the warning.)

Leaving out everything `timeout` touches would have gutted the process, signal and socket
coverage, so the job installs Homebrew's `coreutils`, `gnu-sed`, `bash` and `ripgrep` and
puts the GNU tools first on `PATH` instead of rewriting the call sites. Homebrew's
`openssl@3` and `sqlite` are preinstalled on the runner; `postgresql@16` and
`mariadb-connector-c` install cleanly, with Connector/C's headers under both its prefix's
`include` and `include/mariadb`.

## FreeBSD

Checked against FreeBSD 15.1-RELEASE booted in QEMU (`vmactions/freebsd-vm`).

### Build changes

- Use `gmake`: base `make` is BSD make, which doesn't understand this Makefile's GNU
  syntax (`ifeq`, `$(wildcard ...)`, `$(shell ...)`).
- The mariadb-connector-c port puts `mysql.h` and `libmariadb.so` under a `mariadb/`
  subdirectory (`/usr/local/include/mariadb/`, `/usr/local/lib/mariadb/`), like Debian's
  `libmariadb-dev`.
- Most link recipes use `$(LDLIBS)` without `$(LDFLAGS)`, so `LDFLAGS_EXTRA`'s `-L` paths
  are now prepended to `LDLIBS`, reaching every recipe.
- `tests/collection_relay_contracts.sh` uses a GNU sed loop that BSD sed rejects. The GNU
  sed port installs as `gsed`, and `/usr/local/bin` comes after `/usr/bin`, so the job
  links it into a directory placed first on `PATH`.

### Runtime bugs found

Both were invisible on Linux and musl, and are fixed in the VM:

- **Wildcard binds were IPv6-only.** `TCPServer.listen` and `UDPSocket` bound the IPv6
  wildcard without setting `IPV6_V6ONLY`. Linux defaults that to off, making the socket
  dual-stack; FreeBSD and OpenBSD default it to on, so an IPv4 connect to `127.0.0.1` got
  `ECONNREFUSED`. d6 now turns `IPV6_V6ONLY` off explicitly.
- **`UDPSocket#receive(0)` lost the sender.** FreeBSD's `recvfrom` leaves the address
  unset for a zero-length read, and `getnameinfo` then failed with `EAI_FAMILY`. d6 now
  asks the kernel for at least one byte, still reports zero bytes for `receive(0)`, and
  the datagram is consumed either way.

### What checked out

- `ucontext` works natively; no extra library is needed.
- `crypt(3)` produces correct bcrypt hashes, so `BCrypt.verify` works. `BCrypt.hash` still
  can't make a salt, because libxcrypt's `crypt_gensalt_rn` lives in a `<crypt.h>` that
  FreeBSD doesn't have.
- `-ldl` links. `nproc` and `bc` are in the base system. bash 5+ installs from `pkg` and
  comes first on `PATH`.
- Base `timeout` accepts GNU-style long options, and every call site in `tests/run.sh`
  passes under it.
- The base compiler is Clang 19.1.7; GCC is a package. The image's base system includes
  OpenSSL and SQLite development packages.

## OpenBSD

Checked by hand against OpenBSD 7.9 in QEMU (`vmactions/openbsd-vm`). There is no CI job,
because of one real gap:

- **`<ucontext.h>` doesn't exist** (`fatal error: 'ucontext.h' file not found`). Fibers
  depend on it unconditionally, so OpenBSD needs a fiber implementation without
  `ucontext` (for example `setjmp`/`longjmp` with a manual stack switch). A CI job alone
  can't close that; revisit it only alongside such an implementation.

The rest checked out or has a known answer:

- `crypt(3)` has native bcrypt (OpenBSD is where bcrypt comes from).
- `-ldl` fails ("unable to find library -ldl"); `LDLIBS_DL=` handles it, as on macOS.
- `timeout` is a minimal native dialect (`-fp`, `-k time`, `-s signal`, no long options),
  untested against the harness.
- `nproc` is missing; `sysctl -n hw.ncpu` works. `bc` works. bash 5+ installs with
  `pkg_add` and comes first on `PATH`.
- The base compiler is Clang 19.1.7; GCC is the `egcc` package (`gcc` is an old bundled
  version).

## Known limitations (not fixed, by design)

- **`BCrypt.hash` needs libxcrypt**, and `BCrypt.verify` needs the system `crypt(3)` to
  support bcrypt. Both work on glibc Linux with libxcrypt (Fedora, Ubuntu) and in the
  portable d6. Elsewhere `BCrypt.hash` raises "not supported", and `BCrypt.verify` reports
  no match where `crypt` lacks bcrypt (musl) or `crypt_r` is missing (macOS).
- **Fibers need a working POSIX `ucontext`**, native or through `libucontext` on musl.
  No fallback implementation exists or is planned. WebAssembly has no stack switching, so
  `Fiber.new` raises there.

## What hasn't been found

Checked, not assumed:

- No Linux-only APIs (`epoll`, `eventfd`, `inotify`, `sendfile`, `prctl`, anything under
  `<linux/...>`). Socket and pipe multiplexing uses POSIX `poll(2)` throughout.
- No glibc-only extensions beyond the `crypt.h` ones above. `memmem`, `asprintf`,
  `qsort_r`, `strverscmp`, `get_current_dir_name`, `program_invocation_name` and similar
  were searched for directly, and none is used.
- `thread_local`, `mmap(MAP_ANONYMOUS)`, `mprotect`, `sigaction` and `getaddrinfo` are all
  standard C23 or POSIX, and behave the same on glibc and musl.
