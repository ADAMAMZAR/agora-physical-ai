/* SPDX-License-Identifier: Apache-2.0 */
/*
 * Tier 2 orchestrator (CONTRACTS §5.3, PLAN #13). Its own low-priority task: feeds the trigger
 * engine, then runs capture -> (POST /vision/analyze || CONVERSATION_START) -> SPEAKING.
 * Any failure: error tone, CONVERSATION_STOP if active, IDLE, no retry. Tier 1 is never touched.
 */
#include "nav/nav_tier2.h"

#include "camera/nav_camera.h"
#include "input/ui_input.h"

#include "beep.h"
#include "nav_link.h"
#include "tier1.h"
#include "trigger_engine.h"

#include <mybot/mybot.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/task.h"

#include <stdio.h>

#define TAG "nav_tier2"
#define STEP_MS 50                  /* one trigger-engine step per ultrasonic sample */
#define CONVERSATION_START_MS 6000  /* trigger -> IN_CONVERSATION, else error */
#define CONVERSATION_CAP_MS 30000   /* hard cap from SPEAKING; #14 ends it sooner */
#define STACK (8 * 1024)            /* TLS for /vision/analyze */
#define PRIORITY 3                  /* below Tier 1, audio and the SDK */

static uint32_t now_ms(void) { return (uint32_t)(esp_timer_get_time() / 1000); }

static void enter(nav_state_t state) {
    nav_link_set_state(state);
    ESP_LOGI(TAG, "event=state state=%s", nav_state_name(state));
}

static void fail(const char *event) {
    beep_play(beep_global(), BEEP_TONE_ERROR);
    nav_link_post_event(event);
    if (mybot_ui_input_emit(MYBOT_KEY_EVENT_CONVERSATION_STOP) == 0)
        ESP_LOGI(TAG, "event=conversation action=stop reason=error");
    ESP_LOGW(TAG, "event=tier2 result=error reason=%s", event);
    enter(NAV_STATE_IDLE);
}

/* Returns the 429 retry_after_ms (0 if none). */
static uint32_t run(trig_result_t trigger, int32_t distance_cm) {
    const char *source = trigger == TRIG_DWELL ? "dwell" : "button";
    char event[NAV_EVENT_MAX];
    uint32_t t0 = now_ms();
    snprintf(event, sizeof event, "CAPTURE_TRIGGERED:%s", source);
    nav_link_post_event(event);
    ESP_LOGI(TAG, "event=trigger source=%s distance_cm=%ld", source, (long)distance_cm);

    enter(NAV_STATE_CAPTURING);
    const uint8_t *jpeg;
    size_t len;
    if (nav_camera_capture_jpeg(&jpeg, &len) < 0) {
        fail("ERROR:CAMERA_FAIL");
        return 0;
    }

    /* Both jobs in parallel: the SDK starts the conversation on its own tasks while this task
     * blocks on the upload. START only from READY (CONTRACTS §5.3). */
    enter(NAV_STATE_ANALYZING);
    bool started = mybot_get_state() == MYBOT_STATE_READY &&
                   mybot_ui_input_emit(MYBOT_KEY_EVENT_CONVERSATION_START) == 0;
    ESP_LOGI(TAG, "event=conversation action=start result=%s", started ? "emitted" : "not_ready");
    uint32_t retry_after_ms = 0;
    int status = nav_link_analyze(jpeg, len, distance_cm, source, t0, &retry_after_ms);
    nav_camera_release(); /* #12 keeps its own copy of the frame for RTC video */
    ESP_LOGI(TAG, "event=analyze status=%d trigger_to_analyze_ms=%lu", status,
             (unsigned long)(now_ms() - t0));
    if (status != 200) {
        if (status > 0)
            snprintf(event, sizeof event, "ERROR:HTTP_%d", status);
        fail(status > 0 ? event : "ERROR:UPLOAD_FAIL");
        return status == 429 ? retry_after_ms : 0;
    }
    if (!started) {
        fail("ERROR:CONVERSATION_FAIL");
        return 0;
    }
    while (mybot_get_state() != MYBOT_STATE_IN_CONVERSATION) {
        if (now_ms() - t0 >= CONVERSATION_START_MS) {
            fail("ERROR:CONVERSATION_FAIL");
            return 0;
        }
        vTaskDelay(pdMS_TO_TICKS(STEP_MS));
    }
    ESP_LOGI(TAG, "event=conversation state=in_conversation trigger_to_conversation_ms=%lu",
             (unsigned long)(now_ms() - t0));

    enter(NAV_STATE_SPEAKING);
    /* ponytail: hold until the SDK ends the conversation or the 30 s cap. #14 adds the
     * SPEAKING -> LISTENING_QA -> ANSWERING window from the LCD indicators. */
    uint32_t speaking_at = now_ms();
    while (mybot_get_state() == MYBOT_STATE_IN_CONVERSATION &&
           now_ms() - speaking_at < CONVERSATION_CAP_MS)
        vTaskDelay(pdMS_TO_TICKS(100));
    if (mybot_ui_input_emit(MYBOT_KEY_EVENT_CONVERSATION_STOP) == 0)
        ESP_LOGI(TAG, "event=conversation action=stop reason=cap");
    enter(NAV_STATE_IDLE);
    return 0;
}

static void task(void *arg) {
    (void)arg;
    trig_engine_t engine;
    const trig_config_t cfg = TRIG_CONFIG_DEFAULT;
    trig_init(&engine, &cfg);
    uint32_t blocked_until = 0; /* backend cooldown from a 429 */
    bool blocked = false;
    TickType_t wake = xTaskGetTickCount();
    enter(NAV_STATE_IDLE);

    for (;;) {
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(STEP_MS));
        tier1_reading_t r = tier1_latest();
        uint32_t now = now_ms();
        trig_result_t t = trig_step(&engine, now, r.distance_cm, mybot_ui_input_button_down());
        if (t == TRIG_NONE)
            continue;
        if (blocked && (int32_t)(now - blocked_until) >= 0)
            blocked = false;
        if (t == TRIG_COOLDOWN_REJECTED || blocked) {
            beep_play(beep_global(), BEEP_TONE_TICK);
            nav_link_post_event("COOLDOWN_REJECTED");
            continue;
        }
        uint32_t retry_after_ms = run(t, r.distance_cm);
        if (retry_after_ms) {
            blocked = true;
            blocked_until = now_ms() + retry_after_ms;
        }
        wake = xTaskGetTickCount(); /* run() blocked for seconds; do not burst catch-up steps */
    }
}

int nav_tier2_start(void) {
    static bool started;
    if (started)
        return 0;
    /* PSRAM stack: HTTP/TLS and SDK state reads only, no flash writes. */
    if (xTaskCreateWithCaps(task, "nav_tier2", STACK, NULL, PRIORITY, NULL, MALLOC_CAP_SPIRAM) !=
        pdPASS)
        return -1;
    started = true;
    return 0;
}
