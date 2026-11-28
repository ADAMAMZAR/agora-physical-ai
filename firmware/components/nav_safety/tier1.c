/* SPDX-License-Identifier: Apache-2.0 */
#include "tier1.h"

#include "beep.h"
#include "ultrasonic.h"
#include "ultrasonic_filter.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <stdbool.h>

#define TAG "tier1"
#define POLL_MS 50
#define REPORT_US (120LL * 1000 * 1000) /* latency summary every 2 min */
#define STACK 3072
/* Highest application priority; IDF system tasks (esp_timer 22, ipc 24) stay above. */
#define PRIORITY (configMAX_PRIORITIES - 5)
#define DMA_BOUND_MS (CONFIG_NAV_I2S_DMA_DESC_NUM * 15)

static uint64_t s_latest = 0xFFFFFFFFu; /* distance -1, zone clear */
static int64_t s_beep_started_us;
static bool s_started;

tier1_reading_t tier1_latest(void) { return tier1_unpack(__atomic_load_n(&s_latest, __ATOMIC_ACQUIRE)); }

void tier1_note_beep_started(void) {
    __atomic_store_n(&s_beep_started_us, esp_timer_get_time(), __ATOMIC_RELEASE);
}

static void task(void *arg) {
    (void)arg;
    us_filter_t filter;
    us_filter_init(&filter, CONFIG_NAV_US_CAL_OFFSET_CM);
    lat_hist_t hist;
    lat_hist_reset(&hist);
    uint32_t interval = BEEP_OFF;
    nav_zone_t zone = NAV_ZONE_CLEAR;
    int64_t pending_read_us = 0; /* sensor read that switched the beep on, awaiting first sample */
    int64_t next_report = esp_timer_get_time() + REPORT_US;
    TickType_t wake = xTaskGetTickCount();

    for (;;) {
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(POLL_MS));
        int32_t raw = ultrasonic_measure_cm();
        int64_t read_us = esp_timer_get_time();
        int32_t cm = us_filter_push(&filter, raw);
        tier1_reading_t r = {.distance_cm = cm, .zone = nav_zone_for(cm)};
        __atomic_store_n(&s_latest, tier1_pack(r), __ATOMIC_RELEASE);

        uint32_t want = beep_interval_for_distance(cm);
        if (want != interval) {
            beep_set_interval(beep_global(), want);
            if (interval == BEEP_OFF)
                pending_read_us = read_us;
            else if (want == BEEP_OFF)
                pending_read_us = 0; /* flicker: cleared before it sounded, not a sample */
            interval = want;
        }
        if (r.zone != zone) {
            ESP_LOGI(TAG, "event=zone zone=%s distance_cm=%ld", nav_zone_name(r.zone), (long)cm);
            zone = r.zone;
        }

        int64_t started = __atomic_load_n(&s_beep_started_us, __ATOMIC_ACQUIRE);
        if (pending_read_us && started >= pending_read_us) {
            lat_hist_add(&hist, (uint32_t)((started - pending_read_us) / 1000));
            pending_read_us = 0;
        }
        if (read_us >= next_report) {
            /* to_mix = sensor read -> first beep sample generated (measured).
             * dma_max = worst-case I2S queue after that (configured, not measured). */
            ESP_LOGI(TAG,
                     "event=latency n=%lu to_mix_p50_ms=%lu to_mix_p99_ms=%lu to_mix_max_ms=%lu "
                     "dma_max_ms=%d p99_bound_ms=%lu target_ms=50",
                     (unsigned long)hist.count, (unsigned long)lat_hist_percentile(&hist, 50),
                     (unsigned long)lat_hist_percentile(&hist, 99), (unsigned long)hist.max_ms,
                     DMA_BOUND_MS, (unsigned long)(lat_hist_percentile(&hist, 99) + DMA_BOUND_MS));
            lat_hist_reset(&hist);
            next_report = read_us + REPORT_US;
        }
    }
}

int tier1_start(void) {
    if (s_started)
        return 0;
    if (ultrasonic_init() < 0)
        ESP_LOGE(TAG, "event=start sensor=unavailable"); /* keep running: reads -1, stays silent */
    if (xTaskCreate(task, "tier1", STACK, NULL, PRIORITY, NULL) != pdPASS) {
        ESP_LOGE(TAG, "event=start result=error reason=task");
        return -1;
    }
    s_started = true;
    ESP_LOGI(TAG, "event=start result=ok period_ms=%d priority=%d", POLL_MS, PRIORITY);
    return 0;
}
