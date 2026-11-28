/* SPDX-License-Identifier: Apache-2.0 */
#include "nav_link.h"

#include "tier1.h"

#include "esp_crt_bundle.h"
#include "esp_event.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include <stdio.h>
#include <string.h>

#define TAG "nav_link"
#define TELEMETRY_MS 250
#define TELEMETRY_TIMEOUT_MS 500
#define SESSION_TIMEOUT_MS 5000
#define ANALYZE_TIMEOUT_MS 6000
#define STACK (8 * 1024) /* TLS handshake */
#define PRIORITY 2       /* below audio, SDK and Tier 1 */
#define ID_MAX 64
#define TOKEN_MAX 512
#define URL_MAX 256

static char s_device_id[ID_MAX], s_fw[32];
static char s_session_id[ID_MAX], s_token[TOKEN_MAX];
static bool s_have_session;
static SemaphoreHandle_t s_lock; /* guards session strings and event ring */
static nav_event_ring_t s_events;
static nav_state_t s_state;
static nav_agent_t s_agent;
static bool s_started, s_reconnect;

void nav_link_set_state(nav_state_t state) { __atomic_store_n(&s_state, state, __ATOMIC_RELEASE); }
void nav_link_set_agent(nav_agent_t agent) { __atomic_store_n(&s_agent, agent, __ATOMIC_RELEASE); }

void nav_link_post_event(const char *name) {
    if (!s_lock)
        return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool ok = nav_event_push(&s_events, name);
    xSemaphoreGive(s_lock);
    if (!ok)
        ESP_LOGW(TAG, "event=post_event result=rejected");
}

bool nav_link_session(char *id, size_t id_cap, char *token, size_t token_cap) {
    if (!s_lock)
        return false;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool ok = s_have_session && strlen(s_session_id) < id_cap && strlen(s_token) < token_cap;
    if (ok) {
        strcpy(id, s_session_id);
        strcpy(token, s_token);
    }
    xSemaphoreGive(s_lock);
    return ok;
}

static void drop_session(void) {
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_have_session = false;
    s_token[0] = s_session_id[0] = '\0';
    xSemaphoreGive(s_lock);
}

void nav_link_invalidate_session(void) {
    if (s_lock)
        drop_session();
}

static void on_got_ip(void *arg, esp_event_base_t base, int32_t id, void *data) {
    (void)arg, (void)base, (void)id, (void)data;
    __atomic_store_n(&s_reconnect, true, __ATOMIC_RELEASE); /* new link: new session */
}

/* POST json; returns HTTP status or -1. Reads up to resp_cap-1 body bytes if resp given.
 * A new TLS handshake can take > 500 ms, so connect gets SESSION_TIMEOUT_MS and only the
 * request/response I/O on the kept-alive connection uses io_timeout_ms. */
static int post(esp_http_client_handle_t c, int io_timeout_ms, const char *body, char *resp,
                size_t resp_cap) {
    esp_http_client_set_timeout_ms(c, SESSION_TIMEOUT_MS);
    esp_err_t err = esp_http_client_open(c, (int)strlen(body));
    esp_http_client_set_timeout_ms(c, io_timeout_ms);
    if (err != ESP_OK)
        return -1;
    int status = -1;
    if (esp_http_client_write(c, body, (int)strlen(body)) == (int)strlen(body) &&
        esp_http_client_fetch_headers(c) >= 0) {
        status = esp_http_client_get_status_code(c);
        size_t n = 0;
        int r;
        char sink[64];
        while ((r = esp_http_client_read(c, resp && n + 1 < resp_cap ? resp + n : sink,
                                         resp && n + 1 < resp_cap ? (int)(resp_cap - 1 - n)
                                                                  : (int)sizeof sink)) > 0)
            if (resp && n + 1 < resp_cap)
                n += (size_t)r;
        if (resp)
            resp[n] = '\0';
    }
    if (status < 0)
        esp_http_client_close(c); /* broken connection: reopen next time */
    return status;
}

