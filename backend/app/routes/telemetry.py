"""Telemetry ingest and 3 s offline watchdog (CONTRACTS.md §4.3 & §4.5)."""

from __future__ import annotations

import asyncio
import time
from typing import Literal

from fastapi import APIRouter, Depends, Request, Response
from pydantic import BaseModel

from app.auth import require_session
from app.errors import ApiError
from app.sse import SSEBroadcaster
from app.store import SessionRecord, SessionStore

router = APIRouter(prefix="/api/v1", tags=["telemetry"])


class TelemetryRequest(BaseModel):
    """4 Hz device telemetry payload."""

    session_id: str
    ts_ms: int
    distance_cm: int
    zone: Literal["clear", "hazard", "critical"]
    state: str
    agent: Literal["none", "listening", "thinking", "speaking"]
    event: str | None = None
    rssi: int | None = None


@router.post("/telemetry", status_code=204)
async def ingest_telemetry(
    payload: TelemetryRequest,
    request: Request,
    session: SessionRecord = Depends(require_session),
) -> Response:
    """Update session state and relay telemetry and one-shot events to SSE."""
    if payload.session_id != session.session_id:
        raise ApiError(
            status_code=401,
            code="INVALID_SESSION",
            message="session_id does not match authenticated session.",
        )

    broadcaster: SSEBroadcaster = request.app.state.broadcaster
    was_offline = not session.online

    session.distance_cm = payload.distance_cm
    session.zone = payload.zone
    session.state = payload.state
    session.agent = payload.agent
    session.rssi = payload.rssi
    session.last_telemetry_at = time.monotonic()
    session.online = True

    if was_offline:
        broadcaster.publish(
            "device",
            {"online": True, "reason": "telemetry_resumed"},
            device_id=session.device_id,
        )

    broadcaster.publish(
        "telemetry",
        {
            "ts_ms": payload.ts_ms,
            "distance_cm": payload.distance_cm,
            "zone": payload.zone,
            "state": payload.state,
            "agent": payload.agent,
            "rssi": payload.rssi,
        },
        device_id=session.device_id,
    )

    if payload.event is not None:
        broadcaster.publish(
            "event",
            {"ts_ms": payload.ts_ms, "name": payload.event},
            device_id=session.device_id,
        )

    return Response(status_code=204)


def check_offline_sessions(
    store: SessionStore,
    broadcaster: SSEBroadcaster,
    offline_timeout_s: float,
    now: float | None = None,
) -> list[str]:
    """Mark silent sessions offline and emit SSE device events."""
    current = time.monotonic() if now is None else now
    went_offline: list[str] = []
    for session in store.active_sessions(now=current):
        if (
            session.online
            and session.last_telemetry_at is not None
            and (current - session.last_telemetry_at) >= offline_timeout_s
        ):
            session.online = False
            broadcaster.publish(
                "device",
                {"online": False, "reason": "telemetry_timeout"},
                device_id=session.device_id,
            )
            went_offline.append(session.session_id)
    return went_offline


async def telemetry_watchdog_loop(
    store: SessionStore,
    broadcaster: SSEBroadcaster,
    offline_timeout_s: float,
    check_interval_s: float,
) -> None:
    """Periodically check active sessions for telemetry silence."""
    while True:
        await asyncio.sleep(check_interval_s)
        check_offline_sessions(store, broadcaster, offline_timeout_s)
