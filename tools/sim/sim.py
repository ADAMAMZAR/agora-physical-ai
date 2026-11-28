# /// script
# requires-python = ">=3.11"
# dependencies = [
#   "httpx>=0.27.0",
#   "pillow>=10.0.0",
#   "opencv-python-headless>=4.10.0",
# ]
# ///
"""Hardware simulator for agora-physical-ai (CONTRACTS.md §2, §4, §5.3).

Simulates the ESP32-S31 device over REST:
- POST /api/v1/sessions/start
- POST /api/v1/telemetry at 4 Hz
- POST /api/v1/vision/analyze on #10 dwell / AI button triggers
"""

from __future__ import annotations

import argparse
import io
import os
import sys
import time
from dataclasses import dataclass
from enum import Enum
from typing import Callable

import httpx
from PIL import Image, ImageDraw

HAZARD_DIST_CM = 150
CRITICAL_DIST_CM = 30
DWELL_MS = 1500
TIER2_COOLDOWN_MS = 5000
DWELL_GRACE_READS = 2
DEBOUNCE_MS = 30
SHORT_PRESS_MAX_MS = 1000
MAX_JPEG_BYTES = 80 * 1024
TELEMETRY_PERIOD_S = 0.25  # 4 Hz


class TrigResult(str, Enum):
    """Port of firmware/components/nav_safety/include/trigger_engine.h."""

    NONE = "NONE"
    DWELL = "DWELL"
    BUTTON = "BUTTON"
    COOLDOWN_REJECTED = "COOLDOWN_REJECTED"


@dataclass
class TriggerEngine:
    """Pure-logic port of the #10 Tier 2 trigger engine."""

    hazard_cm: int = HAZARD_DIST_CM
    dwell_ms: int = DWELL_MS
    cooldown_ms: int = TIER2_COOLDOWN_MS
    grace_reads: int = DWELL_GRACE_READS
    debounce_ms: int = DEBOUNCE_MS
    short_press_max_ms: int = SHORT_PRESS_MAX_MS

    armed: bool = True
    dwelling: bool = False
    dwell_start_ms: int = 0
    misses: int = 0
    fired_once: bool = False
    last_trigger_ms: int = 0
    pressed: bool = False
    press_start_ms: int = 0

    def _in_cooldown(self, now_ms: int) -> bool:
        return self.fired_once and (now_ms - self.last_trigger_ms) < self.cooldown_ms

    def _short_press_released(self, now_ms: int, down: bool) -> bool:
        if down and not self.pressed:
            self.pressed = True
            self.press_start_ms = now_ms
            return False
        if not down and self.pressed:
            self.pressed = False
            held = now_ms - self.press_start_ms
            return self.debounce_ms <= held < self.short_press_max_ms
        return False

    def _fire(self, now_ms: int, kind: TrigResult) -> TrigResult:
        self.fired_once = True
        self.last_trigger_ms = now_ms
        if self.dwelling:
            self.dwelling = False
            self.armed = False
        return kind

    def step(
        self, now_ms: int, distance_cm: int, button_down: bool
    ) -> TrigResult:
        """Advance one tick with distance_cm (-1 = no echo) and button state."""
        if self._short_press_released(now_ms, button_down):
            return (
                TrigResult.COOLDOWN_REJECTED
                if self._in_cooldown(now_ms)
                else self._fire(now_ms, TrigResult.BUTTON)
            )

        near = 0 <= distance_cm < self.hazard_cm
        if not near:
            self.misses += 1
            if self.misses > self.grace_reads:
                self.dwelling = False
                self.armed = True
            return TrigResult.NONE

        self.misses = 0
        if not self.armed:
            return TrigResult.NONE
        if not self.dwelling:
            self.dwelling = True
            self.dwell_start_ms = now_ms
            return TrigResult.NONE
        if (now_ms - self.dwell_start_ms) < self.dwell_ms:
            return TrigResult.NONE
        if self._in_cooldown(now_ms):
            self.dwelling = False
            self.armed = False
            return TrigResult.NONE
        return self._fire(now_ms, TrigResult.DWELL)


def classify_zone(distance_cm: int) -> str:
    """Map distance_cm (-1 = no echo) to CONTRACTS.md §4.3 zone."""
    if distance_cm < 0 or distance_cm > HAZARD_DIST_CM:
        return "clear"
    if distance_cm <= CRITICAL_DIST_CM:
        return "critical"
    return "hazard"


