"""SSE broadcaster, event formatting, and snapshot builder (CONTRACTS.md §4.5)."""

from __future__ import annotations

import asyncio
import json
from collections import deque
from dataclasses import dataclass
from typing import Any

from app.store import CaptureRecord, SessionRecord, SessionStore


@dataclass(frozen=True, slots=True)
class SSEEvent:
    """Single published SSE event."""

    id: int
    event: str
    data: dict[str, Any]
    device_id: str | None = None


@dataclass(slots=True)
class Subscriber:
    """Connected SSE client subscription."""

    queue: asyncio.Queue[SSEEvent]
    device_id: str | None = None


def format_sse_frame(event_id: int, event_type: str, data: dict[str, Any]) -> str:
    """Format an SSE event frame per CONTRACTS.md §4.5."""
    payload = json.dumps(data, separators=(",", ":"))
    return f"event: {event_type}\nid: {event_id}\ndata: {payload}\n\n"


def format_capture_payload(capture: CaptureRecord) -> dict[str, Any]:
    """Serialize a CaptureRecord into the SSE capture event schema."""
    return {
        "capture_id": capture.capture_id,
        "image_url": f"/api/v1/captures/{capture.capture_id}.jpg",
        "distance_cm": capture.distance_cm,
        "trigger": capture.trigger,
        "is_safe": capture.is_safe,
        "hazard_type": capture.hazard_type,
        "suggested_direction": capture.suggested_direction,
        "spoken_summary": capture.spoken_summary,
        "latency_ms": capture.latency_ms,
        "created_at": capture.created_at.isoformat().replace("+00:00", "Z"),
    }


def build_snapshot(
    store: SessionStore,
    device_id: str | None = None,
) -> dict[str, Any]:
    """Build the initial SSE snapshot event payload from the latest session."""
    session: SessionRecord | None = (
        store.latest_session_for_device(device_id)
        if device_id
        else store.latest_session()
    )
    if session is None:
        return {
            "session_id": None,
            "device_id": device_id,
            "online": False,
            "distance_cm": -1,
            "zone": "clear",
            "state": "IDLE",
            "agent": "none",
            "last_capture": None,
            "transcript": [],
        }

    last_capture = (
        format_capture_payload(session.current_capture)
        if session.current_capture is not None
        else None
    )
    return {
        "session_id": session.session_id,
        "device_id": session.device_id,
        "online": session.online,
        "distance_cm": session.distance_cm,
        "zone": session.zone,
        "state": session.state,
        "agent": session.agent,
        "last_capture": last_capture,
        "transcript": list(session.transcript)[-20:],
    }


class SSEBroadcaster:
    """Fan-out broadcaster with monotonic event IDs and Last-Event-ID replay."""

    def __init__(self, history_limit: int = 200) -> None:
        self._next_id = 1
        self._history: deque[SSEEvent] = deque(maxlen=history_limit)
        self._subscribers: list[Subscriber] = []

    @property
    def current_id(self) -> int:
        """Return the last assigned event ID (0 before any event is published)."""
        return self._next_id - 1

    def publish(
        self,
        event_type: str,
        data: dict[str, Any],
        device_id: str | None = None,
    ) -> int:
        """Publish an event to all matching connected SSE subscribers."""
        event_id = self._next_id
        self._next_id += 1
        ev = SSEEvent(id=event_id, event=event_type, data=data, device_id=device_id)
        self._history.append(ev)

        for sub in list(self._subscribers):
            if sub.device_id is not None and device_id is not None and sub.device_id != device_id:
                continue
            sub.queue.put_nowait(ev)
        return event_id

    def replay_since(
        self, last_event_id: int, device_id: str | None = None
    ) -> list[SSEEvent]:
        """Return buffered events with id > last_event_id matching device_id."""
        events: list[SSEEvent] = []
        for ev in self._history:
            if ev.id <= last_event_id:
                continue
            if device_id is not None and ev.device_id is not None and ev.device_id != device_id:
                continue
            events.append(ev)
        return events

    def subscribe(self, device_id: str | None = None) -> Subscriber:
        """Register a new subscriber queue."""
        sub = Subscriber(queue=asyncio.Queue(), device_id=device_id)
        self._subscribers.append(sub)
        return sub

    def unsubscribe(self, sub: Subscriber) -> None:
        """Remove a subscriber queue."""
        if sub in self._subscribers:
            self._subscribers.remove(sub)
