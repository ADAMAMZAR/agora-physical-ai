/* SPDX-License-Identifier: Apache-2.0 */
#include "beep.h"

#include <string.h>

#define GAIN_ONE 1024
#define LUT_BITS 8

/* Full-period sine table. Built by rotating a unit vector (cos/sin recurrence) so it
 * needs no libm and host and device produce identical samples. */
static int16_t s_sine[1 << LUT_BITS];

static void build_sine(void) {
    if (s_sine[64]) return; /* already built: sin(pi/2) != 0 */
    double c = 1.0, s = 0.0;
    const double dc = 0.99969881869620425, ds = 0.024541228522912288; /* cos/sin(2*pi/256) */
    for (int i = 0; i < (1 << LUT_BITS); ++i) {
        s_sine[i] = (int16_t)(s * 32767.0);
        double nc = c * dc - s * ds;
        s = s * dc + c * ds;
        c = nc;
    }
}

static const beep_segment_t ERROR_TONE[] = {{400, 120}, {0, 80}, {400, 120}};
static const beep_segment_t TICK_TONE[] = {{1000, 25}};

static uint32_t ms_to_samples(const beep_t *b, uint32_t ms) { return ms * b->rate / 1000u; }
static uint32_t phase_step(const beep_t *b, uint32_t hz) {
    return (uint32_t)(((uint64_t)hz << 32) / b->rate);
}
static int32_t fade_step(const beep_t *b) {
    int32_t n = (int32_t)ms_to_samples(b, BEEP_FADE_MS);
    return n > 0 ? (GAIN_ONE + n - 1) / n : GAIN_ONE;
}
static int32_t approach(int32_t gain, int32_t target, int32_t step) {
    if (gain < target) return gain + step > target ? target : gain + step;
    if (gain > target) return gain - step < target ? target : gain - step;
    return gain;
}
static int32_t osc(uint32_t *phase, uint32_t step, int32_t gain) {
    int32_t v = s_sine[*phase >> (32 - LUT_BITS)];
    *phase += step;
    return v * BEEP_AMPLITUDE / 32767 * gain / GAIN_ONE;
}

void beep_init(beep_t *b, uint32_t rate) {
    build_sine();
    memset(b, 0, sizeof(*b));
    b->rate = rate;
    atomic_store(&b->interval_ms, BEEP_OFF);
    atomic_store(&b->tone_req, BEEP_TONE_NONE);
}

beep_t *beep_global(void) {
    static beep_t instance;
    return &instance;
}

void beep_set_interval(beep_t *b, uint32_t interval_ms) {
    if (interval_ms != BEEP_OFF && interval_ms != BEEP_CONTINUOUS && interval_ms < BEEP_LEN_MS + 10)
        interval_ms = BEEP_LEN_MS + 10;
    atomic_store(&b->interval_ms, interval_ms);
}

uint32_t beep_interval_for_distance(int32_t cm) {
    if (cm < 0 || cm > 150) return BEEP_OFF;
    if (cm <= 30) return BEEP_CONTINUOUS;
    return 80u + (uint32_t)(cm - 30) * (800u - 80u) / (150u - 30u);
}

void beep_play(beep_t *b, beep_tone_t tone) { atomic_store(&b->tone_req, (uint32_t)tone); }

static void start_tone(beep_t *b, beep_tone_t tone) {
    b->seg = tone == BEEP_TONE_ERROR ? ERROR_TONE : TICK_TONE;
    b->seg_count = tone == BEEP_TONE_ERROR ? sizeof ERROR_TONE / sizeof ERROR_TONE[0]
                                           : sizeof TICK_TONE / sizeof TICK_TONE[0];
    b->seg_index = 0;
    b->seg_left = ms_to_samples(b, b->seg[0].ms);
    b->tone_phase = 0;
}

void beep_mix(beep_t *b, int16_t *pcm, size_t frames, size_t stride) {
    uint32_t interval = atomic_load(&b->interval_ms);
    uint32_t req = atomic_exchange(&b->tone_req, BEEP_TONE_NONE);
    if (req != BEEP_TONE_NONE) start_tone(b, (beep_tone_t)req);

    const uint32_t len = ms_to_samples(b, BEEP_LEN_MS);
    const uint32_t period = interval == BEEP_OFF || interval == BEEP_CONTINUOUS
                                ? 0
                                : ms_to_samples(b, interval);
    const uint32_t park_step = phase_step(b, BEEP_FREQ_HZ);
    const int32_t fstep = fade_step(b);
    /* Off -> on: start a beep right now (latency is one mix call, not one period). */
    if (interval == BEEP_OFF) b->since_start = UINT32_MAX;

    for (size_t f = 0; f < frames; ++f) {
        int32_t park_target = 0;
        if (interval == BEEP_CONTINUOUS) {
            park_target = GAIN_ONE;
        } else if (period) {
            if (b->since_start >= period) b->since_start = 0;
            park_target = b->since_start < len ? GAIN_ONE : 0;
            b->since_start++;
        }
        if (park_target && !b->park_gain) atomic_fetch_add(&b->starts, 1);
        b->park_gain = approach(b->park_gain, park_target, fstep);
        int32_t sample = b->park_gain ? osc(&b->park_phase, park_step, b->park_gain) : 0;
        if (!b->park_gain) b->park_phase = 0;

        int32_t tone_target = 0;
        uint32_t tone_hz = 0;
        if (b->seg) {
            tone_hz = b->seg[b->seg_index].freq_hz;
            tone_target = tone_hz ? GAIN_ONE : 0;
            if (b->seg_left-- <= 1) {
                if (++b->seg_index >= b->seg_count) b->seg = NULL;
                else b->seg_left = ms_to_samples(b, b->seg[b->seg_index].ms);
            }
        }
        b->tone_gain = approach(b->tone_gain, tone_target, fstep);
        if (b->tone_gain) sample += osc(&b->tone_phase, phase_step(b, tone_hz ? tone_hz : 400), b->tone_gain);

        for (size_t k = 0; k < stride; ++k) {
            int32_t mixed = pcm[f * stride + k] + sample;
            pcm[f * stride + k] = mixed > 32767 ? 32767 : mixed < -32768 ? -32768 : (int16_t)mixed;
        }
    }
}
