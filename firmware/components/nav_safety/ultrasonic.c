/* SPDX-License-Identifier: Apache-2.0 */
#include "ultrasonic.h"
#include "ultrasonic_filter.h"

#include "driver/gpio.h"
#include "driver/mcpwm_cap.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define TAG "ultrasonic"

static mcpwm_cap_timer_handle_t s_timer;
static uint32_t s_ticks_per_us;
static TaskHandle_t s_waiter;

static bool IRAM_ATTR on_capture(mcpwm_cap_channel_handle_t chan, const mcpwm_capture_event_data_t *e,
                                 void *arg) {
    (void)chan;
    (void)arg;
    static uint32_t rise;
    BaseType_t woken = pdFALSE;
    if (e->cap_edge == MCPWM_CAP_EDGE_POS) {
        rise = e->cap_value;
    } else if (s_waiter) {
        /* Width computed here so a late task still gets the right value; wrap-safe. */
        xTaskNotifyFromISR(s_waiter, e->cap_value - rise, eSetValueWithOverwrite, &woken);
    }
    return woken == pdTRUE;
}

int ultrasonic_init(void) {
    if (s_timer)
        return 0;
    const gpio_config_t trig = {
        .mode = GPIO_MODE_OUTPUT,
        .pin_bit_mask = 1ULL << CONFIG_NAV_US_TRIG_GPIO,
    };
    mcpwm_capture_timer_config_t timer_cfg = {
        .clk_src = MCPWM_CAPTURE_CLK_SRC_DEFAULT,
        .group_id = 0,
    };
    mcpwm_capture_channel_config_t chan_cfg = {
        .gpio_num = CONFIG_NAV_US_ECHO_GPIO,
        .prescale = 1,
        .flags.pos_edge = true,
        .flags.neg_edge = true,
    };
    mcpwm_capture_event_callbacks_t cbs = {.on_cap = on_capture};
    mcpwm_cap_timer_handle_t timer = NULL;
    mcpwm_cap_channel_handle_t chan = NULL;
    uint32_t resolution = 0;

    if (gpio_config(&trig) != ESP_OK || gpio_set_level(CONFIG_NAV_US_TRIG_GPIO, 0) != ESP_OK ||
        mcpwm_new_capture_timer(&timer_cfg, &timer) != ESP_OK ||
        mcpwm_capture_timer_get_resolution(timer, &resolution) != ESP_OK || resolution < 1000000 ||
        mcpwm_new_capture_channel(timer, &chan_cfg, &chan) != ESP_OK ||
        /* Pull-down: a disconnected ECHO reads "no echo" instead of floating edges. */
        gpio_set_pull_mode(CONFIG_NAV_US_ECHO_GPIO, GPIO_PULLDOWN_ONLY) != ESP_OK ||
        mcpwm_capture_channel_register_event_callbacks(chan, &cbs, NULL) != ESP_OK ||
        mcpwm_capture_channel_enable(chan) != ESP_OK ||
        mcpwm_capture_timer_enable(timer) != ESP_OK || mcpwm_capture_timer_start(timer) != ESP_OK) {
        ESP_LOGE(TAG, "event=init result=error trig=%d echo=%d", CONFIG_NAV_US_TRIG_GPIO,
                 CONFIG_NAV_US_ECHO_GPIO);
        return -1; /* ponytail: no teardown of partial init; boot-time, one shot, Tier 1 reports -1 */
    }
    s_ticks_per_us = resolution / 1000000;
    s_timer = timer;
    ESP_LOGI(TAG, "event=init result=ok trig=%d echo=%d res_hz=%lu", CONFIG_NAV_US_TRIG_GPIO,
             CONFIG_NAV_US_ECHO_GPIO, (unsigned long)resolution);
    return 0;
}

int32_t ultrasonic_measure_cm(void) {
    if (!s_timer)
        return -1;
    s_waiter = xTaskGetCurrentTaskHandle();
    (void)xTaskNotifyStateClear(NULL); /* drop a stale edge from the previous ping */
    gpio_set_level(CONFIG_NAV_US_TRIG_GPIO, 1);
    esp_rom_delay_us(10);
    gpio_set_level(CONFIG_NAV_US_TRIG_GPIO, 0);

    uint32_t ticks = 0;
    /* ECHO rises ~0.5 ms after TRIG and lasts <= timeout; +5 ms margin. */
    TickType_t wait = pdMS_TO_TICKS(US_ECHO_TIMEOUT_US / 1000 + 5);
    if (wait == 0)
        wait = 1;
    BaseType_t got = xTaskNotifyWait(0, UINT32_MAX, &ticks, wait);
    s_waiter = NULL;
    return got == pdTRUE ? us_echo_to_cm(ticks / s_ticks_per_us, US_ECHO_TIMEOUT_US) : -1;
}
