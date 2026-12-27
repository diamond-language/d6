# sqlite3

SQLite databases, through the system's SQLite library.

It needs SQLite itself (`sqlite-libs` on Fedora, `libsqlite3-0` on Debian and Ubuntu; macOS has it).

This release is for d6 3.0, where it takes the place of the built-in driver of 2.x. On d6 2.x
`facet` installs 1.0.0, which uses that driver, so `^1.0.0` in your `Cutfile` works on both.

<!-- doc-check: skip -->
```ruby
require_cut "sqlite3"

db = SQLite3.open("data.db")
db.execute("CREATE TABLE IF NOT EXISTS people (id INTEGER PRIMARY KEY, name TEXT, age INTEGER)")
db.execute("INSERT INTO people (name, age) VALUES (?, ?)", ["Ada", 30])
db.query("SELECT name FROM people WHERE age >= :age", {"age": 18})   # => [{"name": "Ada"}]
db.close()
```

It defines `SQLite3` and `SQLite3Error`, replacing the built-in ones in a program that loads
it. Everything in the [database guide](https://github.com/diamond-language/d6/blob/main/docs/databases.md#sqlite3)
holds: `open`, `execute`, `query`, `prepare`, `last_insert_row_id` and `close`, with the same
parameters, results and errors.

## Differences from the built-in driver

- A connection keeps its last 64 statements compiled, so repeating the same SQL through
  `execute` or `query` is faster. Pass values as parameters: SQL with values written into it is
  a new statement every time.
- `--sandbox` counts it as `ffi`. The built-in driver had a category of its own, `database`.
- Error messages about parameters are worded differently. The error classes are the same.
