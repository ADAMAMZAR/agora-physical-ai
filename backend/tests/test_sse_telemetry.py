"""Tests for Issue #21: SSE broadcaster, telemetry ingest, offline watchdog, and captures."""

from __future__ import annotations

import asyncio
import json
import time
from pathlib import Path

import httpx
from fastapi.testclient import TestClient

from app.config import Settings
from app.main import create_app
from app.routes.telemetry import check_offline_sessions
from app.sse import SSEBroadcaster, build_snapshot, format_sse_frame
from app.store import CaptureRecord

FIXTURES_DIR = Path(__file__).parent / "fixtures"
TINY_JPEG = b"\xff\xd8\xff\xe0\x00\x10JFIF\x00\x01\x01\x00\x00\x01\x00\x01\x00\x00\xff\xd9"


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


def test_demo_auth_and_capture_image_serving() -> None:
    app = create_app(
        Settings(
            _env_file=None,
            device_shared_key="dev-key",
            demo_dashboard_key="demo-key",
        )
    )
    client = TestClient(app)
    session_id, _ = _create_session(client)

    cap = CaptureRecord(
        capture_id="cap_01JDX0000000000000000000",
        session_id=session_id,
        image_bytes=TINY_JPEG,
        distance_cm=87,
        trigger="dwell",
        captured_at_ms=1000,
        is_safe=False,
        hazard_type="wet_floor_sign",
        spoken_summary="Wet floor sign one meter ahead. Step right.",
        suggested_direction="right",
        latency_ms=420,
    )
    app.state.store.record_capture(session_id, cap)

    unauth_stream = client.get("/api/v1/demo/stream")
    assert unauth_stream.status_code == 401
    assert unauth_stream.json()["error"]["code"] == "INVALID_DEMO_KEY"

    unauth_img = client.get(f"/api/v1/captures/{cap.capture_id}.jpg")
    assert unauth_img.status_code == 401

    ok_img = client.get(f"/api/v1/captures/{cap.capture_id}.jpg?key=demo-key")
    assert ok_img.status_code == 200
    assert ok_img.headers["content-type"].startswith("image/jpeg")
    assert ok_img.content == TINY_JPEG

    missing_img = client.get("/api/v1/captures/cap_missing.jpg?key=demo-key")
    assert missing_img.status_code == 404
    assert missing_img.json()["error"]["code"] == "CAPTURE_NOT_FOUND"


def test_telemetry_204_relays_events_and_marks_offline_after_silence() -> None:
    telemetry_fixture = json.loads((FIXTURES_DIR / "sse_telemetry.json").read_text())
    event_fixture = json.loads((FIXTURES_DIR / "sse_event.json").read_text())
    device_fixture = json.loads((FIXTURES_DIR / "sse_device_offline.json").read_text())

    app = create_app(
        Settings(
            _env_file=None,
            device_shared_key="dev-key",
            demo_dashboard_key="demo-key",
        )
    )
    client = TestClient(app)
    session_id, token = _create_session(client)
    sub = app.state.broadcaster.subscribe()

    resp = client.post(
        "/api/v1/telemetry",
        json={
            "session_id": session_id,
            "ts_ms": 123456,
            "distance_cm": 87,
            "zone": "hazard",
            "state": "IDLE",
            "agent": "none",
            "event": "CAPTURE_TRIGGERED:dwell",
            "rssi": -61,
        },
        headers={"Authorization": f"Bearer {token}"},
    )
    assert resp.status_code == 204
    assert resp.content == b""

    ev_tel = sub.queue.get_nowait()
    assert ev_tel.event == "telemetry"
    assert set(ev_tel.data.keys()) == set(telemetry_fixture.keys())

    ev_one_shot = sub.queue.get_nowait()
    assert ev_one_shot.event == "event"
    assert set(ev_one_shot.data.keys()) == set(event_fixture.keys())
    assert ev_one_shot.data["name"] == "CAPTURE_TRIGGERED:dwell"

    # Simulate 3 s of telemetry silence.
    session = app.state.store.get_session(session_id)
    assert session is not None and session.last_telemetry_at is not None
    future = session.last_telemetry_at + 3.1
    offline_ids = check_offline_sessions(
        app.state.store,
        app.state.broadcaster,
        offline_timeout_s=3.0,
        now=future,
    )
    assert offline_ids == [session_id]
    assert session.online is False

    ev_offline = sub.queue.get_nowait()
    assert ev_offline.event == "device"
    assert ev_offline.data == device_fixture

    app.state.broadcaster.unsubscribe(sub)


