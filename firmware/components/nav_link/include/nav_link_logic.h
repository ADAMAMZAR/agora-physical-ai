/* SPDX-License-Identifier: Apache-2.0 */
/* Backend client pure helpers (CONTRACTS.md §4.1, §4.3). No IDF calls. */
#ifndef NAV_LINK_LOGIC_H_
#define NAV_LINK_LOGIC_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Device state machine, CONTRACTS §5.3 (owned by the Tier 2 orchestrator, #13). */
typedef enum {
    NAV_STATE_IDLE = 0,
    NAV_STATE_CAPTURING,
    NAV_STATE_ANALYZING,
    NAV_STATE_SPEAKING,
    NAV_STATE_LISTENING_QA,
    NAV_STATE_ANSWERING,
} nav_state_t;

typedef enum { NAV_AGENT_NONE = 0, NAV_AGENT_LISTENING, NAV_AGENT_THINKING, NAV_AGENT_SPEAKING } nav_agent_t;

const char *nav_state_name(nav_state_t s);
const char *nav_agent_name(nav_agent_t a);

/* Session retry: 0 -> 1 s -> 2 -> 4 -> 8 -> 16 -> 30 -> 30 ... (ms). */
uint32_t nav_backoff_next_ms(uint32_t prev_ms);

/* Extract a JSON string value for a top-level-or-nested "key". Handles \" and \\ escapes.
 * Returns length, or -1 if missing / not a string / does not fit (out stays NUL-terminated). */
int nav_json_get_string(const char *json, const char *key, char *out, size_t cap);
/* Non-negative integer for "key". 0 on success, -1 if missing / not a number / > UINT32_MAX. */
int nav_json_get_uint(const char *json, const char *key, uint32_t *out);

/* Event names are fixed identifiers; anything outside [A-Za-z0-9_:.-] or > 47 chars is rejected. */
bool nav_event_name_ok(const char *name);

typedef struct {
    const char *session_id;
    uint32_t ts_ms;
    int32_t distance_cm;
    const char *zone;
    nav_state_t state;
    nav_agent_t agent;
    const char *event; /* NULL -> JSON null */
    int rssi;
} nav_telemetry_t;

/* Returns bytes written (excluding NUL), or -1 if it does not fit. */
int nav_build_telemetry_json(const nav_telemetry_t *t, char *out, size_t cap);
int nav_build_session_request_json(const char *device_id, const char *fw, char *out, size_t cap);

/* One-shot event slots between telemetry ticks. Full -> oldest dropped (never blocks). */
#define NAV_EVENT_SLOTS 4
#define NAV_EVENT_MAX 48
typedef struct {
    char name[NAV_EVENT_SLOTS][NAV_EVENT_MAX];
    uint8_t head, count;
} nav_event_ring_t;

bool nav_event_push(nav_event_ring_t *r, const char *name); /* false if name invalid */
bool nav_event_pop(nav_event_ring_t *r, char *out);          /* out: NAV_EVENT_MAX bytes */

/* multipart/form-data for /vision/analyze (CONTRACTS §4.2): head, JPEG bytes, tail. */
int nav_build_multipart_head(const char *boundary, const char *session_id, int32_t distance_cm,
                             const char *trigger, uint32_t captured_at_ms, char *out, size_t cap);
int nav_build_multipart_tail(const char *boundary, char *out, size_t cap);

#endif /* NAV_LINK_LOGIC_H_ */
