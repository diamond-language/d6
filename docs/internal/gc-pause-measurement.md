# Server pause measurement

What garbage collection cost a production server over two days in December 2026, recorded with
`DIAMOND_GC_LOG` ([diagnostic variables](../runtime-reference.md#diagnostic-environment-variables)).

## Four workers cleaning up

Skindicate 4 ran d6 2.5.2 with four workers for a full day without a restart.
The sample runs from 2026-12-21 05:00 UTC inclusive to 2026-12-22 05:00 UTC
exclusive. Filtering the append-only log by its first column excludes the earlier
2.5.1 deployment and the first eight minutes after the upgrade. The largest pause
in the whole file, 41.199 ms, occurred during the earlier startup.

For each row, sort pause times in microseconds across all threads and take
the nearest rank (round the percentile times the count up to a one-based index).
Times below are milliseconds. Rates cover all four workers together.

| Collection | Count | Per minute | p50 | p95 | p99 | Max | Over 10 ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Major | 74,074 | 51.44 | 1.113 | 1.804 | 3.378 | 27.309 | 45 |
| Minor | 3,683 | 2.56 | 0.968 | 2.313 | 8.667 | 23.428 | 19 |
| All | 77,757 | 54.00 | 1.106 | 1.812 | 3.537 | 27.309 | 64 |

Pauses summed to 92.85 worker-seconds. Each collection stops its own VM.
Pauses can overlap, so summing them cannot tell us how long a request waited.
Eight pauses exceeded 20 ms. Five fell within 205 ms of one another across all
four threads. Of the 64 pauses over 10 ms, 43 ended at minute 51, second 58
of an hour (UTC), including 18 of the 19 slow minor collections. Those 24
one-second intervals contained only 424 collections in total.

The service started at 04:51:57 UTC. Each worker checks for expired uploads
on its first one-second tick and repeats the sweep hourly. Each sweep builds
a set of referenced blobs and scans storage. This timing makes synchronized
maintenance worth testing first. The log does not identify the running code
or distinguish collector work from scheduling delays.

Median tracked bytes before and after collection were 1,115,300 and 557,588 for
major collections and 2,247,844 and 1,210,022 for minor collections. The median
after a major collection was 552,408 bytes in the first hour and 561,210 in the
last. These are per-VM measurements. Shortly after the sample the process had
92.4 MiB resident and a 107.7 MiB lifetime high-water mark. The service cgroup
peaked at 160.8 MiB against a 320 MiB limit with no OOM events. Those peaks
include startup. Neither is a time series of the managed heap.

This workload gives no clear reason to change the default thresholds. A larger
live heap or a different allocation pattern could give a different result.

## One worker cleaning up

The measurement was repeated from 2026-12-22 07:00 UTC inclusive to 2026-12-23
07:00 UTC exclusive, on the same d6 2.5.2 package and default thresholds. The app
had one change: a single worker claims each hourly upload sweep, where all four
used to run it at the same second.

| Collection | Count | Per minute | p50 | p95 | p99 | Max | Over 10 ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Major | 82,560 | 57.33 | 1.050 | 1.576 | 2.221 | 16.771 | 6 |
| Minor | 1,205 | 0.84 | 0.879 | 1.488 | 3.349 | 4.226 | 0 |
| All | 83,765 | 58.17 | 1.048 | 1.575 | 2.234 | 16.771 | 6 |

Pauses over 10 ms fell from 64 to 6, and none of the 6 overlapped a sweep. Most of
the long pauses in the first sample (43 of 64) came as four workers swept at once, not
from the thresholds. Pauses summed to 89.21 worker-seconds, close to the first day.

All 24 sweeps ran once an hour without a failure, with a median of 57.9 ms and a
maximum of 151.1 ms. No request overlapped one, so this sample cannot show what a
sweep costs a request. Of 1,530 requests, 3 took over 50 ms (maximum 96.9 ms) and
none failed. The first day had 7 of 2,032 (maximum 307.5 ms), but its traffic was
different, so the two are not a latency comparison.

The service cgroup peaked at 111.9 MiB in the 23.6 hours up to a restart at
06:07 UTC on 2026-12-23, when the host installed library updates. The 4,373 collections after the
restart include a startup. Without them the p99 is 2.249 ms, with the same 6 pauses
over 10 ms.

The default thresholds stay as they are.
