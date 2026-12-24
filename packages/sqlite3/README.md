# sqlite3

SQLite databases, through the system's SQLite library.

**Experimental.** It needs d6 3.0, or d6 2.6.0 or later built with `make FFI=1`, and SQLite itself
(`sqlite-libs` on Fedora, `libsqlite3-0` on Debian and Ubuntu; macOS has it). d6 2.x
already has a built-in driver with the same API, so most programs don't need this cut yet.
In d6 3.0 it is planned to take the built-in driver's place.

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
- `--sandbox` counts it as `ffi`, not `database`.
- Error messages about parameters are worded differently. The error classes are the same.
