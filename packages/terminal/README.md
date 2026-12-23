# terminal

Building blocks for full-screen terminal programs: key names from raw input,
text fitted to screen columns, and a screen that redraws only what changed.
Needs d6 1.4.0 or later.

```ruby
require_cut "terminal"

keys = Terminal::Keys.new()
Terminal::Screen.open() do |screen|
  loop do
    rows, columns = screen.size()
    screen.draw([Terminal::Cells.fit(" press q to quit", columns)] +
      Array.new(rows - 1, " " * columns))
    bytes = screen.read(200)
    break if bytes == nil
    pressed = bytes.empty?() && keys.pending?() ? keys.flush() : keys.feed(bytes)
    break if pressed.include?("q")
  end
end
```

## Installation

A project needs a `Cutfile` first: `facet new` creates one along with the project, and
`facet init` adds one to an existing directory (see the [package guide](https://github.com/diamond-language/d6/blob/main/docs/packages.md)).
Then, from the project directory:

```sh
facet add terminal
facet install
```

This installs the cut into `cuts/terminal/`; load it with `require_cut "terminal"`.

## Terminal::Keys

`feed(bytes)` returns the keys in the bytes read so far: `"a"`, `"日"`,
`"enter"`, `"tab"`, `"backspace"`, `"escape"`, `"ctrl-c"`, `"up"`, `"down"`,
`"left"`, `"right"`, `"home"`, `"end"`, `"insert"`, `"delete"`, `"page-up"`,
`"page-down"`, `"shift-tab"` and `"f1"` to `"f12"`. A key split across reads waits for the rest.
Modifiers held with those keys come in front: `"ctrl-left"`, `"shift-up"`. Alt held
with any other key comes as one key, `"alt-b"` or `"alt-backspace"`;
`Terminal::Keys.new(false)` reports `"escape"` and then the key instead, as before 0.3.0.
Text pasted with bracketed paste on comes as one key, `"paste:"` and the text, and focus
reports as `"focus-in"` and `"focus-out"`:

```ruby
require_cut "terminal"

Terminal::Keys.new().feed("\eb\e[1;5D\e[200~hi\e[201~")   # => ["alt-b", "ctrl-left", "paste:hi"]
```

A lone ESC could be the start of a sequence, so it waits too. When a read
comes back empty and `pending?` is true, call `flush`: the ESC becomes
`"escape"`.

## Terminal::Mouse

`Terminal::Screen.open(:cells)` turns on mouse events for clicks, the wheel and drags, and
`open(:all)` for every move as well. `Terminal::Keys` reports each event as a key,
`"mouse:BUTTON:ACTION:X:Y"`, among the others, and `Terminal::Mouse.parse(key)` reads it
into a Hash:

```ruby
require_cut "terminal"

keys = Terminal::Keys.new()
key = keys.feed("\e[<0;12;4M")[0]   # what a left click at column 12, row 4 sends
key                                  # => "mouse:left:press:11:3"
Terminal::Mouse.parse(key)["x"]      # => 11
```

BUTTON is `left`, `middle`, `right`, `none` (moving with no button held), `wheel-up`,
`wheel-down`, `wheel-left` or `wheel-right`, with `shift+`, `alt+` or `ctrl+` in front for
held modifiers. ACTION is `press`, `release`, `drag` or `move`. X and Y count columns and
rows from 0 at the top left. `Terminal::Mouse.event?(key)` tells mouse keys from the rest.

## Terminal::Cells

- `Terminal::Cells.fit(text, width)` cuts or pads `text` to exactly `width`
  columns, ending cut text in "…".
- `Terminal::Cells.wrap(text, width)` breaks `text` into lines no wider than
  `width`, at spaces where it can.

Both count columns with `String#display_width`, so wide characters such as 日
and emoji line up.

## Terminal::Screen

- `Terminal::Screen.open(mouse = nil, paste = false, focus = false) do |screen| ... end`
  runs the block in raw mode on the alternate screen, and restores the terminal however
  the block ends. `paste` turns on bracketed paste and `focus` focus reports.
  It raises `IOError` when standard input is not a terminal.
- `size()` is `[rows, columns]`.
- `read(wait)` returns the bytes that arrive within `wait` milliseconds: `""`
  if none do, `nil` when the terminal has gone away.
- `draw(lines)` draws one line per row, sending only the rows that changed.
  Each line should fill its row: `Cells.fit` makes that easy.
- `clear()` makes the next `draw` repaint everything, as after a resize.
- `write(text)` sends `text` as it is, for escape sequences of your own.

To wait on a socket as well as the keyboard, skip `read` and pass `STDIN` to
`IO.poll` next to the socket, then read the keys with `STDIN.readpartial(64)`.
To redraw on resize, trap the `WINCH` signal and call `clear` before the next
draw.

## Testing

`bash test.sh` checks the key decoding and text fitting. Run whatever uses
`Screen` by hand in a real terminal, or in tmux (`tmux send-keys` and
`tmux capture-pane`).
