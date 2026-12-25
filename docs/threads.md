# Threads

`Thread` runs d6 code concurrently on native OS threads. Threads can use
multiple CPU cores; [`Fiber`](fibers.md) instead provides cooperative
concurrency within one OS thread.

## Creating and joining a thread

`Thread.new(callable, *args)` starts a thread immediately. The callable must
accept the supplied arguments and must not capture local state.

```ruby
def square(n)
  n * n
end

left = Thread.new(square, 6)
right = Thread.new(square, 7)

left.join()   # => 36
right.join()  # => 49
```

`join()` blocks until the thread finishes and returns its result. Joining the
same thread again returns the cached result. `alive?()` reports whether the
thread is still running without blocking.

### Dropped handles and shutdown

The VM owns every thread it starts. If an unjoined handle becomes unreachable,
garbage collection can continue while the worker and its descendants run.
Normal shutdown waits for them to finish.

If the main program ends with an uncaught exception while a thread or supervised
child is still running, d6 reports the exception and exits immediately with
status 70. A worker may be blocked on a channel that only the failed program
could drain.

### Unjoined errors

When d6 reclaims an unjoined thread with an uncaught exception, it writes
`d6: runtime error in unjoined thread: ...` and the backtrace to stderr. The
program keeps its exit status. The report omits threads stopped by their
supervisor.

