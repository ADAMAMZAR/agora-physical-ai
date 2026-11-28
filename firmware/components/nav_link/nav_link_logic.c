/* SPDX-License-Identifier: Apache-2.0 */
#include "nav_link_logic.h"

#include <stdio.h>
#include <string.h>

const char *nav_state_name(nav_state_t s) {
    static const char *const names[] = {"IDLE",     "CAPTURING",    "ANALYZING",
                                        "SPEAKING", "LISTENING_QA", "ANSWERING"};
    return (unsigned)s < sizeof names / sizeof names[0] ? names[s] : "IDLE";
}

const char *nav_agent_name(nav_agent_t a) {
    static const char *const names[] = {"none", "listening", "thinking", "speaking"};
    return (unsigned)a < sizeof names / sizeof names[0] ? names[a] : "none";
}

uint32_t nav_backoff_next_ms(uint32_t prev_ms) {
    if (prev_ms == 0) return 1000;
    return prev_ms >= 15000 ? 30000 : prev_ms * 2;
}

/* Points just past `"key":` with whitespace skipped, or NULL. Key text used as a value is skipped. */
static const char *json_value(const char *json, const char *key) {
    size_t klen = strlen(key);
    for (const char *p = json; (p = strchr(p, '"')) != NULL; ++p) {
        if (strncmp(p + 1, key, klen) || p[1 + klen] != '"') continue;
        const char *v = p + 2 + klen;
        while (*v == ' ' || *v == '\t' || *v == '\n' || *v == '\r') ++v;
        if (*v != ':') continue;
        ++v;
        while (*v == ' ' || *v == '\t' || *v == '\n' || *v == '\r') ++v;
        return v;
    }
    return NULL;
}

int nav_json_get_string(const char *json, const char *key, char *out, size_t cap) {
    if (!json || !key || !out || cap == 0) return -1;
    out[0] = '\0';
    const char *v = json_value(json, key);
    if (!v || *v != '"') return -1;
    size_t n = 0;
    for (++v; *v && *v != '"'; ++v) {
        if (*v == '\\') {
            ++v;
            if (*v != '"' && *v != '\\' && *v != '/') return -1; /* tokens never need \uXXXX */
        }
        if (n + 1 >= cap) {
            out[0] = '\0';
            return -1;
        }
        out[n++] = *v;
    }
    if (*v != '"') {
        out[0] = '\0';
        return -1;
    }
    out[n] = '\0';
    return (int)n;
}

int nav_json_get_uint(const char *json, const char *key, uint32_t *out) {
    const char *v = json && key ? json_value(json, key) : NULL;
    if (!v || *v < '0' || *v > '9') return -1;
    uint64_t n = 0;
    for (; *v >= '0' && *v <= '9'; ++v)
        if ((n = n * 10 + (uint64_t)(*v - '0')) > UINT32_MAX) return -1;
    *out = (uint32_t)n;
    return 0;
}

bool nav_event_name_ok(const char *name) {
    if (!name || !*name) return false;
    size_t n = 0;
    for (const char *c = name; *c; ++c, ++n) {
        bool ok = (*c >= 'A' && *c <= 'Z') || (*c >= 'a' && *c <= 'z') || (*c >= '0' && *c <= '9') ||
                  *c == '_' || *c == ':' || *c == '.' || *c == '-';
        if (!ok || n >= NAV_EVENT_MAX - 1) return false;
    }
    return true;
}

static int fits(int n, size_t cap) { return n < 0 || (size_t)n >= cap ? -1 : n; }

int nav_build_telemetry_json(const nav_telemetry_t *t, char *out, size_t cap) {
    char event[NAV_EVENT_MAX + 2] = "null";
    if (t->event && nav_event_name_ok(t->event)) snprintf(event, sizeof event, "\"%s\"", t->event);
    return fits(snprintf(out, cap,
                         "{\"session_id\":\"%s\",\"ts_ms\":%lu,\"distance_cm\":%ld,\"zone\":\"%s\","
                         "\"state\":\"%s\",\"agent\":\"%s\",\"event\":%s,\"rssi\":%d}",
                         t->session_id, (unsigned long)t->ts_ms, (long)t->distance_cm, t->zone,
                         nav_state_name(t->state), nav_agent_name(t->agent), event, t->rssi),
                cap);
}

int nav_build_session_request_json(const char *device_id, const char *fw, char *out, size_t cap) {
    return fits(snprintf(out, cap, "{\"device_id\":\"%s\",\"firmware_version\":\"%s\"}", device_id, fw),
                cap);
}

#define FIELD(name) "--%s\r\nContent-Disposition: form-data; name=\"" name "\"\r\n\r\n"
int nav_build_multipart_head(const char *boundary, const char *session_id, int32_t distance_cm,
                             const char *trigger, uint32_t captured_at_ms, char *out, size_t cap) {
    return fits(snprintf(out, cap,
                         FIELD("session_id") "%s\r\n" FIELD("distance_cm") "%ld\r\n" FIELD("trigger")
                             "%s\r\n" FIELD("captured_at_ms") "%lu\r\n"
                             "--%s\r\nContent-Disposition: form-data; name=\"frame\"; "
                             "filename=\"frame.jpg\"\r\nContent-Type: image/jpeg\r\n\r\n",
                         boundary, session_id, boundary, (long)distance_cm, boundary, trigger,
                         boundary, (unsigned long)captured_at_ms, boundary),
                cap);
}
#undef FIELD

int nav_build_multipart_tail(const char *boundary, char *out, size_t cap) {
    return fits(snprintf(out, cap, "\r\n--%s--\r\n", boundary), cap);
}

bool nav_event_push(nav_event_ring_t *r, const char *name) {
    if (!nav_event_name_ok(name)) return false;
    if (r->count == NAV_EVENT_SLOTS) { /* drop oldest */
        r->head = (uint8_t)((r->head + 1) % NAV_EVENT_SLOTS);
        r->count--;
    }
    snprintf(r->name[(r->head + r->count) % NAV_EVENT_SLOTS], NAV_EVENT_MAX, "%s", name);
    r->count++;
    return true;
}

bool nav_event_pop(nav_event_ring_t *r, char *out) {
    if (!r->count) return false;
    memcpy(out, r->name[r->head], NAV_EVENT_MAX);
    r->head = (uint8_t)((r->head + 1) % NAV_EVENT_SLOTS);
    r->count--;
    return true;
}
