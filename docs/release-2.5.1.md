# d6 2.5.1

2.5.1 fixes a hang with MySQL and MariaDB, and a use-after-free in the experimental FFI.
The language and every API are the same as in 2.5.0.

## Fixes

- **A failed MySQL or MariaDB statement no longer hangs its next run.** d6 prepares every
  statement, and libraries such as Arel reuse a prepared statement for the same SQL. When a
  statement's result ended in an error, such as an `INSERT ... RETURNING` that hit a duplicate
  key, the next run of that statement waited forever for rows the server would never send.
  Mjolnir writes through `RETURNING` on MariaDB, so one "already taken" error froze the next
  insert of the same shape on that connection. The statement is now reset after the error.
- **FFI (experimental, source builds only):** a callback's block that freed its own
  `FFI::Callback` while C was calling it read freed memory once the block returned. The
  callback is now released after that call is over.

## Also since 2.5.0

These cut releases were published separately and need no new d6:

- **mjolnir 0.7.3.** `Mjolnir::Table` defines a table once and writes the `CREATE TABLE`
  that SQLite, PostgreSQL, MySQL and MariaDB each accept, and a `Table` is a migration step
  on its own. `Migrations.add_column`, `index?` and `missing_columns` cover changing a table
  later. See [the mjolnir README](https://github.com/diamond-language/d6/tree/main/packages/mjolnir#defining-tables).
- **mjolnir 0.7.1 and 0.7.2.** `query.select(field)` subqueries, `repo.pluck`, `upsert`
  with an expression such as a counter's `hits + 1`, and `Migrations.column?`, which makes a
  migration that adds a column work on PostgreSQL.
- **gtk4 0.1.x (experimental).** Native Linux forms with labels, text entries and button
  callbacks, for a d6 built with FFI. Forms free their callbacks when destroyed.
- The cuts catalog's install commands always name `https://cuts.rolld6.codes`.

## Installing

[Getting started](getting-started.md#1-install) compares the ways to install d6. Packages
and tarballs are on the [release page](https://github.com/diamond-language/d6/releases/tag/v2.5.1).
