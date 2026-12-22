# markdown_terminal

Markdown drawn for the terminal: headings, emphasis, inline code, links, lists with task
boxes, block quotes, code blocks, tables and rules, wrapped to a width and styled with the
[paint](https://github.com/diamond-language/d6/tree/main/packages/paint) cut. Use it for a
README in a CLI's help, release notes, or messages in a chat client. It ports the design
of Charm's [Glamour](https://github.com/charmbracelet/glamour) (MIT) to d6. Needs d6 2.5.0
or later.

```ruby
require_cut "markdown_terminal"

notes = "## 0.2.0\n\n- **Faster** startup\n- [x] Fixed `--help`"
MarkdownTerminal.render(notes, 40)   # => "  ## 0.2.0\n\n  • Faster startup\n  • [✓] Fixed --help"
```

Output that isn't a terminal gets no escape sequences, as above, so the same call prints
readable plain text into a pipe or a log. On a terminal, the dark theme colors headings,
code, links and quotes.

## Installation

A project needs a `Cutfile` first: `facet new` creates one along with the project, and
`facet init` adds one to an existing directory (see the [package guide](https://github.com/diamond-language/d6/blob/main/docs/packages.md)).
Then, from the project directory:

```sh
facet add markdown_terminal
facet install
```

This installs the cut, and paint with it; load it with `require_cut "markdown_terminal"`.

## Rendering

`MarkdownTerminal.render(source, width = 80, theme = nil)` returns the rendered text,
lines separated by `"\n"`. `width` counts the left margin. Paragraphs, list items and
quotes wrap at spaces; code blocks are cut, not wrapped, so code keeps its lines. A table
wider than `width` shortens its widest columns and ends cut cells in "…".

It reads the Markdown the [markdown](https://github.com/diamond-language/d6/tree/main/packages/markdown)
cut does:

- ATX headings (`#` to `######`), paragraphs, and hard breaks from two trailing spaces or
  a backslash;
- fenced (```` ``` ```` or `~~~`) and indented code;
- bullet and ordered lists, nested by indentation, with `[ ]` and `[x]` task boxes;
- block quotes, nested, with lazy continuation lines;
- tables with `:--`, `:-:` and `--:` alignment, and rules;
- inline code, links (shown with their URL), autolinks, images (shown as
  `Image: alt → url`), `**strong**`, `*emphasis*`, `~~strikethrough~~` and backslash
  escapes.

HTML is shown as text.

## Themes

`MarkdownTerminal::Theme.dark()` is the default. `light()` suits a light background,
`auto()` picks one by `Paint.dark_background?`, and `plain()` keeps the layout without
colors. `set(name, value)` returns a copy with one part changed:

```ruby
require_cut "markdown_terminal"

compact = MarkdownTerminal::Theme.plain().set("margin", 0).set("bullet", "-")
MarkdownTerminal.render("* tea\n* cake", 20, compact)   # => "- tea\n- cake"
```

The styles are `Paint::Style`s named `heading1` to `heading6`, `text`, `strong`,
`emphasis`, `strikethrough`, `code`, `code_block`, `link`, `link_text`, `image`, `quote`,
`rule`, `bullet_style`, `task`, `table_header` and `table_border`. The other settings are
`bullet` (`"•"`), `quote_bar` (`"│ "`), `rule_char` (`"─"`), `heading_prefix` (`true`
shows `## ` before level 2 and down), `code_indent` (2) and `margin` (2).

## Lower level

`MarkdownTerminal::Parser.new().parse(source)` returns the document as Hashes, one per
block, each with a `"type"`: `heading`, `paragraph`, `code`, `quote`, `list`, `rule`,
`table` or `html`. `MarkdownTerminal::Renderer.new(theme).document(blocks, width)` draws
them, and `MarkdownTerminal::Inline.new(theme).render(text)` styles one line of inline
Markdown.

## Differences from Glamour

- Code blocks aren't syntax highlighted.
- Themes are d6 values, not JSON style files, and colors follow `Paint.profile`.
- Footnotes, definition lists and setext headings (underlined with `===`) aren't read,
  matching the markdown cut.
