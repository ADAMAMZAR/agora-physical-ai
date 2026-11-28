/* SPDX-License-Identifier: Apache-2.0 */
#include "trigger_engine.h"

#include <string.h>

void trig_init(trig_engine_t *eng, const trig_config_t *cfg) {
    memset(eng, 0, sizeof(*eng));
    eng->cfg = *cfg;
    eng->armed = true;
}

static bool in_cooldown(const trig_engine_t *eng, uint32_t now_ms) {
    return eng->fired_once && (uint32_t)(now_ms - eng->last_trigger_ms) < eng->cfg.cooldown_ms;
}

/* Returns true on the release edge of a press that lasted debounce..short_press_max. */
static bool short_press_released(trig_engine_t *eng, uint32_t now_ms, bool down) {
    if (down && !eng->pressed) {
        eng->pressed = true;
        eng->press_start_ms = now_ms;
        return false;
    }
    if (!down && eng->pressed) {
        eng->pressed = false;
        uint32_t held = now_ms - eng->press_start_ms;
        return held >= eng->cfg.debounce_ms && held < eng->cfg.short_press_max_ms;
    }
    return false;
}

static trig_result_t fire(trig_engine_t *eng, uint32_t now_ms, trig_result_t kind) {
    eng->fired_once = true;
    eng->last_trigger_ms = now_ms;
    /* Whatever fired, the obstacle in front has now been looked at: wait for it to clear. */
    if (eng->dwelling) {
        eng->dwelling = false;
        eng->armed = false;
    }
    return kind;
}

trig_result_t trig_step(trig_engine_t *eng, uint32_t now_ms, int32_t distance_cm, bool button_down) {
    /* Button first: an explicit request wins over a dwell landing on the same tick. */
    if (short_press_released(eng, now_ms, button_down)) {
        return in_cooldown(eng, now_ms) ? TRIG_COOLDOWN_REJECTED : fire(eng, now_ms, TRIG_BUTTON);
    }

    bool near = distance_cm >= 0 && distance_cm < eng->cfg.hazard_cm;
    if (!near) {
        if (eng->misses < UINT8_MAX) eng->misses++;
        if (eng->misses > eng->cfg.grace_reads) { /* path really cleared */
            eng->dwelling = false;
            eng->armed = true;
        }
        return TRIG_NONE;
    }

    eng->misses = 0;
    if (!eng->armed) return TRIG_NONE;
    if (!eng->dwelling) {
        eng->dwelling = true;
        eng->dwell_start_ms = now_ms;
        return TRIG_NONE;
    }
    if ((uint32_t)(now_ms - eng->dwell_start_ms) < eng->cfg.dwell_ms) return TRIG_NONE;

    if (in_cooldown(eng, now_ms)) { /* same scene just analysed: consume silently */
        eng->dwelling = false;
        eng->armed = false;
        return TRIG_NONE;
    }
    return fire(eng, now_ms, TRIG_DWELL);
}
