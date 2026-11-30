# http

Serve HTTP/1.1 requests and make outbound HTTP requests.

## Installation

A project needs a `Cutfile` first: `facet new` creates one along with the project, and
`facet init` adds one to an existing directory (see the [package guide](https://github.com/diamond-language/d6/blob/main/docs/packages.md)).
Then, from the project directory:

```sh
facet add http
facet install
```

This installs the cut into `cuts/http/`; load it with `require_cut "http"`.

## Usage

```ruby
require_cut "http"

def run()
  def handler(request)
    path = request["path"]
    [200, {"Content-Type": "text/plain"}, "hello, #{path}"]
  end
  http_serve(8080, handler)
end
run()
```

## Serving from a thread

`http_serve(port, handler, host, ready, stop)` takes three optional arguments after the
handler. `host` is the address to listen on, `ready` is a Channel that gets the port once the
server listens (pass port 0 for any free one), and closing the `stop` Channel makes it
return. Together they let a program, such as a test, run a server on its own thread:

```ruby
require_cut "http"

def hello(request) = [200, {"Content-Type": "text/plain"}, "hello #{request["path"]}"]

ready = Channel.new(1)
stop = Channel.new(1)
server = Thread.new(http_serve, 0, hello, "127.0.0.1", ready, stop)
port = ready.receive()
http_get("http://127.0.0.1:#{port}/x")["body"]   # => "hello /x"
stop.close()
server.join()
```

The handler must be a top-level function, as every thread entry point is.

## Making requests

`http_get`, `http_post`, `http_put`, `http_patch`, `http_delete`, `http_head`, and
`http_options` return a Hash with `status`, `headers` (lower-case names), and `body`. Against
the server above:

<!-- doc-check: skip -->
```ruby
require_cut "http"

response = http_get("http://127.0.0.1:8080/ping", {"Accept": "application/json"})
response["status"]                      # => 200
JSON.parse(response["body"])

posted = http_post("http://127.0.0.1:8080/items", "name=widget",
  {"Content-Type": "application/x-www-form-urlencoded"})
```

`http_request(method, url, headers = {}, body = "", options = {})` is the general form.
Its `options` include timeouts, `follow_redirects`, and `max_body_bytes`, the largest
response body it will read (25 MiB by default; a longer one raises `IOError`).
`https://` URLs are supported. To fetch a URL a user supplied, check it first with the
[`network_safety`](https://github.com/diamond-language/d6/tree/main/packages/network_safety) cut.

`HttpSession` caches connections that can be reused. Set
`"retry_stale"` to `"safe"` (the default), `"never"`, or `"always"`.
The default retries GET, HEAD, OPTIONS, and TRACE once after an I/O
error on a reused socket. A POST may already have committed when
the response fails, so only choose `"always"` when replay is safe.
This policy is separate from HTTP redirects.

For an application-owned event loop, pass `{"connector": connect_transport}`
to `http_request` or `HttpSession.new`. The callable receives
`(host, port, tls, options)` for each new connection, including redirects
and retries. Only socket and TLS options are passed to it. The returned
stream supplies `gets()` for lines without line endings, `read(n)` for
up to `n` bytes (short only at EOF), `write(bytes)` for complete writes,
and `close()` for cleanup. An injected stream can yield while waiting
for readiness. Its connector owns TLS setup and certificate verification
for HTTPS. The client still handles HTTP framing, redirects, and cleanup.

## Server limits

`http_serve` handles one connection at a time and closes it after the response, with no
keep-alive or chunked responses, and a handler that raises stops it. That suits
development, tests and internal tools. For a production site, use
[`gremlin`](https://github.com/diamond-language/d6/tree/main/packages/gremlin), which runs
the same handlers on worker threads with keep-alive, limits and graceful shutdown.
`http_parse_request` and `http_write_response` are there for writing your own accept
loop; the API reference below shows one.
