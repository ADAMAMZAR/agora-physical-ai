"""Authentication dependencies for device key and bearer session tokens."""

from __future__ import annotations

import hmac

from fastapi import Header, Request

from app.config import Settings
from app.errors import ApiError
from app.store import SessionRecord, SessionStore


def require_device_key(
    request: Request,
    x_device_key: str | None = Header(default=None, alias="X-Device-Key"),
) -> None:
    """Validate X-Device-Key on POST /api/v1/sessions/start."""
    settings: Settings = request.app.state.settings
    expected = settings.device_shared_key
    if not expected or not x_device_key or not hmac.compare_digest(x_device_key, expected):
        raise ApiError(
            status_code=401,
            code="INVALID_DEVICE_KEY",
            message="Missing or invalid X-Device-Key header.",
        )


def require_session(
    request: Request,
    authorization: str | None = Header(default=None, alias="Authorization"),
) -> SessionRecord:
    """Validate Authorization: Bearer <session_token> and return active session."""
    if not authorization:
        raise ApiError(
            status_code=401,
            code="INVALID_SESSION",
            message="Session token is missing, expired, or unknown.",
        )

    scheme, sep, token = authorization.partition(" ")
    if sep != " " or scheme.lower() != "bearer" or not token.strip():
        raise ApiError(
            status_code=401,
            code="INVALID_SESSION",
            message="Session token is missing, expired, or unknown.",
        )

    store: SessionStore = request.app.state.store
    session = store.get_session_by_token(token.strip())
    if session is None:
        raise ApiError(
            status_code=401,
            code="INVALID_SESSION",
            message="Session token is missing, expired, or unknown.",
        )
    return session
