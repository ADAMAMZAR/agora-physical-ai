"""Vision analysis endpoint (CONTRACTS.md §4.2)."""

from __future__ import annotations

import time
from typing import Literal

from fastapi import APIRouter, Depends, File, Form, Request, UploadFile
from pydantic import BaseModel

from app.auth import require_session
from app.config import Settings
from app.errors import ApiError
from app.store import CaptureRecord, SessionRecord, SessionStore, generate_ulid
from app.vision import (
    FALLBACK_SPOKEN_SUMMARY,
    OpenAICompatibleVisionAnalyzer,
    VisionAnalyzer,
    VisionTimeoutError,
    VisionUpstreamError,
)

MAX_FRAME_BYTES = 80 * 1024

router = APIRouter(prefix="/api/v1", tags=["vision"])


class VisionAnalyzeResponse(BaseModel):
    """Response body for POST /api/v1/vision/analyze."""

    capture_id: str
    is_safe: bool
    hazard_type: str
    spoken_summary: str
    suggested_direction: str
    latency_ms: int


def _resolve_analyzer(request: Request) -> VisionAnalyzer:
    analyzer = getattr(request.app.state, "vision_analyzer", None)
    if analyzer is not None:
        return analyzer
    settings: Settings = request.app.state.settings
    return OpenAICompatibleVisionAnalyzer(settings)


@router.post("/vision/analyze", response_model=VisionAnalyzeResponse)
async def analyze_vision(
    request: Request,
    session_id: str = Form(...),
    distance_cm: int = Form(...),
    trigger: Literal["dwell", "button"] = Form(...),
    captured_at_ms: int = Form(...),
    frame: UploadFile = File(...),
    session: SessionRecord = Depends(require_session),
) -> VisionAnalyzeResponse:
    """Analyze a Tier 2 JPEG capture, enforce cooldown, and store the capture."""
    settings: Settings = request.app.state.settings
    store: SessionStore = request.app.state.store

    if session_id != session.session_id:
        raise ApiError(
            status_code=401,
            code="INVALID_SESSION",
            message="session_id does not match authenticated session.",
        )

    image_bytes = await frame.read(MAX_FRAME_BYTES + 1)
    if len(image_bytes) > MAX_FRAME_BYTES:
        raise ApiError(
            status_code=413,
            code="FRAME_TOO_LARGE",
            message="Uploaded JPEG frame exceeds the 80 KB limit.",
        )

    remaining_ms = store.cooldown_remaining_ms(
        session.session_id,
        settings.tier2_cooldown_ms,
    )
    if remaining_ms > 0:
        raise ApiError(
            status_code=429,
            code="COOLDOWN_ACTIVE",
            message="Tier 2 analysis cooldown is active; wait before retrying.",
            extra={"retry_after_ms": remaining_ms},
        )

    store.record_trigger(session.session_id)
    capture_id = generate_ulid("cap_")
    started_at = time.monotonic()
    analyzer = _resolve_analyzer(request)

    try:
        result = await analyzer.analyze(
            image_bytes=image_bytes,
            distance_cm=distance_cm,
            trigger=trigger,
        )
    except VisionTimeoutError as exc:
        elapsed_ms = int((time.monotonic() - started_at) * 1000)
        raise ApiError(
            status_code=504,
            code="VISION_TIMEOUT",
            message=str(exc),
            extra={
                "capture_id": capture_id,
                "is_safe": False,
                "hazard_type": "other",
                "spoken_summary": FALLBACK_SPOKEN_SUMMARY,
                "suggested_direction": "stop",
                "latency_ms": elapsed_ms,
            },
        ) from exc
    except VisionUpstreamError as exc:
        raise ApiError(
            status_code=502,
            code="VISION_UPSTREAM_ERROR",
            message=str(exc),
        ) from exc

    latency_ms = int((time.monotonic() - started_at) * 1000)
    capture = CaptureRecord(
        capture_id=capture_id,
        session_id=session.session_id,
        image_bytes=image_bytes,
        distance_cm=distance_cm,
        trigger=trigger,
        captured_at_ms=captured_at_ms,
        is_safe=result.is_safe,
        hazard_type=result.hazard_type,
        spoken_summary=result.spoken_summary,
        suggested_direction=result.suggested_direction,
        latency_ms=latency_ms,
    )
    store.record_capture(session.session_id, capture)

    return VisionAnalyzeResponse(
        capture_id=capture.capture_id,
        is_safe=capture.is_safe,
        hazard_type=capture.hazard_type,
        spoken_summary=capture.spoken_summary,
        suggested_direction=capture.suggested_direction,
        latency_ms=capture.latency_ms,
    )
