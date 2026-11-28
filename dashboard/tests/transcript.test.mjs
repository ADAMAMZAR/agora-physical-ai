import assert from "node:assert/strict";
import test from "node:test";

import {
  applyStreamEvent,
  INITIAL_STREAM_STATE,
} from "../src/lib/streamReducer.ts";
import { groupTranscriptByCapture } from "../src/lib/transcript.ts";

test("groupTranscriptByCapture groups entries by capture_id in order", () => {
  const entries = [
    {
      capture_id: "cap_1",
      role: "assistant",
      text: "Wet floor ahead.",
      final: true,
      ts: "2026-11-28T05:00:01Z",
    },
    {
      capture_id: "cap_1",
      role: "user",
      text: "How far?",
      final: true,
      ts: "2026-11-28T05:00:02Z",
    },
    {
      capture_id: "cap_2",
      role: "assistant",
      text: "Clear path forward.",
      final: true,
      ts: "2026-11-28T05:01:00Z",
    },
  ];

  const groups = groupTranscriptByCapture(entries);
  assert.equal(groups.length, 2);
  assert.equal(groups[0].captureId, "cap_1");
  assert.equal(groups[0].entries.length, 2);
  assert.equal(groups[1].captureId, "cap_2");
  assert.equal(groups[1].entries.length, 1);
});

test("transcript stream replaces partial text with final and caps at 50 entries", () => {
  let state = INITIAL_STREAM_STATE;
  state = applyStreamEvent(state, "transcript", {
    capture_id: "cap_0",
    role: "user",
    text: "Is there",
    final: false,
    ts: "2026-11-28T05:00:00Z",
  });
  state = applyStreamEvent(state, "transcript", {
    capture_id: "cap_0",
    role: "user",
    text: "Is there a curb?",
    final: true,
    ts: "2026-11-28T05:00:01Z",
  });
  assert.equal(state.transcript.length, 1);
  assert.equal(state.transcript[0].text, "Is there a curb?");

  for (let i = 1; i <= 60; i++) {
    state = applyStreamEvent(state, "transcript", {
      capture_id: `cap_${i}`,
      role: "assistant",
      text: `Message ${i}`,
      final: true,
      ts: `2026-11-28T05:01:${String(i % 60).padStart(2, "0")}Z`,
    });
  }
  assert.equal(state.transcript.length, 50);
  assert.equal(state.transcript[0].capture_id, "cap_11");
  assert.equal(state.transcript[49].capture_id, "cap_60");
});
