# terminal_widgets

Components for terminal programs: a text input and a text area, a scrolling viewport, a
list with filtering, a table, a file picker, a spinner, a progress bar, a stopwatch and a
timer, a paginator and key help, with mouse input. It ports the design of Charm's
[Bubbles](https://github.com/charmbracelet/bubbles) (MIT) to d6, and draws with the
[terminal_paint](https://github.com/diamond-language/d6/tree/main/packages/terminal_paint) cut. Needs d6 2.5.0 or later.

Every widget is a plain object with two methods that matter:

- `update(key)` takes one key name and returns `true` when the widget used it. Key names
  are the ones `Terminal::Keys` from the [terminal](https://github.com/diamond-language/d6/tree/main/packages/terminal) cut gives:
  `"up"`, `"enter"`, `"ctrl-c"`, `"a"`.
- `view()` returns what to draw, a String of lines.

Nothing here reads the keyboard or writes to the screen. Your loop does that, so a widget
is tested by feeding it keys and comparing its view, and several widgets share one screen:

```ruby
require_cut "terminal_widgets"

todo = TerminalWidgets::List.new(["Write docs", "Ship it"], 30, 10).title("Today")
todo.update("down")
todo.selected()   # => "Ship it"
```

`example/picker.d6` is a full-screen program that puts a list, a spinner and a progress
bar on a `Terminal::Screen`.

## Installation

A project needs a `Cutfile` first: `facet new` creates one along with the project, and
`facet init` adds one to an existing directory (see the [package guide](https://github.com/diamond-language/d6/blob/main/docs/packages.md)).
Then, from the project directory:

```sh
facet add terminal_widgets
facet add terminal
facet install
```

This installs the cut, and terminal_paint with it; load it with `require_cut "terminal_widgets"`. Add
terminal for `Terminal::Screen` and `Terminal::Keys`.

## A loop

Read keys, offer each one to the widget that has focus, act on the ones nobody used, and
draw. `TerminalWidgets.fit` pads every line to the screen's width, so a redraw covers the last one:

```ruby
require_cut "terminal"
require_cut "terminal_widgets"

def lines_for(view, rows, columns)
  placed = TerminalPaint.place(columns, rows, :left, :top, view)
  TerminalPaint.lines(placed).map() do |line| TerminalWidgets.fit(line, columns) end
end

keys = Terminal::Keys.new()
Terminal::Screen.open() do |screen|
  rows, columns = screen.size()
  list = TerminalWidgets::List.new(["red", "green", "blue"], columns, rows)
  loop do
    screen.draw(lines_for(list.view(), rows, columns))
    bytes = screen.read(100)
    break if bytes == nil
    pressed = bytes.empty?() && keys.pending?() ? keys.flush() : keys.feed(bytes)
    quit = false
    pressed.each() do |key|
      quit = true if !list.update(key) && key == "q"
    end
    break if quit
  end
end
```

## The widgets

**`TerminalWidgets::TextInput.new(prompt = "> ")`**: one line of text with a cursor. Typing
inserts; left, right, home, end, backspace and delete move and delete, as do the shell's
`ctrl-a`, `ctrl-e`, `ctrl-b`, `ctrl-f`, `ctrl-d`, `ctrl-k`, `ctrl-u` and `ctrl-w`.
`placeholder(text)`, `limit(n)`, `width(n)` (longer text scrolls), `echo(:password)` or
`echo(:none)`, and `focus` / `blur` for forms. Read it with `value()`; set it with
`set_value(text)`.

**`TerminalWidgets::Viewport.new(width, height)`**: a window onto longer text, set with
`content(text)`. Scrolls by line (up, down, `k`, `j`), page (page-up, page-down, `b`, `f`,
space), half page (`u`, `d`) and to either end (home, end). `at_top?`, `at_bottom?` and
`scroll_percent` say where it is.

**`TerminalWidgets::List.new(items, width, height)`**: items to pick from, Strings or Hashes with a
`"title"` and a `"description"`. Moves with up and down, pages with left and right, jumps
with home and end (`g`, `G`). `/` filters: type, then enter to keep the filter or escape
to drop it. Items containing the text come first, then those holding its letters in
order. `selected()` is the item under the cursor. `title`, `noun`, `show_descriptions`,
`show_help`, `extra_keys` and `styles` change how it looks.

**`TerminalWidgets::Table.new(columns, rows, height)`**: rows under a header, with a selected row.
`columns` are `[title, width]` pairs, and cells too wide end in "…". Moves by row, page
and half page, and to either end. `selected()` is the row under the cursor.

```ruby
require_cut "terminal_widgets"

table = TerminalWidgets::Table.new([["Cut", 8], ["Version", 7]], [["markdown", "0.1.3"], ["terminal", "0.1.3"]], 4)
TerminalPaint.lines(table.view())[2]   # => " markdown  0.1.3   "
```

**`TerminalWidgets::TextArea.new(width, height)`**: several lines of text. Enter starts a
line, long lines wrap at the width, and the view scrolls to the cursor. It takes the text
input's editing keys, with up and down moving by screen line and page-up and page-down by
a screen. `limit(n)` counts newlines too; `show_line_numbers`, `placeholder(text)`,
`value()`, `set_value(text)` and `cursor()` (`[line, character]`) do what they say.

**`TerminalWidgets::FilePicker.new(directory, width, height)`**: browses for a file.
Directories come first, with a `/`, and files show their size. Enter or right opens a
directory or picks a file, backspace or left goes up, and `.` shows dot files. After a
pick, `chosen()` is the path. `allowed([".md"])` limits the files shown, and
`directories_only` picks a directory instead.

**`TerminalWidgets::Stopwatch.new()`** and **`TerminalWidgets::Timer.new(seconds)`** count
up and down. Like the spinner they never read the clock: pass the time to `start(now)`,
`stop(now)` and `view(now)`, which shows `"4.2s"`, `"3m05s"` or `"1h02m03s"`. `s` starts
and stops either and `r` resets it, through `update(key, now)`. A timer is `done?(now)`
at zero.

```ruby
require_cut "terminal_widgets"

tea = TerminalWidgets::Timer.new(180).start(0.0)
tea.view(45.0)   # => "2m15s"
```

**`TerminalWidgets::Spinner.new(kind = :dot)`**: shows that work is going on. The kinds are
`:line`, `:dot`, `:mini_dot`, `:jump`, `:pulse`, `:points`, `:globe`, `:moon`, `:monkey`,
`:meter`, `:hamburger` and `:ellipsis`. Call `tick` every `interval` seconds and draw
`view`, or draw `at(seconds)` from the time the work began.

**`TerminalWidgets::Progress.new(width = 40, show_percentage = true)`**: `view(0.42)` draws the bar
42% full. It blends from purple to pink unless given `color(full, empty)` or
`gradient(start, finish)`; `characters(full, empty)` changes the blocks.

**`TerminalWidgets::Paginator.new(per_page = 10)`**: pages through `total_items(n)` items. Left and
right (`h`, `l`) turn pages, `bounds(n)` gives the slice of the current page, and `view`
shows dots (`•○○`) or, after `style(:numbers)`, `2/3`.

**`TerminalWidgets::Help`** shows bindings, `short_view(bindings)` on one line and
`full_view(groups)` in columns. Each widget's `keys()` gives its bindings.
`TerminalWidgets::Binding.new(keys, help_key, help)` makes your own, and `match?(key)` tests a
key against one.

## The mouse

Open the screen with `Terminal::Screen.open(:cells)` (terminal 0.2.0) and mouse events
arrive among the keys as `"mouse:..."` names. Pass them to `update` like any key: the
viewport, list, table and file picker scroll with the wheel. A click carries the screen
position, and only your program knows where each widget is drawn, so
`TerminalWidgets.click(key)` gives `[x, y]` and the list's and table's `click(row)` take
the row within the widget:

```ruby
require_cut "terminal_widgets"

list = TerminalWidgets::List.new(["one", "two", "three"], 20, 12)
x, y = TerminalWidgets.click("mouse:left:press:4:8")
list.click(y - 2)   # => true
list.selected()     # => "two"
```

`example/picker.d6` takes clicks and the wheel.

## Differences from Bubbles

- There is no runtime: widgets take key names and return Strings, and your program owns
  the loop. Time-based widgets (spinner, stopwatch, timer) take the time instead of
  sending messages.
- Widgets are mutable objects, and setters return the widget to chain.
- Mouse clicks go through `click(row)` with a row inside the widget, because widgets
  don't know where they are drawn.
