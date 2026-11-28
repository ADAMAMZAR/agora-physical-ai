/* SPDX-License-Identifier: Apache-2.0 */
/*
 * Tier 1 local reflex (CONTRACTS.md §2): every 50 ms read the ultrasonic sensor,
 * filter, publish {distance, zone}, drive the parking-sensor beep.
 * HARD RULE: no network, SDK, HTTP, camera or JPEG calls in tier1.c (CI greps for it).
 */
#ifndef NAV_TIER1_H_
#define NAV_TIER1_H_

#include "tier1_logic.h"

/* Start the Tier 1 task. Call once at boot, after the audio sink is running. Idempotent. */
int tier1_start(void);

/* Latest filtered reading. Lock-free; safe from any task. */
tier1_reading_t tier1_latest(void);

/* Audio sink hook: a parking beep just began mixing. Used for latency measurement. */
void tier1_note_beep_started(void);

#endif /* NAV_TIER1_H_ */
