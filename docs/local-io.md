# Local I/O

[I/O and native services](io.md) · Next: [Networking and signals](networking.md)

This guide covers standard streams, files, and path manipulation. See the
[I/O index](io.md) for networking, databases, time, and processes.

Every built-in name on this page (`print`, `puts`, `warn`, `p`, `gets`, `File.open` and the
rest) is an ordinary name, not a keyword: a local variable or function of the same name
shadows it. `def print(x) ... end` replaces the built-in entirely.

## stdout: `print`/`puts`

```ruby
print("hello, ")
puts("world")
```

`print(value)` writes `value` as text to stdout with no trailing newline; `puts(value)` adds
one. Both take exactly one argument and return `nil`.

### How a value becomes text

`print`, `puts`, `warn`, `File#write` and `#{}` interpolation all turn a value into text the
same way:

- a `String` is written unchanged;
- an instance with a `to_s()` method has it called. It must return a `String`, or the call
  raises `TypeError`, and a `to_s` that takes arguments raises `ArgumentError`;
- anything else uses the interpolation formatter: `nil`, `true`/`false`, numbers, and
  `[...]`/`{...}` for arrays and hashes.

### Flushing

`puts` flushes stdout after every write; `print` does not.

Once stdout isn't a terminal (a file, a pipe, a test harness capturing `> log`), the C
library buffers it fully. Without the flush, a `puts("ready")` written just before the
program blocks (in `.accept()`, `IO.poll`, a `UDPSocket#receive` loop) could sit in the
buffer until the process exits, and a harness waiting to see "ready" would wait forever.
`print` stays buffered so that building a line from many `print` calls doesn't pay a flush
per fragment.

### Write failures

A failed write raises `IOError` (`"write error: <reason>"`), as `File#write` does. The most
common cause is `EPIPE`, from a reader that closed its end of a pipe. d6 ignores `SIGPIPE`
for the whole process, so that case always arrives as an exception you can rescue:

```ruby
begin
  loop do
    puts("line")
  end
rescue e: IOError
  # the reader went away
end
```

When nothing rescues it and the write was to stdout or stderr (`d6 prog.d6 | head`), the
program ends quietly with status 141, as a C tool killed by SIGPIPE does, rather than
printing the error.

## stderr: `warn`

```ruby
warn("config file not found; using defaults")
```

`warn(value)` writes `value` and a newline to stderr, turned into text as `puts` does, and
returns `nil`. Use it for diagnostics that shouldn't mix into stdout, which may be piped
somewhere else.

## Terminals: `IO.tty?`

```ruby
color = IO.tty?(:stdout) && ENV["NO_COLOR"] == nil
puts(color ? "\e[32mok\e[0m" : "ok")
```

`IO.tty?(stream)` is true when `:stdin`, `:stdout` or `:stderr` is a terminal (`isatty`), and
false for a file or a pipe: the usual test before printing colour or prompting. Any other
name raises `TypeError`.

### Full-screen programs

- `STDIN.raw() do ... end` puts the terminal in raw mode for the block, so the program sees
  each key as it is typed.
- `STDIN.readpartial(n)` reads what has arrived: one key, or an escape sequence such as
  `"\e[A"` for Up.
- `IO.poll([STDIN], [], ms)` waits for a key with a timeout.
- `STDOUT.winsize()` is `[rows, columns]`, and `Signal.trap("WINCH", handler)` runs
  `handler` when the window is resized.
- Drawing is ANSI escape sequences written to `STDOUT`: `"\e[?1049h"` switches to the
  alternate screen, and `"\e[ROW;COLH"` moves the cursor.

The terminal is restored when the raw block ends, even if the program exits inside it. A
signal the program doesn't trap leaves it raw (`reset` fixes that), so trap `TERM` and
`HUP` too. The [`terminal` cut](../packages/terminal/README.md) builds key names, column
fitting and a redrawing screen on top of these.

## Debug printing: `p`

```ruby
total = p(price * quantity) + shipping   # prints 42, then adds
```

`p(value)` writes `value.inspect()` and a newline to stdout and evaluates to `value`, so it
can wrap any expression while you debug.

