/* SPDX-License-Identifier: Apache-2.0 */
#include "tier1_logic.h"

#include <string.h>

nav_zone_t nav_zone_for(int32_t cm) {
    if (cm < 0 || cm > 150) return NAV_ZONE_CLEAR;
    return cm <= 30 ? NAV_ZONE_CRITICAL : NAV_ZONE_HAZARD;
}

const char *nav_zone_name(nav_zone_t zone) {
    return zone == NAV_ZONE_CRITICAL ? "critical" : zone == NAV_ZONE_HAZARD ? "hazard" : "clear";
}

uint64_t tier1_pack(tier1_reading_t r) {
    return (uint64_t)(uint32_t)r.distance_cm | (uint64_t)(uint8_t)r.zone << 32;
}

tier1_reading_t tier1_unpack(uint64_t w) {
    return (tier1_reading_t){.distance_cm = (int32_t)(uint32_t)w, .zone = (nav_zone_t)(uint8_t)(w >> 32)};
}

void lat_hist_reset(lat_hist_t *h) { memset(h, 0, sizeof(*h)); }

void lat_hist_add(lat_hist_t *h, uint32_t ms) {
    h->bucket[ms < LAT_BUCKETS ? ms : LAT_BUCKETS - 1]++;
    h->count++;
    if (ms > h->max_ms) h->max_ms = ms;
}

uint32_t lat_hist_percentile(const lat_hist_t *h, uint32_t pct) {
    if (!h->count) return 0;
    uint64_t need = ((uint64_t)h->count * pct + 99) / 100; /* ceil */
    uint64_t seen = 0;
    for (uint32_t v = 0; v < LAT_BUCKETS; ++v) {
        seen += h->bucket[v];
        if (seen >= need) return v;
    }
    return LAT_BUCKETS - 1;
}
