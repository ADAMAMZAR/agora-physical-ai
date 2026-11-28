"""Tests for Issue #18: POST /api/v1/vision/analyze."""

from __future__ import annotations

import asyncio
import json
import re
from pathlib import Path

from fastapi.testclient import TestClient

from app.config import Settings
from app.main import create_app
from app.vision import (
    FALLBACK_SPOKEN_SUMMARY,
    OpenAICompatibleVisionAnalyzer,
    VisionAnalysisResult,
    VisionTimeoutError,
    parse_and_clamp_vision_payload,
)

FIXTURES_DIR = Path(__file__).parent / "fixtures"
TINY_JPEG = b"\xff\xd8\xff\xe0\x00\x10JFIF\x00\x01\x01\x00\x00\x01\x00\x01\x00\x00\xff\xd9"


class _StubVisionAnalyzer:
    def __init__(self, result: VisionAnalysisResult | Exception) -> None:
        self._result = result

    async def analyze(
        self,
        *,
        image_bytes: bytes,
        distance_cm: int,
        trigger: str,
    ) -> VisionAnalysisResult:
        if isinstance(self._result, Exception):
            raise self._result
        return self._result


def _create_session(client: TestClient) -> tuple[str, str]:
    resp = client.post(
        "/api/v1/sessions/start",
        json={
            "device_id": "ESP32S31-0123456789ABCDEF01234567",
            "firmware_version": "0.1.0",
        },
        headers={"X-Device-Key": "dev-key"},
    )
    assert resp.status_code == 200
    data = resp.json()
    return data["session_id"], data["session_token"]


def _post_analyze(
    client: TestClient,
    session_id: str,
    token: str,
    frame_bytes: bytes = TINY_JPEG,
    trigger: str = "dwell",
):
    return client.post(
        "/api/v1/vision/analyze",
        data={
            "session_id": session_id,
            "distance_cm": "87",
            "trigger": trigger,
            "captured_at_ms": "12345",
        },
        files={"frame": ("capture.jpg", frame_bytes, "image/jpeg")},
        headers={"Authorization": f"Bearer {token}"},
    )


def test_parse_and_clamp_unknown_enums_and_20_word_limit() -> None:
    raw = json.dumps(
        {
            "is_safe": False,
            "hazard_type": "alien_spaceship",
            "spoken_summary": " ".join(f"word{i}" for i in range(1, 28)),
            "suggested_direction": "teleport_up",
        }
    )
    parsed = parse_and_clamp_vision_payload(raw)
    assert parsed.is_safe is False
    assert parsed.hazard_type == "other"
    assert parsed.suggested_direction == "stop"
    assert len(parsed.spoken_summary.split()) == 20


def test_vision_analyze_rejects_frame_over_80kb() -> None:
    fixture = json.loads((FIXTURES_DIR / "error_frame_too_large_413.json").read_text())
    app = create_app(Settings(_env_file=None, device_shared_key="dev-key"))
    app.state.vision_analyzer = _StubVisionAnalyzer(
        VisionAnalysisResult(
            is_safe=True,
            hazard_type="none",
            spoken_summary="Clear path ahead. Continue forward.",
            suggested_direction="forward",
        )
    )
    client = TestClient(app)
    session_id, token = _create_session(client)

    oversized = b"x" * (80 * 1024 + 1)
    resp = _post_analyze(client, session_id, token, frame_bytes=oversized)
    assert resp.status_code == 413
    assert resp.json()["error"]["code"] == fixture["error"]["code"]


def test_vision_analyze_success_stores_capture_and_enforces_cooldown() -> None:
    ok_fixture = json.loads(
        (FIXTURES_DIR / "vision_analyze_200_hazard.json").read_text()
    )
    cooldown_fixture = json.loads(
        (FIXTURES_DIR / "error_cooldown_active_429.json").read_text()
    )

    app = create_app(Settings(_env_file=None, device_shared_key="dev-key"))
    app.state.vision_analyzer = _StubVisionAnalyzer(
        VisionAnalysisResult(
            is_safe=False,
            hazard_type="wet_floor_sign",
            spoken_summary="Wet floor sign one meter ahead. Clear path two steps to your right.",
            suggested_direction="right",
        )
    )
    client = TestClient(app)
    session_id, token = _create_session(client)

    first = _post_analyze(client, session_id, token)
    assert first.status_code == 200
    body = first.json()
    assert set(body.keys()) == set(ok_fixture.keys())
    assert re.fullmatch(r"cap_[0-9A-HJKMNP-TV-Z]{26}", body["capture_id"])
    assert len(body["spoken_summary"].split()) <= 20

    session = app.state.store.get_session(session_id)
    assert session is not None
    assert session.current_capture is not None
    assert session.current_capture.capture_id == body["capture_id"]
    assert app.state.store.get_capture(body["capture_id"]) is session.current_capture

    second = _post_analyze(client, session_id, token, trigger="button")
    assert second.status_code == 429
    cooldown_body = second.json()
    assert cooldown_body["error"]["code"] == cooldown_fixture["error"]["code"]
    assert 0 < cooldown_body["retry_after_ms"] <= 5000


def test_vision_analyze_timeout_returns_504_fallback() -> None:
    timeout_fixture = json.loads(
        (FIXTURES_DIR / "vision_analyze_504_timeout.json").read_text()
    )
    app = create_app(Settings(_env_file=None, device_shared_key="dev-key"))
    app.state.vision_analyzer = _StubVisionAnalyzer(
        VisionTimeoutError("Vision model timed out after 3000 ms.")
    )
    client = TestClient(app)
    session_id, token = _create_session(client)

    resp = _post_analyze(client, session_id, token)
    assert resp.status_code == 504
    body = resp.json()
    assert set(body.keys()) == set(timeout_fixture.keys())
    assert body["error"]["code"] == timeout_fixture["error"]["code"]
    assert body["is_safe"] is False
    assert body["spoken_summary"] == FALLBACK_SPOKEN_SUMMARY
    assert body["suggested_direction"] == "stop"


def test_openai_compatible_analyzer_times_out(monkeypatch) -> None:
    settings = Settings(
        _env_file=None,
        vision_api_key="test-key",
        vision_model="gpt-4o-mini",
        vision_timeout_ms=50,
    )

    class _SlowClient:
        async def post(self, *args, **kwargs):
            await asyncio.sleep(0.2)
            raise AssertionError("should have timed out")

    analyzer = OpenAICompatibleVisionAnalyzer(settings, client=_SlowClient())  # type: ignore[arg-type]
    try:
        asyncio.run(
            analyzer.analyze(image_bytes=TINY_JPEG, distance_cm=80, trigger="dwell")
        )
        raise AssertionError("Expected VisionTimeoutError")
    except VisionTimeoutError:
        pass