def make_sample_jpeg(label: str, distance_cm: int) -> bytes:
    """Generate a <= 80 KB 320x240 JPEG with scenario details drawn on it."""
    img = Image.new("RGB", (320, 240), color=(28, 36, 48))
    draw = ImageDraw.Draw(img)
    draw.rectangle((16, 16, 304, 224), outline=(245, 158, 11), width=4)
    draw.text((32, 48), "AGORA PHYSICAL AI SIM", fill=(226, 232, 240))
    draw.text((32, 96), f"SCENARIO: {label}", fill=(251, 191, 36))
    draw.text((32, 136), f"DISTANCE: {distance_cm} cm", fill=(148, 163, 184))

    buf = io.BytesIO()
    img.save(buf, format="JPEG", quality=82)
    return buf.getvalue()


def capture_webcam_jpeg(camera_index: int = 0) -> bytes:
    """Capture one webcam frame via OpenCV and encode <= 80 KB JPEG."""
    import cv2  # noqa: PLC0415

    cap = cv2.VideoCapture(camera_index)
    if not cap.isOpened():
        raise RuntimeError(f"Could not open webcam index {camera_index}.")
    try:
        ok, frame = cap.read()
        if not ok or frame is None:
            raise RuntimeError("Failed to read frame from webcam.")
        height, width = frame.shape[:2]
        if width > 640 or height > 480:
            scale = min(640 / width, 480 / height)
            frame = cv2.resize(
                frame,
                (max(1, int(width * scale)), max(1, int(height * scale))),
            )

        for quality in (82, 70, 55, 40):
            ok_enc, encoded = cv2.imencode(
                ".jpg", frame, [int(cv2.IMWRITE_JPEG_QUALITY), quality]
            )
            if ok_enc and len(encoded.tobytes()) <= MAX_JPEG_BYTES:
                return encoded.tobytes()
        raise RuntimeError("Webcam JPEG exceeded 80 KB limit even at low quality.")
    finally:
        cap.release()


@dataclass(frozen=True)
class SimStep:
    """Single 4 Hz (250 ms) scripted simulator tick."""

    distance_cm: int
    button_down: bool = False
    force_analyze_on_cooldown: bool = False


def build_scenario(name: str) -> list[SimStep]:
    """Return scripted 4 Hz ticks for the requested scenario."""
    normalized = name.lower().strip()
    if normalized in {"wet_floor", "approach", "approach_and_stop"}:
        # Approach from 240 cm -> stop at 90 cm for 2.0 s (8 ticks) -> dwell fires at 1.5 s -> clear.
        return (
            [SimStep(240), SimStep(210), SimStep(175), SimStep(140), SimStep(110)]
            + [SimStep(90)] * 9
            + [SimStep(190), SimStep(220), SimStep(-1), SimStep(-1)]
        )
    if normalized in {"cooldown", "button_cooldown"}:
        # Button press triggers capture (200), then another button press 1.5 s later tests 429.
        return [
            SimStep(120, button_down=True),
            SimStep(120, button_down=False),  # release -> TRIG_BUTTON -> 200
            SimStep(120),
            SimStep(120),
            SimStep(120),
            SimStep(120, button_down=True),
            SimStep(120, button_down=False, force_analyze_on_cooldown=True),  # expects 429
            SimStep(180),
        ]
    if normalized in {"clear_path", "clear"}:
        return [
            SimStep(240),
            SimStep(260),
            SimStep(280),
            SimStep(-1),
            SimStep(310),
            SimStep(220),
            SimStep(-1),
            SimStep(250),
        ]
    raise ValueError(
        f"Unknown scenario '{name}'. Choose from: wet_floor, cooldown, clear_path."
    )


def _timed_post(
    client: httpx.Client,
    url: str,
    **kwargs: object,
) -> tuple[httpx.Response, float]:
    t0 = time.monotonic()
    resp = client.post(url, **kwargs)  # type: ignore[arg-type]
    latency_ms = (time.monotonic() - t0) * 1000.0
    return resp, latency_ms


