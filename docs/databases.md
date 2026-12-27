# Databases

[I/O and native services](io.md) · Previous: [Networking and signals](networking.md) · Next: [Time](time.md)

d6 reaches databases through three cuts: `sqlite3`, `postgresql`, and `mysql` (which also
talks to MariaDB). Their classes, `SQLite3`, `PostgreSQL` and `MySQL`, share one shape:
`open`, then `execute`, `query`, `prepare`, `last_insert_row_id` and `close`, with `?`
placeholders in every driver.

- The [`database_config` package](../packages/database_config/README.md) opens any of them
  from a JSON configuration.
- The [database benchmark](../bench/databases/README.md) is a reproducible Podman
  comparison of the networked drivers.
- The [Database API reference](api/database.md) lists every method.

| | SQLite3 | PostgreSQL | MySQL / MariaDB |
|---|---|---|---|
| Opened with | a file path | a libpq conninfo String | five positional arguments |
| C library | system `libsqlite3`, through FFI | none | none |
| Placeholders | `?` or `:name` | `?` (translated to `$1`, `$2`...) | `?` |
| Errors | `SQLite3Error` | `PostgreSQLError` | `MySQLError` |
| `last_insert_row_id` | `sqlite3_last_insert_rowid` | `SELECT lastval()` | the last `AUTO_INCREMENT` value |

## The database cuts

Add the cut for your database and require it before you open one:

```sh
facet add sqlite3
```

<!-- doc-check: skip -->
```ruby
require_cut "sqlite3"

db = SQLite3.open("data.db")
```

`facet new <kind> <path> -d <adapter>` creates a project with both in place.

### Moving from d6 2.x

The drivers were built into d6 until 3.0. The same cuts exist for d6 2.x, where they use the
built-in drivers, so a program can load them first and move to 3.0 later. d6 2.6 warns about
a program that opens a database without its cut:

1. On 2.x, run `facet add sqlite3` (or `postgresql`, `mysql`) and add the `require_cut` line.
2. On 3.0, run `facet update` to fetch the release that brings the driver.

