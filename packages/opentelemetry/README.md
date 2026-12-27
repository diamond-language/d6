# opentelemetry

Measure a program and send the numbers to a performance monitoring service. It speaks
[OpenTelemetry](https://opentelemetry.io)'s open protocol, OTLP, which New Relic, Datadog, Grafana,
Honeycomb and others accept, so changing service means changing a setting and no code.

This cut sends metrics. It doesn't send traces or logs.

## Installation

A project needs a `Cutfile` first: `facet new` creates one along with the project, and
`facet init` adds one to an existing directory (see the [package guide](https://github.com/diamond-language/d6/blob/main/docs/packages.md)).
Then, from the project directory:

```sh
facet add opentelemetry
facet install
```

This installs the cut into `cuts/opentelemetry/`; load it with `require_cut "opentelemetry"`.

## Usage

```ruby
require_cut "opentelemetry"

OpenTelemetry.configure("shop", {"service.version": "1.4.0"})
meter = OpenTelemetry.meter()

meter.counter("orders.placed", unit: "{order}").add(1, {"plan": "pro"})
meter.up_down_counter("carts.open").add(-1)
meter.gauge("queue.length").set(12)
meter.histogram("checkout.duration", unit: "s").record(0.21)
meter.time("report.duration", {"kind": "daily"}) do
  6 * 7
end

OpenTelemetry.flush()
```

Nothing is measured or sent until a service is set, so this code can stay in place on a laptop
and in tests:

```sh
export OTEL_EXPORTER_OTLP_ENDPOINT=https://otlp.example.com
export OTEL_EXPORTER_OTLP_HEADERS=api-key=YOUR_KEY
```

What was measured is added up in memory and sent once a minute from a thread of its own, so a
slow or broken service never holds up the program. A script calls `flush` before it ends. A
server that is stopped loses what it measured since the last send.

Without help, each send starts a short-lived thread, which costs memory in a large program with
several workers. d6 2.6.0 and older hold on to it for a while, too. A server that already has a background
thread can send from there instead: call `OpenTelemetry.deliver()` in it every few seconds. The
workers then queue their numbers for it and start no threads.

Each different set of attributes is a series, which services store and charge for. Use attributes
with few values, such as a plan or a route, and never a user's id or a full URL. An instrument
keeps at most 2,000 series and adds the rest together as `otel.metric.overflow`.

## In a server

```ruby
require_cut "gremlin"
require_cut "rack"
require_cut "opentelemetry"

class Shop
  def self.route(request, context)
    OpenTelemetry::Http.annotate(request, {"http.route": "/orders/{id}"})
    [200, {"Content-Type": "text/plain"}, "order"]
  end

  def self.build()
    OpenTelemetry.configure("shop")
    OpenTelemetry::ProcessMetrics.start()
    rack_compose([OpenTelemetry::Http.call], Shop.route)
  end

  def self.call(request, context) = rack_run_chain(RackChain.get(Shop.build), 0, request, context)
  def self.tick(context) = OpenTelemetry.tick()
end

gremlin_serve(8080, Shop.call, tick_interval: 1.0, on_tick: Shop.tick)
```

| What | Metrics |
|---|---|
| `OpenTelemetry::Http.call`, rack middleware | `http.server.request.duration` by method, status, scheme and what `annotate` adds |
| `OpenTelemetry::Database.new("sqlite")` | `db.client.operation.duration` by kind of statement; never the SQL |
| `OpenTelemetry::ProcessMetrics.start()` | `process.memory.usage`, `process.cpu.time`, `process.thread.count`, `process.uptime` (Linux) |

These are OpenTelemetry's standard names, which services know how to chart. The database timer
plugs into the [`logger`](https://github.com/diamond-language/d6/tree/main/packages/logger) cut:

```ruby
db = Logging::QueryTimer.new(SQLite3.open("shop.sqlite3"), log, observer: OpenTelemetry::Database.new("sqlite"))
```

For your own numbers that are only worth reading at each send, such as a queue's length, use
`meter.observe() do ... end` and set gauges in the block. In a server with several workers each one
measures for itself and is sent as its own `service.instance.id`, so count per-process things in
one worker only.

## Settings

The standard [OpenTelemetry variables](https://opentelemetry.io/docs/specs/otel/configuration/sdk-environment-variables/).
A mistake in one is reported on standard error, and never stops the program.

| Variable | What it does |
|---|---|
| `OTEL_EXPORTER_OTLP_ENDPOINT` | the service's address; `/v1/metrics` is added. Nothing is sent without it |
| `OTEL_EXPORTER_OTLP_METRICS_ENDPOINT` | the full address for metrics, used as it is |
| `OTEL_EXPORTER_OTLP_HEADERS` | headers such as `api-key=KEY`, separated by commas, with `%20` for a space. Keep it out of the repository |
| `OTEL_EXPORTER_OTLP_METRICS_TEMPORALITY_PREFERENCE` | `delta` sends what was added since the last send, `cumulative` (the default) running totals |
| `OTEL_METRIC_EXPORT_INTERVAL` | milliseconds between sends (60000) |
| `OTEL_EXPORTER_OTLP_TIMEOUT` | milliseconds to keep trying one send (10000) |
| `OTEL_EXPORTER_OTLP_COMPRESSION` | `gzip` (the default) or `none` |
| `OTEL_SERVICE_NAME`, `OTEL_RESOURCE_ATTRIBUTES` | the program's name, and `name=value` pairs describing it; they win over `configure` |
| `OTEL_SDK_DISABLED=true`, `OTEL_METRICS_EXPORTER=none` | send nothing |

Unlike other OpenTelemetry libraries, an unset address means off, and not a collector on this
machine; for one, set `http://localhost:4318`. `OTEL_EXPORTER_OTLP_HEADERS`, `_TIMEOUT`,
`_COMPRESSION` and `_PROTOCOL` have `OTEL_EXPORTER_OTLP_METRICS_` forms too. The protocol is always
`http/protobuf`.

| Service | Address | Header | Temporality |
|---|---|---|---|
| New Relic | `https://otlp.nr-data.net` (EU: `https://otlp.eu01.nr-data.net`) | `api-key=LICENSE_KEY` | `delta` |
| Datadog | metrics address: `https://otlp.datadoghq.com/v1/metrics`, or your site's | `dd-api-key=KEY` | `delta`, or its counters are dropped |
| Grafana Cloud | from your stack's OpenTelemetry page | from the same page | `cumulative` |
| Your own collector | `http://localhost:4318` | | either |
