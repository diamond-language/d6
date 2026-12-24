# sqlite3

SQLite databases.

<!-- doc-check: skip -->
```ruby
require_cut "sqlite3"

db = SQLite3.open("data.db")
db.query("SELECT 1 AS one")   # => [{"one": 1}]
db.close()
```

d6 3.0 will move its database drivers out of the language and into cuts. This release is for
d6 2.x, where `SQLite3` and `SQLite3Error` are built in: it adds no code, and the
[database guide](https://github.com/diamond-language/d6/blob/main/docs/databases.md#sqlite3)
describes the driver.

Add it now and your program is ready for 3.0:

```sh
facet add sqlite3
```

This writes `^1.0.0` in your `Cutfile`. After you move to d6 3.0, `facet update` fetches the 1.x
release that brings the driver. The calls stay the same.