- Unlike `puts`, Strings print quoted with escapes, and `nil` prints as `nil`.
- It takes exactly one argument: no `p a`, no `p(a, b)`.
- It gives way to anything else named `p`: a local, a function, or a method of the
  surrounding class or its superclass.

## stdin: `gets()`

```ruby
name = gets()
puts("hi #{name}")
```

`gets()` takes no arguments and reads one line from stdin, without its line ending.

- Both `\n` and `\r\n` are stripped, wherever an internal buffer boundary falls.
- It returns `nil` only when no bytes were read before end of input. A last line with no
  newline still comes back, as in Ruby.
- Lines have no length limit.

### `gets()` with threads and supervisors

On native builds, `Supervisor#stop(timeout_ms)` and sibling restarts interrupt a worker
blocked in `gets()`, including one queued behind another reader.

- Readers share one serialized stdin stream. An interrupted reader leaves any partial line
  for the next `gets()` to finish.
- The inherited descriptor's flags are not changed. The terminal debugger reads through the
  same reader.
- Embedders shouldn't mix these reads with buffered C stdio reads on `stdin`: stdio's
  read-ahead is invisible to the readiness checks.
- WebAssembly keeps a direct stdio reader, and has no threads or supervisors.

## Files: `File.open`/`.read`/`.gets`/`.write`/`.close`

```ruby
f = File.open("data.txt", "w")
f.write("hello, ")
f.write("world")
f.close()

g = File.open("data.txt", "r")
g.read()   # => "hello, world"
g.close()
```

`File.open(path, mode)` opens with C's `fopen(path, mode)`. `mode` is passed through as is:
`"r"`, `"w"`, `"a"`, `"r+"` and the rest behave as in C, and an invalid mode fails like a
missing path. A failed open raises `IOError`: `cannot open '<path>': <reason>`.

- `.read()` reads everything from the current position to the end as one `String`.
  `.read(n)` reads up to `n` bytes and stops, which is how to read a fixed-size chunk (an
  HTTP body of known `Content-Length`) without waiting on whatever comes next.
- `.gets()` reads one line, by the same rules as the global `gets()`.
- `.write(value)` writes `value` as text, the way `print` does.
- `.close()` can be called more than once; closing a closed file does nothing.
- `.pos()` is the byte offset the next read or write starts from, and `.seek(offset)` moves
  to a byte offset from the start. A pipe or socket raises `IOError`.

Any other call on a closed file raises `IOError`, and so does a real read or write failure
(checked with `ferror`, not inferred from a short result).

Two reads may come back empty without meaning end of file for good:

- A regular file read to its end can be read again after it grows: `.read()` and `.gets()`
  try once more instead of remembering the earlier end of file. That's how a program
  follows a log.
- On a terminal in noncanonical mode with `VMIN=0` and a read timeout, an empty result can
  mean the timeout expired. Later reads on the same handle still see input.

A `File` value is a garbage-collected wrapper around a `FILE *`. If one becomes unreachable
while still open, the collector closes it.

## Files compiled in: `File.embed`

`File.embed("schema.graphql")` is the file's contents as a String, read when the program is
compiled rather than when it runs. A `d6 build` binary or a bytecode cache carries the text
with it, so a schema, a SQL migration or a template can ship inside one executable:

```ruby
SCHEMA = File.embed("schema.graphql")   # next to this source file
schema = GraphQL::App.new(SCHEMA).resolvers("Query", QueryResolvers.new()).build()
```

- The path is a plain string literal (no `#{...}` interpolation and no escapes). A
  relative path is resolved against the directory of the file the call is written in,
  like `require`, so a library can embed files beside itself. `-e` and the REPL use the
  working directory.
- The file may be up to 16 MiB of any bytes, NUL included. A missing or unreadable file
  is a load error naming the file and line, before anything runs.
- Editing an embedded file invalidates the bytecode cache, as editing a `require`d file
  does (see [Bytecode caching](caching.md)).
- Text in a comment or a string that only mentions `File.embed` is left alone.
- Under `--sandbox`, `File.embed` is refused unless the `filesystem` category is allowed
  (see [Sandbox mode](sandbox.md)).

Use `File.read` for a file that should be read again on every run, or that is not there
when the program is compiled.

## File paths: `File.join`/`.dirname`/`.basename`/`.extname`/`.absolute?`/`.expand_path`