static esp_http_client_handle_t client(const char *path, int timeout_ms) {
    char url[URL_MAX];
    snprintf(url, sizeof url, "%s%s", CONFIG_NAV_BACKEND_URL, path);
    const esp_http_client_config_t cfg = {
        .url = url,
        .method = HTTP_METHOD_POST,
        .timeout_ms = timeout_ms,
        .keep_alive_enable = true,
        .crt_bundle_attach = esp_crt_bundle_attach,
    };
    esp_http_client_handle_t c = esp_http_client_init(&cfg);
    if (c)
        esp_http_client_set_header(c, "Content-Type", "application/json");
    return c;
}

static bool start_session(void) {
    esp_http_client_handle_t c = client("/api/v1/sessions/start", SESSION_TIMEOUT_MS);
    if (!c)
        return false;
    esp_http_client_set_header(c, "X-Device-Key", CONFIG_NAV_DEVICE_KEY);
    char body[160], resp[1024], id[ID_MAX], token[TOKEN_MAX];
    bool ok = nav_build_session_request_json(s_device_id, s_fw, body, sizeof body) > 0 &&
              post(c, SESSION_TIMEOUT_MS, body, resp, sizeof resp) == 200 &&
              nav_json_get_string(resp, "session_id", id, sizeof id) > 0 &&
              nav_json_get_string(resp, "session_token", token, sizeof token) > 0;
    esp_http_client_cleanup(c);
    if (ok) {
        xSemaphoreTake(s_lock, portMAX_DELAY);
        strcpy(s_session_id, id);
        strcpy(s_token, token);
        s_have_session = true;
        xSemaphoreGive(s_lock);
        ESP_LOGI(TAG, "event=session result=ok session=%s", id);
    }
    return ok;
}

int nav_link_analyze(const uint8_t *jpeg, size_t len, int32_t distance_cm, const char *trigger,
                     uint32_t captured_at_ms, uint32_t *retry_after_ms) {
    /* ponytail: fixed boundary; a JPEG containing this exact line is vanishingly unlikely. */
    static const char boundary[] = "navframe-7d1c3a9e5b20f4";
    char id[ID_MAX], token[TOKEN_MAX], auth[TOKEN_MAX + 8], head[512], tail[48], resp[1024];
    if (retry_after_ms)
        *retry_after_ms = 0;
    if (!jpeg || !len || !nav_link_session(id, sizeof id, token, sizeof token))
        return -1;
    int head_len = nav_build_multipart_head(boundary, id, distance_cm, trigger, captured_at_ms,
                                            head, sizeof head);
    int tail_len = nav_build_multipart_tail(boundary, tail, sizeof tail);
    esp_http_client_handle_t c = client("/api/v1/vision/analyze", ANALYZE_TIMEOUT_MS);
    if (head_len < 0 || tail_len < 0 || !c) {
        if (c)
            esp_http_client_cleanup(c);
        return -1;
    }
    char content_type[64];
    snprintf(content_type, sizeof content_type, "multipart/form-data; boundary=%s", boundary);
    snprintf(auth, sizeof auth, "Bearer %s", token);
    esp_http_client_set_header(c, "Content-Type", content_type);
    esp_http_client_set_header(c, "Authorization", auth);

    int status = -1;
    if (esp_http_client_open(c, head_len + (int)len + tail_len) == ESP_OK &&
        esp_http_client_write(c, head, head_len) == head_len &&
        esp_http_client_write(c, (const char *)jpeg, (int)len) == (int)len &&
        esp_http_client_write(c, tail, tail_len) == tail_len &&
        esp_http_client_fetch_headers(c) >= 0) {
        status = esp_http_client_get_status_code(c);
        int n = esp_http_client_read_response(c, resp, sizeof resp - 1);
        resp[n > 0 ? n : 0] = '\0';
    }
    esp_http_client_cleanup(c);

    if (status == 200) {
        char hazard[32] = "", capture[48] = "";
        (void)nav_json_get_string(resp, "hazard_type", hazard, sizeof hazard);
        (void)nav_json_get_string(resp, "capture_id", capture, sizeof capture);
        ESP_LOGI(TAG, "event=analyze status=200 capture=%s hazard=%s", capture, hazard);
    } else {
        if (status == 401)
            drop_session(); /* next telemetry tick starts a new one; this capture is not retried */
        if (status == 429 && retry_after_ms)
            (void)nav_json_get_uint(resp, "retry_after_ms", retry_after_ms);
        ESP_LOGW(TAG, "event=analyze status=%d", status);
    }
    return status;
}

