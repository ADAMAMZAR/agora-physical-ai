"""Tests for Issue #16: config, error shape, in-memory store, and /healthz."""

from __future__ import annotations

import json
from pathlib import Path

from fastapi.testclient import TestClient

from app.config import Settings
from app.errors import ApiError
from app.main import create_app
from app.store import CaptureRecord, SessionStore

FIXTURES_DIR = Path(__file__).parent / "fixtures"


def _make_capture(capture_id: str, session_id: str) -> CaptureRecord:
    return CaptureRecord(
        capture_id=capture_id,
        session_id=session_id,
        image_bytes=b"\xff\xd8\xff\xd9",
        distance_cm=90,
        trigger="dwell",
        captured_at_ms=1000,
        is_safe=False,
        hazard_type="wet_floor_sign",
        spoken_summary="Wet floor sign one meter ahead. Step right.",
        suggested_direction="right",
        latency_ms=420,
    )


def test_settings_reads_environment_variables(monkeypatch) -> None:
    monkeypatch.setenv("VISION_API_KEY", "test-vision-key")
    monkeypatch.setenv("VISION_MODEL", "gpt-4o-mini")
    monkeypatch.setenv("VISION_TIMEOUT_MS", "2500")
    monkeypatch.setenv("DEVICE_SHARED_KEY", "dev-secret")
    monkeypatch.setenv("DEMO_DASHBOARD_KEY", "demo-secret")

    cfg = Settings(_env_file=None)
    assert cfg.vision_api_key == "test-vision-key"
    assert cfg.vision_model == "gpt-4o-mini"
    assert cfg.vision_timeout_ms == 2500
    assert cfg.device_shared_key == "dev-secret"
    assert cfg.demo_dashboard_key == "demo-secret"
    assert cfg.vision_configured is True


def test_healthz_reports_vision_status_against_fixtures() -> None:
    ok_fixture = json.loads((FIXTURES_DIR / "healthz_200_ok.json").read_text())
    err_fixture = json.loads(
        (FIXTURES_DIR / "healthz_200_vision_error.json").read_text()
    )

    app_unconfigured = create_app(Settings(_env_file=None))
    client_err = TestClient(app_unconfigured)
    resp_err = client_err.get("/healthz")
    assert resp_err.status_code == 200
    assert resp_err.json() == err_fixture

    app_configured = create_app(
        Settings(_env_file=None, vision_api_key="k", vision_model="m")
    )
    client_ok = TestClient(app_configured)
    resp_ok = client_ok.get("/healthz")
    assert resp_ok.status_code == 200
    assert resp_ok.json() == ok_fixture


def test_all_errors_use_contracts_shape() -> None:
    app = create_app(Settings(_env_file=None))

    @app.get("/boom-api")
    async def boom_api() -> None:
        raise ApiError(413, "FRAME_TOO_LARGE", "Frame over 80 KB.")

    @app.get("/boom-unhandled")
    async def boom_unhandled() -> None:
        raise RuntimeError("unexpected failure")

    client = TestClient(app, raise_server_exceptions=False)

    not_found = client.get("/does-not-exist")
    assert not_found.status_code == 404
    body_404 = not_found.json()
    assert set(body_404.keys()) == {"error"}
    assert set(body_404["error"].keys()) == {"code", "message"}
    assert body_404["error"]["code"] == "NOT_FOUND"

    api_err = client.get("/boom-api")
    assert api_err.status_code == 413
    assert api_err.json() == {
        "error": {"code": "FRAME_TOO_LARGE", "message": "Frame over 80 KB."}
    }

    unhandled = client.get("/boom-unhandled")
    assert unhandled.status_code == 500
    assert unhandled.json() == {
        "error": {"code": "INTERNAL_ERROR", "message": "Internal server error."}
    }


def test_session_store_tracks_current_last_50_captures_and_trigger_time() -> None:
    store = SessionStore(max_captures=50)
    session = store.create_session(
        device_id="ESP32S31-0123456789ABCDEF01234567",
        firmware_version="0.1.0",
        ttl_seconds=86400,
        now=100.0,
    )
    assert session.session_id.startswith("ses_")
    assert len(session.session_id) == 4 + 26
    assert store.get_session_by_token(session.session_token, now=100.0) is session

    for idx in range(55):
        cap = _make_capture(f"cap_{idx:026d}", session.session_id)
        store.record_capture(session.session_id, cap)

    assert len(session.captures) == 50
    assert session.current_capture is not None
    assert session.current_capture.capture_id == f"cap_{54:026d}"
    assert store.get_capture(f"cap_{0:026d}") is None
    assert store.get_capture(f"cap_{4:026d}") is None
    assert store.get_capture(f"cap_{5:026d}") is not None
    assert store.get_capture(f"cap_{54:026d}") is not None

    store.record_trigger(session.session_id, triggered_at=200.0)
    assert session.last_trigger_at == 200.0
    assert store.cooldown_remaining_ms(session.session_id, 5000, now=202.0) == 3000
    assert store.cooldown_remaining_ms(session.session_id, 5000, now=205.5) == 0
