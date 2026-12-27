# Sandbox mode

`--sandbox` runs a program without access to files, the network, databases, other programs, signals
or C libraries. Use it for code you don't trust yet. Everything else works as usual, including
`puts`, so a sandboxed program can still report a result.

```sh
d6 --sandbox untrusted.d6
DIAMOND_SANDBOX=1 d6 untrusted.d6    # the same
DIAMOND_SANDBOX=1 ./program          # for a program d6 build made
```

Any value of `DIAMOND_SANDBOX` except `0` turns it on, even an empty one, so a script that
passes on an unset variable stays sandboxed. `--sandbox` wins over `DIAMOND_SANDBOX=0`.

## What it denies

A denied call does nothing and raises `SandboxError`, a `StandardError` you can rescue:

<!-- doc-check: skip -->
```ruby
begin
  File.open("secrets.txt", "r")
rescue error: SandboxError
  puts(error.message())  # => "sandbox denies File.open"
end
```

The denied calls fall into six categories:

| Category | Calls |
|---|---|
| `filesystem` | every `File` and `Dir` call that touches the disk, including checks such as `File.exist?`; `File.expand_path`; `File.embed`; `Process.executable`; `ProgramBuilder#expand_source`, which reads files |
| `network` | connecting and listening with `TCPSocket`, `TCPServer`, `UNIXSocket`, `UNIXServer`, `UDPSocket`, `TLSSocket` and `TLSServer`; `DNS.resolve`; `Process.hostname` |
| `subprocess` | `Process.run` and `Process.spawn` |
| `signals` | `Signal.trap`, because a handler changes what `SIGINT` or `SIGTERM` does to the whole process |
| `database` | `SQLite3.open`, `PostgreSQL.open` and `MySQL.open` |
| `ffi` | calling C libraries through the `ffi` cut, in a build that has FFI |

- **A database needs only `database`,** although SQLite opens a file and the others a
  connection.
- **Path arithmetic is allowed.** `File.join`, `File.dirname`, `File.basename`, `File.extname`
  and `File.absolute?` only work on text. `File.expand_path` is denied, because it can ask for
  the working directory.
- **Methods on an open resource aren't checked.** `read`, `write` and `accept` need a file or
  socket, and opening one is what the sandbox denies.

## Allow a category

`DIAMOND_SANDBOX_ALLOW` lists the categories to let through, separated by commas:

```sh
DIAMOND_SANDBOX=1 DIAMOND_SANDBOX_ALLOW=network d6 app.d6
DIAMOND_SANDBOX=1 DIAMOND_SANDBOX_ALLOW=network,signals d6 server.d6
```

- **A misspelled category stays denied.** The variable only ever allows what it names exactly.
- **Allowing `ffi` gives up the sandbox.** A C library can do anything the process can. Allow
  it only for a program you trust, when you want its other limits.
- **A category is all or nothing.** You can't allow one directory or one host. Use a container
  or the operating system's own controls for that.

## Resource limits

Three variables limit how much a program may do. They work with or without the sandbox, and in
any combination. An unset limit is no limit.

| Variable | Limits |
|---|---|
| `DIAMOND_MAX_INSTRUCTIONS` | bytecode instructions run |
| `DIAMOND_MAX_WALL_MILLISECONDS` | elapsed time |
| `DIAMOND_MAX_MEMORY_BYTES` | live memory, after a garbage collection |

```sh
DIAMOND_MAX_WALL_MILLISECONDS=5000 DIAMOND_MAX_MEMORY_BYTES=100000000 d6 untrusted.d6
```

A fourth, `DIAMOND_MAX_LIVE_THREADS`, lowers the limit on live threads from 64. Past it,
`Thread.new` and `Supervisor#add_child` raise `ThreadError`. A value above 64 changes nothing.

**The limits are not a security boundary on their own.** They stop an honest program that loops
or allocates by mistake. For code you don't trust, use `--sandbox` as well, and limit the
process from outside with a timeout or a cgroup.

### When a program goes over

The program first gets a `ResourceLimitError`, which it can rescue to clean up:

<!-- doc-check: skip -->
```ruby
begin
  loop do                       # goes over DIAMOND_MAX_INSTRUCTIONS here
  end
rescue error: ResourceLimitError
  puts(error.message())         # => "resource limit exceeded"
end
50_000_000.times() do           # stopped: "instruction budget exhausted"
end
```

It then has a small allowance for that cleanup. A program still running when the allowance is
used up is stopped by an error nothing can rescue. The main program exits with status 70, and
for a thread `join` raises `ThreadError`.

| Limit | Allowance | Variable that changes it |
|---|---|---|
| instructions | 1,000,000 more | `DIAMOND_GRACE_INSTRUCTIONS` |
| time | 1,000 ms past the limit | `DIAMOND_GRACE_WALL_MILLISECONDS` |
| memory | a quarter more, and at least 4 MiB | `DIAMOND_GRACE_MEMORY_BYTES` |

- The allowance starts at the limit, not at the rescue, so rescuing late buys no time.
- An unset, invalid or zero value keeps the default.

### How they count

- **Threads share the limits.** The main program, its threads, supervisor children and
  `ProgramBuilder#run` programs add to one total, so starting more of them buys nothing. Each
  one still working when the total goes over gets its own `ResourceLimitError` and its own
  allowance. A supervisor restarts a stopped child like any crash, and the new attempt draws on
  the same totals.
- **Counting isn't exact.** Instructions are checked every 4,096 in each thread, and the clock
  every few thousand, so a program can go slightly over.
- **Waiting counts as time.** `IO.poll` and waits on a channel end when the time runs out. A
  blocking read from a file, pipe or socket isn't interrupted, and `Thread#join` waits for the
  thread, which has its own check.
- **Memory is what d6 allocates.** Buffers inside a native library, such as OpenSSL or SQLite,
  aren't counted.
- **The JIT is off** in a program with any of the three limits, even with `DIAMOND_JIT=1`,
  because the interpreter does the checking.

## What the sandbox doesn't hide

- **The environment, the arguments and the clock.** A sandboxed program can read `ENV` and
  `ARGV`, so don't start one with secrets in its environment.
- **The files it `require`s.** They are loaded before the program runs, as part of the program
  you chose to run. `File.embed` is different: it needs `filesystem`.
- **Threads.** A sandboxed program can start them, up to the thread limit, and the same rules
  apply in each.
