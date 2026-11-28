"""Offline/live evaluation runner for 10 images in backend/tests/images/ (Issue #18)."""

from __future__ import annotations

import asyncio
import statistics
import sys
import time
from pathlib import Path

from app.config import get_settings
from app.vision import OpenAICompatibleVisionAnalyzer

IMAGES_DIR = Path(__file__).parent / "images"


async def main() -> int:
    images = sorted(
        p for p in IMAGES_DIR.glob("*") if p.suffix.lower() in {".jpg", ".jpeg", ".png"}
    )
    if not images:
        print(f"No images found in {IMAGES_DIR}.")
        return 1

    settings = get_settings()
    analyzer = OpenAICompatibleVisionAnalyzer(settings)
    latencies: list[int] = []

    print("| Image | Safe | Hazard | Direction | Words | Latency (ms) | Summary |")
    print("|---|---|---|---|---|---|---|")
    for path in images:
        t0 = time.monotonic()
        res = await analyzer.analyze(
            image_bytes=path.read_bytes(),
            distance_cm=100,
            trigger="dwell",
        )
        ms = int((time.monotonic() - t0) * 1000)
        words = len(res.spoken_summary.split())
        latencies.append(ms)
        print(
            f"| {path.name} | {res.is_safe} | {res.hazard_type} | "
            f"{res.suggested_direction} | {words} | {ms} | {res.spoken_summary} |"
        )

    p50 = statistics.median(latencies)
    print(f"\np50 latency: {p50:.0f} ms across {len(images)} images")
    return 0


if __name__ == "__main__":
    raise SystemExit(asyncio.run(main()))
