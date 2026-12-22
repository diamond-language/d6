# terminal_paint

Styles and layout for terminal output: colors, bold and other attributes, padding,
margins, borders, fixed widths and alignment, and blocks joined side by side or
stacked. It ports the design of Charm's [Lip Gloss](https://github.com/charmbracelet/lipgloss)
(MIT) to d6. Needs d6 2.5.0 or later.

```ruby
require_cut "terminal_paint"

card = TerminalPaint::Style.new()
  .bold()
  .foreground("#fafafa")
  .background("#7d56f4")
  .padding(1, 4)
  .width(22)
  .border(TerminalPaint::Border.rounded())
  .border_foreground(63)

puts(card.render("Hello, terminal"))
```

Output that isn't a terminal gets no escape sequences, so the same program prints
plain text into a pipe or a log, and tests compare plain strings.

## Installation

A project needs a `Cutfile` first: `facet new` creates one along with the project, and
`facet init` adds one to an existing directory (see the [package guide](https://github.com/diamond-language/d6/blob/main/docs/packages.md)).
Then, from the project directory:

```sh
facet add terminal_paint
facet install
```

This installs the cut into `cuts/terminal_paint/`; load it with `require_cut "terminal_paint"`.

## Styles

`TerminalPaint::Style.new()` makes an empty style. Every setter returns a new style and leaves
the old one alone, so a shared base can be varied:

```ruby
require_cut "terminal_paint"

base = TerminalPaint::Style.new().padding(0, 1)
base.width(8).align(:right).render("42")   # => "     42 "
base.render("42")                          # => " 42 "
```

- **Attributes:** `bold`, `faint`, `italic`, `underline`, `blink`, `reverse`,
  `strikethrough`. Each takes an optional `false` to turn it back off.
- **Colors:** `foreground` and `background` take an ANSI number from 0 to 255 (`205` or
  `"205"`), a hex string (`"#ff8800"` or `"#f80"`), or `TerminalPaint.adaptive(light, dark)`.
  Padding and alignment spaces get the background too.
- **Padding and margins:** `padding` and `margin` take one to four values, the way CSS
  does: all sides; vertical and horizontal; top, horizontal and bottom; or top, right,
  bottom and left. `padding_left(n)` and the like set one side.
- **Size:** `width(n)` is the block's width in columns, padding included but not the
  border or margin. Longer text wraps at spaces. `height(n)` is its least height in lines.
  `max_width(n)` and `max_height(n)` cut the finished block, border and margin included.
- **Alignment:** `align` (`:left`, `:center`, `:right`) places lines across the block, and
  `align_vertical` (`:top`, `:middle`, `:bottom`) places text in a taller one. Both also
  take a Float from 0.0 to 1.0.
- **Inline:** `inline()` renders on one line, without padding, margins, border or width,
  for a styled word inside a sentence.
- `inherit(other)` fills in what a style doesn't set from `other`. `get("width")` reads a
  setting back. `horizontal_frame()` and `vertical_frame()` give the columns and lines that
  padding, border and margin add, to subtract from the space you have.

`render(*parts)` joins its arguments with spaces and returns the styled block as one
String, lines separated by `"\n"`. A styled piece inside the text keeps its own look, and
the outer style picks up again after it.

## Borders

`border(border, *sides)` draws one of `TerminalPaint::Border.normal()`, `rounded()`, `thick()`,
`double()`, `block()`, `outer_half_block()`, `inner_half_block()`, `ascii()`, `markdown()`
or `hidden()`. The sides are given like padding, `true` or `false` for each:

```ruby
require_cut "terminal_paint"

TerminalPaint::Style.new().border(TerminalPaint::Border.double()).render("ok")   # => "╔══╗\n║ok║\n╚══╝"
TerminalPaint::Style.new().border(TerminalPaint::Border.normal(), true, false).render("ok")   # => "──\nok\n──"
```

`border_foreground` and `border_background` color it, one to four colors given like
padding. `TerminalPaint::Border.new` takes a Hash of the parts to make your own.

## Layout

- `TerminalPaint.join_horizontal(position, *blocks)` puts blocks side by side. `position`
  (`:top`, `:middle`, `:bottom`) says where shorter blocks sit.
- `TerminalPaint.join_vertical(position, *blocks)` stacks them. `position` (`:left`, `:center`,
  `:right`) says where narrower lines sit.
- `TerminalPaint.place(width, height, horizontal, vertical, text)` puts `text` in an area of
  spaces, as do `place_horizontal` and `place_vertical` in one direction.

```ruby
require_cut "terminal_paint"

box = TerminalPaint::Style.new().border(TerminalPaint::Border.normal())
TerminalPaint.join_horizontal(:top, box.render("a"), " ", box.render("b\nc"))   # => "┌─┐ ┌─┐\n│a│ │b│\n└─┘ │c│\n    └─┘"
```

## Tables, lists and trees

`TerminalPaint::Table` draws headers and rows inside a border. Cells may span several
lines, `style_func(callable)` styles each one (row `-1` is the header), `border_side`
turns lines on and off (`"row"` lines are off by default), and `width(n)` makes columns
shrink, wrapping their cells, or grow to fill `n` columns.

```ruby
require_cut "terminal_paint"

table = TerminalPaint::Table.new().headers("Lang", "Year").row("d6", "2026").border(TerminalPaint::Border.normal())
table.render()   # => "┌──────┬──────┐\n│ Lang │ Year │\n├──────┼──────┤\n│ d6   │ 2026 │\n└──────┴──────┘"
```

`TerminalPaint::List` takes Strings and nested lists, with `enumerator(:bullet)`, `:dash`,
`:asterisk`, `:arabic`, `:alphabet`, `:roman` or a callable. `TerminalPaint::Tree` takes a
root and children, Strings or trees, and draws branch lines:

```ruby
require_cut "terminal_paint"

TerminalPaint::List.new("Plan", TerminalPaint::List.new("Draft", "Ship").enumerator(:arabic)).render()   # => "• Plan\n  1. Draft\n  2. Ship"
TerminalPaint::Tree.new("src").child("main.d6", "lib.d6").enumerator(:rounded).render()   # => "src\n├── main.d6\n╰── lib.d6"
```

Each has `enumerator_style` and `item_style` (and the tree `root_style`) for colors.

## Measuring text

`TerminalPaint.width(text)` is the columns its widest line takes, `TerminalPaint.height(text)` its
lines, and `TerminalPaint.size(text)` both. They skip escape sequences and count wide
characters such as 日 as two. `TerminalPaint.strip`, `TerminalPaint.truncate` and `TerminalPaint.wrap` remove
escapes, cut a line to a width and wrap text, keeping escape sequences intact.

## Color profiles

`TerminalPaint.profile()` is the color support the output has: `:true_color`, `:ansi256`, `:ansi`
or `:none`. A color the profile can't show turns into the nearest one it can, so
`"#ff8700"` becomes palette color 208 on a 256-color terminal and bright yellow on a
16-color one. It's detected once:

- `:none` when `NO_COLOR` is set, `TERM` is `dumb`, or standard output isn't a terminal
  (unless `CLICOLOR_FORCE` is set to something other than `0`);
- `:true_color` when `COLORTERM` is `truecolor` or `24bit`;
- `:ansi256` when `TERM` mentions `256color`;
- `:ansi` otherwise.

`TerminalPaint.use_profile(:ansi256)` sets it instead, for a `--color` flag or a test, and
`TerminalPaint.use_profile(nil)` goes back to detecting. The setting belongs to the thread that
makes it, as class variables do in d6, so set it in each thread that renders.

`TerminalPaint.adaptive(light, dark)` picks a color by the terminal's background. That comes from
`COLORFGBG` when the terminal sets it; otherwise dark is assumed, and
`TerminalPaint.use_dark_background(false)` says otherwise.

## Differences from Lip Gloss

- Setters return new styles, as Lip Gloss's do, but names follow d6: `padding_left`,
  `border_foreground`, `join_horizontal`. Positions are symbols or Floats.
- Color profiles are detected from the environment, without querying the terminal.
