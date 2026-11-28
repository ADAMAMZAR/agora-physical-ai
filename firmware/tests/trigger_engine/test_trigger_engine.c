/* SPDX-License-Identifier: Apache-2.0 */
#include "trigger_engine.h"

#include <stdio.h>
#include <stdlib.h>

#define CHECK(condition)                                                                           \
    do {                                                                                           \
        if (!(condition)) {                                                                        \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);                   \
            exit(1);                                                                               \
        }                                                                                          \
    } while (0)

static trig_engine_t e;
static const trig_config_t CFG = TRIG_CONFIG_DEFAULT;

static void reset(void) { trig_init(&e, &CFG); }
static trig_result_t d(uint32_t t, int32_t cm) { return trig_step(&e, t, cm, false); }
/* Hold `cm` from t0 to t1 inclusive in 50 ms steps; return first non-NONE result and its time. */
static trig_result_t hold(uint32_t t0, uint32_t t1, int32_t cm, uint32_t *at) {
    for (uint32_t dt = 0;; dt += 50) { /* elapsed, so it survives uint32 wrap */
        trig_result_t r = d(t0 + dt, cm);
        if (r != TRIG_NONE) {
            if (at) *at = t0 + dt;
            return r;
        }
        if (dt >= t1 - t0) return TRIG_NONE;
    }
}
static trig_result_t press(uint32_t t, uint32_t len) {
    CHECK(trig_step(&e, t, 400, true) == TRIG_NONE);
    return trig_step(&e, t + len, 400, false);
}

static void dwell_boundary(void) {
    reset();
    CHECK(d(0, 100) == TRIG_NONE);
    CHECK(d(1499, 100) == TRIG_NONE);
    CHECK(d(1500, 100) == TRIG_DWELL);
    reset();
    uint32_t at = 0;
    CHECK(hold(0, 3000, 100, &at) == TRIG_DWELL && at == 1500);
}

static void hazard_threshold(void) {
    reset();
    CHECK(hold(0, 3000, 150, NULL) == TRIG_NONE); /* 150 is not "within" 150 */
    reset();
    CHECK(hold(0, 3000, -1, NULL) == TRIG_NONE);  /* no echo */
    reset();
    CHECK(hold(0, 3000, 149, NULL) == TRIG_DWELL);
}

static void grace_reads(void) {
    reset(); /* 2 misses tolerated: dwell keeps its start time */
    CHECK(hold(0, 700, 100, NULL) == TRIG_NONE);
    CHECK(d(750, -1) == TRIG_NONE);
    CHECK(d(800, 400) == TRIG_NONE);
    uint32_t at = 0;
    CHECK(hold(850, 3000, 100, &at) == TRIG_DWELL && at == 1500);

    reset(); /* 3 misses: dwell restarts */
    CHECK(hold(0, 700, 100, NULL) == TRIG_NONE);
    CHECK(d(750, -1) == TRIG_NONE && d(800, -1) == TRIG_NONE && d(850, -1) == TRIG_NONE);
    CHECK(hold(900, 5000, 100, &at) == TRIG_DWELL && at == 900 + 1500);
}

static void rearm_after_clear(void) {
    reset();
    uint32_t at = 0;
    CHECK(hold(0, 2000, 100, &at) == TRIG_DWELL && at == 1500);
    CHECK(hold(1550, 20000, 100, NULL) == TRIG_NONE); /* still standing there: no repeat */
    CHECK(hold(20050, 20150, 400, NULL) == TRIG_NONE); /* 3 clear reads */
    CHECK(hold(20200, 30000, 100, &at) == TRIG_DWELL && at == 20200 + 1500);
}

static void button_press_shapes(void) {
    reset();
    CHECK(press(0, 100) == TRIG_BUTTON);
    reset();
    CHECK(press(0, 10) == TRIG_NONE);   /* bounce */
    CHECK(press(100, 999) == TRIG_BUTTON);
    reset();
    CHECK(press(0, 1000) == TRIG_NONE); /* long press belongs to stock Wi-Fi/reset handling */
    CHECK(press(2000, 3500) == TRIG_NONE);
}

static void button_in_cooldown(void) {
    reset();
    CHECK(press(0, 100) == TRIG_BUTTON);        /* trigger at t=100 */
    CHECK(press(2000, 100) == TRIG_COOLDOWN_REJECTED);
    CHECK(press(4900, 199) == TRIG_COOLDOWN_REJECTED); /* t=5099 < 5100 */
    CHECK(press(5000, 100) == TRIG_BUTTON);     /* t=5100 */
}

static void dwell_in_cooldown(void) {
    reset();
    CHECK(press(0, 100) == TRIG_BUTTON);        /* path clear, trigger at t=100 */
    CHECK(hold(150, 12000, 100, NULL) == TRIG_NONE); /* dwell lands at 1650 inside cooldown: consumed */
    CHECK(hold(12050, 12150, -1, NULL) == TRIG_NONE);
    uint32_t at = 0;
    CHECK(hold(12200, 20000, 100, &at) == TRIG_DWELL && at == 12200 + 1500);
}

static void button_while_dwelling(void) {
    reset();
    CHECK(hold(0, 500, 100, NULL) == TRIG_NONE);
    CHECK(press(550, 100) == TRIG_BUTTON);      /* user asks before dwell completes */
    CHECK(hold(700, 20000, 100, NULL) == TRIG_NONE); /* same obstacle: no dwell repeat */
}

static void clock_wrap(void) {
    reset();
    uint32_t t0 = 0xFFFFFF00u, at = 0;
    CHECK(hold(t0, t0 + 3000u, 100, &at) == TRIG_DWELL && at == t0 + 1500u);
    CHECK(press(t0 + 3000u, 100) == TRIG_COOLDOWN_REJECTED); /* cooldown spans the wrap */
    CHECK(press(t0 + 6600u, 100) == TRIG_BUTTON);
}

int main(void) {
    dwell_boundary();
    hazard_threshold();
    grace_reads();
    rearm_after_clear();
    button_press_shapes();
    button_in_cooldown();
    dwell_in_cooldown();
    button_while_dwelling();
    clock_wrap();
    puts("trigger_engine: all tests passed");
    return 0;
}
