/* SPDX-License-Identifier: Apache-2.0 */
#ifndef NAV_AUDIO_OUT_H_
#define NAV_AUDIO_OUT_H_

#include <mybot/platform/mybot_audio.h>

/*
 * Owns the single codec playback stream from boot so Tier 1 beeps play with or
 * without an SDK conversation and without Wi-Fi. Beeps are mixed at the I2S sink
 * (after the playback FIFO). Idempotent; call from board prepare().
 */
int nav_audio_out_start(void);

/* Pass-through playback ops for the SDK and announcements. init() hands out the
 * shared codec stream, so mybot_audio_playback_drain() keeps working; start/stop
 * only mark the SDK as active and never close the stream. */
const mybot_audio_playback_ops_t *nav_audio_out_sdk_ops(void);

#endif /* NAV_AUDIO_OUT_H_ */
