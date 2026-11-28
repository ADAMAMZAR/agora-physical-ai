# CONTRACTS.md §4 Test Fixtures

Example JSON payloads for every REST response and SSE event defined in `CONTRACTS.md` §4 (used for contract tests and frontend mock SSE replay).

## REST API Responses

| File | Endpoint | Status | Contract |
|---|---|---|---|
| `sessions_start_200.json` | `POST /api/v1/sessions/start` | `200` | §4.1 |
| `error_invalid_device_key_401.json` | `POST /api/v1/sessions/start` | `401` | §4, §4.1 |
| `vision_analyze_200_hazard.json` | `POST /api/v1/vision/analyze` | `200` | §4.2 |
| `vision_analyze_200_safe.json` | `POST /api/v1/vision/analyze` | `200` | §4.2 |
| `error_invalid_session_401.json` | `POST /api/v1/vision/analyze` | `401` | §4, §4.2 |
| `error_frame_too_large_413.json` | `POST /api/v1/vision/analyze` | `413` | §4, §4.2 |
| `error_cooldown_active_429.json` | `POST /api/v1/vision/analyze` | `429` | §4, §4.2 |
| `vision_analyze_504_timeout.json` | `POST /api/v1/vision/analyze` | `504` | §4, §4.2 |
| `healthz_200_ok.json` | `GET /api/v1/healthz` / `/healthz` | `200` | §4.6 |
| `healthz_200_vision_error.json` | `GET /api/v1/healthz` / `/healthz` | `200` | §4.6 |

Note: `POST /api/v1/telemetry` (§4.3) returns HTTP `204 No Content` with an empty body.

## SSE Events (`GET /api/v1/demo/stream`, §4.5)

| File | SSE `event` | Description |
|---|---|---|
| `sse_snapshot.json` | `snapshot` | Initial stream state on connect |
| `sse_telemetry.json` | `telemetry` | Periodic 4 Hz sensor/device update |
| `sse_event.json` | `event` | One-shot device event |
| `sse_capture.json` | `capture` | New Tier 2 camera analysis result |
| `sse_transcript_assistant.json` | `transcript` | Spoken summary / assistant turn |
| `sse_transcript_user.json` | `transcript` | Follow-up user utterance |
| `sse_device_offline.json` | `device` | Device offline transition after 3 s telemetry silence |
