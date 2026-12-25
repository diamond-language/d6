# gtk4

Linux GTK 4 forms for d6 3.0. Install GTK 4, and libffi's development headers to build d6, then
run from the d6 source tree. On d6 2.x, `facet` installs 0.3.0, which needs a d6 built with `FFI=1`.

```sh
make release facet
FACET_BIN="$PWD/build/facet" bash tools/install_local_cuts.sh .
build/d6 packages/gtk4/example/greet.d6
```

Create a `Gtk4::Form` on the main thread. Each widget has a name, unique in
the form. The form stacks widgets in a column, in the order they are added.
Call `run()` once. Its optional block runs once the window is shown.

<!-- doc-check: skip -->
```ruby
form = Gtk4::Form.new("Tasks", 420, 520)
form.row("new") do
  form.entry("text", "", placeholder: "Something to do", expand: true) do
    add(form.text("text"))           # Enter pressed
  end
  form.button("Add") do add(form.text("text")) end
end
form.list("items")                   # scrolls, fills the space left
form.within("items") do
  form.row("item 1") do
    form.check("done 1", false) do |done| finish(1, done) end
    form.label("text 1", "Buy milk", expand: true)
    form.button("Delete", name: "delete 1") do form.remove("item 1") end
  end
end
form.run()
```

Widgets:

- `label(name, text)`: text. Read it with `label_text` and change it with `set_label`.
- `entry(name, text)`: one line of input. Its block runs on Enter, and
  `placeholder:` shows when it is empty. Read it with `text` and change it with `set_text`.
- `button(title)`: runs its block on each click. It is named after its title,
  or after `name:`.
- `check(name, checked)`: a check box, with an optional `label:`. Its block gets
  the new state. Use `checked?` and `set_checked` to read and change it.

- `text_area(name, text)`: text of any length, wrapped and scrolling, filling
  the space left. Its block runs after each change. `text` and `set_text` work
  as for an entry.

`expand: true` lets a label or entry take a row's spare width.

Layout:

- `row(name)`: the widgets its block adds sit side by side.
- `list(name)`: a scrolling column. Add rows to it later with `within(name)`.
- `remove(name)`: takes a widget out of the window, or a row or list with all
  its contents. Their blocks are disconnected and freed, and their names are
  free again. A button's block may remove its own row.

Use `set_class(name, style)` for GTK's style classes, such as `dim-label`,
`heading`, `title-1` to `title-4`, `suggested-action` and `destructive-action`.
Pass `false` as a third argument to take a class off, and use `class?` to check
for one.

The window:

- `title` and `set_title(title)`.
- `shortcut(keys)`: runs its block when `keys` are pressed anywhere in the
  window, before the focused widget sees them. `keys` is in GTK's form, such as
  `"<Control>s"` or `"<Control><Shift>z"`.
- `on_close`: runs its block when the window is about to close. The window
  closes only if the block returns true, for example to ask about unsaved changes.
- `every(ms)` and `after(ms)`: run a block on a timer, repeatedly or once, from
  the main loop. Both return an id for `stop`.

Dialogs wait for their answer, running the main loop meanwhile, so timers and
the window keep working:

- `confirm(message, detail:, buttons:, cancel:, default:)` returns the index of
  the chosen button.
- `open_file(title)` returns a path to open.
- `save_file(title, name:)` returns a path to save to.

Each returns `nil` once `cancel_dialog()` dismisses it.

`click(name)` clicks a button: its block has run by the time `click` returns.
`press(keys)` runs a shortcut's block. `activate(name)` does what the keyboard does. For an entry that is Enter. For a
button GTK first shows the press, then runs the block from `run()`'s loop about
a quarter of a second later.

Closing the window ends the loop and destroys the widgets, and every block is
disconnected and freed. For a form you never run, call `destroy()` to do the
same. A widget's block may call `destroy()` too: it takes effect once that
block returns.

Run `DIAMOND_BIN="$PWD/build/d6" bash packages/gtk4/test.sh` to check the
greeting example, then run the tests in `test/`. Outside CI it shows their
windows on a private Broadway display when `gtk4-broadwayd` is installed. That
keeps them from taking keyboard focus on your desktop. Set `GDK_BACKEND` to
choose a display yourself.
