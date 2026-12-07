# Bytecode caching

`d6 script.d6` caches the compiled program, so a second, unchanged run skips compilation
entirely. No flag, no separate command -- it's on by default for the ordinary CLI.

```sh
d6 app.d6   # first run: compiles, writes the cache
d6 app.d6   # second run: reads the cache, skips straight to running
```

On a real, substantial multi-file application (skindicate.dia's own `app.d6`),
this took startup from ~1.35s to ~0.11s on a second run -- roughly 13x, with byte-
identical behavior.

## Where caches live

Every cache sits in one directory, named after the SHA-256 of the script's real path
(`d6 cache path app.d6` prints it):

1. `DIAMOND_CACHE_DIR`, when set;
2. otherwise `$XDG_CACHE_HOME/d6`, when `XDG_CACHE_HOME` is an absolute path;
3. otherwise `~/.cache/d6`.

d6 creates missing directories with mode 0700. It uses the directory only when it is owned
by you or by root and nobody else can write to it, and it reads a cache file only when the
file is a regular file (not a symbolic link) with the same owner rule and no group or other
write permission. Anything else is a cache miss, or no caching at all, never an error. New
cache files are written with mode 0644, so a private directory keeps them private and a
shared, read-only `DIAMOND_CACHE_DIR` can serve them to another user.

Before 2.1, d6 wrote each cache beside its script (`app.d6c` next to `app.d6`, `app.dic`
next to a legacy `app.di`). Anyone who could create a file in the script's directory could
plant bytecode there that ran in place of the script, so those files are no longer read.
`d6 cache clear DIR` removes the ones left in a tree.

## What gets cached, and how a change invalidates it

The cache key is a SHA-256 hash of the *fully `require`-expanded* source -- the entry
file's own text with every transitively `require`d file's content already spliced in,
the same flat string compilation itself operates on. `require` resolution reads real
files from disk on every run regardless of caching -- there's no separate cache for
*that* step, only for compiling the result. This means:

- editing the entry file invalidates the cache, obviously;
- editing a `require`d library file, with the entry file itself completely unchanged,
  *also* invalidates the cache -- the hash covers the whole expanded program, not just
  the one file named on the command line.
- editing a file read with `File.embed` invalidates the cache too: the loader writes
  the file's SHA-256 into the expanded source beside its path.

Caching only ever skips the **compile** step (lexing, parsing, bytecode generation).
`require` resolution and file reads still happen on every run, cache hit or not -- there
is no way around that without caching the load step separately, which this doesn't
attempt.

A cache file that's missing, truncated, damaged, hand-edited, or was written by a
different build of `d6` is treated exactly like a cache miss: `d6` falls back
to a clean recompile and, on success, overwrites the stale file. This never crashes and
never affects a script's own observable behavior -- caching is a pure optimization.
Every read checks, in order:

1. the magic bytes and a build fingerprint (the exact struct layouts, opcode count and
   byte order the format depends on, plus a checksum of the compiler's own sources and
   prelude);
2. the SHA-256 of the expanded source, so the file belongs to this program;
3. a checksum of the whole body, which catches truncation, bit rot and partial
   overwrites that leave the header intact;
4. bounds on every count read from the file, scalar-only constants, in-range method
   and superclass indices, and `diamond_verify_bytecode` over every function (register
   bounds, instruction alignment, jump targets) -- the same checks a hand-assembled
   program gets. This layer does not trust the checksum: it is not cryptographic, so a
   file deliberately re-signed after editing still has to pass it.

A cache is still not a distribution format. A file that passes every check runs whatever
bytecode it contains: the source hash only says which program a file belongs to, and anyone
who can write the file can set it. That is why d6 reads caches only from a directory that you
or root control (see "Where caches live"); point `DIAMOND_CACHE_DIR` only at such a
directory. Validation guarantees memory safety, not that the bytecode matches the source. Cache format
version 4 added the body checksum; older files are ignored and rebuilt.

## Size

A cache holds the program's own bytecode, not the prelude: the binary already embeds a
compiled copy, and a cache file leaves out the prelude's functions and rebuilds them from
that copy on load. A three-line script's cache is about 20 KB. Each function is stored as
its used bytes, not its full in-memory record (under 1 KB plus its bytecode and tables).

A program that mentions `JSON` is compiled against the same embedded prelude (it already
includes JSON), so its cache is just as small. Only a program that declares names of its own
that collide with the prelude's JSON classes falls back to compiling a live prelude, and its
cache then stores the whole prelude too. Large applications are large in their own code: a
program that requires ActiveRecord or GraphSQL has a cache of a few megabytes (Pheint, a GraphQL
server of about 1.2 MB of source with its cuts, has a 7 MB cache).

Format version 2 stored string constants as length-prefixed bytes rather than fixed 4 KB
records, version 6 stored the prelude once in the binary instead of in every file, and
version 7 added the byte order to the fingerprint (an image built for an opposite-endian
target is refused), and version 21 stored type sets as their used members only instead of fixed
354-byte records (which had made a large program's cache, and its `d6 build` binary, ten times
larger); older files are ignored and rebuilt.

The runtime also keeps these tables compact in memory: strings have their actual
character lengths plus a terminator, and type sets allocate only their used members.
Loading a cache does not recreate the old 4 KB string buffers or eight-member
type-set records. Template and thread clones copy the used data into independently
owned storage. Format version 22 reflects the new in-memory metadata ownership;
older caches rebuild automatically.

## Removing caches

```sh
d6 cache clear app.d6        # app.d6's cache only
d6 cache clear src/ lib/     # the caches of every .d6 and .di script under those directories
d6 cache clear               # every cache in the cache directory
d6 cache clear --dry-run     # list what would go, remove nothing
d6 cache path app.d6         # where app.d6's cache goes
d6 cache path                # the cache directory
```

A script or directory argument also removes the `.d6c` and `.dic` files that d6 before 2.1
wrote beside scripts. It removes only files that start with a d6 cache's magic bytes, so an unrelated file
that happens to end in `.d6c` is left alone, and it never follows symbolic links or enters
`.git`. A script whose cache was removed just recompiles and writes a new one on its next
run, so clearing is always safe.


## Warming caches

```sh
d6 cache warm app.d6 lib/worker.d6
```

compiles each script and writes its cache without running it, which is what an image or
package build wants. Give the build and the deployment the same `DIAMOND_CACHE_DIR`: warm
as root (or the image's owner) at build time, leave the directory readable by the service's
user (`chmod 755`), and a read-only deployment (a container image, a system-wide install)
then reads the cache on every start. The directory must stay unwritable by anyone but its
owner, or d6 ignores it.
It prints `cached PATH`, or `up to date PATH` when a valid cache is already there, and exits
65 if a script does not compile or 73 if the cache could not be written. A cache is only valid
for the `d6` binary that wrote it, so warm with the binary the deployment runs.

## Disabling it

`DIAMOND_NO_CACHE=1` (any value except an empty one or `0`) turns
caching off entirely for that invocation -- no cache is read or written.
`DIAMOND_TRACE_CACHE=1` prints a `cache: hit`/`cache: miss`/`cache: wrote` line to
stderr, useful for confirming the feature is actually doing something.

## What's explicitly not covered

- **`-e`/the REPL.** Neither has a stable on-disk path a cache could be named after
  -- `-e`'s own display name is always the literal string `"-e"` regardless of what
  code was actually passed. Not worth a content-addressed store either: a one-liner
  compiles in milliseconds against the embedded prelude, so there is little to save.
- **A step-debugger session (`DIAMOND_DEBUG_BREAKPOINTS` set).** Already forces a
  live, uncached compile unconditionally, so the DAP server's own assumptions about a
  freshly-compiled combined source buffer stay true.
- **`d6 build`.** Its own AOT-embed mechanism already means the *produced* binary
  never recompiles at all at run time; this cache is unrelated to that one-shot build
  command.
- **`tests/run_cases.c`'s own batch corpus runner** (the default for `make test`) never
  touches this cache at all, by construction -- it calls `diamond_run_source_with_template`,
  a distinct entry point from the CLI's own auto-dispatch that caching only ever hooks
  into. This is deliberate: a stale-but-fingerprint-compatible cache surviving between two
  test runs could otherwise mask a real compiler regression the test suite exists to
  catch. `DIAMOND_CASE_RUNNER=subprocess` runs every case through the real CLI instead,
  which does write caches for the test sources (`d6 cache clear tests/cases` removes
  them).
