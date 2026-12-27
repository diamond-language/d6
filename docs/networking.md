# Networking and signals

[I/O and native services](io.md) · Previous: [Local I/O](local-io.md) · Next: [Databases](databases.md)

d6 has two styles of socket:

- **Blocking**: `TCPSocket`, `TCPServer`, `UDPSocket` and `TLSSocket`. Each call waits
  until it is done. They're the simplest choice for a script, or a server with one thread
  per connection.
- **Nonblocking**: `TCPServer.listen_nonblocking`, `Socket` and `IO.poll`. Calls return at
  once, and `IO.poll` waits on many sockets together. Fiber-based servers such as
  [`gremlin`](../packages/gremlin/README.md) are built on these.

## TCP sockets: `TCPSocket.connect`/`TCPServer.listen`/`.accept`

```ruby
server = TCPServer.listen(8080)
conn = server.accept()   # blocks until a client connects
line = conn.gets()
conn.write("echo: #{line}\n")
conn.close()

client = TCPSocket.connect("example.com", 8080)
client.write("hello\n")
client.gets()
client.close()
```

`TCPSocket.connect(host, port)` and `TCPServer.listen(port)` resolve addresses with
`getaddrinfo`, so IPv4 and IPv6 both work, and try each address in turn until one
succeeds. `port` is an `Int` and `host` a hostname or address String. A failure raises
`IOError` with the reason from the attempt that actually failed.

