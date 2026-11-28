# CONTRACTS.md — Shared Contracts (v2, hybrid Agent Studio)

**Architecture (v2):**
- The device runs the **Agent Studio device SDK**, paired to our **Agent Studio bot** (`botstation.agora.io/api`). That bot owns voice, the Q&A conversation, and the camera frame sent over RTC video.
- Our **FastAPI backend** owns structured vision analysis, the judge dashboard, and (if spike #4 passes) the bot's custom LLM.
- Sections marked **[SPIKE #4]** are provisional until that spike reports.

Firmware, Backend and Dashboard build against this file. To change it, open a PR labelled
`priority:blocker` and get one approval from each track owner. Every contract change bumps the version.

---

## 0. Hardware reality check (read first)

| Fact | Source | Impact |
|---|---|---|
| CoreBoard V1.2 SoC is **ESP32-S31** (RISC-V), **not ESP32-S3**. | `refs/mybot-esp32s31/docs/esp-mosaico-v1.2.zh-CN.md`; `components/agora_rtc/lib/riscv32` | Build for target `esp32s31` with **ESP-IDF v6.1 preview**. Do not copy S3 sdkconfig or S3 RTSA binaries. |
| `mybot-esp32s31` already vendors the **Agent Studio device SDK** (`components/mybot_stack/mybot_sdk`) and the S31 RTSA library. That library exports `agora_rtc_send_video_data` and `agora_rtm_publish`. | `refs/mybot-esp32s31/components/mybot_stack/` | Use it as the firmware base. JPEG video uplink to the agent is technically possible on S31. |
| The SDK has **no outbound RTM publish API**. It drops inbound RTM messages except `state.listening`, `state.thinking`, `state.speaking`, `message.sal_status` and DeviceCommand v1, and it exposes no RTM callback. | `refs/agent-studio-device-firmware/docs/PORTING.md` "RTM account mapping" | Custom Signaling strings cannot reach the app without patching the SDK. §5 uses only the agent's built-in state messages. |
| A conversation starts only through `MYBOT_KEY_EVENT_CONVERSATION_START` from `MYBOT_STATE_READY`. Each start does HTTPS, then RTM login and subscribe (each waits up to 5 s), then RTC join. | same, "Keys" and "Step 6" | Every Tier 2 trigger pays the conversation start-up latency. Spike #4 measures it. |
| `mybot-esp32s31` removed all camera code (`esp_video`, `esp_cam_sensor`, `esp_new_jpeg`). | `refs/mybot-esp32s31/docs/s31-validation.md:58` | The DVP plus JPEG path must be ported from `refs/agora-esp32-devkit/components/esp_cam_sensor` and `esp_video` (S3 code). **Top firmware risk.** |
| The DVP camera fits the **left header H2 only**. It uses GPIO 0/1 (SCCB = I2C1), 4, 12–19, 33, 34, 48, 53, 55. | [Espressif camera guide](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s31/esp-mosaico/user_guide_camera.html) | While the camera is in use, the left header is fully taken, and USB-Serial/JTAG (GPIO33/34) is lost. Read logs over native USB CDC (as mybot does) or UART0. |
| The camera sensor is an OV3640 (V1.2 module) or SC101IOT (V1.4) and outputs **UYVY, not JPEG**. XCLK comes from an oscillator on the module. | same | JPEG must be encoded in software (`esp_new_jpeg`) after downscaling. |
| The camera module can be flipped to face front or rear, and it can be rotated. | Workshop deck p.8 | Mount it **facing away from the display**, in the user's walking direction. Lock the angle before calibrating #10. |
| The Agora firmware **replaces** the ESP-Mosaico firmware. Vibe Mode, IDEAs and `.irisfw` stop working. | Workshop deck p.20 | We use the custom-firmware path (deck Part 4), not Vibe Coding. To restore: go to mosaico.ai/en/firmware, hold BOOT and press POWER, then use Connect Device and choose Latest Official Firmware. |
| The **Interaction Module** (LEDs, PIR, IR, light sensor, touch pads) is the other expansion module. | Workshop deck p.8 | **Leave it off.** The right header H1 carries the ultrasonic wiring (§1.2). |
| The board has a built-in motion sensor (IMU, `SENSOR_INT` GPIO2). | Workshop deck p.3; Espressif guide | Not used in v1. Later it could confirm that the user has actually stopped for the dwell trigger. |

## 1. Hardware pinout

### 1.1 Pins already in use (do not touch)

| Function | GPIO |
|---|---|
| I2S MCLK / BCLK / WS / DOUT(TX) / DIN(RX) | 54 / 37 / 49 / 52 / 40 |
| Speaker PA enable | 45 |
| I2C0 (codec ES8311 + touch CST9220) SDA / SCL | 56 / 3 |
| VCC_3V3 + 5V_OUT enable (active-low, strapping pin) | 60 |
| Power-off | 57 |
| **AI Button** (active-low) | **7** |
| Display CO5300 QSPI: RST/SCLK/CS/D0/D1/D2/D3/TE | 44/42/50/36/51/35/9/43 |
| Touch INT | 6 |
| Sensor INT / Motor | 2 / 8 |
| NAND | 20–25 |
| NOR flash / PSRAM (unconfirmed, avoid) | 26–28, 30–32 |
| Strapping (avoid) | 36, 37, 60, 61 |
| UART0 RX/TX (keep for logs) | 59 / 58 |
| DVP camera (left header H2) | 0, 1, 4, 12–19, 33, 34, 48, 53, 55 |

### 1.2 Ultrasonic sensor: **right header H1**

| HC-SR04 pin | Board | H1 pin |
|---|---|---|
| `TRIG` | **GPIO10** | 8 |
| `ECHO` | **GPIO11** (through a divider if 5 V, see 1.3) | 6 |
| `VCC` | `5V_OUT` (HC-SR04) **or** `VCC_3V3` (HC-SR04P) | 18 / 19 |
| `GND` | GND | 20 |

- Fallback pair if GPIO10/11 misbehave: `TRIG=GPIO38` (H1 pin 11) and `ECHO=GPIO5` (H1 pin 12).
- None of these pins conflict with the camera, codec, I2S, display, touch or UART0. The Espressif guide does not assign them to anything.
- GPIO10/11 also have touch-sensor capability. Keep the touch peripheral off for these pins.
- `5V_OUT` and `VCC_3V3` on the header are live only after the firmware drives GPIO60 low. The mybot soft-start already does this. **Power the sensor only after board power-up.**
- Pin numbers and the calibration offset live in **one** place: Kconfig `NAV_US_TRIG_GPIO` (10), `NAV_US_ECHO_GPIO` (11), `NAV_US_CAL_OFFSET_CM` (0), in `firmware/components/nav_safety/Kconfig`. Nothing else hard-codes them.

### 1.3 ⚠️ 3.3 V logic warning

The ESP32-S31 GPIOs are **3.3 V logic and not 5 V tolerant**. The Espressif guide does not state the header logic level. Treat it as 3.3 V max.

- **HC-SR04 (5 V part)**: its ECHO output is a **5 V** pulse. Use a voltage divider on ECHO **before** GPIO11.
  `ECHO ──[ 1 kΩ ]──┬── GPIO11`, then `┴── [ 2 kΩ ] ── GND`. This gives 5 V × 2/3 = 3.33 V. You can use 10 k/20 k instead.
  TRIG can be driven directly from GPIO10, because the HC-SR04 accepts 3.3 V as logic high.
- **HC-SR04P (3–5.5 V part)**: power it from `VCC_3V3`. ECHO is then 3.3 V. **No divider is needed.** This is the preferred part.
- Connecting a 5 V ECHO line directly to GPIO11 can permanently damage the pin or the SoC.

## 2. Timing constants (shared, tunable)

These are the defaults. Firmware reads them from `main/safety_config.h`. The backend enforces the same cooldown.

| Name | Value | Meaning |
|---|---|---|
| `US_POLL_PERIOD_MS` | 50 | Ultrasonic poll period (20 Hz) |
| `US_ECHO_TIMEOUT_US` | 25000 | About 4.3 m max range. A timeout counts as "no obstacle". |
| `US_MEDIAN_WINDOW` | 3 | Median filter over the last 3 reads |
| `US_CAL_OFFSET_CM` | 0 | Calibration knob, added to every reading |
| `HAZARD_DIST_CM` | 150 | Tier 1 alert threshold and Tier 2 dwell threshold |
| `BEEP_MIN_INTERVAL_MS` / `BEEP_MAX_INTERVAL_MS` | 80 / 800 | Beep interval, linear between 30 cm (min) and 150 cm (max) |
| `BEEP_CONTINUOUS_CM` | 30 | At or below 30 cm the tone is continuous |
| `BEEP_FREQ_HZ` / `BEEP_LEN_MS` | 2000 / 60 | Tone frequency and length |
| `DWELL_MS` | 1500 | Obstacle must stay below `HAZARD_DIST_CM` this long to fire Tier 2 |
| `DWELL_GRACE_READS` | 2 | Consecutive out-of-range reads tolerated before the dwell timer resets |
| `TIER2_COOLDOWN_MS` | 5000 | Minimum gap between Tier 2 triggers (dwell or button), counted from the trigger |
| `QA_WINDOW_MS` | 10000 | Time the mic stays open after the summary finishes playing |
| `AI_BUTTON_SHORT_MAX_MS` | 1000 | A press shorter than this triggers Tier 2. Long presses (3 s and 10 s) keep the stock Wi-Fi and factory-reset behaviour. |

**Tier 1 invariants (non-negotiable):**
- Tier 1 runs in its own FreeRTOS task. It has the highest application priority and is pinned so it never blocks on Wi-Fi, HTTP, RTC or JPEG work.
- Tier 1 makes **zero** network calls.
- Beeps are **mixed into** the speaker output. They are never muted by AI speech. They play even when Wi-Fi is down.
- Latency from a sensor read to the start of the beep is **< 50 ms**. Firmware must log it.

## 3. Identity and naming

| Item | Owner | Format |
|---|---|---|
| `device_id` | Firmware | `ESP32S31-<24 uppercase hex>`. HMAC-SHA256 of the STA MAC with the fixed key `CONFIG_NAV_DEVICE_ID_KEY`, first 12 bytes, as the SDK's "Device ID generation" rule requires. Stable across reboots and OTA. |
| Agent Studio pairing | Agent Studio | The device shows a pair code. Enter it once in the Agent Studio console to bind the device to our bot. |
| RTC channel, RTC/RTM uid, `agent_uid`, `conversation_id` | Agent Studio | Generated by the server for each conversation. **Never hard-coded.** |
| `session_id` | Backend | `ses_<ULID>`. Our own session, separate from Agent Studio. |
| `capture_id` | Backend | `cap_<ULID>` |

## 4. REST API (our FastAPI, base `/api/v1`)

- All bodies are JSON in UTF-8.
- Errors use one shape: `{"error": {"code": "<SNAKE_CASE>", "message": "<text>"}}`.
- The device sends `X-Device-Key: <DEVICE_SHARED_KEY>` on `sessions/start` only. Every other call uses `Authorization: Bearer <session_token>`.
- **Agora tokens are not issued here.** The Agent Studio device service issues them.

### 4.1 `POST /api/v1/sessions/start`

Request:
```json
{ "device_id": "ESP32S31-0123456789ABCDEF01234567", "firmware_version": "0.1.0" }
```

Response `200`:
```json
{
  "session_id": "ses_01JDX0000000000000000000",
  "session_token": "<opaque bearer>",
  "expires_in": 86400,
  "config": { "tier2_cooldown_ms": 5000, "qa_window_ms": 10000 }
}
```

- The device calls this at boot, after a reconnect, and after any `401`.
- Error: `401 INVALID_DEVICE_KEY`.
- If the backend is unreachable, Tier 1 still works and so does voice through Agent Studio. Only the analysis and the dashboard are lost.

### 4.2 `POST /api/v1/vision/analyze`

Request: `multipart/form-data`, with `Authorization: Bearer <session_token>`.

| Field | Type | Rules |
|---|---|---|
| `session_id` | string | Required |
| `distance_cm` | int | Required. Median distance at capture. `-1` means no echo. |
| `trigger` | string | `dwell` or `button` |
| `captured_at_ms` | int | Device uptime in ms |
| `frame` | file `image/jpeg` | At most 640×480 and at most **80 KB** |

The device also sends **the same JPEG** as an RTC video frame into the Agent Studio conversation (§5.2). That way the bot sees exactly what the backend analysed.

Response `200`. Target for the vision step: p50 **< 1.5 s**.
```json
{
  "capture_id": "cap_01JDX0000000000000000000",
  "is_safe": false,
  "hazard_type": "wet_floor_sign",
  "spoken_summary": "Wet floor sign one meter ahead. Clear path two steps to your right.",
  "suggested_direction": "right",
  "latency_ms": 1240
}
```

| Field | Values |
|---|---|
| `is_safe` | `true` means the path ahead is passable |
| `hazard_type` | `none`, `person`, `vehicle`, `bicycle`, `stairs_down`, `stairs_up`, `curb`, `door`, `wall`, `pole`, `furniture`, `wet_floor_sign`, `sign`, `hole`, `vegetation`, `animal`, `other` |
| `spoken_summary` | **20 words max**, plain English. Distances in meters or steps. Ends with an action. |
| `suggested_direction` | `forward`, `slight_left`, `left`, `slight_right`, `right`, `stop`, `turn_around` |

Side effects:
- The frame and result become the session's **current capture**.
- `capture` and `transcript` events are pushed to SSE.
- `spoken_summary` is delivered to the voice agent as in §4.4 **[SPIKE #4]**.

Errors:
- `401 INVALID_SESSION`
- `413 FRAME_TOO_LARGE`
- `429 COOLDOWN_ACTIVE` with `retry_after_ms`. The backend enforces the same 5 s cooldown per session.
- `504 VISION_TIMEOUT` after 3 s. The body still contains the fallback result: summary "I could not see clearly. Please scan again.", `is_safe: false`, `suggested_direction: "stop"`.

On any non-200 response, the device plays the local error tone (2 × 400 Hz) and does not retry.

### 4.3 `POST /api/v1/telemetry`

A background task sends this at 4 Hz, fire-and-forget, with a 500 ms timeout. **Tier 1 never calls it.**

```json
{ "session_id": "ses_…", "ts_ms": 123456, "distance_cm": 87, "zone": "hazard",
  "state": "IDLE", "agent": "none", "event": null, "rssi": -61 }
```

| Field | Values |
|---|---|
| `zone` | `clear` (> 150 cm or no echo), `hazard` (30–150 cm), `critical` (≤ 30 cm) |
| `state` | Device state from §5.3 |
| `agent` | `none`, `listening`, `thinking`, `speaking`. Mirrors the SDK indicators in §5.1. |
| `event` | One-shot: sent on the next tick, otherwise `null`. Values: `CAPTURE_TRIGGERED:dwell`, `CAPTURE_TRIGGERED:button`, `COOLDOWN_REJECTED`, `QA_OPENED`, `QA_CLOSED`, `ERROR:CAMERA_FAIL`, `ERROR:UPLOAD_FAIL`, `ERROR:HTTP_<status>`, `ERROR:CONVERSATION_FAIL` |

Response: `204`.

### 4.4 Summary delivery to the voice agent **[SPIKE #4]**

Spike #4 picks **one** mode. The firmware is the same in all three modes.

| Mode | How `spoken_summary` reaches the user's ear | Needs |
|---|---|---|
| **A: Custom LLM (preferred)** | The Agent Studio bot's LLM URL is our `POST /api/v1/llm/chat/completions` (OpenAI-compatible, streaming). On the bot's first turn, the endpoint returns the session's current `spoken_summary` verbatim. Later turns answer follow-ups using the current capture image, in 30 words max. | Agent Studio must accept a custom LLM URL. A first agent turn must happen without the user speaking (a greeting hook). |
| **B: Speak API** | The backend finds the Agent Studio agent for this device (ConvoAI REST, list agents by channel; the device reports the channel through a small SDK patch). It then calls the ConvoAI `speak` API with the summary. | The bot runs in our own Agora project, so our customer key can call ConvoAI REST on it. |
| **C: Own device service** | `server_base` points to our backend, which implements the 5 SDK device-service endpoints (`pair-codes`, `binding-status`, `conversations/start`, `rtc-token`, `conversations/stop`). The backend starts the ConvoAI agent itself, reusing the Agent Studio pipeline if possible, and calls `speak`. | Fallback with full control. The bot is no longer hosted by Agent Studio. |

- `/llm/chat/completions` auth: `Authorization: Bearer <LLM_PROXY_SECRET>`.
- If no capture is younger than 60 s, the agent says: "Press the button so I can take a new look."

### 4.5 `GET /api/v1/demo/stream` (SSE, dashboard)

- Query: `?device_id=<id>`, optional. The default is the latest active session.
- Auth: `?key=<DEMO_DASHBOARD_KEY>`.
- A `: ping` is sent every 15 s. `Last-Event-ID` is supported.

Each event looks like this:
```
event: <type>
id: <monotonic int>
data: <one-line JSON>
```

| `event` | `data` | Rate |
|---|---|---|
| `snapshot` | `{"session_id","device_id","online","distance_cm","zone","state","agent","last_capture","transcript":[…last 20]}` | On connect |
| `telemetry` | `{"ts_ms","distance_cm","zone","state","agent","rssi"}` | ≤ 4 Hz |
| `event` | `{"ts_ms","name"}`, where `name` is the telemetry `event` value | When one occurs |
| `capture` | `{"capture_id","image_url":"/api/v1/captures/<id>.jpg","distance_cm","trigger","is_safe","hazard_type","suggested_direction","spoken_summary","latency_ms","created_at"}` | Per Tier 2 |
| `transcript` | `{"capture_id","role":"assistant"\|"user","text","final","ts"}` | Per utterance. Modes A and C provide both roles. Mode B provides only the summary. |
| `device` | `{"online","reason"}` | Offline after 3 s without telemetry |

- `GET /api/v1/captures/{capture_id}.jpg` uses the same key auth. The last 50 captures are kept in memory.
- Badge rule: show **SAFE** when `last_capture.is_safe` is true, otherwise **HAZARD**. While `zone` is `critical`, the badge is forced to **HAZARD**.

### 4.6 `GET /healthz`

Returns `{"ok":true,"vision":"ok"|"error"}`.

## 5. Agora RTC and Signaling (managed by the Agent Studio SDK)

### 5.1 Signaling the device consumes

These messages come from the agent on the conversation channel. **We define no custom Signaling strings**, because the SDK drops them (§0).

| Agent message | SDK exposes | Firmware uses it for |
|---|---|---|
| `state.listening` (`payload.value: bool`) | `MYBOT_LCD_INDICATOR_LISTENING` | Q&A window running; telemetry `agent=listening` |
| `state.thinking` | `MYBOT_LCD_INDICATOR_THINKING` | Pauses the Q&A timer |
| `state.speaking` | `MYBOT_LCD_INDICATOR_SPEAKING` | Detecting when speech starts and ends, which drives the Q&A window |

- Firmware reads these through the platform LCD ops `set_indicator` hook. It is the only public path.
- Device events go to the backend through HTTP telemetry (§4.3).
- An SDK patch to publish RTM (`agora_rtm_publish`) is out of scope unless mode B needs it.

### 5.2 RTC media during a conversation

| Track | Direction | Content |
|---|---|---|
| Audio | Both ways | 16 kHz mono PCM, full duplex, barge-in. **The mic is live for the whole conversation.** The conversation *is* the Q&A window. |
| Video | Uplink only | JPEG through `mybot_video_ops_t` (`MYBOT_ENABLE_VIDEO=ON`). The device sends the Tier 2 capture once RTC connects, then resends that same frame every 1 s while the conversation lasts. No live stream: the bot stays grounded on the analysed frame. |

### 5.3 Device state machine (`state` in telemetry)

```
IDLE ──trigger (dwell|button, cooldown ok)──▶ CAPTURING ──JPEG ok──▶ ANALYZING
   ANALYZING runs both jobs in parallel: POST /vision/analyze  AND  CONVERSATION_START (SDK)
ANALYZING ──analyze 200 AND SDK state IN_CONVERSATION──▶ SPEAKING (waits for the SPEAKING indicator to turn on, then off)
SPEAKING ──SPEAKING indicator off──▶ LISTENING_QA (10 s timer)
LISTENING_QA ──SPEAKING or THINKING indicator on──▶ ANSWERING ──SPEAKING off──▶ LISTENING_QA (timer restarts, hard cap 30 s)
LISTENING_QA ──10 s with no agent activity──▶ emit CONVERSATION_STOP ──▶ IDLE
any ──analyze non-200 / conversation not started within 6 s / error──▶ error tone, CONVERSATION_STOP if active ──▶ IDLE
```

- If the SPEAKING indicator does not turn on within 5 s of entering `SPEAKING`, go to `LISTENING_QA` anyway.
- SDK rule: emit `CONVERSATION_START` only when `mybot_get_state()` is `MYBOT_STATE_READY`. Emit `CONVERSATION_STOP` only when it is `IN_CONVERSATION`. Do not keep a second copy of the SDK state.
- AI Button: a short press is a Tier 2 trigger. Only the trigger engine starts or stops SDK conversations. The button never does it directly.
- **Tier 1 runs in every state.**

## 6. Environment variables (`.env.example`)

| Var | Used by | Notes |
|---|---|---|
| `VISION_API_KEY`, `VISION_MODEL`, `VISION_TIMEOUT_MS` | backend | Vision LLM. Timeout default 3000. |
| `LLM_PROXY_SECRET` | backend | Bearer token that Agent Studio sends to our custom LLM (mode A) |
| `PUBLIC_BASE_URL` | backend | HTTPS URL reachable from Agora cloud (use a tunnel for the demo) |
| `AGORA_APP_ID`, `AGORA_CUSTOMER_ID`, `AGORA_CUSTOMER_SECRET` | backend | Modes B and C only (ConvoAI REST) |
| `AGORA_APP_CERTIFICATE` | backend | Mode C only (tokens) |
| `DEVICE_SHARED_KEY` | backend, firmware | `X-Device-Key` |
| `DEMO_DASHBOARD_KEY` | backend, frontend | SSE auth |
| `VITE_API_BASE`, `VITE_DEMO_KEY` | frontend | |
| `CONFIG_MYBOT_SERVER_BASE` | firmware | `https://botstation.agora.io/api` (Agent Studio). Our backend in mode C. |
| `CONFIG_NAV_BACKEND_URL`, `CONFIG_NAV_DEVICE_KEY`, `CONFIG_NAV_DEVICE_ID_KEY` | firmware | Set in `sdkconfig.defaults.local`, which is gitignored |

Agent Studio bot settings, configured in the console and recorded in `docs/AGENT_STUDIO.md`:
- ASR `en-US` and one TTS voice.
- LLM as chosen in §4.4.
- System prompt: "You are a mobility guide for a blind user. You see one camera frame. Answer in at most 30 words, give distances in steps or meters, end with an action."
- Greeting as chosen in §4.4.

Secrets never go in git.
