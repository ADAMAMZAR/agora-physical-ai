"""Dashboard SSE stream and capture image endpoints (CONTRACTS.md §4.5)."""

from __future__ import annotations

import asyncio
import hmac
from collections.abc import AsyncIterator

from fastapi import APIRouter, Depends, Header, Query, Request, Response
from fastapi.responses import StreamingResponse

from app.config import Settings
from app.errors import ApiError
from app.sse import SSEBroadcaster, build_snapshot, format_sse_frame
from app.store import SessionStore

router = APIRouter(prefix="/api/v1", tags=["demo"])


def require_demo_key(
    request: Request,
    key: str | None = Query(default=None),
) -> None:
    """Validate ?key=<DEMO_DASHBOARD_KEY> for SSE and capture image endpoints."""
    settings: Settings = request.app.state.settings
    expected = settings.demo_dashboard_key
    if not expected or not key or not hmac.compare_digest(key, expected):
        raise ApiError(
            status_code=401,
            code="INVALID_DEMO_KEY",
            message="Missing or invalid dashboard key.",
        )


@router.get("/demo/stream", dependencies=[Depends(require_demo_key)])
async def demo_stream(
    request: Request,
    device_id: str | None = Query(default=None),
    last_event_id: str | None = Header(default=None, alias="Last-Event-ID"),
) -> StreamingResponse:
    """Stream live snapshot, telemetry, event, capture, transcript, and device events."""
    settings: Settings = request.app.state.settings
    store: SessionStore = request.app.state.store
    broadcaster: SSEBroadcaster = request.app.state.broadcaster

    parsed_last_id: int | None = None
    if last_event_id is not None:
        try:
            parsed_last_id = int(last_event_id)
        except ValueError:
            parsed_last_id = None

    sub = broadcaster.subscribe(device_id=device_id)

    async def event_generator() -> AsyncIterator[str]:
        try:
            if parsed_last_id is not None:
                for ev in broadcaster.replay_since(parsed_last_id, device_id=device_id):
                    yield format_sse_frame(ev.id, ev.event, ev.data)
            else:
                snapshot = build_snapshot(store, device_id=device_id)
                yield format_sse_frame(broadcaster.current_id, "snapshot", snapshot)

            while True:
                if await request.is_disconnected():
                    break
                try:
                    ev = await asyncio.wait_for(
                        sub.queue.get(),
                        timeout=settings.sse_ping_interval_s,
                    )
                    yield format_sse_frame(ev.id, ev.event, ev.data)
                except (TimeoutError, asyncio.TimeoutError):
                    yield ": ping\n\n"
        finally:
            broadcaster.unsubscribe(sub)

    return StreamingResponse(
        event_generator(),
        media_type="text/event-stream",
        headers={
            "Cache-Control": "no-cache",
            "X-Accel-Buffering": "no",
        },
    )


@router.get("/captures/{capture_id}.jpg", dependencies=[Depends(require_demo_key)])
async def get_capture_image(capture_id: str, request: Request) -> Response:
    """Serve an in-memory JPEG capture by capture_id."""
    store: SessionStore = request.app.state.store
    capture = store.get_capture(capture_id)
    if capture is None:
        raise ApiError(
            status_code=404,
            code="CAPTURE_NOT_FOUND",
            message=f"Capture {capture_id} was not found.",
        )
    return Response(content=capture.image_bytes, media_type="image/jpeg")
