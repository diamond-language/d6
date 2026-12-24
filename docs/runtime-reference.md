# Runtime features and debugging

[Language reference](syntax.md) · Previous: [Collections and Enumerable](collections.md)

## Fibers

```ruby
f = Fiber.new(callable)
f.resume(0)      # runs/resumes; returns the yielded or completed value
f.status()       # "runnable" / "suspended" / "completed" / "failed"
f.alive?()
```

- `Fiber.new` takes a zero-argument callable. Captures are fine; only nested `def`s produce
  a callable you can refer to (see [Functions, closures, and calls](callables.md)).
- Inside a callable body with no `&block` parameter, `yield(value)` suspends the fiber and
  hands `value` to whoever resumed it. The next `.resume(v)` makes `v` the result of that
  `yield` expression.
- `Fiber.yield(value)` does the same explicitly, and stays unambiguous inside a callable
  that also declares `&block`. `Fiber.yield()` sends `nil`.

## I/O

```ruby
puts("hello, #{name}")     # print(value) has no trailing newline
warn("disk almost full")    # stderr, with a newline
line = gets()               # one line from stdin, nil at EOF

f = File.open("data.txt", "w")
f.write("some text")
f.close()

server = TCPServer.listen(8080)
conn = server.accept()      # blocks until a client connects
conn.gets()
conn.write("response\n")
conn.close()

client = TCPSocket.connect("example.com", 8080)
```

A connected socket (from `.connect` or `.accept()`) is a `File` underneath, so `.read()`,
`.read(n)`, `.gets()`, `.write(value)` and `.close()` work the same on both.

### Paths

`File` has path helpers that need no open handle:

- `File.join("a", "b")` (`=> "a/b"`), `.dirname(path)`, `.basename(path, suffix = nil)`,
  `.extname(path)` and `.absolute?(path)` work on the string alone.
- `.expand_path(path, base = nil)` resolves `path` against `base` (or the working
  directory) and normalizes it, also without touching the filesystem.
- `.directory?(path)` is the exception: it calls `stat()`, and is `true` only for an
  existing directory. Any `stat()` failure (a missing path, permission denied) is plain
  `false` rather than an error, as in Ruby, so a directory walk can use it in a condition.

