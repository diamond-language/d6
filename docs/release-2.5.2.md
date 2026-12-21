# d6 2.5.2

2.5.2 fixes two bugs in the language. Since 2.5.1, the cuts have also received a SQL injection
fix in arel and a stricter rate limiter in heimdall. The language and every API are the same as
in 2.5.1.

## Fixes

- **`dig` returns `nil` past the end of an Array, as documented.** `Array#dig` and `Hash#dig`
  are for lookups that may miss, but an Array index outside the Array raised `IndexError`
  instead. So `ARGV.dig(0)` failed in a program run with no arguments. Now every step of a
  `dig` treats an index outside the Array as missing, the same way it treats a missing Hash key.
- **A one-line if-expression after `return`, `break` or `next` no longer hides later methods.**
  After `return if ok then a else b end`, the compiler lost track of the singleton methods
  defined further down the class. Calling one of them from earlier in the class failed with
  "undefined class singleton method".

## Also since 2.5.1

These cut releases were published separately and need no new d6. Run `facet update` to get them.

- **arel 0.35.13: a security fix.** `Arel.function` wrote a String argument straight into the
  SQL. A function call built from user input, such as a search term passed to `instr` or
  `lower`, could therefore inject SQL. Plain arguments are now bound as parameters. Functions
  and scalar subqueries can also do arithmetic and be ordered on.
- **heimdall 0.2.1.** Rate limits are judged over the last full window, as a sliding window
  would judge them. Fixed windows reset at each boundary, so failures that straddled one got up
  to twice the limit before a lockout. Lockout messages and `Retry-After` now report the real
  wait.
- **mjolnir 0.7.4 and 0.7.5.** These releases add:
  - per-table character sets on MySQL and MariaDB;
  - `Repo#insert_or_ignore`, which inserts unless the row is already stored and says which
    happened;
  - `pluck` of several fields;
  - `Repo#rows`, which runs any Arel select.
- **gtk4 0.2.0 and 0.3.0 (experimental).** Native GTK 4 forms grew enough widgets for a small
  to-do app and a text editor:
  - rows and scrolling lists;
  - check boxes and multi-line text;
  - keyboard shortcuts and timers;
  - confirm and file dialogs.

## Installing

[Getting started](getting-started.md#1-install) compares the ways to install d6. Packages
and tarballs are on the [release page](https://github.com/diamond-language/d6/releases/tag/v2.5.2).
