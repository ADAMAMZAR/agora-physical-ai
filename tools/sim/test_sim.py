"""Unit tests for tools/sim trigger engine and scripted scenarios."""

from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))

from sim import (  # noqa: E402
    MAX_JPEG_BYTES,
    TrigResult,
    TriggerEngine,
    build_scenario,
    classify_zone,
    make_sample_jpeg,
)


def test_dwell_and_cooldown_match_issue_10_rules() -> None:
    eng = TriggerEngine()
    # 1499 ms below 150 cm should not fire; 1500 ms should fire TRIG_DWELL.
    assert eng.step(0, 100, False) == TrigResult.NONE
    assert eng.step(1499, 100, False) == TrigResult.NONE
    assert eng.step(1500, 100, False) == TrigResult.DWELL

    # Button inside 5 s cooldown returns COOLDOWN_REJECTED on release.
    assert eng.step(2000, 100, True) == TrigResult.NONE
    assert eng.step(2100, 100, False) == TrigResult.COOLDOWN_REJECTED

    # After 3 misses (> grace_reads=2), path clears and re-arms.
    for t in (2200, 2250, 2300):
        assert eng.step(t, -1, False) == TrigResult.NONE

    # After cooldown expires (1500 + 5000 = 6500), dwell fires again.
    assert eng.step(6600, 90, False) == TrigResult.NONE
    assert eng.step(8100, 90, False) == TrigResult.DWELL


def test_scenarios_and_sample_jpeg() -> None:
    wet = build_scenario("wet_floor")
    eng = TriggerEngine()
    results = [eng.step(i * 250, s.distance_cm, s.button_down) for i, s in enumerate(wet)]
    assert TrigResult.DWELL in results

    cooldown = build_scenario("cooldown")
    eng2 = TriggerEngine()
    results2 = [
        eng2.step(i * 250, s.distance_cm, s.button_down) for i, s in enumerate(cooldown)
    ]
    assert TrigResult.BUTTON in results2
    assert TrigResult.COOLDOWN_REJECTED in results2

    clear = build_scenario("clear_path")
    eng3 = TriggerEngine()
    results3 = [
        eng3.step(i * 250, s.distance_cm, s.button_down) for i, s in enumerate(clear)
    ]
    assert all(r == TrigResult.NONE for r in results3)

    jpg = make_sample_jpeg("wet_floor", 90)
    assert jpg.startswith(b"\xff\xd8")
    assert len(jpg) <= MAX_JPEG_BYTES
    assert classify_zone(200) == "clear"
    assert classify_zone(90) == "hazard"
    assert classify_zone(30) == "critical"
    assert classify_zone(-1) == "clear"
