# logger

Write leveled text or structured JSON logs.

## Installation

A project needs a `Cutfile` first: `facet new` creates one along with the project, and
`facet init` adds one to an existing directory (see the [package guide](https://github.com/diamond-language/d6/blob/main/docs/packages.md)).
Then, from the project directory:

```sh
facet add logger
facet install
```

This installs the cut into `cuts/logger/`; load it with `require_cut "logger"`.

## Usage

```ruby
require_cut "logger"

log = Logger.new("myapp")
log.info("starting up")
log.warn("low disk space")
log.error("connection failed: timeout")
# [2026-10-07 23:49:29] INFO myapp: starting up
log.info("listening", {"port": 8080, "host": "127.0.0.1"})
# [2026-10-07 23:49:29] INFO myapp: listening port=8080 host=127.0.0.1

json = Logger.new("myapp", "debug", nil, "json")
json.info("started", {"port": 8080})
# {"port":8080,"timestamp":"…","level":"info","tag":"myapp","message":"started"}

log = Logger.new("myapp", "info", nil, ENV["LOG_FORMAT"] || "auto")
```

`Logger.new(tag, level = "info", output = nil, format = "text")`. Levels are `debug`,
`info`, `warn`, `error`, and `off`. Formats:

- `"text"` writes `[time] LEVEL tag: message` followed by the fields as `key=value`. A value
  with spaces, quotes or `=` is quoted like JSON, a Float is rounded to two decimal places, and a Hash
  or Array is written as JSON.
- `"json"` writes one JSON object per line, which the
  [`log_viewer`](https://github.com/diamond-language/d6/tree/main/packages/log_viewer) cut formats for reading.
- `"auto"` is text when the log goes to standard output and that is a terminal, and JSON
  otherwise (a file, a pipe, journald). `log.format()` says which one it chose.

## Logging every request in a server

`RequestLogging` is a [`rack`](https://github.com/diamond-language/d6/tree/main/packages/rack) middleware that gives each request a
`request_id` and logs `request.started` (at debug level), then `request.completed` (with status and
`duration_ms`, rounded to two decimal places) or `request.failed` before re-raising, so the info level shows one line per request. Put it first in the chain so its
timing covers the other middleware, and configure it inside the per-worker chain builder:

```ruby
require_cut "gremlin"
require_cut "rack"
require_cut "logger"

class Pages
  def self.hello(request, context)
    RequestLogging.info(request, context, "greeting", {"who": "world"})
    [200, {"Content-Type": "text/plain"}, "hello\n"]
  end
end

def build_chain()
  RequestLogging.configure("app", "info", nil, "json")
  rack_compose([RequestLogging.call], Pages.hello)
end

def app(request, context)
  rack_run_chain(RackChain.get(build_chain), 0, request, context)
end

gremlin_serve(8080, app)
```

Handlers log with `RequestLogging.debug/info/warn(request, context, event, fields)`; the
request's `request_id`, `method`, and `path` are attached to every line.

To put what a handler learned on the request's closing line (`request.completed`,
`request.upgraded` or `request.failed`), call `RequestLogging.annotate(request, fields)`:

```ruby
RequestLogging.annotate(request, {"operation": "Inbox", "query_fields": 12})
# [2026-11-28 17:21:49] INFO app: request.completed method=POST path=/graphql status=200 duration_ms=3.1 operation=Inbox query_fields=12 request_id=ee756af0376266c2
```
