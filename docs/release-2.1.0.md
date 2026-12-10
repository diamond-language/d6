# d6 2.1.0

2.1.0 closes two ways a program could end up running code its author never reviewed, adds
a few things the example apps needed, and fixes what they ran into. Two changes are
**Breaking** under the [compatibility policy](compatibility.md): both are security fixes,
and neither changes a program that keeps its cuts in its own project.

## Breaking

- **`require_cut` looks in the working directory last.** It searches the requiring cut's
  sibling `cuts/`, then the entry file's project, then the directory you ran d6 from. The
  working directory can still supply a cut neither of the others has (`d6 -e`, a script
  outside any project), but it can no longer replace one. Running a tool from inside a
  downloaded directory used to load that directory's copy of the tool's own dependencies.
  [Packages](packages.md) lists the three places.
- **Bytecode caches live in one directory.** `d6 script.d6` used to write `script.d6c` next
  to the script and trust it by its source hash alone, so anyone who could create a file
  there (a shared `/tmp`, a group-writable directory, a `.d6c` committed beside a reviewed
  script) could make the script run other bytecode. Caches now go to `DIAMOND_CACHE_DIR`, else
  `$XDG_CACHE_HOME/d6`, else `~/.cache/d6`, and are read only from a directory owned by you or
  root that nobody else can write. Old sibling `.d6c` and `.dic` files are ignored, and
  `d6 cache clear DIR` removes them. A container image that warms its cache at build time
  needs the same `DIAMOND_CACHE_DIR` when it runs. [Caching](caching.md) has the details.

## Added

- `Process.hostname()`, for telling workers on different machines apart.
- `DIAMOND_GC_LOG=PATH` logs every garbage collection (thread, kind, pause, heap before and
  after), so a long-running server's pauses can be measured.
- `d6 cache path [SOURCE...]` prints the cache directory, or where each script's cache goes.

## Fixes

- Nil checks narrow inside `loop do` when the loop sits in a `begin` body. Before,
  `next if job == nil` followed by a call that takes a String failed to compile there
  ("expected String, got String | Nil"). Outside `begin` the same mistake only made the
  enclosing function slower.
- A keyword written where a parameter name belongs (`retry: Bool`) is named in the error.
- A `class` or `struct` declared inside a `def` or a block is a compile error, as modules
  already were. It used to compile into a class whose `initialize` had lost its parameters.
- `pack("U")` rejects code points that `chr` rejects, instead of writing invalid UTF-8.

## Cut releases

Published to the registry since 2.0.1; they need no new d6 beyond what each Cutfile says. Run
`facet update NAME` in a project to move to
one:

- **redis 0.3.0**: `lmove`, `blmove`, `blpop` and `brpop`, the commands a reliable work
  queue is built from.
- **rack 0.3.0**: `Router`, with `:name` captures and the decoded query string. `facet new
  web` projects use it.
- **mjolnir 0.6.0**: `Repo#count_by` counts rows per value in one query; `Repo#count`
  ignores a query's limit, as documented; a duplicate composite primary key is a field
  error on MySQL too. **mjolnir 0.5.1** made transactions and migrations work on MySQL and
  MariaDB.
- **arel 0.35.12**: `count` works on MySQL, MariaDB and PostgreSQL before 16.
- **deploy 0.4.0**: `ship` refuses secrets that other users can read, and rejects
  deploy.toml values that could add lines to the unit file or nginx site.

## Installing

[Getting started](getting-started.md#1-install) compares the ways to install d6. Packages
and tarballs are on the [release page](https://github.com/diamond-language/d6/releases/tag/v2.1.0).
