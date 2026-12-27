# Bytecode caching

`d6 script.d6` saves the compiled program, so running it again unchanged skips compiling. It is
on by default.

```sh
d6 app.d6   # compiles, and writes the cache
d6 app.d6   # reads the cache and starts at once
```

It matters most for large programs: a server with a megabyte of source and cuts spends most of
its startup compiling. The program behaves the same either way.

## Where caches live

Every cache is in one directory, under a name made from the script's real path. `d6 cache path
app.d6` prints it. The directory is the first of these:

1. `DIAMOND_CACHE_DIR`, when set;
2. `$XDG_CACHE_HOME/d6`, when `XDG_CACHE_HOME` is an absolute path;
3. `~/.cache/d6`.

A cache is code that will run, so d6 is strict about who could have written it:

- The directory must belong to you or to root, and nobody else may write to it. d6 creates a
  missing one with mode 0700.
- The file must be a regular file, not a symbolic link, with the same owner rule and no write
  permission for its group or others.
- If either check fails, d6 compiles the script as usual. It is never an error.

Before 2.1, d6 wrote each cache beside its script (`app.d6c`, or `app.dic` for `app.di`). It no
longer reads those. `d6 cache clear DIR` removes them.

## When a cache is rebuilt

d6 recompiles, and replaces the cache, when any of these changes:

- the script;
- a file it `require`s, directly or through another file;
- a file it reads with `File.embed`;
- the `d6` binary. Each build reads only its own caches.

d6 still reads the source files on every run to find out, so a cache saves the compiling but
not the reading.

A missing, truncated or damaged cache is rebuilt too. Before running one, d6 checks that:

1. this build of d6 wrote it;
2. it was made from exactly this source;
3. its checksum matches;
4. its bytecode is well formed: registers, jumps and indexes are all in range.

These checks catch damage and keep memory safe. They can't tell that the bytecode is what the
source says, and that is why the directory has to be private.

## Size

A small script's cache is about 20 KB. A large application's is a few megabytes: Pheint, a
GraphQL server with about 1.2 MB of source and cuts, has a 7 MB cache. The bytecode for d6's
own prelude is in the binary and isn't repeated in each cache.

## Clearing caches

```sh
d6 cache clear app.d6        # app.d6's cache
d6 cache clear src/ lib/     # the caches of every script under those directories
d6 cache clear               # every cache in the cache directory
d6 cache clear --dry-run     # list what would go, and remove nothing
d6 cache path                # print the cache directory
```

Clearing is always safe: the next run compiles again. d6 removes only files that begin as its
caches do, so another program's `.d6c` file is left alone, and it doesn't follow symbolic links
or enter `.git`.

## Warming caches

```sh
d6 cache warm app.d6 lib/worker.d6
```

This compiles each script and writes its cache without running it, for an image or a package
build. It prints `cached PATH`, or `up to date PATH`. The exit status is 65 if a script doesn't
compile and 73 if a cache can't be written.

To use the caches in a read-only deployment:

- Give the build and the deployment the same `DIAMOND_CACHE_DIR`.
- Warm with the same `d6` binary the deployment runs.
- Warm as root, or as the image's owner, and let the service's user read the directory
  (`chmod 755`). Only the owner may write to it.

## Turning it off

- `DIAMOND_NO_CACHE=1` neither reads nor writes a cache.
- `DIAMOND_TRACE_CACHE=1` prints `cache: hit`, `cache: miss` or `cache: wrote` to standard error.

Some programs never use a cache:

- code given to `-e` or typed in the REPL;
- a program running under the step debugger;
- a program made with `d6 build`, which already contains its bytecode.
