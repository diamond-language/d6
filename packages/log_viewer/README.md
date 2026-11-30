# log_viewer

Format newline-delimited JSON logs as readable text.

## Installation

A project needs a `Cutfile` first: `facet new` creates one along with the project, and
`facet init` adds one to an existing directory (see the [package guide](https://github.com/diamond-language/d6/blob/main/docs/packages.md)).
Then, from the project directory:

```sh
facet add log_viewer
facet install
```

This installs the cut into `cuts/log_viewer/`; load it with `require_cut "log_viewer"`.

## Usage

```sh
d6 app.d6 | cuts/log_viewer/bin/diamond-log
cuts/log_viewer/bin/diamond-log logs.ndjson
```

## In a project

Services that log with the [`logger`](https://github.com/diamond-language/d6/tree/main/packages/logger) cut's `"json"` format (or `RequestLogging`) write one
JSON object per line to standard output. Pipe that through the viewer while developing:

```sh
d6 app.d6 | cuts/log_viewer/bin/diamond-log
# 2026-10-07T23:55:01Z INFO [app] request.completed status=200
```

`diamond-log` prints each entry as `timestamp LEVEL [tag] message`, followed by any extra fields as `key=value`. Keep the raw JSON for
production and aggregation; the viewer is for reading.

## Notes

Set `DIAMOND_BIN` if `d6` is not on `PATH`. Use `--strict` to exit nonzero when a line is not a JSON log object.