<!-- doc-check: skip -->
```ruby
File.join("a", "b", "c")             # => "a/b/c"
File.join("a/", "/b/", "c")          # => "a/b/c" -- redundant separators collapsed
File.dirname("/a/b/c")               # => "/a/b"
File.basename("/a/b/c.rb")           # => "c.rb"
File.basename("/a/b/c.rb", ".rb")    # => "c"
File.extname("archive.tar.gz")       # => ".gz"
File.absolute?("/a/b")               # => true
File.absolute?("a/b")                # => false
File.expand_path("../b", "/a/x")     # => "/a/b"
File.expand_path("relative/path")    # => cwd + "/relative/path"
```

These work on the String alone: none touches the filesystem or needs the path to exist.
The one exception is `.expand_path`, which asks for the working directory (`getcwd()`)
when it has to resolve a relative path with no absolute `base`.

- `.join(*parts)` skips empty parts and collapses a doubled `/` where parts meet. This is
  simpler than Ruby's `File.join`, where a leading `""` part still adds a separator.
- `.dirname(path)`, `.basename(path, suffix = nil)` and `.extname(path)` follow Ruby:
  - a path with no separator has `dirname` `"."`;
  - a path of only separators (`"/"`) stays `"/"`, never `""`;
  - a dotfile's leading dots never start an extension (`".bashrc"` gives `""`);
  - `suffix` is removed from `basename` only on an exact match (no `".*"` wildcard).
- `.absolute?(path)` means `path` starts with `/`. There's no drive-letter or UNC handling;
  d6 targets POSIX systems only.
- `.expand_path(path, base = nil)` returns an absolute, normalized path:
  - an absolute `path` is normalized as is, and `base` is ignored;
  - otherwise `path` is joined onto `base` (itself resolved against the working directory
    if relative), or onto the working directory when `base` is nil;
  - normalizing drops empty and `"."` segments, and `".."` removes the segment before it.
    A `".."` with nothing left to remove stays, so the path never climbs above the root.

## Filesystem: `File.exist?`/`.directory?`/`.delete`, `Dir.entries`

<!-- doc-check: skip -->
```ruby
File.exist?("README.md")             # => true -- a file, directory, or anything else
File.exist?("/no/such/path")         # => false -- not an error
File.directory?(".")                 # => true
File.directory?("README.md")         # => false
File.directory?("/no/such/path")     # => false -- not an error

File.delete("/tmp/scratch.txt")      # => "/tmp/scratch.txt", or nil if already gone

Dir.entries("/tmp")                  # => ["a.txt", "b.txt", ...] -- excludes "." and ".."
```

These touch the filesystem, and `--sandbox` gates them under its `filesystem` capability
(see [Sandbox mode](sandbox.md)).

- `File.exist?(path)` and `File.directory?(path)` call `stat()`. A failure (a missing path,
  permission denied) is `false`, not an error, as in Ruby, so they sit directly in a
  condition.
- `File.delete(path)` removes a file and returns the path. A file that is already gone returns
  `nil`; a real failure (permission denied, a non-empty directory) raises `IOError`.
- `Dir.entries(path)` lists one directory's entries as an `Array` of Strings, without `"."`
  and `".."` and without recursing. A directory that can't be opened raises `IOError`.
- `Dir.glob("content/**/*.md")` searches a tree with a shell-style pattern and returns the
  sorted matches (see the [Dir reference](api/dir.md)).

### Files and directories: `File.copy`, `File.size`, `File.mtime`, `File.sha256`, `File.file?`, `File.symlink?`, `Dir.mkdir`, `Dir.delete`, `Dir.sync`

<!-- doc-check: skip -->
```ruby
Dir.mkdir("backup", 0o700)         # => "backup"; IOError if it exists or the parent is missing
File.copy("db.sqlite", "backup/db.sqlite")   # => the destination path
File.size("backup/db.sqlite")      # => bytes, as an Int
File.file?("backup/db.sqlite")     # => true for a regular file (a symlink to one counts)
File.symlink?("backup/db.sqlite")  # => true only for a symlink itself, not what it points at
Dir.sync("backup")                 # fsync the directory so its entries are durable
Dir.delete("backup")               # rmdir: an empty directory only
```

All of these are gated by the `filesystem` sandbox capability.