[Local I/O](local-io.md#file-paths-filejoindirnamebasenameextnameabsoluteexpand_path) has
the full rules.

### `ARGV` and `ENV`

`ARGV` and `ENV` are global values, not calls. A constant or function you define with
either name shadows it.

- `ARGV` is an `Array` of `String`s: the script's trailing command-line arguments
  (`d6 script.d6 one two` gives `["one", "two"]`). It is `[]` for `-e`, for a file run
  without arguments, and in the REPL.
- `ENV` is a `Hash` of `String` to `String`, a snapshot of the environment taken at
  startup (`ENV["PATH"]`, `ENV["HOME"]`). A missing key is `nil`, as in any `Hash`.
- `ENV["K"] = "v"` and `ENV.delete("K")` change that Hash, and every later
  `Process.run` or `Process.spawn` starts its child with the current contents. Values must
  be Strings, or the spawn raises `TypeError`. The process's own C-level environment does
  not change.

Constant definitions belong at top level or inside a class or module.

### `__FILE__` and `__DIR__`

`__FILE__` is the absolute path of the source file it is written in, and `__DIR__` is that
file's directory.

- Each file gets its own: a `require`d file reports itself, not the file that required it.
  `"#{__DIR__}/data.json"` finds a file next to the script whatever the working directory.
- `-e` and the REPL have no file: `__FILE__` is the name given, and `__DIR__` is the
  working directory.
- They are filled in when the program is loaded, so a bytecode cache or a `d6 build`
  binary keeps the path it was compiled from.
- Inside a string they work in `#{...}` interpolation. A comment or string that only
  mentions them is left alone.

`File.embed("data.json")` is a file's contents, read when the program is compiled, with
the path resolved the same way; see [Local I/O](local-io.md#files-compiled-in-fileembed).

### `exit`

`exit(code = 0)` ends the whole process at once with the given status.

- The code must be 0–255; anything else raises `ArgumentError`, and a non-`Int` raises
  `TypeError`. Those are ordinary exceptions you can rescue.
- A valid code is a *hard* exit, unlike Ruby's `exit`, which raises. No `ensure` block
  runs, and every other `Thread.new` thread stops too, since they share the process.

```ruby
begin
  exit(-1)
rescue error: ArgumentError
  puts("bad exit code: #{error.message()}")
end
exit(1)   # this one actually terminates the process
```

A local variable or function named `exit` shadows it, as with every built-in name.

## Debugging

```ruby
def compute(x)
  y = x * 2
  debugger()   # breakpoint() is the same thing, either name works
  y + 1
end
compute(5)
```

```
--- paused at compute:3:3 ---
locals:
  x = 5
  y = 10
(press Enter to continue)
```

`debugger()` (or `breakpoint()`) pauses, prints where it was called and every live local,
parameters included, then waits for a line on stdin before carrying on.

- It is **read-only inspection, not a REPL**: you can't evaluate an expression or assign a
  local from the pause. It stops short of Ruby's `binding.pry` on purpose.
- With stdin at end of input (closed, or redirected from `/dev/null`, as in most scripts
  and test runs) it continues at once, so a `debugger()` left in code never hangs a
  non-interactive run.
- A local variable or function named `debugger` or `breakpoint` shadows it:
  `def debugger(); ...; end` makes `debugger()` call yours.

An editor's gutter breakpoints use this same pause, inserted at compile time instead of
written in the source. [Debugging](debugging.md) covers the DAP integration (`dap/` and
the "Debugging" section of `editors/vscode`), its limits, and the
`DIAMOND_DEBUG_FD`/`DIAMOND_DEBUG_BREAKPOINTS` environment variables behind it.

## Regexp

```ruby
re = Regexp.new("(\\d+)-(\\d+)")
m = re.match("id:42-99")   # => ["42-99", "42", "99"]
m[0]                        # full match
m[1]                        # first capture group

re.match?("id:42-99")       # => true, no captures allocated
re.match("no digits")       # => nil, no match

Regexp.new("foo", 1)        # 1 = case-insensitive (see options below)
```

Patterns use Ruby regex syntax, compiled by `reginold`, a regex engine vendored in the
repository under `reginold/`.

- `Regexp.new(pattern, options = 0)` takes an `Int` bitmask: `1` ignores case, `2` lets
  `.` match a newline, `4` is extended mode (whitespace and `#` comments in the pattern are
  ignored). Combine them with `|`: `1 | 2` is case-insensitive and dot-matches-newline.
  [Classes and modules](classes-and-modules.md) covers the Int bitwise operators.
- An invalid pattern raises `RegexpError` from `Regexp.new`.
- `/pattern/imx` literals are the same thing (see the [Collections guide](collections.md)).

### Matching

- `.match(string)` returns an `Array`: index `0` is the whole match and `1..` the capture
  groups in order, with `nil` for an optional group that didn't take part (`(a)|(b)`
  against `"b"` gives `["b", nil, "b"]`). It returns `nil` when nothing matches.
- `.match?(string)` is the same search without building capture data, for a yes/no check.
- `"text".match(re)` and `"text".match?(re)` behave like `re.match("text")` and
  `re.match?("text")`; a `String` pattern is compiled first.
- `.match_data(string, position = 0)` returns a `MatchData` instead: groups by number or
  name (`m["year"]`), `pre_match`, `post_match`, `offset(n)` and `named_captures`.
- `.source`, `.options` and `.names` describe the pattern, and a Regexp prints as
  `/pattern/flags`.
- `text =~ re` (or `re =~ text`) is the character index of the first match, or `nil`, and
  `text !~ re` is `true` when nothing matches. No `$~` or `$1` is set; use `match_data`
  for the groups. A `String` on both sides is a `TypeError`.

`String#split`, `#sub`, `#gsub` and `#scan` also take a `Regexp` (`"a,b,c".split(re)`,
`"abc123".sub(re, "X")`), each with its own backreference and capture-group handling; see
the [Collections guide](collections.md) and the [Regexp API reference](api/regexp.md).

## JSON

```ruby
text = JSON.stringify({"name": "Ada", "scores": [98, 91.5], "admin": false, "note": nil})
# => {"name":"Ada","scores":[98,91.5],"admin":false,"note":null}

data = JSON.parse(text)
data["scores"][1]   # => 91.5
```

### Writing

`JSON.stringify(value)` accepts `nil`, `Bool`, `Int` (big integers included), finite
`Float`, `String`, and any `Array` or `Hash` built from those.

- A Hash key that isn't a String is written as its string form (`{1: 2}` becomes
  `{"1":2}`). Entries keep their insertion order.
