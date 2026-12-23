# gremlin

Serve concurrent HTTP requests with fiber-based connection handling.

## Installation

A project needs a `Cutfile` first: `facet new` creates one along with the project, and
`facet init` adds one to an existing directory (see the [package guide](https://github.com/diamond-language/d6/blob/main/docs/packages.md)).
Then, from the project directory:

```sh
facet add gremlin
facet install
```

This installs the cut into `cuts/gremlin/` along with `http` and `logger`; load it with `require_cut "gremlin"`.

## Usage

```ruby
require_cut "gremlin"

def run()
  def handler(request, context)
    path = request["path"]
    [200, {"Content-Type": "text/plain"}, "hello, #{path}"]
  end
  gremlin_serve(8080, handler)
end
run()
```

The handler receives `(request, context)` and returns `[status, headers, body]`. The
context is private to its worker. Call `gremlin_serve(port, handler, threads: 4)` for
multiple workers. Every option below is a keyword argument to `gremlin_serve`.

## Request limits

`limits:` turns on bounded HTTP parsing and per-worker connection controls:

```ruby
limits = {"line_bytes": 8192, "header_bytes": 32768, "header_count": 100,
  "body_bytes": 26214400, "connections": 8, "timeout_seconds": 30}
gremlin_serve(8080, handler, limits: limits)
```

Without `limits:`, nothing is bounded: request lines, headers and bodies may be any size,
connections are unlimited, and none times out. With it:

- Each value must be a positive integer. A missing key takes its default from
  `GREMLIN_DEFAULT_LIMITS` (8192, 32768, 100, 1 MiB, 1024 connections and 30 seconds).
  An unknown key raises `ArgumentError` naming it.
- Each connection gets a generated `request_id` in its request hash.
- A parse failure answers a JSON error with `X-Request-ID`. Deadline and capacity failures
  close the socket and log an event.
- Accepts are batched, so a busy listener still yields to existing connections.
- `timeout_seconds` is an I/O deadline counted from accept. It covers stalled response
  writes too, but it does not preempt a handler doing synchronous work.
- A WebSocket is not cut off by `timeout_seconds`: `websocket_accept` clears the deadline
  once the upgrade is answered. It still counts toward `connections` while it is open.

## HTTP keep-alive

`keep_alive: true` reuses HTTP/1.1 sockets. It turns on bounded parsing, with the default
limits or your `limits:`. Without it every response says `Connection: close`, unless the
handler set a `Connection` header itself.

- Pipelined requests run in order, and other sockets get a turn between responses.
- Each request gets its own ID and deadline. Idle connections use the same timeout and
  close at shutdown.
- A connection serves at most 100 requests.
- HTTP/1.0, `Connection: close` and upgraded connections keep their own lifecycle.

## Worker timing events

`on_event: observe` calls `observe(event, context)` in the worker. Timestamps are seconds
on the monotonic clock:

- `http_request` includes `accepted_at`, `parse_started_at`, `handler_started_at`,
  `handler_finished_at`, `response_finished_at`, `request_id`, `method`, `status` and
  `reused`, for each completed HTTP response. `accepted_at` is when the socket was
  accepted, so time a keep-alive request from `parse_started_at`.
- `tick` includes `scheduled_at`, `started_at` and `finished_at`. The start minus the
  scheduled time is the scheduling lag.

Callbacks run synchronously, so keep observers short, and use a zero-capture callable with
multiple workers. An observer error is logged without failing the response or stopping
the worker.

## Binding to one address

By default every worker listens on all interfaces (`0.0.0.0`). A server behind a reverse
proxy on the same machine shouldn't be reachable directly, and an application that trusts
the proxy's `X-Real-IP` header must not be: anyone who can reach the port could forge it.
`host:` listens on one address only, for every worker:

```ruby
gremlin_serve(8080, handler, host: "127.0.0.1")
```

## The client's address

`request["peer_address"]` is the TCP peer's address as text (`"203.0.113.7"`, `"::1"`),
read from the socket, never from a header. Behind a reverse proxy it is the proxy's
address, so read the client from the proxy's forwarding header (`X-Real-IP`), and only
when the proxy overwrites that header.

## HEAD requests

The response to a `HEAD` request is written with its headers and `Content-Length` but
never its body. The handler sees the method as `HEAD`; rack's `HeadAsGet` middleware runs
it through GET routes instead, with `request["head"]` set.

## Handler errors

A handler that raises answers `500 Internal Server Error` with a generic plain body, and
the server keeps serving other requests.

- It logs `request.handler_failed` with the `request_id` and the error message: as JSON,
  or as text when standard output is a terminal. The message is never sent to the client.
- This includes a handler that recurses until the call stack overflows
  (`SystemStackError`, which is not a `StandardError`), so input that drives a handler
  that deep gets a 500 instead of taking the worker down.
- A handler that took over the connection itself (a WebSocket) and then raised gets the
  500 written onto its own stream, so catch errors inside such handlers.

## Shutdown

By default, the first shutdown signal drains connections and exits the process, and a
second signal forces the exit. Two options hand control back to the application instead.

### Returning after shutdown

`return_after_shutdown: true` makes a single-worker server return after draining (or
after closing at the shutdown deadline) instead of exiting, so the caller's `ensure` can
cancel and join other work it owns:

```ruby
begin
  gremlin_serve(8080, handler, return_after_shutdown: true)
ensure
  # Close application-owned resources here.
end
```

- It needs `threads: 1`; multi-worker coordination isn't implemented for this mode.
- A second shutdown signal still forces the exit and skips cleanup.
- Signal handlers are not restored when the server returns, so use it to shut down the
  owning service.

### Token-managed shutdown

`shutdown_token:` takes a token from the [`cancellation`](https://github.com/diamond-language/d6/tree/main/packages/cancellation)
cut, and `shutdown_timeout:` sets the grace period in seconds (default `10.0`, finite and
nonnegative). Only callers that pass a token need `cancellation` installed.

```ruby
source = Cancellation::Source.new()
begin
  gremlin_serve(8080, handler, shutdown_token: source.token(), shutdown_timeout: 0.5)
ensure
  source.cancel()
  # Join other owned work and close application resources.
end
```

- It works with multiple workers (`threads: 4`), and always returns to its caller.
  Handlers and tick callbacks must be zero-capture callables, as with any multi-worker
  server; class variables and request contexts stay private to each VM.
- The application owns signal handling: gremlin installs no `Signal.trap` handlers in this
  mode. A handler can call `source.cancel()`, as the
  [job service](https://github.com/diamond-language/d6/blob/main/examples/job_service/README.md) does.
- Cancelling the token from another thread, through a parent source, or by its deadline
  closes each worker's listener and starts draining. `server.shutdown_started` is logged
  once the listener closes. A token cancelled before the call accepts no requests.
- The grace deadline is fixed by the first worker to notice and shared by all of them;
  another cancellation doesn't restart it.
- Connections can finish until the deadline. Then the remaining sockets close, and
  handlers suspended in socket I/O resume once so their `ensure` cleanup runs.
  `server.shutdown_complete` reports `forced` and, if forced, how many connections remained.
- The caller joins every worker before returning. A worker's setup or loop failure stops
  its siblings too, and the error is raised after the joins finish.

Handlers must cooperate. Synchronous CPU or native work can't be preempted, and code that
catches a closed-socket error and then waits again isn't guaranteed to finish: the grace
period bounds I/O waits, not arbitrary code. Without a token, a custom `shutdown_timeout:`
still needs `threads: 1`.
