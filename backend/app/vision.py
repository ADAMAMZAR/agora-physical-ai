"""Vision LLM client, strict schema validation, and output clamping (CONTRACTS.md §4.2)."""

from __future__ import annotations

import asyncio
import base64
import json
import re
from typing import Any, Literal, Protocol

import httpx
from pydantic import BaseModel, Field

from app.config import Settings

ALLOWED_HAZARD_TYPES: tuple[str, ...] = (
    "none",
    "person",
    "vehicle",
    "bicycle",
    "stairs_down",
    "stairs_up",
    "curb",
    "door",
    "wall",
    "pole",
    "furniture",
    "wet_floor_sign",
    "sign",
    "hole",
    "vegetation",
    "animal",
    "other",
)

ALLOWED_DIRECTIONS: tuple[str, ...] = (
    "forward",
    "slight_left",
    "left",
    "slight_right",
    "right",
    "stop",
    "turn_around",
)

HazardType = Literal[
    "none",
    "person",
    "vehicle",
    "bicycle",
    "stairs_down",
    "stairs_up",
    "curb",
    "door",
    "wall",
    "pole",
    "furniture",
    "wet_floor_sign",
    "sign",
    "hole",
    "vegetation",
    "animal",
    "other",
]

SuggestedDirection = Literal[
    "forward",
    "slight_left",
    "left",
    "slight_right",
    "right",
    "stop",
    "turn_around",
]

VISION_SYSTEM_PROMPT = (
    "You are a real-time mobility assistant for a blind or low-vision user. "
    "Analyze the single forward-facing camera frame and optional ultrasonic distance. "
    "Return ONLY valid JSON with keys: is_safe (boolean), hazard_type (one of: "
    + ", ".join(ALLOWED_HAZARD_TYPES)
    + "), spoken_summary (plain English, max 20 words, distances in meters or steps, "
    "ending with a clear action), and suggested_direction (one of: "
    + ", ".join(ALLOWED_DIRECTIONS)
    + ")."
)

VISION_RESPONSE_SCHEMA: dict[str, Any] = {
    "type": "object",
    "additionalProperties": False,
    "required": ["is_safe", "hazard_type", "spoken_summary", "suggested_direction"],
    "properties": {
        "is_safe": {"type": "boolean"},
        "hazard_type": {"type": "string", "enum": list(ALLOWED_HAZARD_TYPES)},
        "spoken_summary": {"type": "string"},
        "suggested_direction": {"type": "string", "enum": list(ALLOWED_DIRECTIONS)},
    },
}

FALLBACK_SPOKEN_SUMMARY = "I could not see clearly. Please scan again."


class VisionAnalysisResult(BaseModel):
    """Validated and clamped output from the vision LLM."""

    is_safe: bool
    hazard_type: HazardType
    spoken_summary: str = Field(min_length=1)
    suggested_direction: SuggestedDirection


class VisionAnalyzer(Protocol):
    """Protocol for vision analysis implementations."""

    async def analyze(
        self,
        *,
        image_bytes: bytes,
        distance_cm: int,
        trigger: str,
    ) -> VisionAnalysisResult: ...


class VisionTimeoutError(Exception):
    """Raised when the vision LLM call exceeds VISION_TIMEOUT_MS."""


class VisionUpstreamError(Exception):
    """Raised when the vision LLM fails or returns unparseable output."""


def truncate_words(text: str, max_words: int = 20) -> str:
    """Truncate text to at most max_words whitespace-delimited words."""
    words = text.strip().split()
    if len(words) <= max_words:
        return " ".join(words)
    return " ".join(words[:max_words])