- Strings are escaped as JSON requires (quotes, backslashes, control characters) and
  otherwise written byte for byte.
- Anything else (a `Symbol`, an instance, `NaN`, `Infinity`) raises `JSONError`.

Output is compact unless you pass options, as a Hash with String or Symbol keys, in
`JSON.stringify(value, options)`:

- `"indent"` is a number of spaces (0 to 16; 0 is compact) or a String of spaces and tabs.
  Each array element and object entry goes on its own line, with `": "` after a key.
  Empty arrays and objects stay `[]` and `{}`.
- `"sort_keys": true` writes every Hash's keys in ascending bytewise order; equal keys
  keep insertion order.
- Any other option, or a value of the wrong type, raises `TypeError`.

```ruby
JSON.stringify({"b": [1, 2], "a": {}}, {"indent": 2, "sort_keys": true})
# {
#   "a": {},
#   "b": [
#     1,
#     2
#   ]
# }
```

### Reading

`JSON.parse(text)` (also `text.parse_json()`) returns the value the document describes:

- objects become Hashes with String keys, arrays become Arrays, and `null` becomes `nil`;
- a number with no fraction or exponent becomes an `Int` (growing past 64 bits as needed),
  and any other number a `Float`;
- `\uXXXX` escapes are decoded to UTF-8.

Invalid input raises `JSONError` (for example "unexpected end of input").

### Nesting depth

Reading and writing both recurse once per level of nesting, so they share the call-depth
budget the thread has left: about 9,600 levels on the main thread, and never fewer than
150 on any thread or fiber. A deeper document, or an Array or Hash that contains itself,
raises `JSONError` ("JSON nested more than N levels deep").

## No AST

The compiler is a Pratt parser that emits register bytecode directly, with no retained AST.
It walks the source twice per compile:

1. A throwaway *discovery* pass registers every declaration, whatever its position in the
   file. It tolerates a reference to a class, module or interface declared further down
   just long enough to keep going.
2. The real pass emits the bytecode that runs, with every declaration already known.

That is why a class can construct or call a singleton method on a class declared later in
the same file (`SomeClass.new(...)`, `OtherClass.someMethod(...)`), and why a type
annotation can name a later class. A superclass must still come first: `class B < A` needs
`A`'s complete, fully compiled field table, not just its name. The two passes share no
tree; each walks the token stream on its own. The "Compiler representation" section of
`docs/roadmap.md` covers where this may go.

`--dump-bytecode` shows how any construct lowers. The dump is the real pass's output only.

### Targeted bytecode dumps

`d6 --dump-bytecode=user FILE [ARGS...]` (or `-e CODE [ARGS...]`) prints the program's
bytecode and its `require`/`require_cut` imports, leaving out the bundled core and JSON
preamble.

- Instruction offsets, registers, function IDs and jump targets keep their values from the
  complete program.
- The program still runs afterwards, with its usual output and exit status, unless
  `DIAMOND_DUMP_ONLY` is set: then it stops after the dump, with status 0.
- It recompiles rather than reading or updating the bytecode cache, so the preamble boundary
  is known even for a cached program.
- It filters out the preamble; it doesn't select one file or function.

Plain `--dump-bytecode`, or `--dump-bytecode=all`, prints the complete dump.
Function and method names print beside their indexes: `CALL r3, f439 (f), r2, 1 args`,
`INVOKE r6, r4, s0 (x), r5, 0 args`.

## Diagnostic environment variables

These switches report what the interpreter did; none changes what a program means.

- A flag is on when set to anything but an empty value or `0`. A numeric one takes a
  positive integer and is ignored otherwise.
- Every report goes to standard error.
- Counter reports print once, after the program finishes without a runtime error. A
  server stopped by a signal never prints them.
- They apply to the `d6` command.

Documented with their features instead: `DIAMOND_JIT`, `DIAMOND_JIT_THRESHOLD`
and `DIAMOND_TRACE_JIT` ([deployment](deployment.md)); `DIAMOND_CACHE_DIR`, `DIAMOND_NO_CACHE` and
`DIAMOND_TRACE_CACHE` ([caching](caching.md)); `DIAMOND_SANDBOX`,
`DIAMOND_SANDBOX_ALLOW` and the three `DIAMOND_MAX_*` budgets
([sandbox](sandbox.md)); `DIAMOND_DEBUG_FD`, `DIAMOND_DEBUG_BREAKPOINTS` and
`DIAMOND_DEBUG_BREAKPOINT_OFFSETS` ([debugging](debugging.md)); `DIAMOND_FORCE_REPL`
([repl](repl.md)); `DIAMOND_AOT_KIT` ([deployment](deployment.md)).

