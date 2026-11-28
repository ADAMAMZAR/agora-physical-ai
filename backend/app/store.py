"""In-memory session, capture, and trigger cooldown store."""

from __future__ import annotations

import os
import secrets
import time
from collections import deque
from dataclasses import dataclass, field
from datetime import UTC, datetime

_CROCKFORD_BASE32 = "0123456789ABCDEFGHJKMNPQRSTVWXYZ"


def generate_ulid(prefix: str = "") -> str:
    """Generate a 26-character Crockford Base32 ULID with an optional prefix."""
    timestamp_ms = time.time_ns() // 1_000_000
    rand_int = int.from_bytes(os.urandom(10), "big")
    value = (timestamp_ms << 80) | rand_int

    chars = ["0"] * 26
    for idx in range(25, -1, -1):
        chars[idx] = _CROCKFORD_BASE32[value & 0x1F]
        value >>= 5
    return f"{prefix}{''.join(chars)}"


@dataclass(slots=True)
class CaptureRecord:
    """Single Tier 2 capture and vision analysis result."""

    capture_id: str
    session_id: str
    image_bytes: bytes
    distance_cm: int
    trigger: str
    captured_at_ms: int
    is_safe: bool
    hazard_type: str
    spoken_summary: str
    suggested_direction: str
    latency_ms: int
    created_at: datetime = field(default_factory=lambda: datetime.now(UTC))


@dataclass(slots=True)
class SessionRecord:
    """Active device session state held in memory."""

    session_id: str
    device_id: str
    firmware_version: str
    session_token: str
    created_at: float
    expires_at: float
    current_capture: CaptureRecord | None = None
    captures: deque[CaptureRecord] = field(default_factory=lambda: deque(maxlen=50))
    last_trigger_at: float | None = None
    online: bool = True
    distance_cm: int = -1
    zone: str = "clear"
    state: str = "IDLE"
    agent: str = "none"
    rssi: int | None = None
    last_telemetry_at: float | None = None
    transcript: deque[dict[str, object]] = field(
        default_factory=lambda: deque(maxlen=50)
    )


class SessionStore:
    """In-memory store for sessions, current/last-50 captures, and trigger timestamps."""

    def __init__(self, max_captures: int = 50) -> None:
        self._max_captures = max_captures
        self._sessions: dict[str, SessionRecord] = {}
        self._token_to_session_id: dict[str, str] = {}
        self._captures: dict[str, CaptureRecord] = {}
        self._capture_order: deque[str] = deque()

    def create_session(
        self,
        device_id: str,
        firmware_version: str,
        ttl_seconds: int,
        now: float | None = None,
    ) -> SessionRecord:
        """Create and index a new device session with an opaque bearer token."""
        current = time.monotonic() if now is None else now
        session_id = generate_ulid("ses_")
        token = secrets.token_urlsafe(32)
        record = SessionRecord(
            session_id=session_id,
            device_id=device_id,
            firmware_version=firmware_version,
            session_token=token,
            created_at=current,
            expires_at=current + ttl_seconds,
            captures=deque(maxlen=self._max_captures),
        )
        self._sessions[session_id] = record
        self._token_to_session_id[token] = session_id
        return record

    def get_session(self, session_id: str) -> SessionRecord | None:
        """Look up a session by ID without token validation."""
        return self._sessions.get(session_id)

    def get_session_by_token(
        self, token: str, now: float | None = None
    ) -> SessionRecord | None:
        """Return the session for an active token, or None if unknown or expired."""
        session_id = self._token_to_session_id.get(token)
        if session_id is None:
            return None
        record = self._sessions.get(session_id)
        if record is None:
            return None
        current = time.monotonic() if now is None else now
        if current >= record.expires_at:
            return None
        return record

    def latest_session(self) -> SessionRecord | None:
        """Return the most recently created session, if any."""
        if not self._sessions:
            return None
        return next(reversed(self._sessions.values()))

    def latest_session_for_device(self, device_id: str) -> SessionRecord | None:
        """Return the most recently created session for a given device_id."""
        for record in reversed(list(self._sessions.values())):
            if record.device_id == device_id:
                return record
        return None

    def active_sessions(self, now: float | None = None) -> list[SessionRecord]:
        """Return all non-expired sessions."""
        current = time.monotonic() if now is None else now
        return [
            record for record in self._sessions.values() if current < record.expires_at
        ]

    def record_capture(self, session_id: str, capture: CaptureRecord) -> None:
        """Set current_capture and append to bounded last-50 capture history."""
        session = self._sessions.get(session_id)
        if session is None:
            raise KeyError(f"Unknown session_id: {session_id}")

        session.current_capture = capture
        session.captures.append(capture)

        self._captures[capture.capture_id] = capture
        self._capture_order.append(capture.capture_id)
        while len(self._capture_order) > self._max_captures:
            evicted_id = self._capture_order.popleft()
            self._captures.pop(evicted_id, None)

    def get_capture(self, capture_id: str) -> CaptureRecord | None:
        """Return a stored capture by ID if still retained in memory."""
        return self._captures.get(capture_id)

    def record_trigger(
        self, session_id: str, triggered_at: float | None = None
    ) -> float:
        """Record the timestamp of the latest Tier 2 trigger for cooldown checks."""
        session = self._sessions.get(session_id)
        if session is None:
            raise KeyError(f"Unknown session_id: {session_id}")
        ts = time.monotonic() if triggered_at is None else triggered_at
        session.last_trigger_at = ts
        return ts

    def cooldown_remaining_ms(
        self,
        session_id: str,
        cooldown_ms: int,
        now: float | None = None,
    ) -> int:
        """Return remaining Tier 2 cooldown in milliseconds (0 when ready)."""
        session = self._sessions.get(session_id)
        if session is None or session.last_trigger_at is None:
            return 0
        current = time.monotonic() if now is None else now
        elapsed_ms = (current - session.last_trigger_at) * 1000.0
        remaining = int(cooldown_ms - elapsed_ms)
        return max(0, remaining)
