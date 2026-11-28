/* SPDX-License-Identifier: Apache-2.0 */
/* Tier 1 pure helpers (CONTRACTS.md §2, §4.3): zones, lock-free reading word, latency stats. */
#ifndef NAV_TIER1_LOGIC_H_
#define NAV_TIER1_LOGIC_H_

#include <stdint.h>

typedef enum { NAV_ZONE_CLEAR = 0, NAV_ZONE_HAZARD, NAV_ZONE_CRITICAL } nav_zone_t;

typedef struct {
    int32_t distance_cm; /* -1 = no echo */
    nav_zone_t zone;
} tier1_reading_t;

/* clear: > 150 cm or no echo; hazard: 31..150; critical: <= 30. */
nav_zone_t nav_zone_for(int32_t distance_cm);
const char *nav_zone_name(nav_zone_t zone); /* "clear" / "hazard" / "critical" */

/* One 64-bit word so readers get distance and zone from the same sample without a lock. */
uint64_t tier1_pack(tier1_reading_t r);
tier1_reading_t tier1_unpack(uint64_t word);

#define LAT_BUCKETS 200 /* 1 ms buckets; >= 199 ms lands in the last one */
typedef struct {
    uint32_t bucket[LAT_BUCKETS];
    uint32_t count;
    uint32_t max_ms;
} lat_hist_t;

void lat_hist_reset(lat_hist_t *h);
void lat_hist_add(lat_hist_t *h, uint32_t ms);
/* Smallest bucket value v such that >= pct% of samples are <= v. 0 if empty. */
uint32_t lat_hist_percentile(const lat_hist_t *h, uint32_t pct);

#endif /* NAV_TIER1_LOGIC_H_ */