### Where the time goes

- `DIAMOND_TRACE_STARTUP` -- `startup: load Xs, compile Xs (N bytes: P prelude + U
  user), run Xs, total Xs`. The prelude figure is 0 when the prelude comes
  precompiled instead of being compiled with the program.
- `DIAMOND_TRACE_COMPILE` -- `compile: discovery Xs, real Xs, total Xs, source N
  bytes`, once per compile: the throwaway declaration-discovery pass, then the pass
  that emits bytecode (see "No AST" above).
- `DIAMOND_TRACE_GC` -- `GC: M major (Xs), m minor (Xs)`: collection counts and
  total pause time.
- `DIAMOND_GC_LOG=PATH` -- appends one line per collection to `PATH`:
  `<unix ms> <thread> <major|minor> <pause µs> <bytes before> <bytes after>`. Every VM in
  the process writes to it, the main program and each thread, so a server stopped by a
  signal still leaves a record; `DIAMOND_TRACE_GC` prints only at a normal exit.
  `<thread>` numbers OS threads in the order they first collect, from 1. A path that
  cannot be opened turns the log off.
  See the [server pause measurement](#server-pause-measurement) for an example.
- `DIAMOND_TRACE_TAIL_CALLS` -- `tail calls: N optimized in place`: how many
  tail calls ran as a jump rather than a nested call ([callables](callables.md)). `0` for a
  program whose recursion did not qualify.
- `DIAMOND_REPEAT=N` -- run the compiled program `N` times in one VM, stopping at the
  first failure. Later runs start with warm caches, which is what a steady-state
  measurement wants; the program's own output repeats every time.
- `DIAMOND_TRACE_OPCODES` -- one `opcode[N]: count` line per opcode that ran, where
  `N` is the opcode's ordinal in `DiamondOpCode` (`src/vm.h`).
  `--dump-bytecode` prints the names.

### Inline caches and shapes

Method calls and field reads are cached per call site. A site that keeps hitting
one class is rewritten to dispatch directly.

- `DIAMOND_TRACE_IC` -- `inline caches: H hits, M misses`.
- `DIAMOND_TRACE_IC_SITES` -- one `inline cache site[i]: H hits, M misses, C classes`
  line for every site that was ever used.
- `DIAMOND_TRACE_IC_FAST` -- `monomorphic dispatches: N`, the calls that took the
  single-class fast path.
- `DIAMOND_TRACE_IC_PROBES` -- `method cache probes: N`.
- `DIAMOND_TRACE_IC_REWRITES` -- `direct dispatch rewrites: N`, the call sites
  rewritten to direct dispatch.
- `DIAMOND_TRACE_IC_POLICY` -- the two thresholds in effect, `quicken threshold` and
  `monomorphic threshold`.
- `DIAMOND_IC_MONO_THRESHOLD=N` -- how many cache hits a site needs before it counts
  as monomorphic and may be rewritten. Default 1.
- `DIAMOND_TRACE_SHAPES` -- `shape transitions: N`, the times an instance's field
  layout changed.
- `DIAMOND_INVALIDATE_IC_EACH_RUN` -- with `DIAMOND_REPEAT`, clear the method caches
  before every run after the first, so each run measures a cold cache.
- `DIAMOND_TRACE_IC_EACH_RUN` -- with `DIAMOND_REPEAT`, a `run N: inline caches: H
  hits, M misses, rewrites: R` line after every run instead of only a final total.

### Quickening

- `DIAMOND_QUICKEN` -- rewrite a generic `+`, `-`, `*`, `/`, `==`, `!=`, `<`, `<=`, `>` or
  `>=` site to an `Int`-specialized opcode once it has seen `Int` operands. A site whose
  operands later stop being `Int` falls back to the generic opcode, which is how
  mixed `Int`/`Float` arithmetic keeps working after a rewrite. Off by default.
- `DIAMOND_QUICKEN_THRESHOLD=N` -- `Int` observations, counted across the whole VM,
  needed before a rewrite. Default 1.
- `DIAMOND_TRACE_QUICKEN` -- `quickened sites: N, deoptimized sites: M`.

### Stress and verification

- `DIAMOND_STRESS_GC` / `DIAMOND_STRESS_MINOR_GC` -- force a major or a minor
  collection before every allocation that could trigger one. Programs run far
  slower; this exists to expose a value that is not rooted when the collector runs
  (see [GC design](internal/gc-generational-design.md)).
- `DIAMOND_DEBUG_VERIFY` -- the bytecode verifier (run on every `ProgramBuilder#run`
  program and on the embedded prelude) disassembles what it checks and normally
  discards the text. With this set the disassembly goes to standard error.

## Server pause measurement

Skindicate 4 ran d6 2.5.2 with four workers for a full day without a restart.
The sample runs from 2026-12-21 05:00 UTC inclusive to 2026-12-22 05:00 UTC
exclusive. Filtering the append-only log by its first column excludes the earlier
2.5.1 deployment and the first eight minutes after the upgrade. The largest pause
in the whole file, 41.199 ms, occurred during the earlier startup.

For each row, sort pause times in microseconds across all threads and take
the nearest rank (round the percentile times the count up to a one-based index).
Times below are milliseconds. Rates cover all four workers together.

| Collection | Count | Per minute | p50 | p95 | p99 | Max | Over 10 ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Major | 74,074 | 51.44 | 1.113 | 1.804 | 3.378 | 27.309 | 45 |
| Minor | 3,683 | 2.56 | 0.968 | 2.313 | 8.667 | 23.428 | 19 |
| All | 77,757 | 54.00 | 1.106 | 1.812 | 3.537 | 27.309 | 64 |

Pauses summed to 92.85 worker-seconds. Each collection stops its own VM.
Pauses can overlap, so summing them cannot tell us how long a request waited.
Eight pauses exceeded 20 ms. Five fell within 205 ms of one another across all
four threads. Of the 64 pauses over 10 ms, 43 ended at minute 51, second 58
of an hour (UTC), including 18 of the 19 slow minor collections. Those 24
one-second intervals contained only 424 collections in total.

The service started at 04:51:57 UTC. Each worker checks for expired uploads
on its first one-second tick and repeats the sweep hourly. Each sweep builds
a set of referenced blobs and scans storage. This timing makes synchronized
maintenance worth testing first. The log does not identify the running code
or distinguish collector work from scheduling delays.

Median tracked bytes before and after collection were 1,115,300 and 557,588 for
major collections and 2,247,844 and 1,210,022 for minor collections. The median
after a major collection was 552,408 bytes in the first hour and 561,210 in the
last. These are per-VM measurements. Shortly after the sample the process had
92.4 MiB resident and a 107.7 MiB lifetime high-water mark. The service cgroup
peaked at 160.8 MiB against a 320 MiB limit with no OOM events. Those peaks
include startup. Neither is a time series of the managed heap.

This workload gives no clear reason to change the default thresholds. A larger
live heap or a different allocation pattern could give a different result.

### One worker cleaning up

The measurement was repeated from 2026-12-22 07:00 UTC inclusive to 2026-12-23
07:00 UTC exclusive, on the same d6 2.5.2 package and default thresholds. The app
had one change: a single worker claims each hourly upload sweep, where all four
used to run it at the same second.

| Collection | Count | Per minute | p50 | p95 | p99 | Max | Over 10 ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Major | 82,560 | 57.33 | 1.050 | 1.576 | 2.221 | 16.771 | 6 |
| Minor | 1,205 | 0.84 | 0.879 | 1.488 | 3.349 | 4.226 | 0 |
| All | 83,765 | 58.17 | 1.048 | 1.575 | 2.234 | 16.771 | 6 |

Pauses over 10 ms fell from 64 to 6, and none of the 6 overlapped a sweep. Most of
the long pauses in the first sample (43 of 64) came as four workers swept at once, not
from the thresholds. Pauses summed to 89.21 worker-seconds, close to the first day.

All 24 sweeps ran once an hour without a failure, with a median of 57.9 ms and a
maximum of 151.1 ms. No request overlapped one, so this sample cannot show what a
sweep costs a request. Of 1,530 requests, 3 took over 50 ms (maximum 96.9 ms) and
none failed. The first day had 7 of 2,032 (maximum 307.5 ms), but its traffic was
different, so the two are not a latency comparison.

The service cgroup peaked at 111.9 MiB in the 23.6 hours up to a restart at
06:07 UTC on 2026-12-23, when the host installed library updates. The 4,373 collections after the
restart include a startup. Without them the p99 is 2.249 ms, with the same 6 pauses
over 10 ms.

The default thresholds stay as they are.
