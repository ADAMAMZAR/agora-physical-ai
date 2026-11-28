# PLAN.md: Parallel Build Plan (v2, hybrid Agent Studio)

The interfaces are defined in [CONTRACTS.md](CONTRACTS.md). Each track builds against that contract, not against another track's code.

**Cross-checked against the workshop deck** ("Physical AI Malaysia Hackathon 2026 Workshop Slide Deck.pdf"):
- Part 4 of the deck is the official route: the Agent Studio voice assistant over RTSA and Signaling, using the same three reference repositories.
- Back up the stock firmware before flashing.
- Restore through mosaico.ai/en/firmware.
- The camera module fits the left slot only and can be flipped front or rear.
- The AI Button is free for custom use.

## Tracks and decoupling

| Track | Builds against | Unblocked by |
|---|---|---|
| A: Firmware | CONTRACTS §1–3, §4.1–4.3, §5 | Hardware, #3. The voice path needs only Agent Studio, not our backend. |
| B: Backend | CONTRACTS §3–4, §6 | #2, #3. The simulator (#23) stands in for the device. |
| C: Frontend | CONTRACTS §4.5 | #3. Mock SSE replay (#24) stands in for the backend. |

- Cross-track edges are limited to #2, #3, #4 (the spike gates only #19 and #20), and Phase 2.
- The firmware is the same whichever summary-delivery mode #4 picks.

## Phase 0: Blockers

- #1, then #2 and #3.
- #4, the Agent Studio spike, runs in parallel on day 1 and takes 4 hours at most.

## Phase 1: Concurrent tracks

```
Firmware  #5 ─▶ #6 ─┬▶ #7 ─┐
                    ├▶ #8 ─┴▶ #9 ─────────────┐
           #3 ─▶ #10 (pure logic, host tests) ┤
                    ├▶ #11 (camera) ─▶ #12 ───┼▶ #13 ─▶ #14
                    └─────────────────────────┴▶ #15
Backend   #16 ─┬▶ #17 ──────────────┐
               ├▶ #18 ─┬▶ #19 (#4) ─┼▶ #22
               │       └▶ #20 (#4)  │
               └▶ #21 ──────────────┘   #17+#18+#21 ─▶ #23
Frontend  #24 ─┬▶ #25
               └▶ #26
```

