import assert from "node:assert/strict";
import test from "node:test";

import {
  buildCaptureImageUrl,
  computeSafetyBadge,
  distanceFillPercent,
  formatDirectionArrow,
} from "../src/lib/monitor.ts";

const SAFE_CAPTURE = {
  capture_id: "cap_1",
  image_url: "/api/v1/captures/cap_1.jpg",
  distance_cm: 180,
  trigger: "button",
  is_safe: true,
  hazard_type: "none",
  suggested_direction: "forward",
  spoken_summary: "Clear ahead.",
  latency_ms: 900,
  created_at: "2026-11-28T05:00:00Z",
};

const HAZARD_CAPTURE = {
  ...SAFE_CAPTURE,
  capture_id: "cap_2",
  is_safe: false,
  hazard_type: "wet_floor_sign",
  suggested_direction: "right",
};

test("computeSafetyBadge follows §4.5 SAFE/HAZARD and critical override rules", () => {
  assert.equal(computeSafetyBadge(SAFE_CAPTURE, "clear"), "SAFE");
  assert.equal(computeSafetyBadge(SAFE_CAPTURE, "hazard"), "SAFE");
  assert.equal(computeSafetyBadge(SAFE_CAPTURE, "critical"), "HAZARD");
  assert.equal(computeSafetyBadge(HAZARD_CAPTURE, "clear"), "HAZARD");
  assert.equal(computeSafetyBadge(null, "clear"), "HAZARD");
});

test("formatDirectionArrow and distance helpers return expected UI values", () => {
  assert.deepEqual(formatDirectionArrow("right"), { arrow: "→", label: "Right" });
  assert.deepEqual(formatDirectionArrow("stop"), { arrow: "■", label: "Stop" });
  assert.equal(distanceFillPercent(-1), 0);
  assert.equal(distanceFillPercent(150), 50);
  assert.equal(distanceFillPercent(500), 100);
  assert.equal(
    buildCaptureImageUrl("/api/v1/captures/cap_1.jpg", "http://localhost:8000/", "k 1"),
    "http://localhost:8000/api/v1/captures/cap_1.jpg?key=k%201"
  );
});
