#!/usr/bin/env bash
set -euo pipefail

# Sends metrics and a trace to the real OpenTelemetry Collector in a container and checks what it understood.
# Not part of `make test-integration`, since it downloads an image; run it after changing the wire format.
diamond="${DIAMOND_BIN:-diamond}"
engine="${CONTAINER_ENGINE:-podman}"
root="$(cd "$(dirname "$0")/../.." && pwd)"
project="$(mktemp -d)"
container=""
cleanup() {
    if [[ -n "$container" ]]; then "$engine" stop -t 1 "$container" >/dev/null 2>&1 || true; fi
    rm -rf "$project"
}
trap cleanup EXIT
"$root/tools/install_local_cuts.sh" "$project" >/dev/null
cd "$project"

cat > config.yaml <<'YAML'
receivers: {otlp: {protocols: {http: {endpoint: "0.0.0.0:4318"}}}}
exporters: {debug: {verbosity: detailed}}
service: {pipelines: {metrics: {receivers: [otlp], exporters: [debug]}, traces: {receivers: [otlp], exporters: [debug]}}}
YAML
container="$("$engine" run -d --rm -p 127.0.0.1::4318 -v "$project/config.yaml:/etc/otelcol/config.yaml:ro,Z" \
    docker.io/otel/opentelemetry-collector:latest)"
address="$("$engine" port "$container" 4318)"

cat > send.d6 <<'D6'
require_cut "opentelemetry"
OpenTelemetry.configure("collector-test")
meter = OpenTelemetry.meter()
meter.counter("orders").add(41, {"plan": "pro"})
meter.up_down_counter("open").add(-3)
meter.gauge("depth").set(1.5)
meter.histogram("took").record(0.03)
OpenTelemetry.trace("job", {"kind": "daily"}) do
  OpenTelemetry::Database.new("sqlite").observe("SELECT * FROM dice", 0.0)
  begin
    OpenTelemetry.trace("failing") do raise ArgumentError.new("no") end
  rescue ArgumentError
  end
end
exit(if OpenTelemetry.flush() then 0 else 1 end)
D6
# The timeout covers the collector's start: the sender tries again until it answers.
OTEL_EXPORTER_OTLP_ENDPOINT="http://$address" OTEL_EXPORTER_OTLP_TIMEOUT=20000 "$diamond" send.d6
sleep 1
"$engine" logs "$container" > seen 2>&1
for line in 'service.name: Str(collector-test)' 'plan: Str(pro)' 'Value: 41' 'Value: -3' 'Value: 1.500000' 'Sum: 0.030000' 'Buckets #3, Count: 1'\
    'Name           : job' 'Name           : SELECT dice' 'Kind           : Client' 'Status code    : Error' 'error.type: Str(ArgumentError)' 'Parent ID      : '; do
    grep -qF -- "$line" seen || { echo "the collector did not report: $line"; cat seen; exit 1; }
done
echo "collector understood every instrument and the trace"
