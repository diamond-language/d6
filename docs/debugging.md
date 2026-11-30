# Debugging

d6 has two ways to pause a program:

- **`debugger()` / `breakpoint()`** in the source ([Runtime features and
  debugging](runtime-reference.md#debugging)). It pauses, prints where it stopped and every
  live local, and waits for a line on standard input before carrying on.
- **`d6-dap`**, a Debug Adapter Protocol server. It gives an editor's own gutter breakpoints
  the same pause without editing the source, in VS Code's "Run and Debug" view or any other
  DAP client. The VS Code side is covered in `editors/vscode`'s "Debugging" section.

For a hands-on example, try the [pricing-bug walkthrough](../examples/debug_me/README.md),
with terminal and editor instructions and a corrected solution.

## What it supports

- Breakpoints set from the editor, added or removed at any time, even while the program
  runs, with no restart (see [Live breakpoints](#live-breakpoints)).
- A call stack, and the locals of the paused frame.
- `next`, `stepIn` (with a choice of call) and `stepOut`.

All of it reuses the pause and print machinery behind `debugger()`, not a separate engine.

Limits:

- **Only the innermost frame has locals.** The VM keeps no table of an outer frame's locals,
  only the paused statement's. `stackTrace` still shows every frame's name, file and line.
- **Breakpoints inside a `Thread` are ignored.** Each thread runs its own VM
  ([threads](threads.md)), and only the main VM's pauses reach the adapter.
- **No standard input** is forwarded to the program while it is paused.

## Building it

```sh
make dap        # build/diamond-dap, with build/d6-dap linked to it
make test-dap   # tests/dap_test.sh: a scripted setBreakpoints, launch,
                 # configurationDone and continue session against a fixture
```

`make test-all` includes `test-dap`.

## Live breakpoints

When a debug session runs a program, every statement gets a breakpoint check. Unlike
`debugger()`, which always pauses, the check pauses only if its line is in the set of armed
lines, and that set can change at any moment.

A `setBreakpoints` request replaces the whole set, whenever it arrives: before launch, while
the program runs, or while it is stopped elsewhere. `d6-dap` works out its complete
breakpoint table, across every source the client has set breakpoints in, and sends it to the
program. Nothing recompiles or restarts.

The cost is bigger bytecode: every statement in the program, prelude included, gets a check,
not just the lines with breakpoints. A debug session already does without the bytecode
cache, the prelude fast path and the JIT (a function containing a debug check is never
JIT-compiled), so speed isn't its goal. An ordinary `d6 script.d6` run has none of this and
pays nothing for it.

The program reads new breakpoints on every 32nd statement rather than every statement
(checking on every statement made a debugged loop about 3x slower), so a live change can take
effect up to 32 statements late. Whether a line is armed, and stepping, are still decided at
every statement.

## Stepping

`next`, `stepIn` and `stepOut` use the same per-statement checks. Each records the current
call depth and resumes; the program pauses at the first check that satisfies the step, with
`"reason": "step"` in the `stopped` event. An armed breakpoint always pauses first.

| Request | Pauses at |
|---|---|
| `stepIn` | the very next statement, at any depth |
| `next` | the next statement in the same frame, or a shallower one if the current statement returns, so calls it makes run to completion |
| `stepOut` | the next statement in the caller, right after the current call returns |

A tail call that runs in place ([callables](callables.md#tail-call-optimization)) keeps the
same depth on purpose, so stepping over such a call can't tell it from a new invocation:
`next` lands on the first statement of the new invocation instead of skipping it. That's an
accepted consequence of the two features meeting, not a bug in either.

### Choosing which call to step into

A line with several calls, such as `total = add(one(), two())`, has more than one place to
step into. `stepInTargets` (`supportsStepInTargetsRequest: true`) lists the calls the
paused statement makes, in the order they run (here `one`, `two`, `add`), and `stepIn` with
a `targetId` enters that one and runs the others to completion.

- The list comes with each pause, so `stepInTargets` answers without asking the program.
- A target is named after its callee: the method or function name, `new` for a constructor,
  `call` for a call through a closure.
- Entering a target pauses at the first statement one frame deeper in a function of that
  name. Two like-named methods on different receivers on one line can't be told apart: the
  first to run wins.
- If the chosen call is native (a built-in such as `.length()`) or never runs, the program
  pauses at the next statement at that depth or shallower, as `next` would.
- Only the innermost frame has targets.

## How it fits together

```text
editor (DAP client)  <--stdio, DAP-->  d6-dap  <--control socket-->  d6 (the program)
```

1. **The editor talks to `d6-dap`** over standard input and output, in `Content-Length`-framed
   JSON, the same transport as `d6-lsp`.
2. **Breakpoints wait for `configurationDone`.** `setBreakpoints` records `(path, line)`
   pairs, replacing whatever that path had. The program starts at `configurationDone`, not
   `launch`, so breakpoints sent in between are in its first armed set.
3. **The program starts.** `d6-dap` loads the program and its `require`d files the way the
   command line does, turns each breakpoint into a position in that combined source, and
   runs `d6 <program> [args...]` with a socket pair as the control channel. Its standard
   output and error come back as DAP `output` events, and its exit as `exited` and
   `terminated`.
4. **Later requests go over the channel.** A `setBreakpoints` while the program runs sends
   the complete new set as `{"command":"setBreakpoints","offsets":[...]}`. `next`, `stepIn`
   and `stepOut` send `{"command":"next"}` and so on; they need no arguments, because the
   program knows its own call depth when it reads them.
5. **Each pause reports back.** An armed breakpoint, a finished step or a `debugger()` call
   writes one JSON payload to the channel, with the stack, step-in targets, locals and a
   `"reason"` (`"breakpoint"` or `"step"`) that becomes the `stopped` event's reason. The
   program then reads commands, applying any `setBreakpoints` in place, until a `continue`,
   `next`, `stepIn` or `stepOut` arrives. The VM hand-parses the few command shapes it
   accepts, and only `d6-dap` uses a JSON library.
6. **`d6-dap` maps positions back** to the original file and line, the same way compiler
   errors are mapped, and answers the client's `stackTrace`, `scopes` and `variables`
   requests.

### Breakpoints across `require`d files

The adapter turns each `(path, line)` into a byte offset in the combined source, and each
breakpoint check carries its statement's line-start offset. So the same line number in two
files stays distinct, and a pause reports the right file and line.

## The environment contract

These are what another DAP client would set to drive `d6` directly.

- **`DIAMOND_DEBUG_FD=<fd>`** is an open, connected, full-duplex descriptor in the child
  process (a socket pair end; a plain pipe won't do). Each pause writes its
  `{"event":"paused","stack":[...],"targets":[...],"locals":[...]}` payload to it, and reads
  commands back from the same descriptor. It is read once, at VM start.
  - It also turns on breakpoint checks for every statement and the uncached compile, so a
    program started with no breakpoints is still ready for a live `setBreakpoints`.
  - Unset, negative or unparseable, `debugger()` keeps printing to standard output and
    waiting on standard input.
- **`DIAMOND_DEBUG_BREAKPOINT_OFFSETS=<offset>[,<offset>...]`** is the first armed set, as
  byte offsets of line starts in the combined source. This is what `d6-dap` sets; an empty
  value arms nothing.
- **`DIAMOND_DEBUG_BREAKPOINTS=<line>[,<line>...]`** is the older manual form, by line
  number. The same line number in different files collides, and the offset variable wins
  if both are set.

Either breakpoint variable, even without `DIAMOND_DEBUG_FD`, also turns on the
per-statement checks, which is handy for testing by hand without a DAP client.
