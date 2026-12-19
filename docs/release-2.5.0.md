# d6 2.5.0

This release adds Linux desktop windows, experimental C bindings and build
feature checks in facet. There are no breaking changes under the
[compatibility policy](compatibility.md).

## Desktop windows

Install the matching `d6-lang-window` package alongside `d6-lang`, or build
the helper from source with `make window`. Only the helper needs GTK 4 and
WebKitGTK. Add the `window` cut to your project to open a web page and bind
d6 functions that the page can call with JavaScript's `d6.call`. Only pages
from the app's own origin can use the bridge.

## Experimental FFI

To call C libraries directly, install libffi development headers and build
from source with `make FFI=1 BUILD_DIR=build-ffi`. Release binaries leave FFI
disabled. The experimental `ffi` cut supports pointers, structs, unions,
bit-fields and callbacks. The source tree includes a native GTK 4 example
in `packages/ffi/example/gtk_counter.d6`.

## Installing cuts

facet warns when installing a cut marked `"experimental": true`. It checks
`"requires": ["ffi"]` against the running build even when installing from a
lockfile. Set `"d6": ">=2.5.0"` when using either key because earlier
versions reject them. See the [cut contract](cut-contract.md).

## Compiler and builds

The self-hosted compiler now uses the same field reads as the native
compiler for struct equality. It also matches native calls in 26 more
test programs, including block forwarding and generic method references.
Source builds now produce `build/d6`, `build/d6-lsp` and `build/d6-dap`
directly. The old `diamond` names remain available as symlinks.