[Upgrading to 3.0](release-3.0.0.md) has every step and what changes. Method names, results and
error classes are the same. Each cut's README lists what differs:
[sqlite3](../packages/sqlite3/README.md#differences-from-the-built-in-driver),
[postgresql](../packages/postgresql/README.md#differences-from-the-built-in-driver) and
[mysql](../packages/mysql/README.md#differences-from-the-built-in-driver).

## SQLite3

```ruby
require_cut "sqlite3"

db = SQLite3.open("data.db")
db.execute("CREATE TABLE people (id INTEGER PRIMARY KEY, name TEXT, age INTEGER)")
db.execute("INSERT INTO people (name, age) VALUES (?, ?)", ["Ada", 30])
db.execute("INSERT INTO people (name, age) VALUES (:name, :age)", {"name": "Grace", "age": 40})
id = db.last_insert_row_id()
db.query("SELECT * FROM people WHERE age >= ?", [18])
# => [{id: 1, name: Ada, age: 30}, {id: 2, name: Grace, age: 40}]

insert = db.prepare("INSERT INTO people (name, age) VALUES (?, ?)")
insert.execute(["Linus", 50])
insert.execute(["Ester", 60])
insert.close()

readonly = SQLite3.open("data.db", "r")
readonly.query("SELECT * FROM people")
readonly.close()

db.close()
```

### Opening

`SQLite3.open(path)` opens the file, creating it if it is missing (sqlite3's default). The
cut loads the system's `libsqlite3` when the program first uses it. The static tarball, which
can't load libraries, has SQLite inside.

`SQLite3.open(path, mode)` takes a `mode` String instead:

- `"r"`: read-only; the file must exist.
- `"rw"`: read-write; the file must exist.
- `"rwc"`: read-write, created if missing (the same as leaving `mode` out).

Any other `mode`, or one that isn't a String, raises `TypeError`, as `File.open` does. A
failed open raises `SQLite3Error`. Every error this driver raises (a bad statement, a bind
or step failure) is a `SQLite3Error`, so one `rescue` covers them all.

### Methods

- `.execute(sql, params = nil)` runs one statement and returns the number of rows it
  changed (`sqlite3_changes`), for `INSERT`, `UPDATE`, `DELETE` and DDL.
  - A statement that returns rows (a `SELECT`) raises `TypeError` rather than throwing
    the rows away; use `.query` for those.
  - `PRAGMA` settings (`journal_mode`, `busy_timeout`) are allowed, though SQLite echoes
    their new value back as a row.
- `.query(sql, params = nil)` runs one statement and returns every row as an `Array` of
  Hashes (column name to typed value).
- `.prepare(sql)` compiles `sql` once and returns a reusable [statement](#statement),
  so repeated runs skip the parse and planning cost.
- `.last_insert_row_id()` returns the `Int` rowid of the last successful `INSERT` on this
  connection.
- `.close()` can be called more than once, like `File#close`.

Each call takes exactly one statement. `sqlite3_prepare_v2` would compile the first and
quietly skip the rest, so `.execute`, `.query` and `.prepare` raise `SQLite3Error` when
anything but whitespace follows it.

### Parameters

`params` is how a value gets into a query safely. Never interpolate a value into the SQL
string.

- An `Array` binds by position to `?` placeholders.
- A `Hash` binds by name to `:name` placeholders: the key `"name"` fills `:name`. The
  `@name` and `$name` spellings are not recognized.

Errors:

- The wrong number of parameters raises `ArgumentError`, and so does a Hash key with no
  matching `:name` placeholder.
- A Hash key that isn't a String raises `TypeError`.
- A value other than `Int`, `Float`, `String`, `Bool` or `Nil` raises `TypeError`, and so
  does a `params` that is neither an `Array` nor a `Hash`.

| d6 → sqlite3 (`params`) | sqlite3 → d6 (`query` results) |
|---|---|
| `Int` → `sqlite3_bind_int64` | `INTEGER` → `Int` |
| `Float` → `sqlite3_bind_double` | `FLOAT` → `Float` |
| `String` → `sqlite3_bind_text` | `TEXT`/`BLOB` → `String` (a d6 `String` is already raw bytes) |
| `Bool` → bound as `Int` 0/1 | `NULL` → `Nil` |
| `Nil` → `sqlite3_bind_null` | |

### Statement

`db.prepare(sql)` returns a `SQLite3Statement`, with the same one-statement rule as `.execute`.

- `.execute(params = nil)` and `.query(params = nil)` take the same `params` and return
  the same values as the connection's methods. Each call first resets the statement and
  clears its old bindings, so a value from a previous call is never reused by accident.
- `.close()` can be called more than once. Closing the statement, collecting it, or
  shutting down the VM releases the native statement.

A statement can outlive its connection. You can let the connection go out of scope, or
`close()` it, and keep using the statement. `close()` uses `sqlite3_close_v2`, which waits
to close the real connection until its last statement is finalized.

### How it works

The cut calls SQLite through [FFI](../packages/ffi/README.md), so `--sandbox` counts it as `ffi`.
A closed connection rejects every other call, and the collector closes one that is unreachable
but still open. A connection keeps its last 64 statements compiled, so repeating the same SQL
is fast.

## Reusable PostgreSQL and MySQL statements

`PostgreSQL#prepare(sql)` and `MySQL#prepare(sql)` return a statement compiled in the
connection's server session, a `PostgreSQLStatement` or a `MySQLStatement`. MySQL and MariaDB use the same interface. Write the SQL and
positional `?` parameters you would pass to the connection's `execute` or `query`.

<!-- doc-check: skip -->
```ruby
require_cut "postgresql"

db = PostgreSQL.open(ENV["DATABASE_URL"])
insert = db.prepare("INSERT INTO people (name, age) VALUES (?, ?)")
insert.execute(["Ada", 30])
insert.execute(["Grace", 36])
insert.close()
db.close()
```

This works with either database, given a `people` table with `name` and `age` columns.

<!-- doc-check: skip -->
```ruby
lookup = db.prepare("SELECT name FROM people WHERE age >= ? ORDER BY name")
begin
  adults = lookup.query([18])
  seniors = lookup.query([65])
ensure
  lookup.close()
end
```

- Each call takes fresh arguments. Leaving them out, or passing `nil`, means no
  parameters.
- `execute` returns the affected row count, and `query` returns rows decoded by the
  connection's usual rules.
- A MySQL procedure returns the rows of its first result set. The driver drains the
  remaining result sets before the statement or connection is used again.

Lifetimes:

- Closing a network statement can be done more than once.
- A reachable statement keeps its connection alive, and closing the connection
  invalidates its statements.
- The collector queues an abandoned statement, and it is released before a later
  operation. PostgreSQL releases those names when the session is idle, so closing a
  statement inside a transaction sends no SQL on that transaction.
- PostgreSQL statement names starting with `d6_statement_` are reserved.

Prepare new statements when you replace a connection. Arel caches statements on the
connection that prepared them, and executes directly when a connection has no `prepare`.
See the [Database API reference](api/database.md#statement).

## PostgreSQL

<!-- doc-check: skip -->

```ruby
require_cut "postgresql"

db = PostgreSQL.open("host=localhost dbname=myapp user=myuser password=secret")
db.execute("CREATE TABLE people (id SERIAL PRIMARY KEY, name TEXT, age INT)")
db.execute("INSERT INTO people (name, age) VALUES (?, ?)", ["Ada", 30])
id = db.last_insert_row_id()
db.query("SELECT * FROM people WHERE age >= ?", [18])
# => [{id: 1, name: Ada, age: 30}]
db.close()
```

### Opening

`PostgreSQL.open(conninfo)` connects over TCP, TLS or a Unix socket. It takes libpq's
connection strings: the keyword form
(`"host=... port=... dbname=... user=... password=..."`) and
`postgresql://user:pass@host:port/dbname` URIs. The
[cut's README](../packages/postgresql/README.md#connecting) covers `sslmode`, the `PG...`
environment variables and what isn't supported. A failed connection raises
`PostgreSQLError`, as does every other failure in this driver.

### Methods

- `.execute(sql, params = nil)` runs one statement and returns the number of rows it
  affected. A statement that reports no count (`CREATE TABLE`) returns
  `0`.
- `.query(sql, params = nil)` returns every row as an `Array` of Hashes, like
  `SQLite3#query`.
- `.prepare(sql)` returns a [reusable statement](#reusable-postgresql-and-mysql-statements).
- `.last_insert_row_id()` runs `SELECT lastval()`, which covers a `serial` or
  `GENERATED ALWAYS AS IDENTITY` column. It raises `PostgreSQLError` if no sequence has
  been used on this connection yet. For a specific insert's id, prefer
  `INSERT ... RETURNING id` through `.query()`.
- `.close()` can be called more than once.

PostgreSQL refuses more than one SQL command per call, and that refusal surfaces as a
`PostgreSQLError`.

### Parameters

`params` is an `Array` bound by position. PostgreSQL wants `$1`, `$2`...
placeholders, but d6 keeps `?` so the same SQL works in every driver (the
[`arel` package](../packages/arel/README.md) relies on that). The driver rewrites each `?`
to `$N` before sending:

- A `?` inside a single-quoted string literal is left alone (`''` is an escaped quote).
- Every other `?` is a placeholder. PostgreSQL's JSONB "key exists" `?` operator therefore
  can't be used in a call that passes `params`.

The wrong number of parameters raises `ArgumentError`. A value other than `Int`, `Float`,
`String`, `Bool` or `Nil` raises `TypeError`; that includes an `Int` too big for 64 bits,
as in SQLite3.

| d6 → Postgres (`params`, text format) | Postgres → d6 (`query` results, by OID) |
|---|---|
| `Int` → decimal text | `int2`/`int4`/`int8` → `Int` |
| `Float` → `%.17g`, or `Infinity`/`-Infinity`/`NaN` | `float4`/`float8`/`numeric` → `Float` (lossy for a `numeric` outside `Float` precision) |
| `String` → passed through unchanged | `text`/`varchar`/`bpchar` → `String` |
| `Bool` → `"true"`/`"false"` | `bool` → `Bool` |
| `Nil` → SQL `NULL` | `NULL` → `Nil` |
| | any other type (`date`/`timestamp`/`json`/`jsonb`/`uuid`/`bytea`/arrays/...) → PostgreSQL's text form, as a `String` |

Other types arrive as text on purpose. `bytea`, for example, stays in
PostgreSQL's hex spelling (`\x...`) rather than raw bytes.

### How it works

The cut speaks PostgreSQL's protocol itself, in d6. Connections are synchronous, parameters
positional, and results decoded from text. A closed connection rejects other calls. Arel's
PostgreSQL visitor uses this driver and its statement cache.

## MySQL

<!-- doc-check: skip -->

```ruby
require_cut "mysql"

db = MySQL.open("localhost", "myuser", "secret", "myapp", 3306)
db.execute("CREATE TABLE people (id INTEGER PRIMARY KEY AUTO_INCREMENT, name TEXT, age INT)")
db.execute("INSERT INTO people (name, age) VALUES (?, ?)", ["Ada", 30])
id = db.last_insert_row_id()
db.query("SELECT * FROM people WHERE age >= ?", [18])
# => [{id: 1, name: Ada, age: 30}]
db.close()
```

### Opening

`MySQL.open(host, user, password, database, port, options = nil)` connects to MySQL or MariaDB
over TCP, TLS or a Unix socket.

- The first five arguments are all required, as separate fields rather than a connection
  string.
- `options` turns on TLS and sets timeouts; see the
  [cut's README](../packages/mysql/README.md#connecting).
- `port` has no default, because `3306` versus a nonstandard port is an easy choice to get
  wrong silently.
- A failed connection raises `MySQLError`, as does every other failure in this driver
  (an unreachable host, bad credentials, a malformed statement).

### Methods

- `.execute(sql, params = nil)` prepares and runs one statement with real binary parameter
  binding (not string escaping), and returns the affected row count.
- `.query(sql, params = nil)` returns every row as an `Array` of Hashes, like the other
  drivers.
- `.prepare(sql)` returns a [reusable statement](#reusable-postgresql-and-mysql-statements).
- `.last_insert_row_id()` returns the connection's last `AUTO_INCREMENT` value.
  On a connection that hasn't inserted anything it returns `0`
  rather than raising.
- `.close()` can be called more than once.

The connection never turns on multiple statements, so a second statement after a
semicolon is a syntax error, raised as `MySQLError`.

### Parameters

`params` is an `Array` bound by position. MySQL already spells its placeholders `?`, so
nothing is rewritten. The wrong number of parameters raises `ArgumentError`, and a value
other than `Int`, `Float`, `String`, `Bool` or `Nil` raises `TypeError`.

| d6 → MySQL (`params`, prepared-statement binary protocol) | MySQL → d6 (`query` results, by field type) |
|---|---|
| `Int` → `MYSQL_TYPE_LONGLONG` | `TINY`/`SHORT`/`LONG`/`LONGLONG`/`INT24`/`YEAR` → `Int` |
| `Float` → `MYSQL_TYPE_DOUBLE` | `FLOAT`/`DOUBLE`/`DECIMAL`/`NEWDECIMAL` → `Float` |
| `String` → `MYSQL_TYPE_STRING` | `STRING`/`VAR_STRING`/`BLOB`/anything else → the raw `String` its text form decodes to |
| `Bool` → `MYSQL_TYPE_TINY` (`0`/`1`) | (no native boolean type — see below) |
| `Nil` → `MYSQL_TYPE_NULL` | `NULL` → `Nil` |

- Dates, times, JSON and bit fields arrive as MySQL's text spelling, on purpose.
- MySQL has no boolean type. `TINYINT(1)` is only a convention that the protocol can't
  tell apart from any other `TINYINT`, so every integer column decodes as `Int`, as in
  SQLite3.

### How it works

The cut speaks the MySQL protocol itself, in d6. Arel has two
visitors on this driver: `Arel::MySQLVisitor`, checked against a live MySQL 8 server, and
`Arel::MariaDBVisitor`, checked against MariaDB 11. MariaDB gets its own visitor because
it differs enough (MariaDB-only `RETURNING`, different upsert and pagination) to need its
own rendering. Connection pooling is out of scope.
