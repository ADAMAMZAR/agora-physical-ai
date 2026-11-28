"""Tests for Issue #17: POST /api/v1/sessions/start and bearer auth dependency."""

from __future__ import annotations

import json
import re
import time
from pathlib import Path

from fastapi import Depends
from fastapi.testclient import TestClient

from app.auth import require_session
from app.config import Settings
from app.main import create_app
from app.store import SessionRecord

FIXTURES_DIR = Path(__file__).parent / "fixtures"


def _make_client(device_shared_key: str = "test-device-key") -> tuple[TestClient, object]:
    settings = Settings(_env_file=None, device_shared_key=device_shared_key)
    app = create_app(settings=settings)

    @app.get("/api/v1/_probe-session")
    async def probe_session(
        session: SessionRecord = Depends(require_session),
    ) -> dict[str, str]:
        return {"session_id": session.session_id, "device_id": session.device_id}

    return TestClient(app), app


def test_sessions_start_rejects_wrong_or_missing_device_key() -> None:
    fixture = json.loads(
        (FIXTURES_DIR / "error_invalid_device_key_401.json").read_text()
    )
    client, _ = _make_client("expected-secret")
    payload = {
        "device_id": "ESP32S31-0123456789ABCDEF01234567",
        "firmware_version": "0.1.0",
    }

    missing = client.post("/api/v1/sessions/start", json=payload)
    assert missing.status_code == 401
    assert missing.json()["error"]["code"] == fixture["error"]["code"]
    assert set(missing.json().keys()) == set(fixture.keys())
    assert set(missing.json()["error"].keys()) == set(fixture["error"].keys())

    wrong = client.post(
        "/api/v1/sessions/start",
        json=payload,
        headers={"X-Device-Key": "wrong-secret"},
    )
    assert wrong.status_code == 401
    assert wrong.json()["error"]["code"] == fixture["error"]["code"]

    unconfigured_client, _ = _make_client("")
    unconfigured = unconfigured_client.post(
        "/api/v1/sessions/start",
        json=payload,
        headers={"X-Device-Key": "anything"},
    )
    assert unconfigured.status_code == 401
    assert unconfigured.json()["error"]["code"] == fixture["error"]["code"]


def test_sessions_start_matches_fixture_shape() -> None:
    fixture = json.loads((FIXTURES_DIR / "sessions_start_200.json").read_text())
    client, _ = _make_client("expected-secret")

    resp = client.post(
        "/api/v1/sessions/start",
        json={
            "device_id": "ESP32S31-0123456789ABCDEF01234567",
            "firmware_version": "0.1.0",
        },
        headers={"X-Device-Key": "expected-secret"},
    )
    assert resp.status_code == 200
    body = resp.json()

    assert set(body.keys()) == set(fixture.keys())
    assert re.fullmatch(r"ses_[0-9A-HJKMNP-TV-Z]{26}", body["session_id"])
    assert isinstance(body["session_token"], str) and len(body["session_token"]) >= 16
    assert body["expires_in"] == fixture["expires_in"]
    assert body["config"] == fixture["config"]


def test_bearer_auth_rejects_unknown_malformed_and_expired_tokens() -> None:
    err_fixture = json.loads(
        (FIXTURES_DIR / "error_invalid_session_401.json").read_text()
    )
    client, app = _make_client("expected-secret")

    start = client.post(
        "/api/v1/sessions/start",
        json={
            "device_id": "ESP32S31-0123456789ABCDEF01234567",
            "firmware_version": "0.1.0",
        },
        headers={"X-Device-Key": "expected-secret"},
    )
    assert start.status_code == 200
    session_data = start.json()
    token = session_data["session_token"]

    ok = client.get(
        "/api/v1/_probe-session",
        headers={"Authorization": f"Bearer {token}"},
    )
    assert ok.status_code == 200
    assert ok.json()["session_id"] == session_data["session_id"]

    for header_val in (None, "Basic abc123", "Bearer ", "Bearer unknown-token"):
        headers = {"Authorization": header_val} if header_val is not None else {}
        resp = client.get("/api/v1/_probe-session", headers=headers)
        assert resp.status_code == 401
        assert resp.json()["error"]["code"] == err_fixture["error"]["code"]
        assert set(resp.json().keys()) == set(err_fixture.keys())

    # Expire the session and confirm bearer auth rejects it.
    record = app.state.store.get_session(session_data["session_id"])
    assert record is not None
    record.expires_at = time.monotonic() - 1.0

    expired = client.get(
        "/api/v1/_probe-session",
        headers={"Authorization": f"Bearer {token}"},
    )
    assert expired.status_code == 401
    assert expired.json()["error"]["code"] == err_fixture["error"]["code"]