def run_simulator(
    *,
    base_url: str,
    device_key: str,
    device_id: str,
    scenario: str,
    use_webcam: bool,
    camera_index: int,
    tick_delay_s: float,
    client: httpx.Client | None = None,
    sleep_fn: Callable[[float], None] = time.sleep,
) -> int:
    """Execute sessions/start, 4 Hz telemetry, and vision/analyze calls."""
    base = base_url.rstrip("/")
    own_client = client is None
    http = client or httpx.Client(timeout=10.0)

    try:
        start_resp, start_ms = _timed_post(
            http,
            f"{base}/api/v1/sessions/start",
            json={"device_id": device_id, "firmware_version": "0.1.0-sim"},
            headers={"X-Device-Key": device_key},
        )
        print(
            f"[sessions/start] HTTP {start_resp.status_code} ({start_ms:.1f} ms): "
            f"{start_resp.text}"
        )
        if start_resp.status_code != 200:
            return 1

        session_data = start_resp.json()
        session_id = session_data["session_id"]
        token = session_data["session_token"]
        auth_headers = {"Authorization": f"Bearer {token}"}

        engine = TriggerEngine()
        steps = build_scenario(scenario)
        now_ms = 0

        for idx, step in enumerate(steps):
            trig = engine.step(now_ms, step.distance_cm, step.button_down)
            zone = classify_zone(step.distance_cm)

            one_shot_event: str | None = None
            device_state = "IDLE"
            if trig == TrigResult.DWELL:
                one_shot_event = "CAPTURE_TRIGGERED:dwell"
                device_state = "CAPTURING"
            elif trig == TrigResult.BUTTON:
                one_shot_event = "CAPTURE_TRIGGERED:button"
                device_state = "CAPTURING"
            elif trig == TrigResult.COOLDOWN_REJECTED:
                one_shot_event = "COOLDOWN_REJECTED"

            tel_payload = {
                "session_id": session_id,
                "ts_ms": now_ms,
                "distance_cm": step.distance_cm,
                "zone": zone,
                "state": device_state,
                "agent": "none",
                "event": one_shot_event,
                "rssi": -58,
            }
            tel_resp, tel_ms = _timed_post(
                http,
                f"{base}/api/v1/telemetry",
                json=tel_payload,
                headers=auth_headers,
            )
            print(
                f"[tick {idx:02d} | t={now_ms:4d}ms | dist={step.distance_cm:3d}cm | {zone:8s}] "
                f"telemetry -> HTTP {tel_resp.status_code} ({tel_ms:.1f} ms)"
                + (f" event={one_shot_event}" if one_shot_event else "")
            )

            should_analyze = trig in {TrigResult.DWELL, TrigResult.BUTTON} or (
                trig == TrigResult.COOLDOWN_REJECTED and step.force_analyze_on_cooldown
            )
            if should_analyze:
                trig_name = "dwell" if trig == TrigResult.DWELL else "button"
                jpeg_bytes = (
                    capture_webcam_jpeg(camera_index)
                    if use_webcam
                    else make_sample_jpeg(scenario, step.distance_cm)
                )
                ana_resp, ana_ms = _timed_post(
                    http,
                    f"{base}/api/v1/vision/analyze",
                    data={
                        "session_id": session_id,
                        "distance_cm": str(step.distance_cm),
                        "trigger": trig_name,
                        "captured_at_ms": str(now_ms),
                    },
                    files={"frame": ("sim.jpg", jpeg_bytes, "image/jpeg")},
                    headers=auth_headers,
                )
                print(
                    f"[vision/analyze | trigger={trig_name}] HTTP {ana_resp.status_code} "
                    f"({ana_ms:.1f} ms): {ana_resp.text}"
                )

            now_ms += int(TELEMETRY_PERIOD_S * 1000)
            if tick_delay_s > 0:
                sleep_fn(tick_delay_s)

        return 0
    finally:
        if own_client:
            http.close()


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="agora-physical-ai hardware simulator")
    parser.add_argument(
        "--base-url",
        default=os.environ.get("SIM_BASE_URL", "http://localhost:8000"),
        help="Backend base URL (default: http://localhost:8000)",
    )
    parser.add_argument(
        "--device-key",
        default=os.environ.get("DEVICE_SHARED_KEY", "dev-key"),
        help="X-Device-Key value (defaults to DEVICE_SHARED_KEY or 'dev-key')",
    )
    parser.add_argument(
        "--device-id",
        default="ESP32S31-0123456789ABCDEF01234567",
        help="Simulated device_id",
    )
    parser.add_argument(
        "--scenario",
        default="wet_floor",
        help="Scripted scenario: wet_floor, cooldown, or clear_path",
    )
    parser.add_argument(
        "--webcam",
        action="store_true",
        help="Capture frames from the laptop webcam instead of synthetic JPEGs",
    )
    parser.add_argument(
        "--camera-index",
        type=int,
        default=0,
        help="OpenCV camera index when --webcam is set (default: 0)",
    )
    parser.add_argument(
        "--fast",
        action="store_true",
        help="Run ticks without sleeping 250 ms between ticks",
    )
    args = parser.parse_args(argv)

    return run_simulator(
        base_url=args.base_url,
        device_key=args.device_key,
        device_id=args.device_id,
        scenario=args.scenario,
        use_webcam=args.webcam,
        camera_index=args.camera_index,
        tick_delay_s=0.0 if args.fast else TELEMETRY_PERIOD_S,
    )


if __name__ == "__main__":
    sys.exit(main())
