/* SPDX-License-Identifier: Apache-2.0 */
#include "nav_link_logic.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition)                                                                           \
    do {                                                                                           \
        if (!(condition)) {                                                                        \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);                   \
            exit(1);                                                                               \
        }                                                                                          \
    } while (0)

static void backoff(void) {
    const uint32_t want[] = {1000, 2000, 4000, 8000, 16000, 30000, 30000};
    uint32_t b = 0;
    for (size_t i = 0; i < sizeof want / sizeof want[0]; ++i) {
        b = nav_backoff_next_ms(b);
        CHECK(b == want[i]);
    }
}

static void json(void) {
    char out[32];
    const char *resp = "{\"session_id\": \"s-1\",\n \"session_token\":\"a\\\"b\\\\c\",\"x\":3}";
    CHECK(nav_json_get_string(resp, "session_id", out, sizeof out) == 3 && !strcmp(out, "s-1"));
    CHECK(nav_json_get_string(resp, "session_token", out, sizeof out) == 5 &&
          !strcmp(out, "a\"b\\c"));
    CHECK(nav_json_get_string(resp, "x", out, sizeof out) == -1);       /* not a string */
    CHECK(nav_json_get_string(resp, "missing", out, sizeof out) == -1);
    CHECK(nav_json_get_string(resp, "session", out, sizeof out) == -1); /* prefix only */
    /* key text appearing as a value is skipped */
    CHECK(nav_json_get_string("{\"a\":\"session_id\",\"session_id\":\"ok\"}", "session_id", out,
                              sizeof out) == 2 &&
          !strcmp(out, "ok"));
    char tiny[3];
    CHECK(nav_json_get_string(resp, "session_id", tiny, sizeof tiny) == -1 && tiny[0] == '\0');
    CHECK(nav_json_get_string("{\"k\":\"open", "k", out, sizeof out) == -1 && out[0] == '\0');
    CHECK(nav_json_get_string("{\"k\":\"\\u0041\"}", "k", out, sizeof out) == -1);
}

static void events(void) {
    CHECK(nav_event_name_ok("CAPTURE_TRIGGERED:dwell"));
    CHECK(!nav_event_name_ok(""));
    CHECK(!nav_event_name_ok("bad\"quote"));
    CHECK(!nav_event_name_ok("has space"));
    char long_name[NAV_EVENT_MAX + 1];
    memset(long_name, 'a', NAV_EVENT_MAX);
    long_name[NAV_EVENT_MAX] = '\0';
    CHECK(!nav_event_name_ok(long_name));
    long_name[NAV_EVENT_MAX - 1] = '\0'; /* 47 chars */
    CHECK(nav_event_name_ok(long_name));

    nav_event_ring_t r = {0};
    char out[NAV_EVENT_MAX];
    CHECK(!nav_event_pop(&r, out));
    CHECK(!nav_event_push(&r, "no good"));
    const char *names[] = {"e0", "e1", "e2", "e3", "e4", "e5"};
    for (int i = 0; i < 6; ++i)
        CHECK(nav_event_push(&r, names[i]));
    for (int i = 2; i < 6; ++i) /* oldest two dropped */
        CHECK(nav_event_pop(&r, out) && !strcmp(out, names[i]));
    CHECK(!nav_event_pop(&r, out));
}

static void telemetry(void) {
    char out[384];
    nav_telemetry_t t = {.session_id = "s-1",
                         .ts_ms = 1234,
                         .distance_cm = 87,
                         .zone = "hazard",
                         .state = NAV_STATE_LISTENING_QA,
                         .agent = NAV_AGENT_SPEAKING,
                         .event = NULL,
                         .rssi = -61};
    const char *want = "{\"session_id\":\"s-1\",\"ts_ms\":1234,\"distance_cm\":87,\"zone\":\"hazard\","
                       "\"state\":\"LISTENING_QA\",\"agent\":\"speaking\",\"event\":null,\"rssi\":-61}";
    CHECK(nav_build_telemetry_json(&t, out, sizeof out) == (int)strlen(want) && !strcmp(out, want));
    t.event = "CAPTURE_TRIGGERED:dwell";
    CHECK(nav_build_telemetry_json(&t, out, sizeof out) > 0 &&
          strstr(out, "\"event\":\"CAPTURE_TRIGGERED:dwell\""));
    t.event = "in\"ject";
    CHECK(nav_build_telemetry_json(&t, out, sizeof out) > 0 && strstr(out, "\"event\":null"));
    t.state = (nav_state_t)99;
    t.agent = (nav_agent_t)99;
    CHECK(nav_build_telemetry_json(&t, out, sizeof out) > 0 && strstr(out, "\"state\":\"IDLE\"") &&
          strstr(out, "\"agent\":\"none\""));
    CHECK(nav_build_telemetry_json(&t, out, 20) == -1);

    CHECK(nav_build_session_request_json("ESP32-ab", "1.0", out, sizeof out) > 0 &&
          !strcmp(out, "{\"device_id\":\"ESP32-ab\",\"firmware_version\":\"1.0\"}"));
    CHECK(nav_build_session_request_json("ESP32-ab", "1.0", out, 10) == -1);
}

int main(void) {
    backoff();
    json();
    events();
    telemetry();
    puts("nav_link_logic: all tests passed");
    return 0;
}
