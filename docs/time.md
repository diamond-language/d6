# Time and calendar guide

d6's `Time` represents an instant as fractional Unix-epoch seconds. Each
value also has an immutable display mode:

- UTC;
- the process-local timezone;
- a fixed UTC offset; or
- a named IANA zone such as `"America/New_York"`, in builds made with
  `make TZ=1` (see [Named time zones](#named-time-zones)).

The display mode controls calendar fields and formatting. It does not change
the represented instant, equality, ordering, hashing, or elapsed-time
arithmetic.

Local time uses the timezone configured for the process; explicit zones use UTC
offsets or IANA names. Both are stored per `Time` value and never mutate the
process-global `TZ` setting, so they are safe when independent VMs run on
concurrent threads.

## Creating times

Current wall-clock time:

```ruby
local_now = Time.now()
utc_now = Time.utc_now()
```

From Unix-epoch seconds:

```ruby
local_epoch = Time.at(0)
fractional = Time.at(0.125)
```

From complete calendar fields:

```ruby
utc = Time.utc(2026, 8, 30, 12, 30, 0)
local = Time.local(2026, 8, 30, 12, 30, 0)
india = Time.fixed("+05:30", 2026, 8, 30, 12, 30, 0)
offset_seconds = Time.fixed(19800, 2026, 8, 30, 12, 30, 0)
```

Calendar constructors require all six `Int` fields. Impossible dates such as
February 30 are rejected with an `ArgumentError` naming the date
(`no such date or time: 2026-02-30 00:00:00`). `Time.local` asks libc to resolve daylight-saving
transitions: a nonexistent local time may normalize forward, and an ambiguous
time uses the platform's choice.

## Parsing and serializing ISO-8601

`Time.parse` accepts a strict timestamp with an explicit zone:

```ruby
Time.parse("2026-08-30T12:30:00Z")
Time.parse("2026-08-30T12:30:00.125+05:30")
Time.parse("2026-08-30T12:30:00-07:00")
Time.parse("2026-08-30T12:30:00+05:30:01")
```

The accepted grammar is:

```text
YYYY-MM-DDTHH:MM:SS[.fraction](Z|+HH:MM[:SS]|-HH:MM[:SS])
```

Dates are validated rather than silently normalized. A malformed string, or a
well-formed one naming no real date (`Time.parse: no such date or time:
2026-02-30T00:00:00`), raises `ArgumentError`; a non-String raises
`TypeError`. An invalid offset String or out-of-range offset for
`localtime`/`Time.fixed` is likewise an `ArgumentError`. A `Z` input produces UTC
mode; a signed input preserves that fixed offset.

Use `iso8601` for canonical, round-trippable output:

```ruby
t = Time.parse("2026-08-30T12:30:00.125+05:30")
t.iso8601()   # => "2026-08-30T12:30:00+05:30"
t.iso8601(3)  # => "2026-08-30T12:30:00.125+05:30"
```

Precision must be an `Int` from 0 through 9. Use enough digits for the
fraction you want to preserve. Calendar years from 1 through 9999 have four
digits. Non-minute offsets include their seconds.

## Changing the display zone

Zone conversion returns a new value at the same instant:

```ruby
t.utc()
t.localtime()
t.localtime("Z")
t.localtime("+05:30")
t.localtime(-28800)
```

String offsets accept `Z` or signed `HH:MM[:SS]`. Integer offsets are seconds
strictly between `-86400` and `86400`.

```ruby
t.utc?()       # true only for explicit UTC mode
t.utc_offset() # active offset in seconds
```

Fixed zero (`localtime("Z")` or `Time.fixed("Z", ...)`) has an offset of zero
but is not explicit UTC, so `utc?()` returns `false`.

## Named time zones

A build made with `make TZ=1` can show a `Time` in a named IANA zone. The zone
decides the offset at each instant, so daylight saving and historical changes
follow the tz database:

<!-- doc-check: skip -->
```ruby
t = Time.utc(2026, 7, 1, 12, 0, 0)
ny = t.in_zone("America/New_York")
ny.iso8601()             # => "2026-07-01T08:00:00-04:00"
ny.strftime("%H:%M %Z")  # => "08:00 EDT"
ny.zone_name()           # => "America/New_York"

Time.zoned("Europe/Paris", 2026, 3, 28, 12, 0, 0).days_from_now(1).iso8601()
# => "2026-03-29T12:00:00+02:00"
```

`Time.zoned(zone, year, month, day, hour, minute, second)` reads a wall-clock
time in a zone. A time the zone skips moves forward past the gap
(`Time.zoned("America/New_York", 2026, 3, 8, 2, 30, 0)` is 03:30 EDT), and a
repeated one is the first of the two (01:30 EDT, not EST, on 2026-11-01).
Calendar movement and boundaries stay in the zone, as they do for local time.

The zones come from the system's zoneinfo files (the `tzdata` package):
`` if it is set to an absolute path, else `/usr/share/zoneinfo`. A zone
is read once per process, the first time a program names it. An unknown name,
or a file that is not a zone, raises `ArgumentError`; names may not leave the
zoneinfo directory, and the leap-second `right/` zones are not offered. Instants
after a zone's last listed change follow the rule at the end of its file, so
future years keep their daylight-saving dates.

Without `make TZ=1`, `in_zone` and `Time.zoned` raise `RuntimeError: named time
zones are not available in this build of d6 (build it with `make TZ=1`)`, and
programs that need no named zone are unaffected. `zone_name()` is `nil` for UTC,
local and fixed zones in every build.

## Calendar fields and formatting

```ruby
t.year()
t.month() # 1..12
t.day()
t.hour()
t.min()
t.sec()
t.wday()  # 0=Sunday .. 6=Saturday
t.yday()  # 1..366
```

`strftime` delegates to the system's `strftime(3)` implementation:

```ruby
t.strftime("%Y-%m-%d %H:%M:%S %z")
```

`%z` on a fixed-offset or named-zone Time is the exception: d6 substitutes it
itself before the format string ever reaches the system implementation,
rather than relying on the platform to honor the offset, since not every
`strftime(3)` does (confirmed on Darwin). A named zone's `%Z` is likewise its
abbreviation at that instant (`EDT`, `CET`). Every other directive still
delegates straight through.

`to_s()` and interpolation use d6's default human-readable format.
`to_i()` returns truncated epoch seconds; `to_f()` returns the fractional
epoch.

## Instants, arithmetic, and comparison

Numeric addition and subtraction use elapsed seconds:

```ruby
deadline = Time.now() + 30
earlier = deadline - 5.5
elapsed = deadline - earlier # => 5.5
```

Adding two `Time` values is an error. Subtracting two returns `Float` seconds.
The result of adding or subtracting a duration preserves the receiver's display
mode.

All comparisons use the represented instant, not displayed fields:

```ruby
utc = Time.parse("2026-08-30T07:00:00Z")
west = Time.parse("2026-08-30T00:00:00-07:00")

utc == west # => true
utc <= west # => true
```

`<`, `<=`, `>`, `>=`, `==`, and `!=` work between `Time` values. A `Time` can
also be used as a Hash key; equal epochs hash equally regardless of zone mode.

## Numeric durations and relative time

`Int` and `Float` provide fixed-length duration units:

```ruby
30.seconds()
5.minutes()
1.5.hours()
2.days()
3.weeks()
```

Singular spellings are also available. These values remain numbers measured in
seconds and compose with arithmetic:

```ruby
2.hours() + 30.minutes() # => 9000
```

Create a local `Time` relative to the current wall clock with:

```ruby
15.minutes().ago()
2.days().from_now()
```

`NaN` and positive or negative infinity are rejected as durations.

## Calendar-aware movement

Fixed numeric durations and calendar movement are intentionally different.
Across a daylight-saving transition, `time + 1.day()` always advances exactly
86,400 seconds, while `time.days_from_now(1)` preserves the local clock time
and may advance 23 or 25 elapsed hours.

```ruby
t.days_ago(1)
t.days_from_now(1)
t.weeks_ago(2)
t.weeks_from_now(2)
t.months_ago(1)
t.months_from_now(1)
t.years_ago(1)
t.years_from_now(1)
```

Calendar movement takes an `Int`, preserves fractional seconds and display
mode, and accepts negative values to reverse direction. Month and year movement
clamps to the target month's final day; for example, one month before March 31
is February 28 or 29.

## Calendar boundaries

Boundary helpers return new values in the receiver's display zone:

```ruby
t.beginning_of_day()
t.end_of_day()
t.beginning_of_week()
t.end_of_week()
t.beginning_of_month()
t.end_of_month()
t.beginning_of_quarter()
t.end_of_quarter()
t.beginning_of_year()
t.end_of_year()
```

Weeks begin Monday. Quarters are Jan–Mar, Apr–Jun, Jul–Sep, and Oct–Dec. End
helpers return the final microsecond before the following period. Local
boundaries follow DST, so a local day or week does not necessarily contain a
fixed number of elapsed seconds.

## Predicates and weekdays

```ruby
t.today?()
t.yesterday?()
t.tomorrow?()
t.past?()
t.future?()
t.on_weekday?()
t.on_weekend?()
t.same_day?(other)
```

Date predicates use the receiver's display zone. `same_day?` projects the
other instant into the receiver's zone before comparing dates. `past?` and
`future?` compare absolute instants.

Navigate Monday–Friday dates without counting weekends:

```ruby
t.next_weekday()
t.next_weekday(5)
t.previous_weekday()
t.previous_weekday(10)
```

Counts are non-negative; zero preserves the exact instant. Navigation keeps
the wall-clock fields, fractional seconds, and display mode across local DST.

## Monotonic time

`Time.monotonic()` is not a calendar `Time`. It returns a `Float` from an
unspecified monotonic origin and is only meaningful for elapsed durations:

```ruby
started = Time.monotonic()
do_work()
elapsed = Time.monotonic() - started
```

Do not serialize it, compare it across processes, or treat it as Unix time.

`sleep(seconds)` pauses for an `Int` or `Float` number of seconds on the same clock, so
changing the system clock neither stretches nor shortens it
([Kernel functions](api/kernel.md#program-control)).

## Deliberate limits

- No bundled timezone database: named zones read the system's zoneinfo, and only
  in builds made with `make TZ=1`.
- No date-only value distinct from `Time`.
- No free-form or locale-dependent parsing.
- No numeric month/year duration because those units need a reference date;
  use calendar movement on a `Time` value.

For lower-level implementation-adjacent I/O reference material, see
[I/O and native services](io.md).