Join a thread if its failure should change what the program does, or run it
under a [Supervisor](#supervisors).

## Isolated heaps

Every spawned thread has its own VM and heap. Threads do not share mutable
objects, class variables, globals, open files, sockets, or other runtime
resources. Arguments and return values cross the boundary as deep copies.

These values may cross a thread boundary:

- `nil`, booleans, integers, floats, strings, symbols, and bignums;
- arrays and hashes containing transferable values;
- instances whose fields contain transferable values;
- `Regexp` (compiled again in the receiving thread from its pattern and options);
- `Time` and `Tensor` (copied as plain data);
- zero-capture callables; and
- `Channel` (see [Channels](#channels) below) -- the one value that crosses
  by *reference*, not by deep copy: every thread that receives one gets its
  own handle onto the same underlying channel, not an independent copy.

Capturing closures and native-resource values such as Fiber, File, Listener,
Socket, TLS socket, ProgramBuilder, and Thread cannot cross the
boundary. Passing one raises `TypeError`.

The process permits at most 64 live spawned threads. Exceeding the limit
raises `ThreadError`. A thread stops counting when it's joined, or, if nobody
joins it, once it has finished and nothing refers to it.

A thread's memory is freed when it's joined. One that finishes unjoined keeps only its
result until then, or until nothing refers to it. A thread that started threads or a
supervisor of its own keeps its memory until nothing refers to it.

## Per-thread initialization

A spawned thread has every definition (top-level methods, classes, modules), but never
runs the program's top-level statements. What it starts with:

- **Constants** defined before `Thread.new` arrive as deep copies, including a `Regexp`,
  which is compiled again. The copy is the thread's own: changing a constant's array in
  one thread doesn't show in another.
- **Class variables a class body sets** (`@@cache = {}` beside the `def`s) are copied the
  same way when the thread starts.
- A constant defined after `Thread.new` is unset in the thread, and reading it raises
  `uninitialized constant`. A constant or class variable whose value can't cross (a
  `File`, a `Socket`, a database handle) is unset too (`nil` for a class variable).
- **Everything else the parent changed at run time** is not copied. A class variable a
  method set in the parent (a `configure` call) is unset in the child.
- A `Supervisor` child gets the constants defined when `add_child` ran, as a fresh copy
  for every restart.

So set up repositories, clients and other mutable services in each worker; a lazy
per-thread accessor is usually simplest. The same holds for multi-threaded Gremlin
servers: configuration done in the calling thread doesn't configure the request workers.

## Results and exceptions

If a worker raises an uncaught d6 exception, `join()` re-raises that
exception in the joining thread:

```ruby
def fail_work()
  raise ArgumentError.new("bad job")
end

worker = Thread.new(fail_work)

begin
  worker.join()
rescue error: ArgumentError
  puts(error.message())
end
```

An internal VM failure is reported as `ThreadError` at `join()`.

## Shared process state

Heaps are separate, but some things belong to the whole process:

- **Standard input and output.** Concurrent writes are memory-safe but may interleave, so
  serialize output when order matters.
- **Signals.** How the OS handles a signal is process-wide, but a `Signal.trap` closure
  lives in the VM that installed it. A VM without a matching trap leaves the signal for
  one that has it, and when several VMs trap the same signal, one of them claims each
  delivery. Keep signal handling in one owner, and broadcast cancellation through
  Channels when every worker needs to stop.

## Channels

`Channel` is a bounded, thread-safe mailbox: one thread `send`s, another
`receive`s, both blocking as needed. Unlike a plain return value, a channel
lets threads exchange values throughout their whole lifetime, not just once
at `join()`.

```ruby
def producer(ch)
  ["first", "second", "third"].each() do |item|
    ch.send(item)
  end
  ch.close()
end

ch = Channel.new(4)  # capacity: 0..1_000_000 (0 is a handoff, below)
worker = Thread.new(producer, ch)

loop
  item = ch.receive()
  break if item == nil
  puts(item)
end

worker.join()
```

- `send(value)` blocks while the channel is full, and `receive()` blocks while it's empty.
- `close()` wakes both: a blocked `send` raises `IOError`, and `receive` returns `nil` once
  every queued value has been taken. `nil` means "nothing left, ever", like end of file.
- `close()` can be called more than once. `closed?()` and `size()` answer without blocking.

### Without blocking

`try_send(value)` and `try_receive()` raise `WouldBlockError` at once instead of waiting
for room or a value, as nonblocking socket calls do.

A blocking `receive`, like `Thread#join`, doesn't run `Signal.trap` handlers while it
waits. For a wait that responds to signals or a timeout, combine the `try_` calls with the
readiness waits:

- `wait_readable(cancellations, deadline)` and `wait_writable(cancellations, deadline)`
  wait for a readiness hint, without taking a value or reserving room.
- `cancellations` is an Array of Channels (duplicates allowed); closing any of them wakes
  the wait. `deadline` is an absolute `Time.monotonic()` time in seconds, as a finite
  Float, or `nil` for none.
- Both return `nil` for every reason they wake: readiness, the channel closing, a
  cancellation channel closing, the deadline, or a spurious wakeup. After each return,
  check your cancellation and deadline, then retry the `try_` call.
- A VM with signal handlers installed returns from them periodically to run the handlers.

Most programs should use the [cancellation cut](../packages/cancellation/README.md) rather
than these low-level hints.

### Rendezvous channels: `Channel.new(0)`

A capacity of 0 makes a handoff. `send(value)` returns only once a receiver has
taken the value, so the two threads meet and the sender knows the value was
received, not just queued.

```ruby
ack = Channel.new(0)
worker = Thread.new(do_work, ack)
ack.send(:ready)      # blocks until the worker's receive() has the value
```

- A blocked `send` that is interrupted (the channel is closed, a deadline or
  cancellation fires) withdraws its value: it was not delivered. `close()`
  raises `IOError` in a sender whose value nobody took.
- `try_send` succeeds only while a blocking `receive` is parked on the channel,
  and returns without waiting for it to pick the value up. Otherwise it raises
  `WouldBlockError`. `wait_writable` is likewise ready only while a receiver is
  parked.
- `receive`, `try_receive` and `Channel.select` take from a rendezvous channel
  like any other. `Channel.select_send` raises `TypeError` for one: choosing
  among channels cannot promise that the receiver has the value.
- `size()` is always 0; nothing is buffered.

### Waiting on several channels: `Channel.select`

`Channel.select(channels, deadline = nil)` receives from whichever of several
channels has a value ready, like Go's `select` with only receive cases. It
returns `[index, value]` -- the position of the channel in `channels` and the
value taken from it -- and blocks until one is ready.

```ruby
orders = Channel.new(8)
cancels = Channel.new(1)

loop
  picked = Channel.select([cancels, orders])
  break if picked == nil
  index, value = picked[0], picked[1]
  break if index == 0          # a cancellation arrived
  puts("order: #{value}")
end
```

- When several channels are ready at once, the **first one in array order**
  wins, so list the channel that should take priority (a cancellation or
  shutdown channel) first. Selection is deterministic, not random as in Go.
- Closing a channel wakes a blocked `select`. A closed channel is still
  selected until its queued values are drained; after that it is skipped.
- It returns `nil` when nothing will arrive: the `deadline` (an absolute
  `Time.monotonic()` Float, as for `wait_readable`) passed, or every channel is
  closed and drained. `closed?` on the channels tells the two apart.
- Only one value is taken per call, under that channel's own lock, so several
  threads may select over the same channels without losing or duplicating
  values.
- `channels` must be a non-empty Array of Channels and `deadline` a finite
  Float or `nil`; anything else raises `TypeError`. Like a plain `receive`, a
  blocking `select` does not service `Signal.trap` handlers while parked --
  pass a short deadline and loop if you need to.

### Sending to whichever channel has room: `Channel.select_send`

`Channel.select_send(channels, value, deadline = nil)` is the send-side twin: it
sends `value` to the first channel (in array order) with room and returns that
channel's index, blocking until one has room.

```ruby
primary = Channel.new(4)
overflow = Channel.new(64)

where = Channel.select_send([primary, overflow], job)
puts("queued on the overflow channel") if where == 1
```

- When several channels have room, the **first one in array order** wins, so
  list the preferred destination first.
- A closed channel is skipped, not an error (unlike `send` on a closed
  channel). Closing a channel wakes a blocked `select_send`.
- It returns `nil` when nothing can accept the value: the `deadline` passed, or
  every channel is closed. `closed?` on the channels tells the two apart.
- The value is copied only into the channel it was sent to, under that
  channel's own lock, so a value that cannot cross a thread boundary raises
  `TypeError` exactly as `send` does.
- `channels` must be a non-empty Array of Channels and `deadline` a finite
  Float or `nil`; anything else raises `TypeError`. As with `select`, a parked
  call does not service `Signal.trap` handlers.

A `Channel` itself can be sent through another channel, passed as a
`Thread.new` argument, or stored in an array/hash/instance that crosses a
thread boundary -- every recipient shares the *same* channel (see the note
in [Isolated heaps](#isolated-heaps) above); only the values passed through
it are ever deep-copied. A value unsupported for cross-thread transfer
(a capturing closure, another native-resource handle) raises `TypeError` on
`send`/`try_send`, exactly as passing one to `Thread.new` already does.

## Cooperative cancellation

The experimental [cancellation cut](../packages/cancellation/README.md) provides
shared cancellation tokens, monotonic deadlines, cancellation-aware channel
waits, and task scopes. It uses explicit checkpoints and native channel wakeups
with monotonic deadlines. It does not change blocking native methods or inject
exceptions into threads.
See the [design and limitations](cancellation.md) and
[persistent job service](../examples/job_service/README.md).

## Supervisors

`Supervisor` restarts a worker automatically when it crashes -- an uncaught
exception or an internal VM failure -- instead of just ending it the way a
plain `Thread` would. By default it restarts only the crashed worker
(Erlang's `one_for_one` strategy); a crash in one child never affects its
siblings. `Supervisor.new(:one_for_all)` and `Supervisor.new(:rest_for_one)`
choose the other two strategies -- see [Restart strategies](#restart-strategies).

```ruby
def fetch_loop(url)
  loop do
    fetch_and_process(url)  # may raise on a transient network error
  end
end

sup = Supervisor.new()
sup.add_child(fetch_loop, "https://example.com/feed")
```

`add_child(callable, *args)` starts a supervised worker at once and returns its index (`0`,
`1`, `2`...) for `restart_count`, `last_error` and `alive?`.

- The callable follows `Thread.new`'s rules: it must accept the arguments and must not
  capture local state.
- Every attempt gets its own heap, like a `Thread`. Nothing carries from a crashed
  attempt to the next except the `add_child` arguments, copied fresh each time: a
  `Channel` argument stays the same channel, but a plain Array doesn't keep a crashed
  attempt's changes.
- A generic singleton reference with no captured value cells may carry immutable type
  bindings from its factory. Threads copy those along with workers, arguments and
  results, and a supervisor keeps a worker's saved bindings across attempts.
- A clean return ends that child for good; only a crash restarts it.
- By default each restart waits 20 ms after a crash, so a worker that crashes at once
  can't spin the CPU, and a child that always crashes is restarted forever. A
  [restart policy](#restart-policy) bounds both.
- A `Supervisor` takes at most 32 children; past that, `add_child` raises
  `SupervisorError`.

<!-- doc-check: skip -->
```ruby
sup.restart_count(0)  # => how many times child 0 has crashed and restarted
sup.last_error(0)     # => the most recent crash's message, or nil if it
                       #    has never crashed
sup.alive?(0)         # => true while child 0 is still running/restarting;
                       #    false once it has returned cleanly or been
                       #    stopped
```

### Wait for workers or stop them

- `join()` waits for every child to finish on its own. A child in an infinite
  crash-and-restart loop keeps it waiting.
- `stop()` disables further restarts and waits for each current attempt.
  A worker stuck in `Channel#receive`, a socket read, or an infinite loop
  keeps `stop()` waiting. With the cancellation cut, cancel the shared source
  first and have workers catch expected cancellation and return.
- Garbage collection disables restarts for an unreachable Supervisor and
  continues while the current attempts run. Normal VM shutdown waits for them.

### Stop with a deadline

`stop(timeout_ms)` puts a limit on the wait. It stops restarts, gives the current attempts
up to `timeout_ms` milliseconds (`0` to `2147483647`) to finish by themselves, then
interrupts whatever is still running and joins.

- It returns `true` if every child finished in time, and `false` if it had to interrupt
  one. `stop(0)` interrupts at once.
- An interrupted child has `alive?` false, no restart counted, and a `last_error` of
  `"stopped: Supervisor#stop timed out"`.

<!-- doc-check: skip -->
```ruby
sup.stop(5000)  # => true if everything wound down within 5 seconds
```

#### What an interruption reaches

A sibling restart uses the same interruption. The attempt's VM stops at its next
instruction. It isn't an exception, so nothing can rescue it, and `ensure` blocks don't
run. It ends an infinite loop or a crash loop, and it wakes a worker parked in any of
these blocking calls:

- `Channel#receive`, `#send` and `#wait_readable`;
- `IO.poll`, and so any sleep built on it;
- `Thread#join` (a thread the interrupted worker started is interrupted too, rather than
  waited for);
- `TCPServer#accept`, socket reads (`read`, `gets`), and `UDPSocket#receive`;
- a TCP or TLS connect, including its host-name lookup, a TLS handshake (client or
  `accept`), and TLS reads and writes;
- `Process.run`, whose child is killed;
- a SQLite, PostgreSQL or MySQL/MariaDB query, cancelled with `sqlite3_interrupt` or
  `PQcancel`, or by shutting the connection's socket down, which leaves that connection
  unusable;
- `MySQL.open`'s host-name lookup, connect and handshake. The connector runs on a helper
  thread, and an abandoned attempt cleans up after itself when the connector returns;
- reads from a pipe or device the worker opened itself (a named pipe, say);
- `gets()` on standard input, including a worker queued behind another reader. A
  partial line an interrupted reader consumed is finished by the next `gets()`, and no
  input helper is left running afterwards.

Those waits sleep in 20 ms slices, so the interruption lands within about that long.

Code running in the opt-in JIT is interrupted at its next loop iteration (a backward jump,
or a function's own tail call). Native Array block loops and C-driven iterators also check
before entering each compiled block, even a block with no loop. A compiled function with
no polling point and no blocking call runs to its end; use [cancellation](cancellation.md)
tokens for that case.

### Restart policy

`restart_policy(options)` bounds how hard a supervisor retries. It takes a
`Hash` with `String` keys, all optional, and must be called before the first
`add_child` (a later call raises `SupervisorError`):

```ruby
sup = Supervisor.new()
sup.restart_policy({"max_restarts": 5, "within_ms": 10000,
                    "backoff_ms": 50, "max_backoff_ms": 2000})
```

- `max_restarts` (0 to 100) and `within_ms` (default 5000): the supervisor
  gives up when more than `max_restarts` crashes, counted across all of its
  children, fall inside a sliding `within_ms` window. Without `max_restarts`
  there is no limit, as before. Restarts a sibling's crash caused do not count.
- `backoff_ms` (default 20) and `max_backoff_ms` (default `backoff_ms`, so no
  growth): the pause before a crashed child restarts starts at `backoff_ms` and
  doubles with each consecutive crash of that child up to `max_backoff_ms`. A
  child whose attempt stays up longer than `max_backoff_ms` starts over at
  `backoff_ms`.

When the supervisor gives up:

- it stops restarting anything and interrupts its other children the way a sibling
  restart does. Those children get `alive?` false and a `last_error` of
  `"stopped: the supervisor's restart intensity was exceeded"`;
- `failed?()` becomes `true`, and `add_child` raises `SupervisorError`;
- `join()` raises `SupervisorError` with the crash count, the window and the last error.
  That is how a program waiting on a supervisor learns it failed. `stop()` never raises;
- `restart_count` leaves out the crash that made it give up, since nothing restarted
  after it.

Invalid options raise `TypeError`: an unknown key, a value that is not an
`Int` in range, or a `max_backoff_ms` below `backoff_ms`.

### Restart strategies

`Supervisor.new(strategy)` takes an optional strategy symbol:

- `:one_for_one` (the default, same as `Supervisor.new()`): only the crashed
  child restarts.
- `:one_for_all`: when any child crashes, every other child that is still
  running restarts too.
- `:rest_for_one`: when a child crashes, the children added *after* it
  restart too; earlier children are untouched.

Any other value raises `TypeError`. Children that already finished with a
clean return stay finished under every strategy.

A sibling is restarted by [interrupting](#what-an-interruption-reaches) its current
attempt, which is then discarded.

- A sibling parked in one of the calls listed there wakes within about 20 ms. One parked
  in any other call restarts only once that call returns, and JIT code stops at its next
  loop iteration.
- The sibling's `restart_count` goes up, and its `last_error` becomes
  `"restarted: a sibling crashed"`.
- It restarts without the crash delay, since it wasn't failing on its own.

A `Supervisor` can't cross a `Thread.new` or `Channel` boundary; passing one raises
`TypeError`, as for `Thread`, `File` and the other handles in
[Isolated heaps](#isolated-heaps). Together with `add_child`'s no-capture rule, that means a
supervised child can never get a handle back to its own supervisor.

Supervision *trees*, where a supervisor's children are themselves supervised, need nothing
special: a supervised child is an ordinary callable on its own thread, and it can create
and manage a `Supervisor` of its own:

```ruby
def managed_subsystem(config)
  inner = Supervisor.new()
  inner.add_child(fetch_loop, config)
  inner.add_child(process_loop, config)
  inner.join()  # this outer worker "crashes" only if the whole subsystem does
end

sup = Supervisor.new()
sup.add_child(managed_subsystem, options)
```

Implementation details, copy semantics, and lifecycle invariants are
documented in [Concurrency internals](internal/concurrency-internals.md).

## Testing threaded code

Threaded bugs are timing bugs, and an idle many-core machine hides most of them.
Three checks exist for that:

- `make test-tsan` builds with ThreadSanitizer (it cannot combine with ASan/UBSan, so
  it is its own build) and runs the Thread, Channel and Supervisor cases once each.
- `make test-stress-threads` re-runs every case that uses `Thread`, `Channel` or
  `Supervisor` many times, each run pinned to two CPUs under a timeout. Pinning makes the
  scheduler interleave threads far more unevenly than an idle machine does; it found the
  `Supervisor#add_child` race that hung CI about once in 40 runs. `STRESS_RUNS`,
  `STRESS_CPUS`, `STRESS_TIMEOUT` and `STRESS_FILTER` tune it, and a failure prints the
  expected and actual output.
- `make test-stress-threads-tsan` is the same loop against the TSan build.

When a test of your own waits for threads, wait for the effect you assert on, not a
neighbouring one: a supervisor counts a restart before the new thread runs its first
line, so a test that waits for one sibling's restart can see another's still pending.
CI runs all three, the stress loop on arm64 as well.
