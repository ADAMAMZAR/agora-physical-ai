"""Device session lifecycle endpoints (CONTRACTS.md §4.1)."""

from __future__ import annotations

from fastapi import APIRouter, Depends, Request
from pydantic import BaseModel, Field

from app.auth import require_device_key
from app.config import Settings
from app.store import SessionStore

router = APIRouter(prefix="/api/v1", tags=["sessions"])


class SessionStartRequest(BaseModel):
    """Request body for POST /api/v1/sessions/start."""

    device_id: str = Field(min_length=1)
    firmware_version: str = Field(min_length=1)


class SessionConfigResponse(BaseModel):
    """Session timing parameters returned to firmware."""

    tier2_cooldown_ms: int
    qa_window_ms: int


class SessionStartResponse(BaseModel):
    """Response body for POST /api/v1/sessions/start."""

    session_id: str
    session_token: str
    expires_in: int
    config: SessionConfigResponse


@router.post(
    "/sessions/start",
    response_model=SessionStartResponse,
    dependencies=[Depends(require_device_key)],
)
async def start_session(
    payload: SessionStartRequest,
    request: Request,
) -> SessionStartResponse:
    """Authenticate a device with X-Device-Key and issue a bearer session token."""
    settings: Settings = request.app.state.settings
    store: SessionStore = request.app.state.store

    record = store.create_session(
        device_id=payload.device_id,
        firmware_version=payload.firmware_version,
        ttl_seconds=settings.session_ttl_seconds,
    )
    return SessionStartResponse(
        session_id=record.session_id,
        session_token=record.session_token,
        expires_in=settings.session_ttl_seconds,
        config=SessionConfigResponse(
            tier2_cooldown_ms=settings.tier2_cooldown_ms,
            qa_window_ms=settings.qa_window_ms,
        ),
    )
