# Processes

[I/O and native services](io.md) · Previous: [Time](time.md)

- **`Process.run`** runs a command, waits for it, and gives you its output.
- **`Process.spawn`** starts a command and returns at once, with a handle to read from, write to
  and stop.

Both need the `subprocess` [sandbox](sandbox.md) capability. The
[API reference](api/process.md) lists every method, including `Process.pid`,
`Process.executable` and `Process.hostname`.

## Commands are Arrays

A command is an Array of Strings: the program, then its arguments. The program is looked up on
`PATH`.

No shell reads the command, so an argument needs no quoting and can't inject another command.
When you want pipes or variables, run a shell yourself: `["sh", "-c", "..."]`.

A program that can't be started, because it is missing or not executable, raises `IOError`.

## `Process.run`

```ruby
result = Process.run(["sh", "-c", "echo out; echo err 1>&2; exit 3"])
result.stdout()      # => "out\n"
result.stderr()      # => "err\n"
result.exit_code()   # => 3
result.success?()    # => false
```

- `exit_code()` is the program's exit status, or 128 plus the signal number if a signal killed
  it, as a shell reports it.
- `success?()` is true for exit status 0.
- `run` returns only when the program exits. A handler set with `Signal.trap` runs after that,
  not during the wait.

## Options

Both calls take a Hash of options with String keys. An unknown key, or a value of the wrong
type, raises `TypeError`.

```ruby
shell = Process.run(["sh", "-c", "echo $NAME; pwd"], {"env": {"NAME": "demo"}, "cwd": "/"})
shell.stdout()       # => "demo\n/\n"
count = Process.run(["wc", "-c"], {"stdin": "bytes to feed"})
count.stdout().strip()   # => "13"
```

| Option | For | What it does |
|---|---|---|
| `"env"` | both | A Hash of String to String, added to the program's `ENV`. A name already there is replaced. |
| `"cwd"` | both | The working directory. |
| `"stdin"` | `run` | A String to write to the program's standard input. |
| `"stdin"` | `spawn` | `true` for a pipe to write to, at `handle.stdin()`. |
| `"stdout"`, `"stderr"` | `spawn` | A file to append that output to, instead of a pipe. d6 creates it with mode 0600. |
| `"stderr_to_stdout"` | `spawn` | `true` to send standard error wherever standard output goes, so the two stay in order. |
| `"process_group"` | `spawn` | `true` to start the program in its own process group, so stopping it also stops what it started. |

- **Without `"stdin"`, the program's standard input is empty,** so one that reads it sees the
  end at once instead of waiting.
- **The file options suit a long-running program whose output nobody reads.** The matching
  `handle.stdout()` or `handle.stderr()` is then `nil`. A relative path is resolved against
  `"cwd"`. In the sandbox they also need the `filesystem` capability.
- `"stderr"` and `"stderr_to_stdout"` can't be used together.

## `Process.spawn`

```ruby
handle = Process.spawn(["sh", "-c", "echo ready; exec sleep 30"])

ready = IO.poll([handle.stdout()], [], 5000)   # wait up to 5 seconds for output
ready["readable"][0]                           # => true
handle.stdout().gets()                         # => "ready"

handle.running?()    # => true
handle.terminate()
handle.wait()        # => 143
```

### Reading and writing

`handle.stdout()` and `handle.stderr()` are streams you can pass to `IO.poll` beside sockets.

- `read(n)` returns the bytes that have arrived, up to `n`. It returns `nil` at the end of the
  output, and raises `WouldBlockError` when nothing has arrived yet.
- `gets()` waits for the next line and returns it without its line ending, or `nil` at the end.
- `handle.stdin()` has `write(text)`, which waits until all of it is written. Call `close()`
  when you're done: a program such as `wc` reads until its input ends.

### Waiting and stopping

- `wait()` waits for the program to exit and returns its exit code. Calling it again returns
  the same code.
- `running?()` checks without waiting.
- `terminate()` sends `SIGTERM`, and `kill()` sends `SIGKILL`. Both raise `IOError` once the
  handle has seen the program exit, because its process ID may belong to another program by
  then.
- With `"process_group"`, they reach the whole group, and still work after `wait()`.

**Read the output before you wait.** `wait()` doesn't read it for you. A program that writes
more than a pipe holds, about 64 KB, stops until someone reads, and then `wait()` never returns.
Read to the end first, or send the output to a file.

A handle you drop doesn't stop its program. The program keeps running, and d6 cleans up after it
once it exits.
