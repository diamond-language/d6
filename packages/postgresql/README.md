# postgresql

PostgreSQL databases, over a TCP, TLS or Unix socket. It speaks PostgreSQL's protocol itself, so
libpq doesn't have to be installed.

**Experimental.** It needs d6 2.6.0 or later. d6 2.x already has a built-in driver with the
same API, so most programs don't need this cut yet. In d6 3.0 it is planned to take the
built-in driver's place.

<!-- doc-check: skip -->
```ruby
require_cut "postgresql"

db = PostgreSQL.open("postgresql://app:secret@localhost/app")
db.execute("CREATE TABLE IF NOT EXISTS people (id SERIAL PRIMARY KEY, name TEXT, age INT)")
db.execute("INSERT INTO people (name, age) VALUES (?, ?)", ["Ada", 30])
db.query("SELECT name FROM people WHERE age >= ?", [18])   # => [{"name": "Ada"}]
db.close()
```

It defines `PostgreSQL` and `PostgreSQLError`, replacing the built-in ones in a program that
loads it. Everything in the
[database guide](https://github.com/diamond-language/d6/blob/main/docs/databases.md) holds: `open`,
`execute`, `query`, `prepare`, `last_insert_row_id` and `close`, with the same parameters, results
and error messages.

## Connecting

`PostgreSQL.open` takes a libpq connection string: `"host=db user=app dbname=app"` or a
`postgresql://` URI, with several hosts if you like. What it leaves out comes from `PGHOST`,
`PGPORT`, `PGUSER`, `PGPASSWORD`, `PGDATABASE`, `PGSSLMODE` and the other usual variables. A host
that starts with `/` is the directory of a Unix socket.

Passwords work with SCRAM-SHA-256, MD5 and in the clear.

`sslmode` decides about TLS over TCP:

| `sslmode` | |
| --- | --- |
| `disable`, `allow` | No TLS |
| `prefer` (the default) | TLS if the server offers it with a certificate that verifies, otherwise none |
| `require`, `verify-ca`, `verify-full` | TLS, or the connection fails |

d6 never skips checking a certificate. A server with a private or self-signed one needs
`sslrootcert=/path/to/ca.pem`.

## Differences from the built-in driver

- libpq's `require` accepts any certificate, and its `prefer` uses TLS without checking. Here
  `require` checks, and `prefer` goes on without TLS when the check fails. Use `require` or
  `verify-full` for a server on another machine.
- Kerberos, `~/.pgpass` and service files aren't supported. A connection string that asks for a
  service file is refused.
- Notices from the server aren't printed.
- Stopping a supervised thread in the middle of a query closes its connection, and the server may
  finish the query.
