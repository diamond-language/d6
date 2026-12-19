# gtk4

Experimental Linux GTK 4 forms for d6 2.5.0 with FFI enabled. Install GTK 4
and libffi development headers, then run from the d6 source tree.

```sh
make FFI=1 BUILD_DIR=build-ffi debug facet
FACET_BIN="$PWD/build-ffi/facet" bash tools/install_local_cuts.sh .
build-ffi/d6 packages/gtk4/example/greet.d6
```

Create a `Gtk4::Form` on the main thread. Add named entries and labels and
give each button a block. The form stacks widgets vertically in insertion
order. Use `text(name)` to read an entry and `set_label(name, text)` to
update a label. Call `run()` once. Its optional block runs after presentation.
Closing the window ends the loop and destroys the widgets, and the button
callbacks are disconnected and freed. For a form you never run, call
`destroy()` to do the same. A button's block may call `destroy()` too: it
takes effect once that block returns.

Run `DIAMOND_BIN="$PWD/build-ffi/d6" bash packages/gtk4/test.sh` on a desktop
to activate the button automatically and check the greeting, then run
`test/lifetimes_test.d6`, which destroys forms from inside clicks and runs
twenty forms in a row.
