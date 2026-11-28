# tools/sim

Python hardware simulator that plays the device side of [CONTRACTS.md](../../CONTRACTS.md) so the backend and dashboard can run and be demoed without ESP32-S31 hardware.

## Scenarios

- `wet_floor`: approaches an obstacle, holds within `< 150 cm` for `1.5 s`, triggers `dwell` analysis with a sample JPEG, and simulates the Q&A window.
- `cooldown`: triggers a capture and then presses the AI button inside the `5 s` cooldown window (verifies #10 local cooldown rejection and backend `429 COOLDOWN_ACTIVE`).
- `clear_path`: streams `4 Hz` telemetry in the `clear` zone (`> 150 cm` and `-1` no-echo) with zero `/vision/analyze` calls.

## Run

```sh
# Against a running backend (default http://localhost:8000)
uv run tools/sim/sim.py --scenario wet_floor
uv run tools/sim/sim.py --scenario cooldown
uv run tools/sim/sim.py --scenario clear_path

# Laptop webcam demo mode (press Enter to trigger AI button capture)
uv run tools/sim/sim.py --webcam
```
