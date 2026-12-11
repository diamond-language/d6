# d6 2.3.0

2.3.0 lets `d6 build` make a standalone binary with no C compiler, for this machine or
for another CPU. Nothing in it is **Breaking** under the [compatibility policy](compatibility.md):
a build that linked before still works with `--link`.

## `d6 build` without a C compiler

- **Appending is the default.** `d6 build` copies the `d6` executable and appends the
  compiled program to the end of the copy. It needs no `gcc`, no development packages and
  no AOT kit, so a `d6` from a package, a tarball or mise can build binaries as it comes.
- **What the binary needs** is what that `d6` needs:
  - from a package, the distribution's shared libraries, at the package's CPU level
    (x86-64-v3 for amd64);
  - from the [portable d6](deployment.md#the-portable-d6), nothing beyond the kernel.
- **Faster binaries.** Appended binaries ran 9-19% faster than linked ones on six of
  seven `bench/` programs (regexp_match was level). `d6` is profile-guided and built for
  a newer CPU level, while the linking kit's runtime is plain `-O2` for the baseline.
- **Linking is still there.** `--link` links with a C compiler as before; so do `--cc`,
  `--target` and `--lto`, and a debug build of `d6`. `--append` insists on appending.
- **Platforms.** Appending works on Linux and FreeBSD. macOS always links.
- **Stripping** an appended binary removes its program; it then exits 74 saying so.

[How a binary is made](deployment.md#how-a-binary-is-made) has the details.

## Building for another CPU

`d6 build --runtime=PATH` appends the program to another `d6` of the same version, such
as the arm64 `d6` from a release tarball:

```sh
tar -xzf d6-2.3.0-linux-aarch64.tar.gz
d6 build app.d6 -o app-arm64 --runtime=d6-2.3.0-linux-aarch64/bin/d6
```

- It works from any host, macOS included, for a Linux or FreeBSD target.
- No cross compiler or kit is needed.
- A `d6` of another version, or a file that isn't `d6`, is refused with exit status 74.
  `d6` executables from before 2.3.0 can't be used.

[Appending to a d6 for the target](deployment.md#appending-to-a-d6-for-the-target)
describes it.

## Cut releases

None since 2.2.0.

## Installing

[Getting started](getting-started.md#1-install) compares the ways to install d6. Packages
and tarballs are on the [release page](https://github.com/diamond-language/d6/releases/tag/v2.3.0).
The extension is `rolld6.d6` on the Visual Studio Marketplace.