Two programs on one machine can use a socket file instead of a port:
[`UNIXSocket.connect(path)` and `UNIXServer.listen(path)`](api/network.md#unixsocket-and-unixserver)
return the same values and take part in `IO.poll` the same way.

A connected socket, from `connect` or `accept()`, is a `File` underneath: `.read()`,
`.read(n)`, `.gets()`, `.write(value)` and `.close()` behave exactly as they do on a file.

### Listening

`TCPServer.listen(port)` takes keyword options after the port, in any order:

<!-- doc-check: skip -->
```ruby
server = TCPServer.listen(0, host: "127.0.0.1", backlog: 16)
server.port()   # => the port the kernel chose
```

- **`host:`** binds one address (`"127.0.0.1"`, `"::1"`, a hostname) instead of every
  interface.
- **`backlog:`** is the `listen(2)` queue length, a positive `Int` (default `SOMAXCONN`).
- **`reuse_port:`** (default `false`) sets `SO_REUSEPORT`, so several listeners can bind
  the same port and the kernel spreads new connections across them. Without it, a second
  listener on a bound port raises `IOError`. A multi-threaded server needs it, because a
  `Listener` can't cross a thread boundary (see [Isolated heaps](threads.md#isolated-heaps)):
  each worker opens its own listener on the shared port, as `gremlin` does.

`listener.port()` returns the bound port, which is how to find a listener opened on port
`0`. `listen_nonblocking` takes the same options. A listener is closed by the garbage
collector if it becomes unreachable while still open.

### Connected sockets

- `shutdown_write()` flushes what was written and half-closes the connection: the peer
  reads to end of file, while this side can still read the reply.
- `peer_address()` is the remote address as text: `"203.0.113.7"` or `"2001:db8::1"`, with
  an IPv4-mapped IPv6 peer shown as plain IPv4. It is `nil` when there's no such address
  (a socket still connecting, a Unix-domain peer). Behind a proxy it is the proxy's
  address; read the client from the proxy's forwarding header.

Both raise `IOError` on something that isn't a socket.

### Connect options

`TCPSocket.connect(host, port, options)` takes an optional third argument, a Hash:

```ruby
client = TCPSocket.connect("example.com", 8080,
    {"connect_timeout_ms": 5000, "read_timeout_ms": 10000})
```

- **`recv_buffer_bytes`** / **`send_buffer_bytes`** set `SO_RCVBUF` / `SO_SNDBUF` before
  connecting, so the window is negotiated from them. The kernel clamps the value (and
  Linux doubles it).
- **`connect_timeout_ms`** bounds the `connect(2)` step, per address rather than across
  all of them: a timeout moves on to the next address, as a refusal does.
- **`read_timeout_ms`** / **`write_timeout_ms`** set `SO_RCVTIMEO` / `SO_SNDTIMEO`, for
  every later read and write. A timeout raises `IOError` ("read error: timed out", or
  "write error: timed out").

A key you leave out keeps the OS default, which waits forever. An unknown key, or a value
of the wrong type, raises `TypeError`.

## Non-blocking sockets: `TCPServer.listen_nonblocking`, `Socket`, `IO.poll`

```ruby
listener = TCPServer.listen_nonblocking(8080)
conn = listener.accept()   # nil immediately if nothing's pending -- never blocks
if conn != nil
  begin
    data = conn.read(4096)   # nil at EOF, or the bytes actually available right now
  rescue error: WouldBlockError
    # nothing to read yet -- not an error, just not ready
  end
  conn.write("hi")           # returns the byte count actually written (may be partial)
  conn.close()
end

ready = IO.poll([listener], [], -1)   # -1 blocks until something's ready, 0 polls once
ready["readable"][0]   # true/false, one entry per readables input, same order
```

A blocking `.accept()`, `.read()` or `.write()` stops the whole thread, not just one
connection, so a fiber per connection gains nothing from them. These calls return at once
instead, which lets each fiber hand control back to a scheduler while it waits.

### `TCPServer.listen_nonblocking(port)`

The same as `TCPServer.listen`, except the listening socket is nonblocking: `.accept()`
returns `nil` instead of waiting when no connection is pending.

### `Socket`

`.accept()` on a nonblocking listener, and `TCPSocket.connect_nonblocking`, return a
`Socket`. Each accepted connection is made nonblocking too, since Linux doesn't pass that
on from the listener.

- `.read(n)` returns the bytes available now (up to `n`), `nil` at end of file (the peer
  closed), or raises `WouldBlockError` when nothing has arrived yet. A blocking read can't
  tell "not yet" from "never"; this one can.
- `.write(value)` returns the number of bytes actually written. A partial write is normal
  when the send buffer fills, and the caller retries the rest (as gremlin's
  `NonblockingConnection#write` does).

A `Socket` isn't a `File`: it reads and writes the descriptor directly, because stdio's
buffering can hide the "nothing available yet" signal a poll loop depends on.

### `IO.poll(readables, writables, timeout_ms)`

`IO.poll` waits until something in either list is ready, or the timeout passes (`-1` waits
forever, `0` checks once).

- The lists may hold nonblocking listeners and `Socket`s, `UDPSocket`s, `Channel`s (see
  below), TLS sockets while a handshake is pending or when opened nonblocking, and a
  `Process.spawn` handle's streams (see [Processes](processes.md)).
- A `UDPSocket` is readable once a datagram is queued, so the next `.receive()` can't
  block. That is how to give a UDP receive a timeout.
- Blocking listeners and files are rejected: their readiness would mean nothing.

It returns `{"readable": [...], "writable": [...]}`, each an Array of `Bool`s in the same
order as its input list: `readable[i]` says whether `readables[i]` is ready.

- The same socket may appear in both lists, or twice in one.
- A hang-up or error on a descriptor counts as ready in both directions, so the next read
  or write sees it.

### Wait for sockets and channels together

A `Channel` can appear alongside descriptors in either readiness list.

```ruby
ready = IO.poll([listener, results], [outbox], -1)
# ready["readable"][0] is the listener's readiness.
# ready["readable"][1] is the results channel's readiness.
# ready["writable"][0] is the outbox channel's readiness.
```

- A channel is readable when it holds a value or is closed, and writable when there is
  room to send (for a rendezvous channel, a waiting receiver) or it is closed.
- Readiness is a hint. Another thread may take the value or the room first, so call
  `try_receive()` or `try_send(value)` and retry on `WouldBlockError`. Polling takes
  nothing and reserves nothing.
- A channel change or a trapped signal may wake the call with every entry `false`. Check
  your conditions and poll again.

### Cancellation and absolute deadlines

`IO.poll(readables, writables, {"cancellations": channels, "deadline": deadline})` returns
the same result as the timeout form.

- `cancellations` is a required Array of Channels (duplicates and an empty Array are
  fine). Closing any of them wakes the wait.
- `deadline` is an absolute `Time.monotonic()` time, as a finite Float, or `nil` (the
  default) for none.
- An unknown option or a wrong type raises `TypeError`.

It returns on readiness, cancellation, the deadline, or a spurious wakeup, possibly with
every entry `false`. It raises nothing for cancellation and consumes no data, so check
your cancellation and deadline, then retry the nonblocking call. An expired deadline, or a
cancellation channel already closed, returns at once.

Signals:

- With only descriptors in the lists, a VM with signal handlers returns at least every
  10 ms to run them.
- With channels in the lists, a trapped signal ends the wait early.
- A VM without handlers never wakes on a timer.

The [cancellation cut](../packages/cancellation/README.md) wraps all this:

- `token.poll(readables, writables)` checks the token before and after each wait.
- `token.read(socket, count)` and `token.write(socket, string)` retry nonblocking TCP
  `Socket` operations until done. `read` returns up to `count` bytes, or `nil` at end of
  file; `write` writes the whole string and returns its byte count.
- A cancelled write may already have sent part of the string. The caller still owns the
  socket and should close it in `ensure`.
- Blocking TCP and TLS handles and SQL calls are outside this contract.

## Nonblocking outbound TCP

`TCPSocket.connect_nonblocking(address, port)` starts a TCP connection and returns a
nonblocking `Socket` at once.

- `address` must be a numeric IPv4 or IPv6 string (`"127.0.0.1"`, `"::1"`), without URL
  brackets or a scope suffix. Hostnames are rejected, so DNS can't block the call.
- `port` is an Int from 1 to 65535. Invalid arguments raise `TypeError`.

`socket.finish_connect()` reports progress: it returns `nil` once connected, raises
`WouldBlockError` while pending, and on a final failure closes the socket and raises
`IOError`.

- Wait for the socket to be writable with `IO.poll` before calling it again. Being
  writable alone doesn't prove the connection succeeded.
- It can be called again on a connected or accepted socket. Reads and writes also check a
  pending connection.
- `close()` abandons a pending connection, and can be called more than once.

These sockets stay in the VM that created them. For hostnames and blocking buffered I/O,
use `TCPSocket.connect`.

For a connection you can cancel, use the cancellation cut's `token.connect`:

```ruby
source = Cancellation::Source.new(nil, 2.0)
token = source.token()
socket = token.connect("localhost", 8080)
begin
  token.write(socket, "hello")
  response = token.read(socket, 4096)
ensure
  socket.close()
end
```

- It takes a hostname or a numeric IP. It resolves the host, then tries each unique IPv4
  and IPv6 address in resolver order after a failed attempt.
- The earliest inherited deadline covers DNS and every attempt, and doesn't restart.
  Addresses are tried one at a time, without Happy Eyeballs racing.
- Failed and cancelled attempts are closed; on success the caller owns the socket.
- `token.connect_tls` carries the same deadline through TLS negotiation.

### Cancellable system DNS

`token.resolve(host)` does the resolution on its own. Underneath is
`DNS.resolve(host, cancellations, deadline)`:

- `host` is a hostname String, `cancellations` an Array of Channels, and `deadline` an
  absolute `Time.monotonic()` Float or `nil`.
- It returns the unique numeric addresses in the system resolver's order, or `nil` if a
  channel closes or the deadline passes.
- A DNS failure, or no free lookup worker, raises `IOError`. Invalid arguments raise
  `TypeError`: an empty host, an embedded NUL, URL brackets, or an IPv6 scope suffix.
- The sandbox's network policy applies to DNS, numeric addresses included.

Lookups run in native workers while the calling VM waits and keeps running its signal
handlers.

- Cancelling abandons the wait but can't stop libc's resolver. A worker holds only its own
  C buffers and descriptors, never the VM, and isn't joined when the VM shuts down.
- At most eight lookups can be outstanding per process, abandoned ones included. Further
  hostname lookups fail at once until a worker finishes; numeric addresses skip the pool.
- There is no DNS cache, and the system's hosts and NSS configuration apply.

### Cancellable client TLS handshakes

`token.connect_tls(host, port, options = nil)` resolves and connects with the token, then
negotiates TLS under the same deadline and cancellation channels.

- Certificate verification is mandatory, against the original hostname (or the IP subject
  alternative names for a numeric host), never a resolved IP.
- Trust store, client certificate, ALPN, session, and application read and write timeout
  options match `TLSSocket.connect`. `connect_timeout_ms` is rejected, since the token owns
  the deadline.
- It checks cancellation before each attempt and after completion. On failure it calls
  `abort()`, which closes without a TLS shutdown exchange.
- A successful handshake returns an ordinary blocking TLS socket, owned by the caller. Its
  reads and writes aren't cancellable, and loading trust and certificate files is still
  synchronous.

`TLSSocket.start_handshake(socket, host, options = nil)` is the native building block. It
takes a connected nonblocking `Socket`:

- Once the arguments pass validation, the descriptor belongs to the TLS socket, and a later
  setup failure closes it. A validation failure leaves it with the original socket.
- While pending, the TLS socket allows only `finish_handshake()`, `close()` and `abort()`.
- `finish_handshake()` returns `"read"` or `"write"` (poll that direction, then call it
  again) or `nil` when done. A final error closes the connection at once, and calling it
  after completion does nothing.
- `IO.poll` accepts the TLS socket while the handshake is pending, and afterwards if it
  was opened nonblocking (the `"nonblocking" => true` option; see the
  [networking reference](api/network.md#nonblocking-tls)).

## Gremlin HTTP and timing

The [`gremlin`](../packages/gremlin/README.md) cut can keep HTTP/1.1 connections open
between requests with `keep_alive: true`. Each request gets its own deadline, idle sockets
expire, and a busy connection serves up to 100 requests before closing.

`on_event:` takes a callable that receives each timing event and the worker context:

<!-- doc-check: skip -->
```ruby
require_cut "gremlin"

def handler(request, context)
  [200, {"Content-Type": "text/plain"}, "ok"]
end

def tick(context)
  nil
end

def observe(event, context)
  if event["type"] == "http_request"
    puts(event["response_finished_at"] - event["parse_started_at"])
  elsif event["type"] == "tick"
    puts(event["started_at"] - event["scheduled_at"])
  end
end

gremlin_serve(8080, handler, tick_interval: 1.0, on_tick: tick,
  host: "127.0.0.1", keep_alive: true, on_event: observe)
```

- Times are seconds on the monotonic clock.
- A request's `accepted_at` belongs to its socket, shared by every request that socket
  serves, so time one request from `parse_started_at`.
- Observers run synchronously in the worker, so keep them short. With several workers, use
  a callable that captures no local variables.

## HTTP and WebSocket client transports

The [`http`](../packages/http/README.md) and [`websocket`](../packages/websocket/README.md)
clients can use a stream your application connects itself. Use a connector when the
application already manages socket readiness and wants one connection path for both.

| Client | Where to pass the connector |
|---|---|
| `http_request` | `"connector"` in its fifth argument, the options Hash |
| `HttpSession.new` | `"connector"` in the session options Hash |
| `websocket_connect` | The `connector:` keyword |

With an adapter named `connect_transport`, pass the same callable to both clients.

<!-- doc-check: skip -->
```ruby
require_cut "http"
require_cut "websocket"

session = HttpSession.new({"connector": connect_transport})
response = session.request("GET", "https://example.com/status")
ws = websocket_connect("wss://example.com/live", connector: connect_transport)
```

The connector receives `(host, port, tls, options)` for each new connection, and returns a
stream whose:

- `gets()` returns a line without its line ending;
- `read(n)` returns `n` bytes, fewer only at end of file;
- `write(bytes)` sends the whole string;
- `close()` releases the socket.

Readiness waits and partial writes are the adapter's job. For HTTPS and WSS, the connector
also sets up TLS and verifies the certificate for the original host.

An HTTP session's `"retry_stale"` option controls retries after an I/O error on a reused
socket: `"safe"` (the default) retries GET, HEAD, OPTIONS and TRACE once, `"never"` turns
retries off, and `"always"` is only for requests your application can safely replay.
Redirects are configured separately.

## UDP sockets: `UDPSocket.bind`/`UDPSocket.open`, `.send`/`.receive`

```ruby
server = UDPSocket.bind(9999)
result = server.receive(1024)   # blocks until a datagram arrives
puts(result["data"])            # the bytes, as a String
puts(result["host"])            # sender's address, e.g. "127.0.0.1"
server.send("ack", result["host"], result["port"])
server.close()

client = UDPSocket.open()
client.send("hello", "example.com", 9999)
reply = client.receive(1024)
client.close()
```

UDP has no connection, no handshake, and no ordering or delivery guarantee. One socket
sends to and receives from whatever address each call names.

- **`UDPSocket.bind(port)`** binds a known local port, the "server" side. It listens on
  every interface; `UDPSocket.bind(port, host: "127.0.0.1")` binds one address or hostname
  instead, like `TCPServer.listen`'s `host:`. A `host:` that isn't a String raises
  `TypeError`.
- **`UDPSocket.open()`** opens a socket with no local address, the "client" side: the OS
  picks an ephemeral port on first use. It is IPv4-only, because there is no destination
  yet to choose an address family from. `bind` has no such limit.
- **`.port()`** is the local port, so a server bound to port `0` can say where it is. On an
  `open()` socket it is `0` until the first `.send` assigns one.
- **`.send(data, host, port)`** resolves `host` (IPv4 or IPv6) and tries each address on the
  same socket until one works, and returns the number of bytes sent.
- **`.receive(n)`** waits for a datagram and returns `{"data": ..., "host": ..., "port": ...}`.
  A datagram longer than `n` is truncated by the kernel. `host` is always a numeric
  address, never a reverse-DNS lookup that could block or fail.
- **`.close()`** can be called more than once.

## Signals: `Signal.trap`

```ruby
def run()
  def handler()
    puts("shutting down")
  end
  Signal.trap("INT", handler)
  # ... normal program, including blocking calls ...
end
run()
```

`Signal.trap(name, handler)` runs a `Callable[0]` when the named signal arrives. The names
are a small fixed set:

| Name | Sent by |
|---|---|
| `"INT"` | Ctrl+C |
| `"TERM"` | `kill` |
| `"HUP"` | a terminal or controlling process hanging up |
| `"WINCH"` | a terminal window resize |

`INT`, `TERM` and `HUP` mean "someone asked this process to stop". Trap them to close a
server's listener and finish in-flight work rather than die mid-request. `SIGKILL` and `SIGSTOP` can't
be caught by anything, and no other signal can be trapped. A `name` that isn't a String, a
`handler` that isn't a `Callable` (a nested `def`), or an unknown name raises `TypeError`.

### When a handler runs

The OS-level handler only sets a flag, which is all POSIX allows. d6 runs your handler
later, synchronously:

- **Running code** checks the flag on every backward jump, every call, and each pass
  through the dispatch loop, so a loop or recursion runs the handler within a few
  instructions.
- **Blocking calls** (`TCPServer#accept`, `IO.poll`, `UDPSocket#receive`, a socket read)
  could wait forever, so d6 installs its handlers without `SA_RESTART`. The signal
  interrupts the system call, d6 runs the handler, then retries the call. A signal that
  arrives just before the wait starts is caught too. To the caller, `.accept()` still
  waits for a connection or raises a real error; it just stays responsive meanwhile.
- `TCPSocket.connect` and buffered `File` and stdin reads don't do this: a signal that
  arrives while one is blocked is handled when the call returns.

A handler that raises an uncaught exception behaves like an exception raised at the
interrupted point: whatever `rescue` was active there can catch it.

When testing `Signal.trap` from a shell script, remember that bash starts background
commands with `SIGINT` and `SIGQUIT` ignored, and that survives `exec`, so `kill -INT`
won't reach a d6 handler started with a plain `... &`. Reset the signal first:

```sh
(trap - INT; exec ./build/d6 signal_test.d6) &
```

## TLS: `TLSSocket.connect`/`TLSServer.listen`/`.accept`

```ruby
listener = TLSServer.listen(8443, "cert.pem", "key.pem")
conn = listener.accept()
puts(conn.gets())
conn.write("hello over TLS\n")
conn.close()
listener.close()
```

```ruby
conn = TLSSocket.connect("example.com", 443)
conn.write("GET / HTTP/1.1\r\nHost: example.com\r\nConnection: close\r\n\r\n")
puts(conn.read())
conn.close()
```

TLS uses the system's OpenSSL rather than code of d6's own: writing TLS from scratch would
be a security liability, not just extra work.

### Connect as a client

`TLSSocket.connect(host, port, options)` resolves and connects like `TCPSocket.connect`,
accepting `connect_timeout_ms`, `read_timeout_ms` and `write_timeout_ms`, then performs the
TLS handshake.

The peer certificate must chain to a trusted CA and match `host`, which d6 also sends as
SNI. An untrusted certificate or a host mismatch raises `IOError`.

```ruby
conn = TLSSocket.connect("internal.example.com", 443,
    {"ca_file": "internal-ca.pem"})

conn = TLSSocket.connect("example.com", 443,
    {"cert": "client-cert.pem", "key": "client-key.pem"})
```

- **`ca_file`** / **`ca_path`** load a CA bundle file and/or directory as the trust store
  instead of the system's, for an internal CA or a test server. Without them, the system
  store is used, honouring `$SSL_CERT_FILE` and `$SSL_CERT_DIR` (which is how d6's own TLS
  tests use a test CA). Verification is never optional; these only choose the store.
- **`cert`** / **`key`** are a client certificate chain and private key (PEM files) for
  mutual TLS, sent only if the server asks for one.
  - They go together: one without the other raises `TypeError`, before any network
    activity.
  - A missing or unreadable file, or a key that doesn't match the certificate, raises
    `IOError`.
- **`alpn`** is an Array of protocol names (1–255 bytes each) to offer, in preference
  order, for Application-Layer Protocol Negotiation:

  <!-- doc-check: skip -->
  ```ruby
  conn = TLSSocket.connect("example.com", 443, {"alpn": ["h2", "http/1.1"]})
  conn.alpn_protocol()   # => "h2", or nil if nothing was negotiated
  ```

  - The list is checked before any network activity.
  - The server chooses: the first protocol in *its* list that the client also offered.
  - No protocol in common is a handshake failure (`IOError`), not a silent fallback.
- **`session`** is a blob saved by `#session` (below), to try resuming that session. It is
  best-effort: a blob that doesn't parse (corrupt, from another OpenSSL build, or for a
  rotated ticket key) is ignored, and TLS does a full handshake instead.
  `#session_reused?` tells you which happened.

An unknown key, or a value of the wrong type, raises `TypeError`, and `options` may be
`nil` (the default).

### Read the negotiated protocol

`TLSSocket#alpn_protocol()` is the negotiated ALPN protocol name, or `nil` if ALPN wasn't
offered or nothing was agreed. It works on client and accepted connections alike.

### Save a resumable session

`TLSSocket#session()` returns the current session as an opaque String, to pass as a later
`TLSSocket.connect`'s `session` option, or `nil` if there is none yet.

**Call it only after at least one read** (`.gets()` or `.read()`). Under TLS 1.3, the
session ticket arrives after the handshake and OpenSSL processes it during a later read, so
calling `session()` straight after connecting can return `nil` even though a ticket is on
its way.

### Inspect the peer certificate

`TLSSocket#peer_subject()` and `#peer_fingerprint()` describe the certificate the peer
presented:

- `peer_subject` is its subject in RFC 2253 form, most specific name first
  (`O=Acme,CN=alice`).
- `peer_fingerprint` is its SHA-256 fingerprint as 64 lowercase hex characters (what
  `openssl x509 -fingerprint -sha256` prints, without the colons or capitals): a stable
  identity to pin or look up.

On a connection accepted by a listener with `client_ca`, that is the client's verified
certificate; on a `TLSSocket.connect` connection, the server's. Both are `nil` when the
peer presented no certificate, and raise `IOError` on a closed socket.

### Read the SNI host name

`TLSSocket#server_name()` is the SNI host name: on an accepted connection, the name the
client asked for (`nil` if it sent none, as for an IP address); on a client connection,
the name it requested.

### Check session resumption

`TLSSocket#session_reused?()` says whether the connection resumed an earlier session
rather than doing a full handshake. It is the only reliable check, because a `session`
that fails to resume (an expired ticket, say) doesn't raise.

### Listen as a server

`TLSServer.listen(port, cert_path, key_path, options)` binds and listens like
`TCPServer.listen`, then loads a certificate chain and private key (PEM files) once, for
every connection. A broken certificate or key fails at `listen` rather than on the first
connection. `options` (a Hash, or `nil`) takes two keys:

- **`alpn`** is the protocols this server will negotiate, in its own preference order.
- **`client_ca`** is the path to a PEM file of the CAs client certificates must chain to.
  It turns on mutual TLS:
  - the server asks every client for a certificate and **refuses the connection unless one
    arrives that verifies**; there is no optional mode;
  - a refusal makes `.accept()` raise `IOError` ("peer did not return a certificate",
    "certificate verify failed"), which a server loop should rescue and carry on from;
  - under TLS 1.3 the client learns of the refusal only on its first read, as an `IOError`
    such as "certificate required" or "unknown ca", because its own handshake finishes
    before the server judges the certificate;
  - the file is loaded at `listen`, so a bad path fails there (`cannot load client CA '...'`),
    and a non-String raises `TypeError`.

Without `client_ca`, the server never asks for a client certificate.

Session resumption needs no server option: a listener reuses one TLS context and ticket
key for every connection, so a returning client's `session` simply works against it.

### Accept a connection

`.accept()` on a TLS listener waits for a connection like `TCPServer#accept`, staying
responsive to trapped signals while it waits, then performs the server-side handshake.

There is no `TLSServer.listen_nonblocking`. For a cancellable client handshake, use
`TLSSocket.start_handshake`.

### Read, write, and close a TLS connection

`connect()` and `accept()` both return a TLS socket with the same methods and behaviour as
a `File`: `.read(n)`, `.read()`, `.gets()` (with `nil` at end of file), `.write(value)` and
`.close()`. A completed connection does blocking I/O, so code such as the `http` cut's
`conn.gets()` and `conn.write()` works on plain and TLS connections alike.

`.close()` sends this side's `close_notify` once, without waiting for the peer's, then
frees the connection and closes the descriptor.

### Writes after a peer reset

d6 ignores `SIGPIPE` for the whole process, so a write to a connection the peer has reset
raises `IOError` (`EPIPE`) instead of killing the process. That applies to TCP, UDP and
standard output too (see [Local I/O](local-io.md#write-failures)).

TLS is where this showed up first. A TLS 1.3 server sends a session ticket right after the
handshake, and a client that disconnects without reading it leaves the ticket unread in
the kernel buffer, which makes Linux send a reset instead of a normal close. The server's
next write then hits the reset.
