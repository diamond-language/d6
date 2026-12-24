# Networking

[API reference](index.md) · Previous: [Supervisor](supervisor.md) · Next: [Databases](database.md)

TCP, Unix, TLS and UDP sockets, plus DNS lookups. Everything here needs the
`network` sandbox capability. [Networking and signals](../networking.md)
covers timeouts, cancellation and the TLS options in more depth.

There are two kinds of TCP connection:

- A blocking connection, from `TCPSocket.connect` or a `TCPServer.listen`
  listener, is a [File](file.md): `read`, `gets`, `write` and `close` behave as
  they do on a file, plus the socket methods below.
- A non-blocking `Socket`, from `connect_nonblocking` or a
  `listen_nonblocking` listener, never waits. Wait for it with `IO.poll`
  (see [Process, Signal, streams and IO](process.md)).

Each write leaves at once, however small (`TCP_NODELAY` is set). Build a message as one String
when you can, since every write is a system call and usually a packet.

```ruby
server = TCPServer.listen(0, host: "127.0.0.1")

def client(port)
  conn = TCPSocket.connect("127.0.0.1", port)
  conn.write("hello\n")
  reply = conn.gets()
  conn.close()
  reply
end

worker = Thread.new(client, server.port())
conn = server.accept()
conn.gets()              # => "hello"
conn.write("hi back\n")
conn.close()
worker.join()            # => "hi back"
```

## TCPSocket

### `TCPSocket.connect(host, port, options = nil) -> File`

Connects to `host`, a name or address, trying each address it resolves to.
Raises `IOError` when every attempt fails. `options` is a Hash with
`"connect_timeout_ms"`, `"read_timeout_ms"`, `"write_timeout_ms"`,
`"recv_buffer_bytes"` and `"send_buffer_bytes"`; a timed-out read or write
raises `IOError`.

The connection reads and writes like a [File](file.md), except that `write`
sends its text at once, with no `flush` needed; a connection that
`TCPServer.listen`'s `accept` returns does the same. `read(n)` waits for `n`
bytes or the end of the stream. To take whatever has arrived, use a
non-blocking `Socket` instead.

### `TCPSocket.connect_nonblocking(address, port) -> Socket`

Starts connecting to a numeric IPv4 or IPv6 address and returns at once. A
host name raises `TypeError`; resolve it with `DNS.resolve` first. Call
`finish_connect` once `IO.poll` reports the socket writable.

## TCPServer

### `TCPServer.listen(port, host:, backlog:, reuse_port:) -> Listener`

Listens on `port` (`0` picks a free one). The keywords are optional: `host:`
binds one address instead of every interface, `backlog:` sets the queue
length and `reuse_port: true` sets `SO_REUSEPORT`.

### `TCPServer.listen_nonblocking(port, host:, backlog:, reuse_port:) -> Listener`

The same, but `accept` returns a `Socket`, or `nil` when no client is waiting.

## UNIXSocket and UNIXServer