Start the camera port (#11) on day 1. It is the biggest firmware risk.

## Phase 2: Integration and stage hardening

#27 (end-to-end test) and #28 (reconnect), then #29 (stage dry run).

## Repo layout (created in #1)

```
firmware/     ESP-IDF v6.1, target esp32s31; based on refs/mybot-esp32s31 (vendors the Agent Studio SDK)
backend/      FastAPI (Python 3.11+, uv)
dashboard/    Vite + React + Tailwind
tools/sim/    Python hardware simulator
docs/         AGENT_STUDIO.md, E2E_RESULTS.md, DEMO_RUNBOOK.md
refs/         reference repos (gitignored)
```

---

# Issues

Numbers assume creation in this order on an empty repo.

## Phase 0

### #1 [Integration] Scaffold monorepo layout and .gitignore
- **Labels:** `track:integration`, `priority:blocker`
- **Depends on:** none
- **Acceptance criteria:**
  - [ ] The current root `main/`, `components/` and `managed_components/` are replaced by `firmware/`, seeded from `refs/mybot-esp32s31` (license headers kept).
  - [ ] `idf.py --preview set-target esp32s31 && idf.py build` succeeds in `firmware/`, or the blocker is written down.
  - [ ] Folders `backend/`, `dashboard/`, `tools/sim/` and `docs/` exist, each with a one-line README.
  - [ ] `.gitignore` covers `build/`, `sdkconfig`, `sdkconfig.old`, `sdkconfig.defaults.local`, `managed_components/`, `refs/`, `.env`, `node_modules/`, `__pycache__/`, `*.bin`.
  - [ ] The root README links CONTRACTS.md and PLAN.md, and the first commit is pushed to `main`.

### #2 [Integration] Add .env.example and secrets policy
- **Labels:** `track:integration`, `priority:blocker`
- **Depends on:** #1
- **Acceptance criteria:**
  - [ ] `.env.example` lists every backend and frontend variable in CONTRACTS §6, each with a comment.
  - [ ] `firmware/sdkconfig.defaults.local.example` holds `CONFIG_MYBOT_SERVER_BASE`, `CONFIG_NAV_BACKEND_URL`, `CONFIG_NAV_DEVICE_KEY` and `CONFIG_NAV_DEVICE_ID_KEY`.
  - [ ] `git grep -nE "(sk-|AKIA|customer_secret)"` returns nothing.

### #3 [Integration] Ratify CONTRACTS.md v2 (pinout, REST, SDK signaling, SSE)
- **Labels:** `track:integration`, `priority:blocker`
- **Depends on:** #1
- **Acceptance criteria:**
  - [ ] One approval from each track owner.
  - [ ] GPIO10 and GPIO11 (H1 pins 8 and 6) are confirmed by continuity test on the board and against the V1.2 schematic.
  - [ ] Sensor part chosen. If it is a 5 V HC-SR04, ECHO measured at GPIO11 is ≤ 3.4 V.
  - [ ] `backend/tests/fixtures/` holds example JSON for each §4 response and each SSE event.

### #4 [Integration] Spike: Agent Studio capabilities, which decides summary-delivery mode A, B or C
- **Labels:** `track:integration`, `priority:blocker`
- **Depends on:** none (needs an Agent Studio account and a device or the Linux SDK example)
- **Acceptance criteria:**
  - [ ] Answer: can the Agent Studio bot's LLM be a custom OpenAI-compatible URL? Can a bot greeting or first turn happen without user speech?
  - [ ] Answer: can our customer key list the bot's ConvoAI agents and call `speak` on them (mode B)? Can a ConvoAI join reuse an Agent Studio pipeline (mode C)?
  - [ ] Answer: does the bot's LLM receive the RTC JPEG video frames (vision), and with which models?
  - [ ] Measure over 5 runs: time from `CONVERSATION_START` to first agent audio (use the Linux SDK example or the device).
  - [ ] Write the decision into CONTRACTS §4.4 and remove the [SPIKE #4] tags. Write `docs/AGENT_STUDIO.md` with the bot configuration.
  - [ ] If time to first audio is more than 3 s, record a mitigation: start the conversation at dwell onset (about 0.8 s) instead of at 1.5 s, or switch to mode C.

## Phase 1, Track A: Firmware

### #5 [Firmware] Back up stock firmware and eFuse before flashing
- **Labels:** `track:firmware`
- **Depends on:** none
- **Acceptance criteria:**
  - [ ] Full 16 MB dump made with `esptool.py --chip esp32s31 read_flash 0 0x1000000 stock_mosaico.bin`. Stored outside git. SHA-256 recorded in `firmware/STOCK_BACKUP.md`.
  - [ ] eFuse summary saved, with `USER_DATA` board version noted (expect `0x0102`).
  - [ ] Both restore paths documented: `write_flash 0 stock_mosaico.bin`, and the official web flasher (mosaico.ai/en/firmware: hold BOOT, press POWER, Connect Device, Latest Official Firmware). One restore actually tested.

### #6 [Firmware] Base bring-up: mybot-esp32s31 and Agent Studio SDK paired to our bot
- **Labels:** `track:firmware`
- **Depends on:** #1, #5
- **Acceptance criteria:**
  - [ ] Built from the `firmware/` seed with the translation UI removed and `CONFIG_MYBOT_SERVER_BASE=https://botstation.agora.io/api`.
  - [ ] `device_id` is generated per CONTRACTS §3 and is stable across reboots.
  - [ ] The pair code shows on the display. Pairing in the Agent Studio console binds the device to our bot.
  - [ ] A temporary debug key event starts a conversation, and full-duplex voice with the bot works (speaker and mic).
  - [ ] Logs go to USB CDC or UART0. USB-Serial/JTAG on GPIO33/34 is reserved for the camera.

### #7 [Firmware] HC-SR04 ultrasonic driver on GPIO10/11 with median filter
- **Labels:** `track:firmware`
- **Depends on:** #3, #6
- **Acceptance criteria:**
  - [ ] Sends a 10 µs TRIG pulse. ECHO width is measured with hardware capture (MCPWM capture or RMT RX), not a busy-wait. Timeout after `US_ECHO_TIMEOUT_US` returns `-1`.
  - [ ] Median-of-3 filter plus `US_CAL_OFFSET_CM`, with a host test covering median, timeout and offset.
  - [ ] Bench test at 50, 100 and 150 cm gives ±5 cm. Results go in the PR.

### #8 [Firmware] Local beep generator mixed into the SDK playback path
- **Labels:** `track:firmware`
- **Depends on:** #6
- **Acceptance criteria:**
  - [ ] PCM sine at `BEEP_FREQ_HZ`, `BEEP_LEN_MS` long, with 5 ms fades. No asset files.
  - [ ] Beeps are summed with a saturating add into the platform audio output that the SDK plays through. Agent speech never mutes them.
  - [ ] Also produces the error tone (2 × 400 Hz) and the cooldown tick.
  - [ ] Works with no Wi-Fi and with no conversation running.

### #9 [Firmware] Tier 1 safety task: poll, zone, parking-sensor beep, zero network
- **Labels:** `track:firmware`, `priority:blocker`
- **Depends on:** #7, #8
- **Acceptance criteria:**
  - [ ] Dedicated FreeRTOS task with the highest application priority and a 50 ms period. It makes no network, SDK, HTTP or JPEG calls; a grep check in review confirms this.
  - [ ] Beep interval scales linearly from 800 ms at 150 cm to 80 ms at 30 cm. At ≤ 30 cm the tone is continuous. Above 150 cm it is silent.
  - [ ] Read-to-beep latency is logged. p99 is under 50 ms over 2 minutes while a conversation is active.
  - [ ] Keeps beeping with Wi-Fi off and with the backend down.
  - [ ] Publishes the latest `{distance_cm, zone}` through a lock-free shared value.

### #10 [Firmware] Tier 2 trigger engine: 1.5 s dwell, AI button, 5 s cooldown
- **Labels:** `track:firmware`
- **Depends on:** #3
- **Acceptance criteria:**
  - [ ] Pure C with no IDF calls in the logic. Takes `(now_ms, distance_cm, button_event)` and returns one of `TRIGGER_DWELL`, `TRIGGER_BUTTON`, `COOLDOWN_REJECTED` or none.
  - [ ] Dwell triggers after the distance stays under 150 cm for 1500 ms, tolerating 2 missed readings. It re-arms only after the distance goes back above 150 cm.
  - [ ] A short AI-button press (under 1000 ms, GPIO7, debounced) triggers. The SDK key ops receive conversation events only from this engine.
  - [ ] Both trigger sources share one 5000 ms cooldown.
  - [ ] Host tests cover the 1499 ms and 1500 ms boundary, grace readings, re-arm, and each source during cooldown.

### #11 [Firmware] Port the DVP camera to S31 and capture a JPEG of 80 KB or less
- **Labels:** `track:firmware`, `priority:blocker`
- **Depends on:** #6
- **Acceptance criteria:**
  - [ ] The H2-slot camera uses the CONTRACTS §0 pins, ported from `refs/agora-esp32-devkit` (`esp_cam_sensor`, `esp_video`, `esp_new_jpeg`). The sensor ID is logged.
  - [ ] The camera is mounted facing away from the display (the deck says it can flip to rear-facing), and the angle is fixed.
  - [ ] `camera_capture_jpeg()` returns a JPEG of at most 640×480 and 80 KB in under 400 ms, with buffers in PSRAM. Heap stays flat over 100 captures.
  - [ ] If blocked for 2 days or more, escalate. The fallback for the demo is the simulator `--webcam` (#23).

### #12 [Firmware] Video ops: send the Tier 2 JPEG over RTC to the bot
- **Labels:** `track:firmware`
- **Depends on:** #11
- **Acceptance criteria:**
  - [ ] `MYBOT_ENABLE_VIDEO=ON` is set and `mybot_video_ops_t` is implemented (JPEG frames, `min_bps`/`max_bps` set, handler runs in task context).
  - [ ] When RTC connects, it sends the current capture, then resends the same frame every 1 s until the conversation stops. No live stream.
  - [ ] Frames stay under `MYBOT_VIDEO_MAX_FRAME_BYTES`. A manual check shows the bot can describe the frame.

### #13 [Firmware] Tier 2 orchestrator: capture, then analyze and start the conversation in parallel
- **Labels:** `track:firmware`
- **Depends on:** #10, #12, #15
- **Acceptance criteria:**
  - [ ] On trigger: capture the JPEG, then **in parallel** POST `/vision/analyze` (6 s timeout) and emit `CONVERSATION_START`, only from `MYBOT_STATE_READY`.
  - [ ] Follows the CONTRACTS §5.3 states up to `SPEAKING`. Any failure plays the error tone, stops the conversation if it is active, and returns to `IDLE` with no retry.
  - [ ] Honors 429 `retry_after_ms`.
  - [ ] Logs the time from trigger to analyze response and from trigger to `IN_CONVERSATION`.
  - [ ] Runs in its own task, never in Tier 1.

### #14 [Firmware] Hands-free Q&A window from SDK speaking indicators
- **Labels:** `track:firmware`
- **Depends on:** #13
- **Acceptance criteria:**
  - [ ] The LCD ops `set_indicator` hook feeds the `SPEAKING`, `THINKING` and `LISTENING` indicators into the state machine.
  - [ ] Implements `SPEAKING`, then `LISTENING_QA` (10 s), then `ANSWERING`, then back to `LISTENING_QA`, with restarts capped at 30 s. Then it emits `CONVERSATION_STOP`.
  - [ ] If no SPEAKING indicator arrives within 5 s, it falls through to `LISTENING_QA`.
  - [ ] After the window closes, the mic is off (the conversation has ended). Verified by asking a question and getting no reply.
  - [ ] Tier 1 beeps stay audible the whole time.

### #15 [Firmware] Backend session client and 4 Hz telemetry
- **Labels:** `track:firmware`
- **Depends on:** #3, #9
- **Acceptance criteria:**
  - [ ] Calls `POST /sessions/start` at boot, after reconnect, and on 401. Backoff is 1, 2, 4 … up to 30 s.
  - [ ] A low-priority task sends `/telemetry` every 250 ms over keep-alive with a 500 ms timeout. Payload per CONTRACTS §4.3, including `agent` and one-shot `event`.
  - [ ] Failures are dropped and never queued. Tier 1 latency is unchanged (re-run the #9 measurement).

## Phase 1, Track B: Backend

### #16 [Backend] FastAPI skeleton: config, error shape, session store, /healthz
- **Labels:** `track:backend`
- **Depends on:** #2, #3
- **Acceptance criteria:**
  - [ ] Runs with `uv run uvicorn app.main:app` and reads env settings.
  - [ ] All errors use the CONTRACTS §4 error shape.
  - [ ] In-memory store holds sessions, the current capture, the last 50 captures, and the time of the last trigger.
  - [ ] `/healthz` works and `pytest` passes.

### #17 [Backend] POST /sessions/start (device key, session token)
- **Labels:** `track:backend`
- **Depends on:** #16
- **Acceptance criteria:**
  - [ ] A wrong `X-Device-Key` returns 401 `INVALID_DEVICE_KEY`. Success returns `session_id`, `session_token` and `config` as in §4.1.
  - [ ] A bearer-auth dependency rejects an unknown or expired token with 401 `INVALID_SESSION`.
  - [ ] Response shape is tested against the #3 fixture.

### #18 [Backend] POST /vision/analyze: vision LLM, 20-word summary, cooldown, timeout fallback
- **Labels:** `track:backend`, `priority:blocker`
- **Depends on:** #16
- **Acceptance criteria:**
  - [ ] Multipart input per §4.2. Rejects files over 80 KB with 413.
  - [ ] Calls `VISION_MODEL` with a fixed system prompt and a strict JSON schema, validated with Pydantic. Unknown enum values are clamped to `other` / `stop`. `spoken_summary` is truncated to 20 words.
  - [ ] Returns 429 with `retry_after_ms` within 5 s of the last trigger. A timeout returns 504 with the fallback body.
  - [ ] Stores the current capture.
  - [ ] Eval on 10 images in `backend/tests/images/`: p50 under 1.5 s and every summary 20 words or fewer. Results table in the PR.

### #19 [Backend] Deliver spoken_summary to the voice agent (mode from #4)
- **Labels:** `track:backend`
- **Depends on:** #4, #18
- **Acceptance criteria:**
  - [ ] Implements only the mode chosen in #4. Mode A: the first turn of `/llm/chat/completions` returns the current summary verbatim. Mode B: list agents by channel, then `speak`. Mode C: the 5 device-service endpoints plus `speak`.
  - [ ] Measured from analyze response to first agent audio: p50 under 1 s, logged.
  - [ ] A failure is logged and does not fail `/vision/analyze`.

### #20 [Backend] Image-grounded follow-up Q&A for the bot
- **Labels:** `track:backend`
- **Depends on:** #4, #18
- **Acceptance criteria:**
  - [ ] If #4 allows a custom LLM: an OpenAI-compatible streaming `/llm/chat/completions` behind the `LLM_PROXY_SECRET` bearer. It injects the current capture image and summary and answers in 30 words or fewer. With no capture newer than 60 s, it gives the fixed "Press the button…" reply.
  - [ ] If not: the bot's own vision LLM and system prompt are configured in Agent Studio (CONTRACTS §6), and this issue only documents that in `docs/AGENT_STUDIO.md`.
  - [ ] Emits `transcript` SSE events for both roles where available.
  - [ ] Manual test: after a sign capture, "What does that sign say?" gets a correct answer.

### #21 [Backend] SSE broadcaster, telemetry ingest and capture images
- **Labels:** `track:backend`
- **Depends on:** #16
- **Acceptance criteria:**
  - [ ] `/demo/stream` sends `snapshot`, `telemetry`, `event`, `capture`, `transcript` and `device` events per §4.5. Supports `Last-Event-ID`, a 15 s ping, and key auth.
  - [ ] `/telemetry` returns 204, and its one-shot `event` is relayed as an SSE `event`. After 3 s of silence, `device {online:false}` is sent.
  - [ ] `/captures/{id}.jpg` serves the image.
  - [ ] Test: two concurrent SSE clients receive identical events.

### #22 [Backend] Wire analyze side effects: SSE capture and transcript, summary delivery
- **Labels:** `track:backend`
- **Depends on:** #18, #19, #21
- **Acceptance criteria:**
  - [ ] `/vision/analyze` pushes the SSE `capture` and assistant `transcript` events and triggers #19 delivery before it responds.
  - [ ] Per-request timing (vision, delivery, total) is logged.
  - [ ] A side-effect failure never changes the HTTP result.

### #23 [Backend] Python hardware simulator (tools/sim)
- **Labels:** `track:backend`
- **Depends on:** #17, #18, #21
- **Acceptance criteria:**
  - [ ] `uv run tools/sim/sim.py --scenario wet_floor` calls `sessions/start`, sends 4 Hz telemetry with scripted distances, applies the #10 dwell and cooldown rules, and posts sample JPEGs.
  - [ ] Covers three scenarios: approach-and-stop, button during cooldown (expects 429), and clear path.
  - [ ] `--webcam` captures from a laptop camera, so the dashboard and analysis can be demoed with no hardware.
  - [ ] Prints each response and its latency.

## Phase 1, Track C: Frontend (judge demo dashboard)

### #24 [Frontend] Scaffold Vite, React and Tailwind with an SSE client and mock replay
- **Labels:** `track:frontend`
- **Depends on:** #3
- **Acceptance criteria:**
  - [ ] `npm run dev` in `dashboard/` works, reading `VITE_API_BASE` and `VITE_DEMO_KEY`.
  - [ ] A `useDemoStream()` hook wraps `EventSource`: it applies the snapshot, then incremental events, and reconnects automatically.
  - [ ] `?mock=1` replays `src/mock/events.json`, built from the #3 fixtures.

### #25 [Frontend] Live monitor: camera frame, distance gauge, SAFE/HAZARD badge, device and agent state
- **Labels:** `track:frontend`
- **Depends on:** #24
- **Acceptance criteria:**
  - [ ] Shows the latest capture with `hazard_type`, a direction arrow, distance at capture, and `latency_ms`.
  - [ ] Shows live distance with a zone-coloured bar at 4 Hz.
  - [ ] A large SAFE/HAZARD badge follows the §4.5 rule.
  - [ ] Shows a device state chip, an agent chip (listening, thinking or speaking), an event ticker, and an offline banner.
  - [ ] Readable on a 1080p projector from 5 m: body text at least 24 px, badge at least 96 px.

### #26 [Frontend] Live AI transcript panel
- **Labels:** `track:frontend`
- **Depends on:** #24
- **Acceptance criteria:**
  - [ ] Shows a chat view of `transcript` events grouped by `capture_id`. Partial text is replaced by final text.
  - [ ] Auto-scrolls and keeps the last 50 entries. The panel uses `aria-live="polite"`.

## Phase 2: Integration and stage hardening

### #27 [Integration] End-to-end test from hardware to cloud
- **Labels:** `track:integration`, `priority:blocker`
- **Depends on:** #9, #14, #15, #20, #22, #25, #26
- **Acceptance criteria:**
  - [ ] Walk toward an obstacle: beeps speed up. Stop for 1.5 s: the summary is spoken by the Agent Studio bot, and the dashboard shows the frame, badge and transcript.
  - [ ] A follow-up question inside the window is answered from the image. After the window closes, the conversation has ended.
  - [ ] Over 10 runs, recorded in `docs/E2E_RESULTS.md`: Tier 1 p99 under 50 ms, trigger to first audio p50 ≤ 3 s and max ≤ 4 s.
  - [ ] A button press 2 s after a trigger gives a tick and makes no API call.

### #28 [Firmware] Wi-Fi, SDK and backend reconnect handling
- **Labels:** `track:firmware`, `track:integration`
- **Depends on:** #13, #15
- **Acceptance criteria:**
  - [ ] When Wi-Fi drops, Tier 1 is unaffected. A trigger plays the error tone at once and never hangs. The SDK reports `WIFI_DISCONNECTED` and ends any conversation.
  - [ ] Wi-Fi is never turned into reprovisioning. After it returns: the SDK is back to `READY`, `sessions/start` has been redone, and telemetry is running, all within 10 s.
  - [ ] A backend restart recovers without a device reboot.
  - [ ] Tested by toggling the AP 5 times, with results logged.

### #29 [Integration] Stage demo hardening and dry run
- **Labels:** `track:integration`, `priority:blocker`
- **Depends on:** #27, #28
- **Acceptance criteria:**
  - [ ] Network: a dedicated hotspot plus a backup. `PUBLIC_BASE_URL` is on a stable HTTPS tunnel. The device is pre-paired with the bot.
  - [ ] `docs/DEMO_RUNBOOK.md` covers power-on order, health checks, a 3-minute script with props, and fallbacks: simulator `--webcam` if the hardware fails, a recorded video if the network fails, and the restore path from #5.
  - [ ] Three back-to-back dry runs complete with no reboot. Device runs on its built-in battery for at least 30 minutes.
