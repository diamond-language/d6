# REPL

Run `d6` with no file argument at a terminal to get the interactive REPL, with line editing,
history and Tab completion. (Without a terminal, plain `d6` prints its usage; see
[below](#without-a-terminal) for driving the REPL from a script.)

A browser version of the same session runs on [rolld6.codes](https://rolld6.codes), from the
WebAssembly build ([internal notes](internal/wasm.md)). It has only the page's own editing,
and no fibers, threads, sockets or databases.

## How input is evaluated

Each round reads one or more lines, then compiles the whole session so far plus the new input
as one program.

- **Unfinished input** (an unclosed block, say) gets a `... ` prompt for another line instead
  of an error.
- **After a successful compile**, the REPL prints the result and keeps the source, so later
  rounds see earlier definitions and variables. An object shows its fields, as `inspect` shows
  them (`#<Point x=1, y=2>`), or its class's own `inspect`. Strings and Symbols print bare.
- **A blank or comment-only line** at the prompt does nothing, and the prompt comes back.
  Inside an unfinished entry it's ordinary input.

## Keys

| Key | Does |
|---|---|
| Printable characters | Insert at the cursor |
| Left, Right | Move the cursor |
| Home, End | Jump to the start or end of the line |
| Backspace, Delete | Remove the character before or under the cursor |
| Up, Down | Step through history. The first Up stashes a line you haven't submitted, and Down past the newest entry brings it back, as in bash. |
| Tab | Complete the identifier or `receiver.method` at the cursor (see [Tab completion](#tab-completion)) |
| Ctrl-C | Discard the line and show a fresh prompt |
| Ctrl-D | Exit, on an empty line only; otherwise it does nothing |
| `exit` or `quit` | Exit, when typed alone as the first line of a statement |

- **Ctrl-C only clears input.** It doesn't interrupt a running evaluation. The REPL reads it as
  an ordinary byte instead of a `SIGINT`, so it has nothing to do with `Signal.trap`
  ([I/O](io.md)).
- **`exit` and `quit`** aren't language builtins, just words the REPL recognizes. Partway
  through a multi-line block they're ordinary identifiers, so they can't end a session by
  accident. They're case-sensitive, as in irb, pry and Python.

### Redrawing

Each edit redraws the prompt and input in full. Input wider than the terminal wraps onto more
rows, and the redraw returns to the prompt's row, clears to the end of the screen and rewrites
it all. The width is read on every redraw (80 if it can't be).

Known limits:

- A wide character, such as CJK text, counts as one column.
- Resizing the terminal while a wrapped line is showing can misplace redraws until the next
  prompt.
- A lone Escape press waits for the next byte, since there's no timeout to tell it apart from
  the start of an arrow key's sequence. Arrow and function keys send their bytes together, so
  this rarely matters.

Escape sequences the editor doesn't act on are read to the end and dropped, so their bytes
never land in the line.

## Tab completion

**Tab** uses the language server's completion engine, in the same process, so it offers what
an editor connected to `d6 lsp` would at the same spot.

- One match fills in the rest at the cursor.
- Several matches are listed below the prompt (unranked), and the prompt is redrawn; type more
  and press Tab again to narrow them.
- No match does nothing.

There's no menu to arrow through, and no completion in the plain fallback.

## History

History is kept in `$HOME/.diamond_history`, one line per entry.

- It is loaded at start, and each line is written as you submit it, so it survives a crash or
  `kill -9`.
- Without a usable `$HOME`, history still works for the session but isn't saved.
- Blank lines aren't recorded, and neither is an exact repeat of the previous entry.
- There's no size limit, in memory or on disk.

## Without a terminal

With standard input from a pipe or a file, `d6` with no arguments prints its usage and exits
64. Set `DIAMOND_FORCE_REPL=1` to start the REPL anyway, as `tests/repl_test.sh` does. It then
prints its prompt and reads plain lines: no editing, no history, no completion, and Ctrl-C
handled by the shell as usual. That keeps it predictable in scripts and tests:

```sh
printf '1 + 2\n' | DIAMOND_FORCE_REPL=1 d6
```
