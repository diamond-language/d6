# d6 1.9.1

1.9.1 warns about code that changes meaning in 2.0, so you can move it now with a spelling
that works in both. The language is the same as in 1.9.0: every warning is about code that
still runs as before.

## Deprecation warnings

d6 2.0 makes five changes that alter what existing code does. From 1.9.1, each use d6 can
detect prints a warning on stderr with its file, line and column, and the spelling that means
the same in 1.x and 2.0:

```
app.d6:12:9: deprecated: HMAC.verify(data, key, signature) becomes HMAC.verify(key, data, signature) in 2.0, and the old order then returns false. Write HMAC.verify(key: k, data: d, signature: s)
```

| Changes in 2.0 | Warned about | Write instead |
|---|---|---|
| `HMAC.verify` takes `(key, data, signature)` | positional calls | `HMAC.verify(key: k, data: d, signature: s)` |
| `x.class()` returns the class | a method other than `to_s` on it; comparing it with a String literal | `x.class().to_s()` |
| `chr(code)` takes a code point | a code from 128 up | `[code].pack("C")` for a byte, `[code].pack("U")` for a character |
| `Hash#select` with a one-parameter block returns a Hash | a block that doesn't take `\|key, value\|` | `h.values().select()` |
| `File.delete` and `Dir.delete_tree` return the path, or `nil` | comparing the result with `true` or `false`; a method on it | `if File.delete(path)` |

The compiler reports the first two and the last when it compiles a program. A program that
runs from its bytecode cache prints them again. The `chr` and `Hash#select` warnings depend on
a value, so they print while the program runs, once per call site.

`DIAMOND_DEPRECATIONS=off` silences them. `DIAMOND_DEPRECATIONS=error` turns the first one
into an error, so a test run finds every remaining use. The language server marks deprecated
code in your editor. [Compatibility](compatibility.md#deprecation-warnings) lists exactly
what is detected and what isn't.

## Also in 1.9.1

- **Cuts updated.** Seven cuts used a form that now warns or that changes in 2.0. blobs
  0.1.1, cookies 0.2.11, graphql 0.4.1, live 0.1.1, logger 0.6.3, toml 0.1.5 and websocket
  0.2.9 use the lasting spelling. cookies 0.2.11 needs d6 1.9.0 or later.
- **Faster byte building.** `pack("C")` and `pack("C*")` on an Array of Ints write the bytes
  directly: a million bytes take about 8 ms, where 1.9.0 took about 350 ms.
- **Right lines after a `require`.** Runtime error traces and debugger stops reported a line
  too early for every `require` above them in the file.
- **Compile warnings on cached runs.** They print on every run, not only the first, and up to
  16 are listed instead of 4.
- **arel 0.35.11.** Prepared statements are cached for at most 16 connections per thread.

## Installing

[Getting started](getting-started.md#1-install) compares the ways to install d6. Packages
and tarballs are on the [release page](https://github.com/diamond-language/d6/releases/tag/v1.9.1).
