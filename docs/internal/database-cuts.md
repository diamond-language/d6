# d6 3.0: move the database drivers into cuts

**Goal:** `SQLite3`, `PostgreSQL` and `MySQL` leave the core and become the cuts `sqlite3`, `postgresql` and `mysql`. Method names, results and error classes stay the same. Work happens on `3.0-prep`.

## Which ones need FFI
- **PostgreSQL and MySQL/MariaDB: no.** Write them in d6 over sockets and TLS. They then work in the static tarball and need no client library.
- **SQLite: yes.** It is a C library with no server to talk to.

## What I measured
- SQLite point read, 5 columns: 1.2 µs today, 34 µs through today's FFI (26 µs with the JIT). Each column costs several FFI calls, so a plain port is too slow.
- Decoding a 5-column PostgreSQL row in d6: about 14 µs. Not yet compared with today's driver.
- PostgreSQL's password login (SCRAM) in d6: about 65 ms per connection.

## Steps
1. **Turn FFI on in default builds. Done.** Packages and CI install libffi, and the self-hosted compiler knows FFI and compiles the database cuts.
2. **Batch FFI calls. Done.** `FFI::Rows` runs a whole statement in one call.
3. **Cover builds that can't load libraries. Done.** The static tarball and the browser build keep SQLite linked in, and FFI finds it through a built-in table (`src/ffi_builtin.h`). The `sqlite3` cut runs in both.
4. **Fill the socket gaps (done, except ed25519).** `UNIXSocket`, `UNIXServer`, `PBKDF2.sha256` and the RSA step of MySQL's logins are in. MariaDB's optional ed25519 login is still to do.
5. **Write the three cuts. Done.** Run the existing driver tests against old and new side by side, plus live PostgreSQL, MySQL and MariaDB.
6. **Prepare users in 2.x. Done; shipped in 2.6.0.** `sqlite3`, `postgresql` and `mysql` 1.0.0 (d6 `>=2.0.0 <3.0.0`) use the built-in drivers; the ones here are 1.1.0 (d6 `>=3.0.0`), so `^1.0.0` works on both. `main` warns when a program opens a database without its cut (#836), and has `facet new -d`.
7. **Move our own code. Done.** `database_config` depends on the three cuts and mjolnir on `sqlite3`. mjolnir, live and calls tell databases apart by the connection's class name, so a program loads only the drivers it uses. Goblin, Pheint and Skindicate load the `sqlite3` cut on their `main` branches; Summit gets it through mjolnir. In a build without the built-in names, the four apps' tests pass, and here only the built-in drivers' own tests need those names.
8. **Remove the core drivers. Done on this branch.** Their opcodes, object types, compiler and language server entries, and the `libpq` and MariaDB dependencies are gone. SQLite's library is linked only into builds that can't load one; elsewhere the cut loads it when a program first opens a database, so the packages recommend it. Using one of the old names without its cut is a compile error that says which cut to add. The live tests compare the cuts with output recorded from d6 2.5.2's built-in drivers. The type name `Statement` went too: a prepared statement is the cut's own class, such as `SQLite3Statement`.

## Left for the 3.0 release
Nothing blocks it. These were checked on 2026-12-25:
- **The website's browser REPL works with a 3.0 build.** `node tools/bundle_cuts.mjs` in the marketing repository now brings `ffi` along with `sqlite3`, and the site can't be published with stale cuts, because its tests fail.
- **Our server has SQLite's library** (`libsqlite3-0`). Other hosts that run standalone backends need it too.
- **The live-data trial passed on the finished 3.0** (see Risks).

The release notes and upgrade guide are written (`docs/release-3.0.0.md`). A Mac CI run should pass before the tag.

At the release: publish the 1.1.0 cuts and the cuts that need them, then move the apps.

## Limits set for step 8
- SQLite point reads at most 2x today's time; PostgreSQL and MySQL within 25% on the database benchmark.
- SQLite meets its limit: a prepared point read takes 1.27x today's time on a file and 1.36x in memory. One-off queries, ranges and full scans are faster than today.
- PostgreSQL meets its limit: small queries take 1.08x to 1.13x today's time over TCP and 1.13x to 1.20x over a Unix socket. 5,000 rows take half the time.
- MySQL and MariaDB meet it too: small queries take 0.94x to 1.24x today's time and 5,000 rows 0.6x. Connecting takes about 0.1 ms longer (1.2x to 1.6x).

## Risks
- Summit and Skindicate run on SQLite, so they were tried on copies of their live data (2026-12-24). One client got the same answers and left the same tables with either driver, about 3% slower with the cut. In ten minutes of concurrent clients (140,000 answers from the cut), memory stayed level with the built-in driver's. The databases survived ten `kill -9`s in the middle of writes. Repeated with the finished 3.0 on 2026-12-25 against 2.6.0: the same answers and tables again, 1% slower under load, level memory over ten minutes (144,000 answers from 3.0), and ten more `kill -9`s survived.
- An FFI mistake crashes the process instead of raising. The SQLite cut needs sanitizer runs in CI.
- Dropping `libpq` loses Kerberos login, `.pgpass` and service files unless we add them.

## Questions for you
- **Is losing Kerberos, `.pgpass` and service files acceptable?** I'd say yes, and list it as a breaking change.
- **Should FFI be on in every 3.0 build?** I'd say yes, still blocked by `--sandbox`. Otherwise SQLite needs a special build.
- **May `sslmode=require` check the server's certificate?** libpq's doesn't, so a server with a self-signed one needs `sslrootcert` after the move. I'd say yes, since d6 checks certificates everywhere else. As a result, `prefer` (the default) uses no TLS with such a server.
- **Settled:** `facet new <kind> <path> -d <adapter>` picks a database, and nothing is added without it. These projects, and `graphql --auth` ones, list and load their adapter's cut.
