#ifndef DIAMOND_TIME_ZONE_H
#define DIAMOND_TIME_ZONE_H

#include <stddef.h>
#include <stdint.h>

/* Named IANA time zones, read from the system's TZif files (`make TZ=1`).
 * A loaded zone is immutable and lives until the process exits, so Time
 * values on any thread can point at it. Builds without TZ=1 keep the same
 * entry points: loading reports that the feature is not compiled in. */
typedef struct DiamondTimeZone DiamondTimeZone;

/* One instant's local-time type in a zone. */
typedef struct DiamondZoneInfo {
    int32_t offset;            /* seconds east of UTC */
    bool dst;
    const char *abbreviation;  /* owned by the zone, e.g. "CEST" */
} DiamondZoneInfo;

typedef enum DiamondZoneLoadStatus {
    DIAMOND_ZONE_LOADED,
    DIAMOND_ZONE_UNAVAILABLE,  /* this build has no named-zone support */
    DIAMOND_ZONE_UNKNOWN,      /* no valid zone of that name */
    DIAMOND_ZONE_NO_MEMORY,
} DiamondZoneLoadStatus;

bool diamond_time_zones_compiled(void);
DiamondZoneLoadStatus diamond_time_zone_load(const char *name,size_t length,
    const DiamondTimeZone **out_zone);
const char *diamond_time_zone_name(const DiamondTimeZone *zone);
DiamondZoneInfo diamond_time_zone_at(const DiamondTimeZone *zone,int64_t epoch);
/* The instant whose wall-clock reading in `zone` is `wall` (wall-clock
 * seconds counted as if UTC). A repeated reading picks the earlier instant;
 * a skipped one is read with the offset in force before the gap, so it lands
 * after the gap, as mktime does. */
int64_t diamond_time_zone_from_wall(const DiamondTimeZone *zone,int64_t wall);

#endif
