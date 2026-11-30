# cancellation

Cooperative cancellation, monotonic deadlines, and scopes that join their tasks.
Needs d6 1.4.0 or later. It is experimental: while its version is below 1.0, a minor
release may change the API.

## Installation

A project needs a `Cutfile` first: `facet new` creates one along with the project, and
`facet init` adds one to an existing directory (see the [package guide](https://github.com/diamond-language/d6/blob/main/docs/packages.md)).
Then, from the project directory:

```sh
facet add cancellation
facet install
```

This installs the cut into `cuts/cancellation/`; load it with `require_cut "cancellation"`.

## Usage

```ruby
require_cut "cancellation"

def worker(token, jobs)
  loop do
    job = token.receive(jobs)
    break if job == nil
    token.checkpoint()
    puts(job)
  end
end

def run(scope)
  jobs = Channel.new(2)
  scope.spawn(worker, jobs)
  scope.token().send(jobs, "hello")
  jobs.close()
end
Cancellation.scope(run, 5)
```

## Sources and tokens

`Source.new(parent_token = nil, timeout_seconds = nil)` creates a source. `source.token()`
returns its token, and `source.cancel()` cancels every copy of that token. A child source
sees its parent's cancellation without cancelling the parent. Tokens and sources can cross
threads and channels; scopes stay in the thread that owns them.

- `token.checkpoint()` raises `Cancellation::Cancelled`, or its subclass
  `Cancellation::DeadlineExceeded`.
- `token.sleep(seconds)`, `token.receive(channel)` and `token.send(channel, value)`
  wait until they finish or the token is cancelled.
- `token.poll(readables, writables)` waits on pollable I/O, up to the earliest inherited
  deadline. Readiness is a hint: every entry can come back false.
- `token.read(socket, count)` returns up to `count` bytes, or `nil` at end of input.
  `token.write(socket, string)` writes the whole string and returns its byte count.
  Both retry nonblocking TCP `Socket` operations and reject blocking File and TLS handles.
  A cancelled write may already have sent part of the string, so close sockets you own in
  `ensure`.

## Scopes

- `Cancellation.scope(body, timeout_seconds = nil)` joins every task the body spawns.
  If the body fails, its children are cancelled; if a child fails, its siblings are.
  Cleanup runs before the error propagates, including raised values that are not
  exceptions.
- For a longer-lived owner, such as a service, use `Scope.new(parent, timeout)` with
  `spawn`, `cancel`, `join` and `close`, and make sure `close()` runs when the owner exits.
- Scope bodies may capture locals. Spawned callables follow the normal Thread transfer rules.
- A child's expected cancellation ends at its task boundary. A scope's own deadline expiry
  still propagates out of `scope`.

## What cancellation can't interrupt

Waits use native channel notifications and the earliest inherited monotonic deadline, so
idle workers don't poll. Some things still need cooperation:

- CPU loops need `token.checkpoint()` calls.
- Blocking native calls already in progress are not interrupted, and a task that never
  checks its token can keep a scope from exiting.
- Cancellation can race with an operation that succeeds.
- With `Signal.trap` handlers installed, a wait returns at least every 10 ms to dispatch
  signals. This is not a latency guarantee.

Clean up resources in `ensure`, and handle `Cancellation::Cancelled` before any generic
retry `rescue`. The [design](https://github.com/diamond-language/d6/blob/main/docs/cancellation.md)
covers error precedence, deadlines, limitations and the native wait lifetime protocol.

Run the interpreted and compiled tests with
`DIAMOND_BIN=/absolute/path/to/d6 bash test.sh`.

## DNS and outbound TCP connections

`token.resolve(host)` returns the host's unique IPv4 and IPv6 addresses as strings, in the
system resolver's order. `token.connect(host, port)` takes a hostname or a numeric IP,
tries each address in turn after a failed connection, and returns a connected nonblocking
`Socket`.

- DNS and every connection attempt share the token's deadline, including inherited ones.
  The deadline does not reset per address, and addresses are not raced (no Happy Eyeballs).
- Cancellation stops the wait for DNS at once. A libc lookup already running may finish
  in a native worker, but it holds no VM objects and can't delay cleanup or exit.
- At most eight native lookups can be outstanding per process, abandoned ones included.
  When all eight are busy, another hostname lookup raises `IOError` at once. Numeric IPs
  don't count against the limit.
- Lookups use the system resolver, including the local hosts file. The cut adds no DNS cache.
- Failed and cancelled attempts close their descriptors. After success the caller owns the
  socket and closes it in `ensure`; `token.read` and `token.write` work on it.
- `token.connect_address` connects to a numeric address directly.

[Outbound TCP](https://github.com/diamond-language/d6/blob/main/docs/networking.md#nonblocking-outbound-tcp)
has an example.

## Cancellable TLS handshakes

`token.connect_tls(host, port, options = nil)` adds TLS negotiation to `connect`. DNS, TCP
and the handshake share the token's inherited deadline.

```ruby
source = Cancellation::Source.new(nil, 5.0)
socket = source.token().connect_tls("localhost", 8443, {"ca_file": "ca.pem"})
begin
  socket.write("hello")
ensure
  socket.close()
end
```

- The hostname is used for SNI and certificate checks; a numeric host is checked against
  the certificate's IP subject alternative names. Peer verification is always on.
- Options match `TLSSocket.connect` (trust store, client certificate, ALPN, session, and
  application read/write timeouts), except that `connect_timeout_ms` is not supported.
- Cancellation or any handshake failure closes the connection with `TLSSocket#abort`,
  which skips the TLS shutdown exchange.
- On success the caller owns an ordinary **blocking** TLS socket. Its reads and writes are
  not cancellable, and `token.read` and `token.write` reject it.
- Loading trust and certificate files is synchronous. The deadline is checked before and
  after, but can't interrupt the file reads.

The low-level API is `TLSSocket.start_handshake(connected_socket, host, options)`, which
takes the TCP descriptor from the socket you pass:

- Call `finish_handshake()` until it returns `nil`. Between calls, poll the TLS socket in
  the direction it returned (`"read"` or `"write"`).
- Application methods are rejected while the handshake is pending. Once it completes, I/O
  is blocking again and polling the TLS socket is rejected.
- `abort()` closes a pending or completed TLS socket without protocol I/O, and can be
  called more than once. `close()` still shuts down gracefully after completion.
