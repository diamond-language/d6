# Cooperative cancellation

How the [`cancellation`](../packages/cancellation/README.md) cut stops work: what a token
promises, where it reaches and where it doesn't, and the native waits underneath. The cut's
README has the API and examples.

## Sources, tokens and deadlines

A `Cancellation::Source` owns a `cancel()` that can be called more than once. Its token can be
passed to a Thread, through a Channel, or as a Supervisor argument.

- Sources and tokens are ordinary d6 objects. Their state is a shared Channel whose closing
  is permanent and visible in every heap.
- Cancelling a source consumes no message and doesn't cancel its parent.
- A child source keeps its parent's token and may add a deadline. Checks consult both.

Deadlines are `Time.monotonic()` seconds, worked out when the source is created, and stay
absolute when copied to another thread. A zero timeout has already expired, and a negative
one fails.

A check looks at the source's own explicit cancellation first, then its ancestors'
cancellations and deadlines, then its own deadline. Cancellation is final. If it races with
the work finishing, either can win.

## What a check does

`checkpoint()` raises `Cancellation::Cancelled`, or its subclass `DeadlineExceeded` when a
deadline passed.

- They are ordinary exceptions, so `ensure` blocks run.
- A broad `rescue StandardError` must re-raise them, or handle them, before applying any
  retry policy.
- Nothing is injected into another thread, and no thread is killed.

## Waiting

`token.sleep`, `token.receive(channel)` and `token.send(channel, value)` wait natively.

- Each wait registers with the channel and every ancestor source, and uses the earliest
  deadline. Closing any source wakes its waiters directly, with no polling timer.
- Scheduling and garbage collection can still add delay; there's no real-time guarantee.
- The wrappers keep a channel's close, end-of-input and type errors.
- A check comes before each operation, and cancellation can still race a successful one, so
  allow for side effects.

A VM with `Signal.trap` handlers returns from a wait at least every 10 ms to run them, and an
interrupted system call returns too. The token retries such wakeups after a check, and a
signal handler can safely cancel a source.

## Scopes

`Cancellation.scope(callback, timeout)` owns every child started with
`scope.spawn(callable, *args)`. The callable receives `(token, *args)` and follows the usual
Thread transfer rules: the scope's body may capture local state, but child callables may not.

| When | The scope |
|---|---|
| The body finishes | joins the children |
| The body raises | cancels and joins the children, then re-raises |
| A child raises | cancels its siblings, joins them all, and raises the first failure in spawn order |
| Both fail | raises the body's exception |
| A child is cancelled as expected | treats that child as finished normally |

- After a successful join the scope checks its own token, so a passed deadline isn't
  reported as success.
- `Scope.close()` cancels and then joins, and can raise a child's error.
- A scope belongs to the thread that created it.

## What a token doesn't reach

`Channel.receive`, `Thread.join`, sockets, SQL calls and plain CPU loops don't become
cancellable by themselves: nothing is raised in them, and an unsupervised worker is never
woken. A scoped child has to check its token and use bounded or nonblocking I/O; one that
doesn't can hold up the join.

Only a supervisor can end a blocking wait from outside:

- `Supervisor#stop(timeout_ms)` and a sibling's restart interrupt a supervised attempt
  between instructions and out of most blocking native waits (see
  [threads](threads.md#supervisors) for which). This interruption can't be rescued and isn't
  `Cancelled`.
- `Supervisor#stop()` without a timeout still waits. Cancel the shared source first, and
  catch the expected cancellation at the child's boundary so it returns normally instead of
  being restarted.

A crashing process doesn't run `ensure`.

## Native waits

`Channel.wait_readable(cancellations, deadline)` and `wait_writable` are readiness hints, not
reservations. They return `nil` on readiness, the channel closing, a cancellation channel
closing, the deadline, or a spurious wakeup, so callers check cancellation and retry their
nonblocking operation.

How a wait avoids missing a wakeup:

- Each wait owns a nonblocking pipe and registers a link on every channel it watches.
- Registering and checking the channel happen under that channel's lock, and send, receive
  and close notify waiters under the same lock, so a change either comes before the check or
  signals the pipe.
- Cleanup unregisters every link before closing the pipe.
- Only one channel lock is held at a time, and no user code runs under it. The handles
  passed in keep the channels alive until the wait returns.
- Duplicate cancellation channels are fine.

Deadlines are absolute: the wait recomputes its `poll` timeout from the deadline, even after
long waits, so it never stretches. Each active wait uses two file descriptors, and running
out raises an ordinary error without leaving a waiter registered.

`IO.poll` takes the same cancellation options, adding the pipe to the caller's descriptors.
Its integer-timeout form still works. With options, the deadline is absolute, so retries
don't extend it, and a spurious return has no ready entries.

## Sockets, DNS and TLS

- **`token.poll(readables, writables)`** checks the token before and after waiting, so a token
  cancelled while a socket became ready raises instead of reporting it.
- **`token.read(socket, count)`** retries until it has bytes or end of input, and
  **`token.write(socket, string)`** retries partial writes until everything is sent. They take
  only nonblocking TCP `Socket`s.
  - They don't close the socket or undo a partial write. Close it in `ensure`, and expect that
    a cancelled write may have sent part of its string.
  - Sockets stay in the VM that owns them: send a cancellation source to another thread, not
    the socket.
- **`token.resolve(host)`** is cancellable system DNS. An abandoned lookup keeps only native
  resources in a bounded worker pool and doesn't hold up VM cleanup or process exit.
- **`token.connect(host, port)`** resolves and tries the IPv4 and IPv6 addresses under one
  inherited deadline, closing failed or cancelled attempts. The socket it returns belongs to
  the caller.
- **`token.connect_tls(host, port, options = nil)`** carries the same deadline through DNS, TCP
  and a verified TLS handshake. A failed or cancelled handshake aborts the connection without
  waiting for a TLS shutdown. Success returns a blocking TLS socket owned by the caller. See
  [cancellable TLS handshakes](networking.md#cancellable-client-tls-handshakes) for options,
  ownership and the native stepping API.

A token doesn't interrupt a SQL call or a TLS read or write, and the VM adds no checks of its
own; only `Supervisor#stop(timeout_ms)` ends those.

HTTP servers have to opt in. Gremlin's `shutdown_token` mode uses these waits, shares one
drain deadline across its workers, and joins them before returning. Installing the
cancellation cut alone changes no existing I/O loop.

## Example service

The [job service](../examples/job_service/README.md) puts this together with SQLite, HTTP and
a supervised worker.

- Jobs have checkpoints, their own monotonic deadlines, and a cancellation request stored in
  the database.
- Shutting down cancels the shared root token: Gremlin closes its listener and drains HTTP for
  up to 0.5 seconds, while the worker requeues interrupted work.
- Once Gremlin returns, the owner joins the supervisor and closes its database; the worker
  closes its own database in `ensure`.
- Ordinary job failures keep the jobs cut's retry and backoff policy. Cancellation and timeout
  are separate, final outcomes.
