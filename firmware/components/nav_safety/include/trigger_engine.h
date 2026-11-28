/* SPDX-License-Identifier: Apache-2.0 */
/*
 * Tier 2 trigger engine (CONTRACTS.md §2, §5.3). Pure logic: no IDF calls,
 * no clocks, no I/O. The caller feeds time, distance and button level; the
 * engine says whether Tier 2 should fire. Not thread-safe: own it from one task.
 */
#ifndef NAV_TRIGGER_ENGINE_H_
#define NAV_TRIGGER_ENGINE_H_

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    TRIG_NONE = 0,
    TRIG_DWELL,             /* obstacle held < hazard_cm for dwell_ms */
    TRIG_BUTTON,            /* AI button short press */
    TRIG_COOLDOWN_REJECTED, /* button pressed inside cooldown: play the tick, call nothing */
} trig_result_t;

typedef struct {
    int32_t hazard_cm;         /* HAZARD_DIST_CM, 150 */
    uint32_t dwell_ms;         /* DWELL_MS, 1500 */
    uint32_t cooldown_ms;      /* TIER2_COOLDOWN_MS, 5000 */
    uint8_t grace_reads;       /* DWELL_GRACE_READS, 2 */
    uint32_t debounce_ms;      /* min press length counted as a press, 30 */
    uint32_t short_press_max_ms; /* AI_BUTTON_SHORT_MAX_MS, 1000; longer = stock long-press */
} trig_config_t;

#define TRIG_CONFIG_DEFAULT                                                                        \
    { .hazard_cm = 150, .dwell_ms = 1500, .cooldown_ms = 5000, .grace_reads = 2,                    \
      .debounce_ms = 30, .short_press_max_ms = 1000 }

typedef struct {
    trig_config_t cfg;
    bool armed;          /* dwell may fire; cleared after a fire until the path clears */
    bool dwelling;
    uint32_t dwell_start_ms;
    uint8_t misses;      /* consecutive out-of-range reads */
    bool fired_once;
    uint32_t last_trigger_ms;
    bool pressed;
    uint32_t press_start_ms;
} trig_engine_t;

void trig_init(trig_engine_t *eng, const trig_config_t *cfg);

/*
 * Call once per ultrasonic sample (every 50 ms) and on every button edge.
 * distance_cm: filtered distance, -1 = no echo. button_down: raw AI button
 * level (true = pressed). A short press is reported on release.
 * Uses wrap-safe uint32 millisecond arithmetic.
 */
trig_result_t trig_step(trig_engine_t *eng, uint32_t now_ms, int32_t distance_cm, bool button_down);

#endif /* NAV_TRIGGER_ENGINE_H_ */