Directories:

- `Dir.mkdir(path, mode = 0o777)` creates one directory (the mode is subject to the umask).
  An existing path, or a missing parent, raises `IOError`.
- `Dir.mkdir_p(path, mode = 0o777)` creates the directory and any missing parents, like
  `mkdir -p`, and returns the path. An existing directory is fine; a file in the way raises
  `IOError`.
- `Dir.delete(path)` removes an empty directory. `Dir.delete_tree(path)` removes a directory
  and everything in it (`rm -r`, never following a symlink), and returns the path, or `nil` when
  nothing is there.
- `Dir.sync(path)` flushes the directory itself to disk.
- `Dir.mktmpdir(prefix = "d6-")` creates a private directory under `$TMPDIR` (or `/tmp`) and
  returns its path.

Files:

- `File.copy(from, to)` creates `to` with the source's permission bits (subject to the
  umask) and copies the bytes. The source must be a regular file. An existing destination
  is never replaced (`IOError`), and a failed copy removes the partial file.
- `File.size(path)` is the size in bytes, read through a symlink. An unreadable path raises
  `IOError`.
- `File.file?(path)` and `File.symlink?(path)` are `false` for a missing path, like
  `File.exist?`. `File.file?(p) && !File.symlink?(p)` means "a regular file that isn't a
  link".
- `File.sha256(path)` is the lowercase hex SHA-256 of the file, read in chunks so a large
  file never has to fit in memory (`Digest.sha256(File.read(path))` gives the same digest).
- `File.mode(path)` is the permission bits as an `Int` (`File.mode(p) & 0o077 == 0` for a
  private file). `File.chmod(path, mode)` sets them and returns the path; it follows a
  symlink, and raises `IOError` for a missing file or one you don't own.
- `File.mtime(path)` is when the file was last modified, as a `Time`. Comparing it with an
  earlier reading is the cheap way to notice a change; `File.sha256` reads the whole file.

## Atomic creation: `File.publish(path, bytes)`

`File.publish(path, bytes)` writes a complete String as a new file and returns its path.

- Both arguments are required Strings. The path must be nonempty and contain no NUL; the
  content may be any bytes, NUL included.
- Anything already at the destination (a file, a directory, a symlink) raises `IOError` and
  is never replaced.
- It is gated by the `filesystem` sandbox capability.

The parent directory must exist and be trusted. The steps are: create a mode-0600
temporary file there, write and sync it, hard-link it to the destination, remove the
temporary name, then sync the directory. So it needs a filesystem with hard links and
directory `fsync`, and its durability depends on the filesystem and device honoring
those syncs.

- An interrupted process can leave `.diamond-publish-*` temporary files. Remove them only
  while no writer is running.
- An error after the link can leave a complete file at the destination. Check it before
  retrying.

## Flushing writes: `File#flush`

`file.flush()` hands everything written so far to the operating system (`fflush`) and
returns the file, so another reader, or the same program after a crash, sees it without
waiting for `close()`. It doesn't force the data to disk; `File.sync(path)` does that. A
failure raises `IOError`.

## Atomic replacement: `File.rename(from, to)`

`File.rename(from, to)` renames with `rename(2)` and returns `to`. An existing file at `to`
is replaced atomically: a reader sees the old contents or the new, never a partial write.
That makes it the safe way to update a file: write the new contents to a temporary file in
the same directory, then rename it over the original.

```ruby
temporary = "#{path}.tmp"
file = File.open(temporary, "w")
file.write(contents)
file.close()
File.rename(temporary, path)
```

- Both paths must be nonempty Strings without NUL (`TypeError` otherwise), on the same
  filesystem.
- Any failure (a missing source, permission denied, a rename across devices) raises
  `IOError`.
- It is gated by the `filesystem` sandbox capability.

## Recovery synchronization: `File.sync(path)`

`File.sync(path)` syncs an existing regular file and the directory that holds it to disk,
and returns the path. It checks nothing about the file's contents.

- An empty path or one containing NUL raises `TypeError`.
- A missing file, a symlink, anything but a regular file, or a failed sync raises `IOError`.
- The directory must be trusted. It is gated by the `filesystem` capability.

The registry uses it when it retries a publish: after verifying an orphan blob, and before
committing a new database reference to it.