def test_two_concurrent_sse_clients_receive_identical_events_and_last_event_id_replays() -> None:
    broadcaster = SSEBroadcaster()
    sub1 = broadcaster.subscribe()
    sub2 = broadcaster.subscribe()

    id1 = broadcaster.publish("telemetry", {"ts_ms": 1, "distance_cm": 95, "zone": "hazard", "state": "IDLE", "agent": "none", "rssi": -60})
    id2 = broadcaster.publish("event", {"ts_ms": 2, "name": "QA_OPENED"})
    id3 = broadcaster.publish("transcript", {"capture_id": "cap_1", "role": "assistant", "text": "Clear ahead.", "final": True, "ts": "2026-11-28T05:00:01Z"})

    async def drain(sub):
        return [
            format_sse_frame(ev.id, ev.event, ev.data)
            for ev in (
                await sub.queue.get(),
                await sub.queue.get(),
                await sub.queue.get(),
            )
        ]

    frames1, frames2 = asyncio.run(_gather_drains(drain(sub1), drain(sub2)))
    assert frames1 == frames2
    assert id1 == 1 and id2 == 2 and id3 == 3

    replayed = broadcaster.replay_since(id1)
    assert [ev.id for ev in replayed] == [id2, id3]


async def _gather_drains(coro1, coro2):
    return await asyncio.gather(coro1, coro2)


def test_snapshot_shape_matches_fixture() -> None:
    snapshot_fixture = json.loads((FIXTURES_DIR / "sse_snapshot.json").read_text())
    app = create_app(
        Settings(
            _env_file=None,
            device_shared_key="dev-key",
            demo_dashboard_key="demo-key",
        )
    )
    session = app.state.store.create_session(
        device_id="ESP32S31-0123456789ABCDEF01234567",
        firmware_version="0.1.0",
        ttl_seconds=86400,
        now=time.monotonic(),
    )
    snap = build_snapshot(app.state.store, device_id=session.device_id)
    assert set(snap.keys()) == set(snapshot_fixture.keys())


def test_http_demo_stream_emits_snapshot_ping_and_last_event_id_replay() -> None:
    async def run() -> None:
        app = create_app(
            Settings(
                _env_file=None,
                device_shared_key="dev-key",
                demo_dashboard_key="demo-key",
                sse_ping_interval_s=0.05,
                telemetry_offline_timeout_s=30.0,
            )
        )
        transport = httpx.ASGITransport(app=app)
        async with httpx.AsyncClient(
            transport=transport, base_url="http://testserver"
        ) as client:
            async with client.stream(
                "GET", "/api/v1/demo/stream?key=demo-key"
            ) as stream:
                assert stream.status_code == 200
                lines = []
                async for line in stream.aiter_lines():
                    lines.append(line)
                    if line == ": ping":
                        break
                joined = "\n".join(lines)
                assert "event: snapshot" in joined
                assert ": ping" in joined

            ev_id = app.state.broadcaster.publish(
                "event", {"ts_ms": 999, "name": "QA_OPENED"}
            )
            async with client.stream(
                "GET",
                "/api/v1/demo/stream?key=demo-key",
                headers={"Last-Event-ID": str(ev_id - 1)},
            ) as replay_stream:
                assert replay_stream.status_code == 200
                replay_lines = []
                async for line in replay_stream.aiter_lines():
                    replay_lines.append(line)
                    if line == "" and len(replay_lines) >= 3:
                        break
                replay_text = "\n".join(replay_lines)
                assert f"id: {ev_id}" in replay_text
                assert "event: event" in replay_text
                assert "QA_OPENED" in replay_text

    asyncio.run(run())

