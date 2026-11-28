/* SPDX-License-Identifier: Apache-2.0 */
/*
 * Backend link (CONTRACTS.md §4.1, §4.3): keeps a session with our FastAPI backend
 * and posts 4 Hz telemetry. Low priority, fire-and-forget: failures are dropped,
 * never queued, and never touch Tier 1. Disabled when CONFIG_NAV_BACKEND_URL is empty.
 */
#ifndef NAV_LINK_H_
#define NAV_LINK_H_

#include "nav_link_logic.h"

#include <stdbool.h>
#include <stddef.h>

/* Start once the network is usable. Idempotent; strings are copied. */
int nav_link_start(const char *device_id, const char *firmware_version);

void nav_link_set_state(nav_state_t state);
void nav_link_set_agent(nav_agent_t agent);
/* Queue a one-shot telemetry event (CONTRACTS §4.3 `event`). Safe from any task. */
void nav_link_post_event(const char *name);

/* Copy the current session for /vision/analyze (#13). false if no session yet. */
bool nav_link_session(char *session_id, size_t id_cap, char *token, size_t token_cap);
/* Force a new session (e.g. /vision/analyze returned 401). */
void nav_link_invalidate_session(void);

/* POST /api/v1/vision/analyze (CONTRACTS §4.2), blocking, 6 s timeout. Returns the HTTP status,
 * or -1 if there is no session or the request failed. A 401 drops the session. On 429,
 * *retry_after_ms gets the backend's value (0 otherwise). Never retries. */
int nav_link_analyze(const uint8_t *jpeg, size_t len, int32_t distance_cm, const char *trigger,
                     uint32_t captured_at_ms, uint32_t *retry_after_ms);

#endif /* NAV_LINK_H_ */
