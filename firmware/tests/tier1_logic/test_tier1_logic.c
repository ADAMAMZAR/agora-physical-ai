/* SPDX-License-Identifier: Apache-2.0 */
#include "beep.h"
#include "tier1_logic.h"
#include "ultrasonic_filter.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition)                                                                           \
    do {                                                                                           \
        if (!(condition)) {                                                                        \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);                   \
            exit(1);                                                                               \
        }                                                                                          \
    } while (0)

static void zones(void) {
    CHECK(nav_zone_for(-1) == NAV_ZONE_CLEAR);
    CHECK(nav_zone_for(151) == NAV_ZONE_CLEAR);
    CHECK(nav_zone_for(150) == NAV_ZONE_HAZARD);
    CHECK(nav_zone_for(31) == NAV_ZONE_HAZARD);
    CHECK(nav_zone_for(30) == NAV_ZONE_CRITICAL);
    CHECK(nav_zone_for(0) == NAV_ZONE_CRITICAL);
    CHECK(!strcmp(nav_zone_name(NAV_ZONE_HAZARD), "hazard"));
    /* zone and beep agree: beeping exactly when not clear, continuous exactly when critical */
    for (int32_t cm = -1; cm <= 500; ++cm) {
        uint32_t iv = beep_interval_for_distance(cm);
        nav_zone_t z = nav_zone_for(cm);
        CHECK((iv == BEEP_OFF) == (z == NAV_ZONE_CLEAR));
        CHECK((iv == BEEP_CONTINUOUS) == (z == NAV_ZONE_CRITICAL));
    }
}

static void pack_roundtrip(void) {
    const int32_t cases[] = {-1, 0, 30, 150, 429, 100000};
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        tier1_reading_t r = {.distance_cm = cases[i], .zone = nav_zone_for(cases[i])};
        tier1_reading_t u = tier1_unpack(tier1_pack(r));
        CHECK(u.distance_cm == r.distance_cm && u.zone == r.zone);
    }
    tier1_reading_t init = tier1_unpack(0xFFFFFFFFu); /* tier1.c boot value */
    CHECK(init.distance_cm == -1 && init.zone == NAV_ZONE_CLEAR);
}

static void histogram(void) {
    lat_hist_t h;
    lat_hist_reset(&h);
    CHECK(lat_hist_percentile(&h, 99) == 0);
    for (uint32_t i = 1; i <= 100; ++i) lat_hist_add(&h, i); /* 1..100 ms */
    CHECK(lat_hist_percentile(&h, 50) == 50);
    CHECK(lat_hist_percentile(&h, 99) == 99);
    CHECK(lat_hist_percentile(&h, 100) == 100);
    CHECK(h.max_ms == 100 && h.count == 100);
    lat_hist_add(&h, 5000); /* clamps into the last bucket, max keeps the truth */
    CHECK(h.max_ms == 5000 && lat_hist_percentile(&h, 100) == LAT_BUCKETS - 1);
}

/* End-to-end of the pure chain the task runs: raw cm -> filter -> zone -> beep pattern. */
static void approach_sequence(void) {
    us_filter_t f;
    us_filter_init(&f, 0);
    beep_t b;
    beep_init(&b, 16000);
    int16_t block[240];
    const int32_t walk[] = {-1, -1, 300, 200, 160, 140, 120, 90, 60, 40, 25, 20};
    uint32_t starts_before = atomic_load(&b.starts);
    nav_zone_t last = NAV_ZONE_CLEAR;
    for (size_t i = 0; i < sizeof walk / sizeof walk[0]; ++i) {
        int32_t cm = us_filter_push(&f, walk[i]);
        nav_zone_t z = nav_zone_for(cm);
        CHECK(z >= last || cm < 0); /* walking closer never lowers the zone */
        last = z;
        beep_set_interval(&b, beep_interval_for_distance(cm));
        for (int k = 0; k < 4; ++k) { /* 50 ms of audio per sample */
            memset(block, 0, sizeof block);
            beep_mix(&b, block, 200, 1);
        }
    }
    CHECK(last == NAV_ZONE_CRITICAL);
    CHECK(atomic_load(&b.interval_ms) == BEEP_CONTINUOUS);
    CHECK(atomic_load(&b.starts) > starts_before); /* the sink saw beeps begin */
}

int main(void) {
    zones();
    pack_roundtrip();
    histogram();
    approach_sequence();
    puts("tier1_logic: all tests passed");
    return 0;
}
