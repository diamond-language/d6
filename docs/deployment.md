# Deployment

`d6 build` compiles a `.d6` program into a standalone native executable. The result needs no
`d6` interpreter, no source files and no compile step when it runs, so a finished program can
go to a machine without d6. Building it needs no C compiler either: by default the binary is
a copy of `d6` with the compiled program appended (see [How a binary is made](#how-a-binary-is-made)).

```sh
./build/d6 build app.d6 -o app
./app arg1 arg2
```

From a project directory, plain `d6 build` builds its entry file and names the binary after
the directory:

```sh
cd greeter          # made by `facet new cli greeter`
d6 build            # builds main.d6 into ./greeter
```

To run a web app on a server (a systemd service behind nginx, with releases, health checks,
backups and a certificate), the [`deploy` cut](https://rolld6.codes/docs/cuts/deploy.html) does it
from one `deploy.toml`. Its `[binary]` section runs `d6 build` in a container of the host's
distribution, so the host needs no d6.

## Command line

```text
d6 build [SOURCE] [-o OUTPUT] [--append | --runtime=D6 | --link] [--cc=COMPILER]
         [--target=TRIPLE] [--lto] [--app-name=NAME] [--app-version=VERSION]
```

| Option | Meaning |
|---|---|
| `SOURCE` | The program. Defaults to the first of `main.d6` (what `facet new` generates), `app.d6` and legacy `app.di` in the current directory. |
| `-o OUTPUT` | The binary. Defaults to `SOURCE`'s name without its extension (`app.d6` -> `app`), or, with no `SOURCE` either, to the current directory's name. |
| `--append` | Append the program to a copy of this `d6`, even from a debug build. This is already the default for a release build. Can't be combined with `--link`, `--cc`, `--target` or `--lto`. |
| `--runtime=D6` | Append the program to a copy of the `d6` executable at `D6` instead, such as one for another CPU (see [Appending to a d6 for the target](#appending-to-a-d6-for-the-target)). It must be the same version as this `d6`. Implies `--append`. |
| `--link` | Link the program with a C compiler instead (see [Linking with a C compiler](#linking-with-a-c-compiler)). |
| `--cc=COMPILER` | Link, with this C compiler (`gcc`, `clang`, a path). Without it, linking uses the compiler recorded in the installed kit, or `make`'s `$(CC)` in a checkout. |
| `--target=TRIPLE` | Link for another platform from a cross kit (see [Cross-compilation](#cross-compilation)). Never falls back to the host toolchain. |
| `--lto` | Link against the kit's LTO runtime (see [Optional LTO runtime](#optional-lto-runtime)). |
| `--app-name=NAME`, `--app-version=VERSION` | What the binary reports for `--version` (see [below](#version-of-a-built-binary)). 1–255 bytes each. |

`SOURCE` is compiled exactly as `d6 program.d6` compiles it, with the same `require`
resolution, so a program that runs under the interpreter builds the same way. Files read
with `File.embed` are compiled into the binary and needn't ship beside it.

| Outcome | Exit status |
|---|---|
| Built: prints `d6: built 'OUTPUT'` | 0 |
| No `SOURCE` found, an empty `--app-*` or `--runtime` value, `OUTPUT` is a directory, or `--append` or `--runtime` with an option that links | 64 |
| A compile error in `SOURCE` or anything it requires (the same message `d6` prints; no C compiler runs) | 65 |
| `OUTPUT` couldn't be written, the link failed, the needed kit is missing (no toolchain, a missing library, no cross or LTO kit), or the `--runtime` file isn't a `d6` of this version | 74 |

## How a binary is made

A built binary is a d6 runtime plus the compiled program. There are two ways to put them
together.

**Appended (the default).** `d6` is already a complete runtime, so `d6 build` copies its own
executable and appends the compiled program to the end of the file. It needs no C compiler,
kit or development packages, and it takes about as long as compiling the program. The copy
is written beside `OUTPUT` and renamed into place, so a failed build leaves nothing behind and
a copy that is still running keeps its old file. A binary made this way:

- **runs on the same machines as the `d6` that built it:** the same shared libraries, the
  same CPU level and the same JIT. A packaged `d6` gives x86-64-v3 binaries that link the
  distribution's libraries. A local `make release` gives `-march=native` binaries (see [Set
  the CPU level](#set-the-cpu-level)). The [portable d6](#the-portable-d6) gives fully static
  binaries that run on any Linux of its architecture;
- **is the size of `d6` plus the program image**, which is about 0.9 MB for a short program,
  because the image carries the compiled prelude too (a linked binary embeds the same image);
- **must not be stripped:** `strip` drops the data after the last ELF section, which is where
  the program is. A stripped binary exits with status 74 and says to rebuild it instead of
  running. Strip `d6` itself before building, if you strip at all.

Appending works on Linux and FreeBSD. Elsewhere, and from a debug build of `d6` (whose copy
would run programs unoptimized), `d6 build` links unless given `--append`. On macOS it links,
because appending would invalidate the executable's code signature.

**Appended to another d6.** `--runtime=D6` appends to a copy of another `d6` executable
instead of this one: one for another CPU, another distribution or the [portable
d6](#the-portable-d6). The binary then runs where that `d6` runs. This works from any host,
macOS included, as long as `D6` is a Linux or FreeBSD `d6` of the same version. See [Appending
to a d6 for the target](#appending-to-a-d6-for-the-target).

**Linked.** `--link`, `--cc`, `--target` and `--lto` link the program with a C compiler
instead, as the next section describes. Linking is how you build with link-time optimization, or for
a platform you have no `d6` for.

## Linking with a C compiler

**An installed `d6`** (from a package, or `make install`) links with one compiler call
against its prebuilt kit. It needs no checkout and no `make`. The release tarball's static `d6`
has no kit, so it only appends ([the portable d6](#the-portable-d6)).

**A `d6` in a source checkout without a kit** uses that checkout:

- It finds the checkout from its own executable, while `SOURCE` and a relative `OUTPUT`
  resolve from your working directory.
- The first build compiles the runtime into `build/aot-COMPILER/libdiamond-aot.a`. Later
  builds reuse it and compile only the program data.
- Changed sources, headers or compiler flags rebuild what they affect. The cache records a
  SHA-256 of the runtime sources, headers, Makefile and prelude, so even files with older
  timestamps invalidate it.
- `make clean` removes the cache, and `--cc` keeps one per compiler. `AOT_CACHE_ROOT` (an
  absolute path) keeps it outside a disposable checkout; container builds should key that
  path to their image and toolchain.

### Installed AOT kit

`make aot-kit` collects what `d6 build` links against into `build/aot-kit/`: the runtime
archive `libdiamond-aot.a` (compiled at `-O2`), `libreginold.a`, and files recording the
compiler, compile flags, link flags and d6 version. `make install` copies the tools to
`PREFIX/bin` and the kit to `PREFIX/lib/diamond/aot`:

```sh
make release facet lsp dap
make install PREFIX="$HOME/.local"
```

An installed `d6 build` finds the kit at `<bin>/../lib/diamond/aot` (`DIAMOND_AOT_KIT`
overrides that) and refuses a kit made for another d6 version.

- It still needs a C23 compiler (GCC 14+ or Clang 19+) and the development
  libraries in the recorded link flags.
- It doesn't need the d6 sources, headers or `make`.
- A kit only suits the platform and library versions it was built against.

### Optional LTO runtime

The default runtime is built at `-O2` without link-time optimization, so `d6 build` links in
a fraction of a second.

- `make aot-kit AOT_LTO=1` (or `make install AOT_LTO=1`) adds `libdiamond-aot-lto.a`: the same
  sources at `-O3` as LTO objects. `d6 build --lto` links against it, optimizing the runtime
  and the program together.
- Measured on five `bench/` programs: about 3% faster (instructions and cycles both), but each
  `--lto` build recompiles the runtime as it links, about 38 s instead of 0.2 s. That's why it
  is opt-in at both ends.
- The compiler needs LTO support: GCC works with plain `ar`; Clang needs a linker plugin or
  lld.
- `--lto` without an LTO kit exits 74 and says how to build one. It doesn't work through a
  checkout's `make`.

## How a built binary behaves

It behaves exactly like `d6 program.d6`: `ARGV` holds its command-line arguments, it prints
only what the program writes, and it honours `DIAMOND_PRINT_RESULT` the same way
([running a program](core-syntax.md#running-a-program)). It runs from any working directory
and doesn't need the checkout.

### JIT

Built executables use the same opt-in JIT settings as the interpreter:

```sh
DIAMOND_JIT=1 ./app
DIAMOND_JIT=1 DIAMOND_JIT_THRESHOLD=1 DIAMOND_TRACE_JIT=1 ./app
```

- A function is compiled after 50 calls, or on its first call if it contains a loop (a loop
  in a function called once would otherwise run interpreted to the end).
- The JIT runs only on glibc x86-64; elsewhere the program stays interpreted.
- `DIAMOND_TRACE_JIT=1` prints compiled-function and bailout counts when the program returns
  normally, so a server stopped by a signal may not print them.
- It stays off when `DIAMOND_JIT` is unset, empty or `0`.

### Version of a built binary

With `--version` as its only argument, a built binary prints its name, its version and the d6
that built it, then exits 0 without running the program:

```output
$ ./pheint --version
pheint 45f7b2915102 (d6 1.0.0-rc6)
```

`d6 build` records these when it links:

- The name is the `name` in the `Cutfile` next to `SOURCE`, else the binary's file name.
- The version is that `Cutfile`'s `version`, else the git revision `SOURCE` is checked out at
  (12 hex digits, plus `-dirty` with uncommitted changes to tracked files), else nothing:
  `tool (d6 1.0.0-rc6)`.
- `--app-name` and `--app-version` replace either, for a build from an export with no `.git`,
  or a version kept elsewhere.
- The d6 version is exactly what that `d6 --version` says, including its revision when d6
  was built from a checkout other than its release tag.

Only a lone `--version` is answered this way. With other arguments, `--version` reaches the
program in `ARGV` like any other argument.

### Shared libraries

The binary links the same libraries as the `d6` that built it: OpenSSL, SQLite3, `libpq`, the
MariaDB client, zlib, `libcrypt`, libffi and their dependencies. An appended binary is a copy of that
`d6`, and a linked one links the build machine's copies. Either way it is exactly as portable
as `d6` itself, built there. The [portable d6](#the-portable-d6) and a static musl kit (see
[Static musl binaries](#static-musl-binaries)) make fully static binaries instead.

## Cross-compilation

There are two ways to build for another platform: append the program to a `d6` for that
platform, which needs only that `d6`, or link it with a cross compiler and a kit built for
the target.

### Appending to a d6 for the target

`d6 build app.d6 --runtime=PATH` appends the program to a copy of the `d6` at `PATH`
instead of the running one. Download the `d6` for the target from the same release, for
example the arm64 `d6-VERSION-linux-aarch64.tar.gz` on an x86-64 machine:

```sh
tar -xzf d6-2.3.0-linux-aarch64.tar.gz
d6 build app.d6 -o app-arm64 --runtime=d6-2.3.0-linux-aarch64/bin/d6
```

- **Same version:** the program image is a dump of the compiler's structures, so the two
  `d6`s must be built from the same sources. `d6 build` compares the image fingerprint
  recorded in each executable and refuses one built from other sources (exit status 74,
  naming both versions). `d6` executables made before 2.3.0 can't be used.
- **Any host:** the build only copies and writes files, so a macOS or x86-64 `d6` can build
  for arm64 Linux. The target must be Linux or FreeBSD (ELF) and 64-bit little-endian.
- **What the binary needs** is what that `d6` needs: a packaged `d6`'s shared libraries, or
  nothing beyond the kernel for the [portable d6](#the-portable-d6). The built program
  reports that `d6`'s version in `--version`.
- `--runtime` can't be combined with `--link`, `--cc`, `--target` or `--lto`.

### Linking with a cross kit

`d6 build app.d6 --target=aarch64-linux-gnu` links a binary for another platform.

The compiled program moves between targets with the same word size and byte order (the
program image records both, and a mismatch is refused when it loads). What changes is the
runtime, which has to be compiled and linked for the target, with the target's own OpenSSL,
SQLite3, `libpq`, MariaDB client, zlib, `libcrypt` and libffi. A *cross kit* holds that runtime, built
once per target:

```sh
make release
make aot-kit-cross TARGET_TRIPLE=aarch64-linux-gnu SYSROOT=/opt/sysroots/aarch64 \
     CROSS_FLAGS_EXTRA='--gcc-install-dir=/opt/sysroots/aarch64/usr/lib/gcc/aarch64-redhat-linux/16'
./build/d6 build app.d6 --target=aarch64-linux-gnu
```

- **What it needs:** a C23 compiler that targets the triple (Clang 19+ with `--target`; the
  default is `CROSS_CC=clang`) and a **sysroot** holding the target's C library, headers and
  the libraries above. A distribution's own packages for that architecture, extracted into a
  directory, work. `CROSS_FLAGS_EXTRA` passes anything else the driver needs
  (`--gcc-install-dir`, `-fuse-ld=lld`).
- **Where kits go:** `build/aot-targets/TRIPLE`. `make install` copies each to
  `PREFIX/lib/diamond/aot/targets/TRIPLE`, which an installed `d6` searches first. A kit
  records its sysroot path, so the sysroot must still be there when `d6 build --target`
  links.
- **The host build is untouched:** the host generates the prelude snapshot, and reginold is
  rebuilt for the target from a scratch copy.
- **No JIT** on targets other than x86-64 glibc.
- **Testing:** `tests/cross_build_test.sh` (`make test-cross-build`) builds and runs a real cross
  binary when `DIAMOND_CROSS_SYSROOT`, `DIAMOND_CROSS_TARGET`, `DIAMOND_CROSS_FLAGS_EXTRA` and
  optionally `DIAMOND_CROSS_RUN` (an emulator such as `qemu-aarch64-static -L SYSROOT`) are set.

Unless the kit is static, the binary links the target's shared libraries, so it is as portable
as that sysroot's libraries.

### Static musl binaries

A musl target with `STATIC=1` produces a fully static executable that doesn't depend on the
target's libc, OpenSSL, SQLite, `libpq`, MariaDB client or zlib. It runs on any Linux of that
architecture, including a `FROM scratch` container.

`tools/musl_sysroot.sh` writes a sysroot with everything the kit links: the file tree of the
[portable d6](#the-portable-d6)'s builder image, an Alpine root with each library as a static
archive, plus MariaDB Connector/C (its authentication plugins linked in) and libxcrypt built
from pinned sources. It needs podman or docker. `--arch aarch64` (or `x86_64`) exports the
image for another architecture without running anything in it, so an x86-64 machine can build
a static arm64 kit; that image is pulled from ghcr.io, never built here.

```sh
tools/musl_sysroot.sh build/musl-sysroot
make aot-kit-cross TARGET_TRIPLE=x86_64-alpine-linux-musl SYSROOT="$PWD/build/musl-sysroot" STATIC=1 \
     CROSS_FLAGS_EXTRA="--gcc-install-dir=$PWD/build/musl-sysroot/usr/lib/gcc/x86_64-alpine-linux-musl/15.2.0 -rtlib=libgcc --unwindlib=libgcc"
./build/d6 build app.d6 --target=x86_64-alpine-linux-musl
```

For arm64, export with `--arch aarch64` and use `TARGET_TRIPLE=aarch64-alpine-linux-musl` and
that sysroot's `usr/lib/gcc/aarch64-alpine-linux-musl/...` directory. Linking another
architecture needs a linker for it, such as `-fuse-ld=lld` in `CROSS_FLAGS_EXTRA`.

- **Every built-in library works**, MySQL and MariaDB included. `BCrypt` works too: the kit
  links libxcrypt, since musl's own `crypt()` has no bcrypt. CI builds this kit and runs what
  it links, for x86-64 and arm64, on every pull request (`test-static-kit`).
- **Another sysroot** works if it holds the static archives: `libc.a`, `libssl.a` and
  `libcrypto.a`, `libsqlite3.a`, `libz.a`, `libpq.a` with `libpgcommon_shlib.a` and
  `libpgport_shlib.a`, `libmariadb.a`, `libucontext.a` (musl has no `ucontext`) and `libgcc.a`.
  `STATIC_PREFIXES` (default `/opt/xcrypt /opt/mariadb`) names directories inside the sysroot
  searched first for headers and libraries; `STATIC_LDLIBS` overrides the extra archives for a
  sysroot that names them differently.
- **A sysroot without MariaDB Connector/C**, such as a plain Alpine root (Alpine packages it
  only as a shared library): add `NO_MYSQL=1`, and `MySQL.open` raises `MySQLError` ("MySQL
  support is not compiled into this build").
- **Leaving out other libraries:** `NO_POSTGRES`, `NO_SQLITE`, `NO_ZLIB`, `NO_TLS` and
  `NO_CRYPTO` do the same for theirs, `NO_FFI` leaves out calls into C libraries (a static kit has them
  for the SQLite inside it only), and `MINIMAL=1` sets all seven. They work for ordinary
  builds too.
- **TLS** reads the host's CA certificates (`/etc/ssl`), so a minimal image still needs a
  certificate bundle for outbound HTTPS.
- **Static means musl on Linux.** glibc can't be static: its name lookups load shared
  libraries at run time. macOS has no static executables at all (Apple supports only linking
  its system library dynamically). FreeBSD could, but its packages lack the archives a static
  kit needs (no `libsqlite3.a`, no `libpgcommon_shlib.a` for `libpq.a`, and Connector/C's
  authentication plugins only as shared objects), so its builds link dynamically.
- **Without a compiler:** `d6 build --runtime=PATH` appends a program to the portable `d6`,
  which is static in the same way, and needs no kit or sysroot at all.

### The portable d6

The release tarballs, `d6-VERSION-linux-x86_64.tar.gz` and `d6-VERSION-linux-aarch64.tar.gz`
(what `mise use github:diamond-language/d6` installs), hold `d6`, `facet`, `d6-lsp` and `d6-dap` as
fully static musl executables that run on any Linux distribution of that architecture. Unpack
one and put its `bin/` on `PATH`. `tools/build_portable.sh` builds them.

```sh
tools/build_portable.sh           # build/portable/d6-VERSION-linux-$(uname -m).tar.gz
tools/test_portable_distros.sh    # packaging/tarball_smoke.sh on each distro
```

On every pull request and every release, CI runs them in clean Ubuntu 26.04, Debian 12, Fedora 44, Arch, Alpine
and openSUSE Leap containers: the smoke script, plus a `facet new` project that installs its
test cut from the registry and passes its tests.

How it is built:

- Inside an Alpine container (podman or docker), from the checkout's tracked files, so the
  host needs neither musl nor static libraries.
- The container is a builder image from `tools/ci_images/portable_builder/`: Alpine's
  packages, plus libxcrypt (for `BCrypt`) and MariaDB Connector/C built from pinned,
  checksummed source releases.
- The script pulls the image from `ghcr.io/diamond-language/d6-portable-builder`, tagged with a
  hash of the recipe, and builds it only when no image has that tag yet (the only time a
  portable build downloads anything). CI pushes the images it builds. `PORTABLE_BUILDER` names
  another image.
- Connector/C's authentication plugins are linked in (`caching_sha2_password`,
  `sha256_password`, `client_ed25519`, `parsec`, `dialog`, clear password), since a static
  binary can't load them later. Kerberos (`auth_gssapi`) is left out.

What works and what doesn't:

- Every built-in library works: SQLite, PostgreSQL, MySQL and MariaDB, TLS, zlib and the
  crypto calls. The Arel dialect tests pass against live MySQL 8, MariaDB 11 and PostgreSQL 16.
- The host still provides CA certificates in `/etc/ssl` (`cert.pem` or `certs/`) for TLS, and
  `curl` (plus `git` for Git sources) for `facet`.
- Compared with the packages:
  - the x86-64 build targets the baseline ISA (`-march=x86-64`), not x86-64-v3;
  - there's no JIT, which needs glibc (`DIAMOND_JIT=1` is ignored);
  - `d6 build` only appends, because the tarball carries no kit: `--link`, `--cc`, `--target`
    and `--lto` stop with "cannot locate d6 build files". The binaries it appends to are
    static like it, so they run on any Linux of the same architecture. With `--runtime` it
    appends to another `d6`, such as the portable `d6` for the other architecture.

## Building for another distribution

A binary links the build machine's OpenSSL, SQLite3, `libpq`, MariaDB client and glibc, so one
built on one distribution isn't guaranteed to run on another. glibc in particular is backward
but not forward compatible: a binary built against a newer glibc can need symbol versions an
older one lacks.

So build on the target's distribution and architecture: a local VM or a container matching
it. Don't compile on a small production host; build elsewhere and upload the binary.

### In a container

`docker/Dockerfile.ubuntu-build` is an example: an `ubuntu:26.04` image with the development
packages from [CONTRIBUTING.md](../CONTRIBUTING.md#build-and-test), and no source baked in.

Never build a live checkout in place through a read-write bind mount. Some build outputs (such
as `reginold/libreginold.a`) are tracked files outside `BUILD_DIR`, so a host build and a
container build sharing one directory can leave `make` reusing an object built for the other
platform. Instead:

1. Bind-mount the source **read-only**.
2. Copy it into the container's own writable layer when the container starts.
3. Build entirely inside that copy, with the container's own freshly built `d6`.
4. Copy only the finished binary out, through a second, **read-write** mount of a dedicated
   output directory.

Keep the AOT runtime cache outside the disposable copy (`AOT_CACHE_ROOT`) to reuse it between
runs. d6 fingerprints the runtime's inputs, so the cache stays safe when a fresh copy has older
timestamps.

### Set the CPU level

`make release` compiles with `-march=native`, which suits building for the machine you're on. A
VM or container isolates the OS and libraries, not the CPU, so a build there would still pick
up the build machine's exact CPU features.

For a binary that runs elsewhere, set a named ISA level instead:

```sh
make CFLAGS_RELEASE="-O3 -DNDEBUG -march=x86-64-v3" release
```

- `x86-64-v3` (AVX2, BMI2, FMA, LZCNT, MOVBE) runs on x86-64 machines from about 2013 (Intel
  Haswell) or 2015 (AMD Excavator) on, and keeps the speed `-march=native` gives:
  `bench/int_arithmetic.d6` takes about 3.9 s per iteration at the `x86-64` baseline and about
  0.5 s at `native` or `x86-64-v3`, since big-number arithmetic leans on BMI2 and ADX.
- It is d6's minimum supported level (see the Makefile's `CFLAGS_RELEASE` comment and the
  README's system dependencies), so an older target is unsupported, not just slower.
- Check the target first: `ssh target grep flags /proc/cpuinfo` should list `avx2`, `bmi2`
  and `fma`.

Matching the distribution and release still doesn't guarantee identical package versions, since
a VM or container can drift from the target's upgrades. Inspect the binary with `file` and
`ldd`, and smoke-test it on the target after uploading.

See the [roadmap](roadmap.md) for what's deferred here, such as 32-bit and big-endian targets
and static glibc output.
