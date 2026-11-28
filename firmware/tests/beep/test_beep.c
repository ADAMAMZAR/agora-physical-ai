/* SPDX-License-Identifier: Apache-2.0 */
#include "beep.h"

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

#define RATE 16000u
#define MS(x) ((x) * RATE / 1000u)
#define N MS(3000)
static int16_t buf[N * 2];
static beep_t b;

/* Render `frames` of beep-only output in 240-frame chunks (the real sink size). */
static void render(int16_t *out, size_t frames, size_t stride) {
    memset(out, 0, frames * stride * sizeof(*out));
    for (size_t at = 0; at < frames; at += 240)
        beep_mix(&b, out + at * stride, frames - at < 240 ? frames - at : 240, stride);
}
static int peak(const int16_t *p, size_t from, size_t to) {
    int m = 0;
    for (size_t i = from; i < to; ++i) m = abs(p[i]) > m ? abs(p[i]) : m;
    return m;
}
static size_t crossings(const int16_t *p, size_t from, size_t to) {
    size_t c = 0;
    for (size_t i = from + 1; i < to; ++i) c += (p[i - 1] < 0) != (p[i] < 0);
    return c;
}

static void off_is_silent(void) {
    beep_init(&b, RATE);
    render(buf, MS(1000), 1);
    CHECK(peak(buf, 0, MS(1000)) == 0);
}

static void parking_pattern(void) {
    beep_init(&b, RATE);
    beep_set_interval(&b, 800);
    render(buf, MS(2000), 1);
    CHECK(peak(buf, 0, MS(5)) > 0);                       /* starts on the first call */
    CHECK(abs(buf[0]) < BEEP_AMPLITUDE / 10);             /* fade-in, no click */
    CHECK(peak(buf, MS(10), MS(55)) >= BEEP_AMPLITUDE * 95 / 100);
    CHECK(peak(buf, MS(70), MS(800)) == 0);               /* 60 ms beep + 5 ms tail, then gap */
    CHECK(peak(buf, MS(800), MS(810)) > 0);               /* next beep on schedule */
    size_t c = crossings(buf, MS(10), MS(50));            /* 2 kHz over 40 ms = 160 crossings */
    CHECK(c >= 155 && c <= 165);
}

static void faster_interval_applies_next_beep(void) {
    beep_init(&b, RATE);
    beep_set_interval(&b, 800);
    render(buf, MS(100), 1);
    beep_set_interval(&b, 80);
    render(buf, MS(200), 1); /* 100 ms already elapsed > 80 ms: next beep starts at once */
    CHECK(peak(buf, 0, MS(5)) > 0);
    CHECK(peak(buf, MS(70), MS(80)) == 0);
    CHECK(peak(buf, MS(80), MS(85)) > 0);
}

static void continuous_has_no_gaps(void) {
    beep_init(&b, RATE);
    beep_set_interval(&b, BEEP_CONTINUOUS);
    render(buf, MS(1000), 1);
    for (size_t at = MS(10); at < MS(1000); at += MS(5))
        CHECK(peak(buf, at, at + MS(5)) > BEEP_AMPLITUDE / 2);
}

static void min_interval_clamped(void) {
    beep_init(&b, RATE);
    beep_set_interval(&b, 10);
    CHECK(atomic_load(&b.interval_ms) == BEEP_LEN_MS + 10);
}

static void distance_mapping(void) {
    CHECK(beep_interval_for_distance(-1) == BEEP_OFF);
    CHECK(beep_interval_for_distance(151) == BEEP_OFF);
    CHECK(beep_interval_for_distance(150) == 800);
    CHECK(beep_interval_for_distance(90) == 440);
    CHECK(beep_interval_for_distance(31) == 86);
    CHECK(beep_interval_for_distance(30) == BEEP_CONTINUOUS);
    CHECK(beep_interval_for_distance(0) == BEEP_CONTINUOUS);
}

static void error_tone_two_bursts(void) {
    beep_init(&b, RATE);
    beep_play(&b, BEEP_TONE_ERROR);
    render(buf, MS(600), 1);
    CHECK(peak(buf, MS(10), MS(110)) >= BEEP_AMPLITUDE * 95 / 100);
    CHECK(peak(buf, MS(130), MS(195)) == 0); /* 80 ms gap minus fades */
    CHECK(peak(buf, MS(210), MS(310)) >= BEEP_AMPLITUDE * 95 / 100);
    CHECK(peak(buf, MS(330), MS(600)) == 0);
    size_t c = crossings(buf, MS(10), MS(110)); /* 400 Hz over 100 ms = 80 crossings */
    CHECK(c >= 76 && c <= 84);
}

static void tick_is_short(void) {
    beep_init(&b, RATE);
    beep_play(&b, BEEP_TONE_TICK);
    render(buf, MS(200), 1);
    CHECK(peak(buf, MS(5), MS(20)) > 0);
    CHECK(peak(buf, MS(35), MS(200)) == 0);
}

static void saturates_and_fills_every_slot(void) {
    beep_init(&b, RATE);
    beep_set_interval(&b, BEEP_CONTINUOUS);
    for (size_t i = 0; i < MS(100) * 2; ++i) buf[i] = (i / 2) % 2 ? 32000 : -32000;
    for (size_t at = 0; at < MS(100); at += 240) beep_mix(&b, buf + at * 2, 240, 2);
    for (size_t f = 0; f < MS(100); ++f) {
        CHECK(buf[f * 2] == buf[f * 2 + 1]); /* both I2S slots get the same sample */
        CHECK(f % 2 ? buf[f * 2] >= 32000 - BEEP_AMPLITUDE : buf[f * 2] <= -32000 + BEEP_AMPLITUDE);
    }
    CHECK(peak(buf, 0, MS(100) * 2) == 32767 || peak(buf, 0, MS(100) * 2) == 32768);
}

static void tone_and_parking_mix(void) {
    beep_init(&b, RATE);
    beep_set_interval(&b, BEEP_CONTINUOUS);
    beep_play(&b, BEEP_TONE_TICK);
    render(buf, MS(100), 1);
    CHECK(peak(buf, MS(6), MS(20)) > BEEP_AMPLITUDE); /* both sources audible at once */
}

int main(void) {
    off_is_silent();
    parking_pattern();
    faster_interval_applies_next_beep();
    continuous_has_no_gaps();
    min_interval_clamped();
    distance_mapping();
    error_tone_two_bursts();
    tick_is_short();
    saturates_and_fills_every_slot();
    tone_and_parking_mix();
    puts("beep: all tests passed");
    return 0;
}