static void task(void *arg) {
    (void)arg;
    esp_http_client_handle_t telemetry = client("/api/v1/telemetry", TELEMETRY_TIMEOUT_MS);
    char auth[TOKEN_MAX + 8], applied_token[TOKEN_MAX] = "", body[384], event[NAV_EVENT_MAX];
    uint32_t backoff = 0;
    int64_t retry_at = 0;
    TickType_t wake = xTaskGetTickCount();

    for (;;) {
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(TELEMETRY_MS));
        if (__atomic_exchange_n(&s_reconnect, false, __ATOMIC_ACQ_REL)) {
            drop_session();
            retry_at = 0;
            backoff = 0;
        }
        char id[ID_MAX], token[TOKEN_MAX];
        if (!nav_link_session(id, sizeof id, token, sizeof token)) {
            int64_t now = esp_timer_get_time();
            if (now < retry_at)
                continue;
            if (start_session()) {
                backoff = 0;
            } else {
                backoff = nav_backoff_next_ms(backoff);
                retry_at = now + (int64_t)backoff * 1000;
                ESP_LOGW(TAG, "event=session result=error retry_ms=%lu", (unsigned long)backoff);
            }
            continue;
        }
        if (!telemetry)
            continue;
        if (strcmp(token, applied_token)) {
            snprintf(auth, sizeof auth, "Bearer %s", token);
            esp_http_client_set_header(telemetry, "Authorization", auth);
            strcpy(applied_token, token);
        }

        xSemaphoreTake(s_lock, portMAX_DELAY);
        bool has_event = nav_event_pop(&s_events, event);
        xSemaphoreGive(s_lock);
        wifi_ap_record_t ap;
        tier1_reading_t r = tier1_latest();
        const nav_telemetry_t t = {
            .session_id = id,
            .ts_ms = (uint32_t)(esp_timer_get_time() / 1000),
            .distance_cm = r.distance_cm,
            .zone = nav_zone_name(r.zone),
            .state = __atomic_load_n(&s_state, __ATOMIC_ACQUIRE),
            .agent = __atomic_load_n(&s_agent, __ATOMIC_ACQUIRE),
            .event = has_event ? event : NULL,
            .rssi = esp_wifi_sta_get_ap_info(&ap) == ESP_OK ? ap.rssi : 0,
        };
        if (nav_build_telemetry_json(&t, body, sizeof body) < 0)
            continue;
        /* dropped on failure, never retried */
        int status = post(telemetry, TELEMETRY_TIMEOUT_MS, body, NULL, 0);
        if (status == 401) {
            ESP_LOGW(TAG, "event=telemetry status=401 action=new_session");
            drop_session();
            retry_at = 0;
        }
    }
}

int nav_link_start(const char *device_id, const char *firmware_version) {
    if (s_started)
        return 0;
    if (!CONFIG_NAV_BACKEND_URL[0]) {
        ESP_LOGW(TAG, "event=start result=disabled reason=no_backend_url");
        return 0;
    }
    snprintf(s_device_id, sizeof s_device_id, "%s", device_id);
    snprintf(s_fw, sizeof s_fw, "%s", firmware_version);
    s_lock = xSemaphoreCreateMutex();
    if (!s_lock)
        return -1;
    (void)esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_got_ip, NULL);
    /* PSRAM stack: HTTP/TLS only, no flash writes (AGENTS.md rule for service tasks). */
    if (xTaskCreateWithCaps(task, "nav_link", STACK, NULL, PRIORITY, NULL, MALLOC_CAP_SPIRAM) !=
        pdPASS) {
        ESP_LOGE(TAG, "event=start result=error reason=task");
        return -1;
    }
    s_started = true;
    ESP_LOGI(TAG, "event=start result=ok backend=%s", CONFIG_NAV_BACKEND_URL);
    return 0;
}
