import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import test from "node:test";

import {
  applyStreamEvent,
  buildStreamUrl,
  INITIAL_STREAM_STATE,
} from "../src/lib/streamReducer.ts";

const mockEvents = JSON.parse(
  fs.readFileSync(path.resolve("src/mock/events.json"), "utf8")
);

test("mock replay sequence covers snapshot and all §4.5 incremental events", () => {
  const types = new Set(mockEvents.map((step) => step.event));
  for (const required of [
    "snapshot",
    "telemetry",
    "event",
    "capture",
    "transcript",
    "device",
  ]) {
    assert.ok(types.has(required), `missing mock event type: ${required}`);
  }
  assert.equal(mockEvents[0].event, "snapshot");
});

test("applyStreamEvent replays mock sequence and replaces partial transcript", () => {
  let state = INITIAL_STREAM_STATE;
  for (const step of mockEvents) {
    state = applyStreamEvent(state, step.event, step.data);
  }

  assert.equal(state.sessionId, "ses_01JDX0000000000000000000");
  assert.equal(state.online, false);
  assert.equal(state.offlineReason, "telemetry_timeout");
  assert.equal(state.lastCapture?.hazard_type, "wet_floor_sign");
  assert.equal(state.events.length, 1);
  assert.equal(state.events[0].name, "CAPTURE_TRIGGERED:dwell");

  // Partial user transcript should have been replaced by the final one (3 entries total).
  assert.equal(state.transcript.length, 3);
  assert.equal(state.transcript[1].role, "user");
  assert.equal(state.transcript[1].final, true);
  assert.equal(state.transcript[1].text, "Is the left side blocked?");
});

test("buildStreamUrl encodes VITE_API_BASE and VITE_DEMO_KEY", () => {
  assert.equal(
    buildStreamUrl("http://localhost:8000/", "demo secret"),
    "http://localhost:8000/api/v1/demo/stream?key=demo+secret"
  );
  assert.equal(
    buildStreamUrl("https://api.example.com", "k", "ESP32S31-ABC"),
    "https://api.example.com/api/v1/demo/stream?key=k&device_id=ESP32S31-ABC"
  );
});
