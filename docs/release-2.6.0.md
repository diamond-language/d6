# d6 2.6.0

2.6.0 gets programs ready for d6 3.0, where the database drivers become cuts. It also ships a
tarball that runs on any Linux, and fixes slow small writes on TCP connections. Programs that run
on 2.5 run on 2.6 without changes.

## Getting ready for 3.0

d6 3.0 moves SQLite, PostgreSQL and MySQL out of the language and into the `sqlite3`,
`postgresql` and `mysql` cuts. The cuts already work on 2.x, where they use the built-in drivers.

- **A warning when a cut is missing.** A program that opens a database without loading its cut
  gets a deprecation warning, once for each driver:

  ```
  app.d6:1:6: deprecated: d6 3.0 moves SQLite3 into the sqlite3 cut. Run `facet add sqlite3` and add `require_cut "sqlite3"`; it works on this d6 too
  ```

  The program still works on every 2.x release. A database opened inside an installed cut isn't
  reported. `DIAMOND_DEPRECATIONS=off` hides the warning, and `error` makes it a compile error.
  [The database cuts](databases.md#the-database-cuts) has the steps.
- **`facet new <kind> <path> -d <adapter>`** makes a project that connects to `sqlite3`,
  `postgresql`, `mysql` or `mariadb`, with the adapter's cut, its settings and a test for the
  connection. `graphql --auth` projects load the `sqlite3` cut too.

## The tarball

The release tarballs, which `mise use github:diamond-language/d6` installs, are now static
builds. They run on any Linux of their architecture and need no shared libraries. The old ones
needed glibc 2.38 and several database libraries.

In return, the tarballs have no JIT, and their `d6 build` has no `--link`, `--cc`, `--target` or
`--lto`. If you use those, install a `.deb` or `.rpm` package or build from source; both are
unchanged. [Getting started](getting-started.md#1-install) compares the ways to install.

## Fixes

- **Small TCP writes leave at once.** The second of two small writes in a row used to wait 40 ms
  or more for the other side to acknowledge the first.
- **MySQL and MariaDB statements survive a table change.** A prepared statement used to fail, and
  leave the connection unusable, after its table gained, lost or renamed a column.
- **MySQL and MariaDB procedures report late errors.** An error after a procedure's first result
  used to be dropped by a one-off `query` or `execute`. It now raises `MySQLError`.
- **Joined threads free their place.** A joined thread counted against the limit of 64 live
  threads until the garbage collector freed it, so a program that started and joined threads one
  at a time could fail.

## Also since 2.5.2

These cuts were published separately. Run `facet update` to get new releases of the ones you use.

- **calls 0.2.1** (new) adds voice and video calls to a web app, with or without a
  [LiveKit](https://livekit.io) media server.
- **stealth 0.1.0** (new) puts a "coming soon" page with beta keys and invite requests in front
  of an unreleased app.
- **presence 0.1.0** (new) combines session heartbeats into one online status per user.
- **The terminal cuts** (new) port the designs of Charm's terminal libraries: styles, widgets,
  Markdown, forms, whole programs, command lines and SSH. They live in the
  [legbracelet](https://github.com/diamond-language/legbracelet) repository.
- **terminal 0.3.1** reads the mouse, function keys, modifiers, pasted text and focus changes.
  Alt held with a key now arrives as one key (`"alt-b"`); `Terminal::Keys.new(false)` keeps the
  old keys.
- **heimdall 0.2.2** has `Heimdall::Housekeeping`, which deletes expired sessions, tokens and
  rate-limit windows.
- **gremlin 0.5.17** says `Connection: close` on responses that close the connection.
- **websocket 0.2.10** gives the code and reason of the other side's Close frame.

## Installing

[Getting started](getting-started.md#1-install) compares the ways to install d6. Packages
and tarballs are on the [release page](https://github.com/diamond-language/d6/releases/tag/v2.6.0).
