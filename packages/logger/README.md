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

## A log file per environment

`Logger.app` sets up an app's logger from where it runs:

```ruby
require_cut "logger"

log = Logger.app("shop", ENV["SHOP_ENV"] || "development")
log.info("server.starting", {"port": 8080})
```

It writes to `log/development.log`, `log/test.log`, `log/production.log` or whatever the
environment is called. The `log` directory is beside the program for one `d6 build` made,
and in the working directory for `d6 main.d6`. Started from a terminal, it shows each line
there too, as text.

| Variable | What it does |
|---|---|
| `LOG_LEVEL` | the level; `info` when unset (`Logger.app(tag, environment, level)` changes that) |
| `LOG_FORMAT` | `text`, `json` or `auto` (the default), which is JSON in a file |
| `LOG_DIR` | another directory for the file |

The file appears with the first line, and several workers can share it. If it can't be
written, the logger says so once on standard error and carries on to standard output. Nothing
removes old lines, so rotate the file where it will grow: the
[`deploy`](https://github.com/diamond-language/d6/tree/main/packages/deploy) cut does. A
rotation must copy and truncate (logrotate's `copytruncate`), since the program keeps the file
open. To use the file with a logger of your own, pass
`Logging::LogFile.in("production")` or `Logging::LogFile.new(path)` as the `output`.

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

To log requests to a logger you already have, such as one from `Logger.app`, use
`RequestLogging.use(logger)` in place of `configure`.

Handlers log with `RequestLogging.debug/info/warn/error(request, context, event, fields)`; the
request's `request_id`, `method`, and `path` are attached to every line.

To put what a handler learned on the request's closing line (`request.completed`,
`request.upgraded` or `request.failed`), call `RequestLogging.annotate(request, fields)`:

```ruby
RequestLogging.annotate(request, {"operation": "Inbox", "query_fields": 12})
# [2026-11-28 17:21:49] INFO app: request.completed method=POST path=/graphql status=200 duration_ms=3.1 operation=Inbox query_fields=12 request_id=ee756af0376266c2
```

Pages that poll would fill the log with the same request. `RequestLogging.fold_repeats(600)`, next to
`configure` or `use`, logs a request that a client keeps repeating once every 600 seconds, and
that line's `repeats` says how many were left out since the one before. Requests that fail or
take 250 ms or more (`slow_ms:`) are always logged, and `LOG_LEVEL=debug` shows every one.

## Counting and timing database queries

`Logging::QueryTimer` wraps a database connection and is used in its place. Put it in the worker's
`context["query_timer"]`, and each request's closing line says how many queries it ran and how
long they took. Give it a logger, and a query slower than `slow_ms` (100 by default) is logged
as `query.slow` with its SQL, never its values:

```ruby
context["query_timer"] ||= Logging::QueryTimer.new(SQLite3.open("shop.sqlite3"), log, slow_ms: 50.0)
db = context["query_timer"]
db.query("SELECT * FROM dice WHERE sides = ?", [6])
# request.completed method=GET path=/dice status=200 duration_ms=1.9 sql_queries=1 sql_ms=0.21 request_id=…
```

Code that asks which driver it has (`db is SQLite3`) needs the connection itself,
`db.connection()`. The counts belong to the worker: when a request waits on the network,
queries another request runs on that worker meanwhile are counted for both.
