# Databases

[API reference](index.md) · Previous: [Networking](network.md) · Next: [Crypto and encoding](crypto.md)

The cuts `sqlite3`, `postgresql` and `mysql` bring a class each, with one shape: `execute` runs a statement that changes data
and returns the number of rows changed, and `query` returns the rows as an
Array of Hashes from column name to value. Pass values as `params`, never by
interpolating them into the SQL. A placeholder is `?` in all three drivers;
SQLite also accepts `:name` with a Hash. Bound values must be `Int`, `Float`,
`String`, `Bool` or `nil`; anything else raises `TypeError`, and the wrong
number of values raises `ArgumentError`. [Databases](../databases.md) has the
full type mappings.

```ruby
require_cut "sqlite3"

db = SQLite3.open(":memory:")
db.execute("CREATE TABLE people (id INTEGER PRIMARY KEY, name TEXT, age INTEGER)")
db.execute("INSERT INTO people (name, age) VALUES (?, ?)", ["Ada", 36])   # => 1
db.execute("INSERT INTO people (name, age) VALUES (:name, :age)", {"name": "Grace", "age": 45})
db.last_insert_row_id()                                                     # => 2
db.query("SELECT name, age FROM people WHERE age > ?", [40])   # => [{"name": "Grace", "age": 45}]
db.close()
```

## SQLite3

From the `sqlite3` cut. Errors raise `SQLite3Error`. Opening a database needs the `ffi`
sandbox capability.

### `SQLite3.open(path, mode = nil) -> SQLite3`

Opens the database at `path`, creating it if missing; `":memory:"` is a
private in-memory database. `mode` is `"r"` (read-only), `"rw"` (must exist)
or `"rwc"` (the default behaviour).

### `execute(sql, params = nil) -> Int`

Runs one statement and returns the number of rows it changed. A statement
that returns rows, other than a `PRAGMA`, raises `TypeError`; use `query`.
More than one statement in `sql` raises `SQLite3Error`.

### `query(sql, params = nil) -> Array`

Runs one statement and returns its rows.

### `prepare(sql) -> SQLite3Statement`

Compiles `sql` once for repeated use.

### `last_insert_row_id() -> Int`

The row ID of the latest successful `INSERT` on this connection.

### `close()`

Closes the connection. Closing again does nothing.

## Statement

What `SQLite3#prepare`, `PostgreSQL#prepare` and `MySQL#prepare` return. Each cut has its own
class for it (`SQLite3Statement`, `PostgreSQLStatement`, `MySQLStatement`). PostgreSQL and MySQL statements keep their connection
reachable and become invalid when it is explicitly closed. SQLite
statements stay usable after closing their connection.

### `execute(params = nil) -> Int`

### `query(params = nil) -> Array`

Run the statement with fresh `params`. PostgreSQL and MySQL bind positional
Arrays and use an omitted argument or `nil` for zero parameters. `execute`
returns the affected-row count. `query` returns rows with the connection's
usual decoding. [Reuse examples](../databases.md#reusable-postgresql-and-mysql-statements).

### `close()`

Releases the statement. Closing again does nothing.

```ruby
require_cut "sqlite3"

db = SQLite3.open(":memory:")
db.execute("CREATE TABLE t (n INTEGER)")
insert = db.prepare("INSERT INTO t (n) VALUES (?)")
[1, 2, 3].each() do |n|
  insert.execute([n])
end
insert.close()
db.query("SELECT SUM(n) AS total FROM t")   # => [{"total": 6}]
```

## PostgreSQL

From the `postgresql` cut. Errors raise `PostgreSQLError`. Connecting needs the `network`
sandbox capability.

<!-- doc-check: skip -->
```ruby
require_cut "postgresql"

db = PostgreSQL.open("postgresql://app:secret@localhost/app")
rows = db.query("INSERT INTO people (name) VALUES (?) RETURNING id", ["Ada"])
rows[0]["id"]
```

### `PostgreSQL.open(conninfo) -> PostgreSQL`

Connects with a libpq-style connection string: `"host=... dbname=... user=..."` or
a `postgresql://` URI.

### `execute(sql, params = nil) -> Int`

### `query(sql, params = nil) -> Array`

As for SQLite3. Integer, float, numeric, text and boolean columns become d6
values; other types come back as their text form.

### `prepare(sql) -> PostgreSQLStatement`

Prepares one SQL statement on this session. Pass positional `?` values as an
Array on each execution. The driver releases closed statements when the
connection is idle.

### `last_insert_row_id() -> Int`

The value of `lastval()`, the most recent sequence value on this connection.
Raises `PostgreSQLError` before any sequence has been used. Prefer
`INSERT ... RETURNING id`.

### `close()`

Closes the connection and invalidates its prepared statements.

## MySQL

From the `mysql` cut, for MySQL and MariaDB. Errors raise `MySQLError`. Connecting needs the
`network` sandbox capability.

<!-- doc-check: skip -->
```ruby
require_cut "mysql"

db = MySQL.open("localhost", "app", "secret", "app", 3306)
db.execute("UPDATE people SET age = age + 1 WHERE id = ?", [1])
```

### `MySQL.open(host, user, password, database, port, options = nil) -> MySQL`

Connects. `options` is a Hash with TLS settings and timeouts; the
[cut's README](../../packages/mysql/README.md#connecting) lists them.

### `execute(sql, params = nil) -> Int`

### `query(sql, params = nil) -> Array`

As for SQLite3. Integer and decimal columns become d6 values; dates, JSON and
other types come back as text.

### `prepare(sql) -> MySQLStatement`

Prepares one SQL statement on this session. Pass positional `?` values as an
Array on each execution. MySQL and MariaDB use the same API.

### `last_insert_row_id() -> Int`

The `AUTO_INCREMENT` value from the latest insert, or `0`.

### `close()`

Closes the connection and invalidates its prepared statements.
