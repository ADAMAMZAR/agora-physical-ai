/* SPDX-License-Identifier: Apache-2.0 */
/*
 * Tier 1 beep synthesizer (CONTRACTS.md §2). Pure PCM math, no IDF calls.
 *
 * Threading: beep_set_interval()/beep_play() may be called from any task
 * (atomics); beep_mix() must only run on the single audio sink task.
 */
#ifndef NAV_BEEP_H_
#define NAV_BEEP_H_

#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>

#define BEEP_OFF 0u
#define BEEP_CONTINUOUS UINT32_MAX

#define BEEP_FREQ_HZ 2000u
#define BEEP_LEN_MS 60u
#define BEEP_FADE_MS 5u
#define BEEP_AMPLITUDE 12000 /* about -8.7 dBFS, leaves headroom over speech */

typedef enum {
    BEEP_TONE_NONE = 0,
    BEEP_TONE_ERROR, /* 2 x 400 Hz: Tier 2 failed */
    BEEP_TONE_TICK,  /* short 1 kHz: button pressed inside cooldown */
} beep_tone_t;

typedef struct {
    uint32_t freq_hz; /* 0 = silence */
    uint32_t ms;
} beep_segment_t;

typedef struct {
    uint32_t rate;
    _Atomic uint32_t interval_ms; /* parking pattern request */
    _Atomic uint32_t tone_req;    /* beep_tone_t request, consumed by beep_mix */
    _Atomic uint32_t starts;      /* parking beeps started (rising from silence); for latency */

    /* sink-task state */
    uint32_t since_start; /* samples since current parking beep started */
    uint32_t park_phase;
    int32_t park_gain; /* 0..BEEP_GAIN_ONE */
    const beep_segment_t *seg;
    size_t seg_count, seg_index;
    uint32_t seg_left; /* samples left in current segment */
    uint32_t tone_phase;
    int32_t tone_gain;
} beep_t;

void beep_init(beep_t *b, uint32_t rate);

/* The device's single beep instance: the audio sink mixes it, Tier 1 / Tier 2 drive it. */
beep_t *beep_global(void);

/* interval_ms: BEEP_OFF, BEEP_CONTINUOUS, or ms between beep starts (min BEEP_LEN_MS + 10). */
void beep_set_interval(beep_t *b, uint32_t interval_ms);

/* Parking-sensor mapping from CONTRACTS §2: 800 ms at 150 cm -> 80 ms at 30 cm, continuous <= 30. */
uint32_t beep_interval_for_distance(int32_t distance_cm);

void beep_play(beep_t *b, beep_tone_t tone);

/*
 * Add the beep signal into pcm with saturation. frames samples are generated;
 * each is added to `stride` consecutive int16 slots (1 = mono, 2 = I2S stereo).
 */
void beep_mix(beep_t *b, int16_t *pcm, size_t frames, size_t stride);

#endif /* NAV_BEEP_H_ */
