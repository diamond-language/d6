# Changelog

## Unreleased

- Highlighting for `=begin` ... `=end` block comments and the `=~` and `!~` operators.

## 0.9.0

- Highlighting for heredocs (`<<~NAME` and raw `<<~'NAME'`).
- Highlighting and auto-closing for single-quoted strings (`'...'`).
- Highlighting for `case`, `when`, `struct`, `sealed`, `protected`, `delegate`, `closure`,
  `__FILE__`, `__DIR__` and the built-in `Class`, `Range`, `Time`, `Channel`, `Tensor` and
  `Supervisor` types.
- Indentation: a new line indents after `def`, `class`, `if`, `do` and the other block
  openers, and `end`, `else`, `elsif`, `when`, `rescue` and `ensure` outdent.
- Completion while typing, and hover on more locals, from `d6-lsp` (see the d6 changelog).

## 0.8.0

- First Marketplace and Open VSX release, as `rolld6.d6`.
- Highlighting for `.d6` files and `.div` templates; diagnostics, hover, go-to-definition,
  outline, completion and workspace symbols from `d6-lsp`; debugging through `d6-dap`.