Connections between programs on one machine, through a socket file instead of a
port. PostgreSQL, MySQL and nginx can all use one. They return the same values
as the TCP calls, so everything below about a [Listener](#listener) or a socket
applies; `port` raises `IOError` and `peer_address` is `nil`.

### `UNIXSocket.connect(path, options = nil) -> File`

Connects to the socket at `path`. Raises `IOError` when nothing is listening
there, and `ArgumentError` when `path` is longer than the system allows (107
bytes on Linux). `options` is the Hash `TCPSocket.connect` takes.

### `UNIXServer.listen(path) -> Listener`

Creates the socket file and listens on it. The file stays when the listener
closes, and `listen` raises `IOError` while it exists, so delete it first. Its
directory's permissions decide who can connect.

```ruby
directory = Dir.mktmpdir()
path = "#{directory}/app.sock"
server = UNIXServer.listen(path)
client = UNIXSocket.connect(path)
client.write("hello\n")
conn = server.accept()
conn.gets()              # => "hello"
[client, conn, server].each() do |open| open.close() end
Dir.delete_tree(directory)
```

### `UNIXServer.listen_nonblocking(path) -> Listener`

The same, but `accept` returns a `Socket`, or `nil` when no client is waiting.

## Listener

### `accept() -> File | Socket | TLSSocket | Nil`

The next client connection. A blocking listener waits for one.

### `port() -> Int`

The port the listener is bound to.

### `close()`

Stops listening.

## Socket methods

These work on blocking TCP connections and non-blocking `Socket`s.

### `shutdown_write()`

Flushes and closes the sending side, so the peer reads to the end while this
side can still read the reply.

### `peer_address() -> String | Nil`

The remote address, such as `"203.0.113.7"` or `"2001:db8::1"`.

### `read(n) -> String | Nil`

On a `Socket`: up to `n` bytes that are ready now, `nil` once the peer has
closed, or `WouldBlockError` when nothing is ready.

### `write(text) -> Int`

On a `Socket`: writes what fits now and returns the byte count, which may be
less than `text`'s length; write the rest later.

### `finish_connect()`

On a `Socket` from `connect_nonblocking`: returns `nil` once connected, raises
`WouldBlockError` while still connecting, or `IOError` if the connection
failed.

### `close()`

Closes the connection. Closing again does nothing.

## TLSSocket and TLSServer

Certificates are always verified: the server's certificate must chain to a
trusted authority and match the host name, or the connection raises `IOError`.
A TLS connection reads and writes like a blocking [File](file.md).

<!-- doc-check: skip -->
```ruby
conn = TLSSocket.connect("example.com", 443)
conn.write("HEAD / HTTP/1.1\r\nHost: example.com\r\nConnection: close\r\n\r\n")
puts(conn.gets())
conn.close()
```

### `TLSSocket.connect(host, port, options = nil) -> TLSSocket`

Connects like `TCPSocket.connect`, with the same timeout options, then
negotiates TLS. More options: `"ca_file"` and `"ca_path"` replace the system
trust store, `"cert"` and `"key"` give a client certificate, `"alpn"` is an
Array of protocols to offer, and `"session"` is a saved `session()` to resume.

### `TLSSocket.start_handshake(socket, host, options = nil) -> TLSSocket`

Starts TLS on a connected non-blocking `Socket`, which it takes over. Call
`finish_handshake` until it returns `nil`. The connection then reads and
writes like a blocking File, unless the options have `"nonblocking" => true`:
see [Nonblocking TLS](#nonblocking-tls).

`socket` can also be the File from `TCPSocket.connect` or a listener's
`accept`, for a protocol that turns to TLS partway through. The File is closed
and the TLSSocket has the connection. Anything the File had already read ahead
is dropped, so read no further than the last message sent in the clear.

<!-- doc-check: skip -->
```ruby
plain = TCPSocket.connect("mail.example.com", 587)
# ... say hello, then ask to switch ...
plain.write("STARTTLS\r\n")
plain.gets()
conn = TLSSocket.start_handshake(plain, "mail.example.com")
while (direction = conn.finish_handshake()) != nil
  IO.poll(direction == "read" ? [conn] : [], direction == "write" ? [conn] : [], 1000)
end
```

### `TLSServer.listen(port, cert_path, key_path, options = nil) -> Listener`

Listens like `TCPServer.listen` with a PEM certificate chain and key. Its
`accept` performs the handshake and returns a `TLSSocket`. Options: `"alpn"`,
an Array of protocols in the server's preference order; `"client_ca"`, a
PEM file that client certificates must chain to (clients without one are
refused); `"host"`, the one address to listen on; and `"nonblocking" => true`,
for a listener whose `accept` returns `nil` when nobody is waiting and
otherwise a TLSSocket whose handshake you finish (see below).

### Nonblocking TLS

A TLSSocket from a nonblocking listener, or from `start_handshake` with
`"nonblocking" => true`, never waits, like a [`Socket`](#socket-methods):

- `finish_handshake` until it returns `nil`, polling in the direction it names.
- `read(n)` returns up to `n` bytes, `nil` once the peer has closed, or raises
  `WouldBlockError`.
- `write(text)` returns how many bytes it took, which may be fewer than
  `text` has, or raises `WouldBlockError`. Send the rest later, starting
  with the bytes it didn't take.
- `IO.poll` accepts the socket. It counts as readable when OpenSSL already
  holds bytes for it, which `poll(2)` alone would miss.
- `gets` raises `IOError`: read with `read(n)` and split lines yourself.

OpenSSL sometimes needs to read in order to write, or the reverse, so a call can
raise `WouldBlockError` even when `IO.poll` reported that direction ready. Polling
the socket in both directions while data is waiting to go out avoids a stall.

<!-- doc-check: skip -->
```ruby
listener = TLSServer.listen(0, "cert.pem", "key.pem", {"nonblocking" => true})
conn = listener.accept()          # nil, or a TLSSocket mid-handshake
while (direction = conn.finish_handshake()) != nil
  IO.poll(direction == "read" ? [conn] : [], direction == "write" ? [conn] : [], 1000)
end
```

### `read(n = nil) -> String | Nil`

### `gets() -> String | Nil`

### `write(text) -> Int`

### `close()`

As on a [File](file.md).

### `alpn_protocol() -> String | Nil`

The negotiated protocol, if any.

### `peer_address() -> String | Nil`

The remote address, as on a [Socket](#peer_address---string--nil). It works
while a handshake is still running.

### `session() -> String | Nil`

The session as an opaque String, to pass to a later connect's `"session"`.
Call it after at least one read.

### `session_reused?() -> Bool`

Whether this connection resumed a saved session.

### `peer_subject() -> String | Nil`

### `peer_fingerprint() -> String | Nil`

The peer certificate's subject (`"O=Acme,CN=alice"`) and SHA-256 fingerprint
in hex, or `nil` when the peer sent no certificate.

### `server_name() -> String | Nil`

The host name the client asked for.

### `readpartial(limit) -> String | Nil`

What has arrived, up to `limit` bytes, or `nil` at the end, as
[on a File](file.md). It returns at most one TLS record, 16,384 bytes.

### `finish_handshake() -> String | Nil`

For `start_handshake`: `nil` when the handshake is complete, or `"read"` or
`"write"`, the direction to wait for with `IO.poll` before calling it again.

### `abort()`

Closes a handshake in progress without the TLS goodbye.

## UDPSocket

```ruby
server = UDPSocket.bind(0, host: "127.0.0.1")
client = UDPSocket.open()
client.send("ping", "127.0.0.1", server.port())   # => 4
message = server.receive(100)
message["data"]   # => "ping"
message["host"]   # => "127.0.0.1"
```

### `UDPSocket.bind(port, host:) -> UDPSocket`

A socket bound to `port`, on every interface unless `host:` names one.

### `UDPSocket.open() -> UDPSocket`

An IPv4 socket on a port the system picks when it first sends.

### `send(data, host, port) -> Int`

Sends one datagram and returns the bytes sent.

### `receive(n) -> Hash`

Waits for a datagram and returns `{"data": ..., "host": ..., "port": ...}`.
A datagram longer than `n` bytes is cut short.

### `port() -> Int`

The local port, or `0` before an `open` socket has sent anything.

### `close()`

Closes the socket.

## DNS

### `DNS.resolve(host, cancellations, deadline) -> Array | Nil`

The addresses `host` resolves to, as Strings in the resolver's order. Returns
`nil` when one of the `cancellations` channels closes or the `deadline` (a
`Time.monotonic()` reading, or `nil`) passes. A failed lookup raises
`IOError`.

```ruby
DNS.resolve("127.0.0.1", [], nil)   # => ["127.0.0.1"]
```
