/* SPDX-License-Identifier: Apache-2.0 */
#include "audio/nav_audio_out.h"
#include "audio/codec_audio.h"
#include "board_config.h"
#include "beep.h"
#include "tier1.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <stdbool.h>

#define TAG "nav_audio"
#define FEED_FRAMES 240           /* one sink block, 15 ms */
#define FEED_PERIOD_MS 14         /* slightly faster than real time: FIFO write blocks and paces */
#define SDK_IDLE_US (150 * 1000)  /* SDK silent this long -> feed silence so the sink keeps mixing */
#define FEED_STACK 3072
#define FEED_PRIORITY 6           /* above the playback worker (5) so the FIFO never starves */

static const mybot_audio_playback_ops_t *s_codec;
static void *s_stream;
static bool s_sdk_active;
static int64_t s_sdk_last_write_us;
static const int16_t s_silence[FEED_FRAMES];

static void mix(int16_t *interleaved, size_t frames, unsigned slots) {
    beep_t *b = beep_global();
    uint32_t before = atomic_load(&b->starts);
    beep_mix(b, interleaved, frames, slots);
    if (atomic_load(&b->starts) != before)
        tier1_note_beep_started(); /* block start time; within 15 ms of the first sample */
}

static bool sdk_feeding(void) {
    int64_t last = __atomic_load_n(&s_sdk_last_write_us, __ATOMIC_ACQUIRE);
    return __atomic_load_n(&s_sdk_active, __ATOMIC_ACQUIRE) &&
           esp_timer_get_time() - last < SDK_IDLE_US;
}

/* ponytail: a FIFO full of silence delays the first SDK audio after an idle gap by up
 * to the FIFO depth (~240 ms). Fine for speech; Tier 1 latency is unaffected because
 * beeps are mixed after the FIFO. Upgrade: let the worker emit silence itself. */
static void feeder(void *arg) {
    (void)arg;
    TickType_t wake = xTaskGetTickCount();
    for (;;) {
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(FEED_PERIOD_MS));
        if (!sdk_feeding())
            (void)s_codec->write(s_stream, s_silence, FEED_FRAMES);
    }
}

int nav_audio_out_start(void) {
    if (s_stream)
        return 0;
    beep_init(beep_global(), MYBOT_AUDIO_SAMPLE_RATE);
    s_codec = mybot_codec_audio_playback_ops();
    void *stream = NULL;
    if (s_codec->init(&stream, MYBOT_AUDIO_SAMPLE_RATE, 1, 16) < 0)
        goto failed;
    if (s_codec->start(stream) < 0) {
        s_codec->destroy(stream);
        goto failed;
    }
    s_stream = stream;
    mybot_codec_audio_set_playback_mixer(mix);
    if (xTaskCreate(feeder, "nav_audio", FEED_STACK, NULL, FEED_PRIORITY, NULL) != pdPASS) {
        ESP_LOGE(TAG, "event=start result=error reason=task");
        return -1; /* stream stays open: SDK audio still plays, beeps only while it does */
    }
    ESP_LOGI(TAG, "event=start result=ok");
    return 0;
failed:
    ESP_LOGE(TAG, "event=start result=error reason=codec");
    return -1;
}

static int sdk_init(void **ctx, int rate, int channels, int bits) {
    if (!ctx || rate != MYBOT_AUDIO_SAMPLE_RATE || channels != 1 || bits != 16)
        return -1;
    if (nav_audio_out_start() < 0 && !s_stream)
        return -1;
    *ctx = s_stream;
    return 0;
}
static int sdk_start(void *ctx) {
    (void)ctx;
    __atomic_store_n(&s_sdk_last_write_us, esp_timer_get_time(), __ATOMIC_RELEASE);
    __atomic_store_n(&s_sdk_active, true, __ATOMIC_RELEASE);
    return 0;
}
static int sdk_write(void *ctx, const void *buf, int frames) {
    __atomic_store_n(&s_sdk_last_write_us, esp_timer_get_time(), __ATOMIC_RELEASE);
    return s_codec->write(ctx, buf, frames);
}
static int sdk_stop(void *ctx) {
    (void)ctx;
    __atomic_store_n(&s_sdk_active, false, __ATOMIC_RELEASE);
    return 0;
}
static void sdk_destroy(void *ctx) { (void)ctx; }

const mybot_audio_playback_ops_t *nav_audio_out_sdk_ops(void) {
    static const mybot_audio_playback_ops_t ops = {
        .init = sdk_init,
        .start = sdk_start,
        .write = sdk_write,
        .stop = sdk_stop,
        .destroy = sdk_destroy,
    };
    return &ops;
}
