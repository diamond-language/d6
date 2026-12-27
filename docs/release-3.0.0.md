# d6 3.0.0

d6 3.0 moves the SQLite, PostgreSQL and MySQL drivers out of the language and into cuts, the
packages facet installs. Programs that don't use a database run on 3.0 without changes, unless
they use one of the [names, settings or build options](#other-changes-that-can-affect-you) that
went with the drivers.

Every ordinary build can now also call C libraries, and programs can talk over Unix sockets.

## Upgrading a program that uses a database

You can do the first two steps on 2.6 and deploy them before you upgrade.

1. **On 2.6, add the cut for your database** with `facet add sqlite3` (or `postgresql`, `mysql`),
   and load it before the program opens a database:

   <!-- doc-check: skip -->
   ```ruby
   require_cut "sqlite3"
   ```

2. **Run your tests on 2.6 with `DIAMOND_DEPRECATIONS=error`.** The run stops at each database
   opened without its cut. A database opened inside an installed cut, such as mjolnir, isn't
   reported; step 3 takes care of it.
3. **Install 3.0, then run `facet update`** and commit the new `Cutfile.lock`. The `^1.0.0` that
   `facet add` wrote needs no change. This lock is for 3.0: go back to the old one if you go back
   to 2.x.
4. **Check that SQLite's library is on every machine that runs the program,** if it uses SQLite:
   `libsqlite3-0` on Debian and Ubuntu, `sqlite-libs` on Fedora. See [SQLite's
   library](#sqlites-library).
5. **Run your tests on 3.0** and read the changes below for your database.

Without step 3 the program doesn't compile, even though it has its `require_cut`, because the cut
for 2.x is still installed. `facet install` keeps the old version, since the lock names it:

```
app.d6:2:6: error: undefined constant 'SQLite3': add `require_cut "sqlite3"`, after `facet add sqlite3`; if it is there, run `facet update`
```

## What changes with the cuts

The methods, results and error classes are the same: `SQLite3.open`, `query`, `execute`, `prepare`
and the rest work as they did. These things differ.

### Every database

- **Prepared statements have their own types.** The type name `Statement` is gone. Annotations
  name `SQLite3Statement`, `PostgreSQLStatement` or `MySQLStatement`.
- **The sandbox category `database` is gone.** PostgreSQL and MySQL count as `network`. SQLite
  counts as `ffi`, and allowing `ffi` gives up the sandbox, because a C library can do anything the
  process can. `DIAMOND_SANDBOX_ALLOW=database` now allows nothing.
- **Some error messages are worded differently.** Code that rescues the error classes is
  unaffected; code that compares message text may need a change.

### SQLite's library

The `sqlite3` cut loads the system's SQLite library when a program first uses it. The d6 packages
recommend it, so it is normally installed with them. Look out for:

- container images built with `--no-install-recommends`
- servers that run a program made with `d6 build` and have no d6 package

The static tarball has SQLite inside, and so do the programs its `d6 build` makes.

### PostgreSQL

The cut is written in d6 and doesn't use libpq.

- **`sslmode=require` checks the server's certificate.** libpq's accepts any. For a server with a
  private certificate, name the authority with `sslrootcert`, or the connection fails.
- **`sslmode=prefer`, the default, can go on without TLS.** It does so when the certificate doesn't
  pass the check. Use `require` or `verify-full` for a server on another machine.
- **Kerberos logins, `~/.pgpass` and service files aren't supported.** Put the password in the
  connection string or in `PGPASSWORD`.

### MySQL and MariaDB

The cut is written in d6 and doesn't use a client library.

- **MariaDB's `ed25519` and `parsec` logins aren't supported.** Give the account another login
  method, such as `mysql_native_password`, before you upgrade.
- **Connections can use TLS,** which the built-in driver never did. The
  [cut's README](../packages/mysql/README.md) has the options.
- **A `BIGINT UNSIGNED` over 9223372036854775807 comes back whole.** It used to come back as
  9223372036854775807.

### Speed

Compared with the built-in drivers in 2.5:

| | Small queries | Large results |
|---|---|---|
| SQLite | prepared reads of one row take about 1.3 times as long; one-off queries are faster | faster |
| PostgreSQL | 1.1 to 1.2 times as long | 5,000 rows in half the time |
| MySQL, MariaDB | 0.9 to 1.2 times as long | 5,000 rows in 0.6 times the time |

These measure the driver alone. On copies of two production apps that use SQLite, whole requests
were about 1% slower than on 2.6, and memory use was the same.

## Other changes that can affect you

- **A `def` nested in an instance method can't use `self`, `@fields` or `super`.** The compiler
  refuses it and names the fix: write `closure name()` instead of `def name()`. It never worked;
  `self` there was whatever happened to be in its place.
- **Building d6 from source needs libffi's headers** (`libffi-devel` on Fedora, `libffi-dev` on
  Debian and Ubuntu) and no longer needs any database library. `make NO_FFI=1` builds without
  libffi, but that build can't use the `sqlite3` cut.
- **The build options `NO_SQLITE`, `NO_POSTGRES` and `NO_MYSQL` are gone,** along with the drivers
  they left out.

## New in 3.0

- **Calling C libraries needs no special build.** The [`ffi` cut](../packages/ffi/README.md) used
  to need a d6 built with `make FFI=1`. It is no longer experimental, and neither is `gtk4`. The
  static tarball and the browser build can't load libraries, so there FFI reaches only the SQLite
  inside d6.
- **Unix sockets.** `UNIXSocket.connect(path)` and `UNIXServer.listen(path)` connect programs on
  one machine through a socket file, and work like the TCP calls. See the
  [Network API](api/network.md#unixsocket-and-unixserver).
- **`PBKDF2.sha256(password, salt, iterations, length = 32)`** derives a key from a password.
- **`readpartial(limit)`** on a File or a TLSSocket returns the bytes that have arrived, without
  waiting for more. `STDIN` already had it.
- **TLS partway through a connection.** `TLSSocket.start_handshake` also takes the File that
  `TCPSocket.connect` returns, for protocols that start in the clear.

The [changelog](../CHANGELOG.md) lists everything, with the version of each cut.

## Installing

[Getting started](getting-started.md#1-install) compares the ways to install d6. Packages and
tarballs are on the [release page](https://github.com/diamond-language/d6/releases/tag/v3.0.0).