def parse_and_clamp_vision_payload(raw_text: str) -> VisionAnalysisResult:
    """Parse JSON from the model, clamp unknown enums, and enforce 20-word summary."""
    cleaned = raw_text.strip()
    fence_match = re.match(r"^```(?:json)?\s*(.*?)\s*```$", cleaned, flags=re.DOTALL)
    if fence_match:
        cleaned = fence_match.group(1).strip()

    try:
        data = json.loads(cleaned)
    except json.JSONDecodeError as exc:
        raise VisionUpstreamError(f"Invalid vision JSON: {exc}") from exc

    if not isinstance(data, dict):
        raise VisionUpstreamError("Vision response JSON must be an object.")

    raw_hazard = str(data.get("hazard_type", "other")).strip()
    hazard_type = raw_hazard if raw_hazard in ALLOWED_HAZARD_TYPES else "other"

    raw_direction = str(data.get("suggested_direction", "stop")).strip()
    suggested_direction = (
        raw_direction if raw_direction in ALLOWED_DIRECTIONS else "stop"
    )

    summary = truncate_words(str(data.get("spoken_summary", "")), max_words=20)
    if not summary:
        summary = FALLBACK_SPOKEN_SUMMARY

    return VisionAnalysisResult(
        is_safe=bool(data.get("is_safe", False)),
        hazard_type=hazard_type,  # type: ignore[arg-type]
        spoken_summary=summary,
        suggested_direction=suggested_direction,  # type: ignore[arg-type]
    )


class OpenAICompatibleVisionAnalyzer:
    """Calls an OpenAI-compatible Chat Completions endpoint with vision input."""

    def __init__(
        self,
        settings: Settings,
        client: httpx.AsyncClient | None = None,
    ) -> None:
        self._settings = settings
        self._client = client

    async def analyze(
        self,
        *,
        image_bytes: bytes,
        distance_cm: int,
        trigger: str,
    ) -> VisionAnalysisResult:
        if not self._settings.vision_configured:
            raise VisionUpstreamError(
                "VISION_API_KEY and VISION_MODEL must be configured."
            )

        timeout_s = max(0.05, self._settings.vision_timeout_ms / 1000.0)
        b64_jpeg = base64.b64encode(image_bytes).decode("ascii")
        distance_note = (
            "Ultrasonic distance: no echo (-1 cm)."
            if distance_cm < 0
            else f"Ultrasonic distance: {distance_cm} cm."
        )

        payload: dict[str, Any] = {
            "model": self._settings.vision_model,
            "temperature": 0.1,
            "max_tokens": 180,
            "response_format": {
                "type": "json_schema",
                "json_schema": {
                    "name": "mobility_vision_analysis",
                    "strict": True,
                    "schema": VISION_RESPONSE_SCHEMA,
                },
            },
            "messages": [
                {"role": "system", "content": VISION_SYSTEM_PROMPT},
                {
                    "role": "user",
                    "content": [
                        {
                            "type": "text",
                            "text": (
                                f"Trigger: {trigger}. {distance_note} "
                                "Identify any hazard and give the next safe action."
                            ),
                        },
                        {
                            "type": "image_url",
                            "image_url": {"url": f"data:image/jpeg;base64,{b64_jpeg}"},
                        },
                    ],
                },
            ],
        }

        url = f"{self._settings.vision_api_base.rstrip('/')}/chat/completions"
        headers = {
            "Authorization": f"Bearer {self._settings.vision_api_key}",
            "Content-Type": "application/json",
        }

        async def _post() -> httpx.Response:
            if self._client is not None:
                return await self._client.post(url, json=payload, headers=headers)
            async with httpx.AsyncClient(timeout=timeout_s) as client:
                return await client.post(url, json=payload, headers=headers)

        try:
            resp = await asyncio.wait_for(_post(), timeout=timeout_s)
        except (TimeoutError, asyncio.TimeoutError, httpx.TimeoutException) as exc:
            raise VisionTimeoutError(
                f"Vision model timed out after {self._settings.vision_timeout_ms} ms."
            ) from exc
        except httpx.HTTPError as exc:
            raise VisionUpstreamError(f"Vision HTTP error: {exc}") from exc

        if resp.status_code >= 400:
            raise VisionUpstreamError(
                f"Vision provider returned HTTP {resp.status_code}."
            )

        try:
            content = resp.json()["choices"][0]["message"]["content"]
        except (KeyError, IndexError, TypeError, ValueError) as exc:
            raise VisionUpstreamError("Malformed vision completion response.") from exc

        return parse_and_clamp_vision_payload(str(content))
