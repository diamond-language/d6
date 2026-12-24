# mysql

MySQL and MariaDB databases, over a TCP, TLS or Unix socket. It speaks their protocol itself, so
no client library has to be installed.

**Experimental.** It needs d6 2.6.0 or later. d6 2.x already has a built-in driver with the
same API, so most programs don't need this cut yet. In d6 3.0 it is planned to take the
built-in driver's place.

<!-- doc-check: skip -->
```ruby
require_cut "mysql"

db = MySQL.open("127.0.0.1", "app", "secret", "app", 3306)
db.execute("CREATE TABLE IF NOT EXISTS people (id INT PRIMARY KEY AUTO_INCREMENT, name TEXT, age INT)")
db.execute("INSERT INTO people (name, age) VALUES (?, ?)", ["Ada", 30])
db.query("SELECT name FROM people WHERE age >= ?", [18])   # => [{"name": "Ada"}]
db.close()
```

It defines `MySQL` and `MySQLError`, replacing the built-in ones in a program that loads it.
Everything in the
[database guide](https://github.com/diamond-language/d6/blob/main/docs/databases.md#mysql) holds:
`open`, `execute`, `query`, `prepare`, `last_insert_row_id` and `close`, with the same parameters
and results. It is tested against MySQL 8.4 and MariaDB 11.

## Connecting

`MySQL.open(host, user, password, database, port, options = nil)`:

- `"localhost"` means the server's Unix socket. The cut looks where `MYSQL_UNIX_PORT` says and in
  the usual places, and uses TCP when there is none. Write `"127.0.0.1"` for TCP.
- A host that starts with `/` is the path of a socket.
- An empty database name selects none.

Connections are not encrypted unless you ask, as with the built-in driver. `options` is a Hash:

| Option | |
| --- | --- |
| `"tls" => true` | Encrypt, and check the server's certificate and host name |
| `"ca_file"`, `"ca_path"` | The authorities to trust instead of the system's, for a private or self-signed certificate |
| `"cert"`, `"key"` | A client certificate |
| `"connect_timeout_ms"`, `"read_timeout_ms"` | How long to wait |

Passwords work with `caching_sha2_password`, `sha256_password` and `mysql_native_password`, and
with `mysql_clear_password` over TLS or a Unix socket. MariaDB's `ed25519`, `parsec` and
`unix_socket` logins aren't supported.

## Differences from the built-in driver

- The built-in driver never encrypts. It has no `options`.
- A `BIGINT UNSIGNED` over 9223372036854775807 comes back whole. The built-in driver returns
  9223372036854775807.
- A prepared statement keeps working after its table gains or loses a column. In the built-in
  driver it fails and leaves the connection unusable.
- A procedure that fails after its first result raises, on MariaDB too.
- Messages about failed connections are worded differently.
