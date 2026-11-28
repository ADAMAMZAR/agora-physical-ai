# agora-physical-ai

AI mobility assistant for blind and visually impaired users, built for Physical AI Hackathon Malaysia 2026. It runs on the ESP-Mosaico CoreBoard V1.2 (ESP32-S31), its DVP camera, and an HC-SR04 ultrasonic sensor. Voice runs on Agora Agent Studio, and a FastAPI backend handles the vision analysis.

- **Tier 1 (on device, under 50 ms):** the ultrasonic sensor drives a parking-sensor style beep. It makes no network calls.
- **Tier 2 (cloud, 2–4 s):** when the user stops near an obstacle, or presses the AI Button, the device takes a camera frame. The backend runs a vision LLM on it, and the Agent Studio bot speaks a short summary. The user then has 10 seconds for follow-up questions.

## Docs

- [CONTRACTS.md](CONTRACTS.md): pinout, REST API, Signaling and SSE contracts. All tracks build against this file.
- [PLAN.md](PLAN.md): the phased plan and the issue breakdown.

## Layout

| Path | What |
|---|---|
| [firmware/](firmware/) | ESP-IDF v6.1 project, target `esp32s31`. Seeded from [junlon2006/mybot-esp32s31](https://github.com/junlon2006/mybot-esp32s31) @ `81b3470` (Apache-2.0); see `firmware/LICENSE` and `firmware/THIRD_PARTY_NOTICES.md`. |
| [backend/](backend/) | FastAPI service |
| [dashboard/](dashboard/) | Judge demo dashboard (Vite + React + Tailwind) |
| [tools/sim/](tools/sim/) | Hardware simulator |
| [docs/](docs/) | Agent Studio configuration, test results, demo runbook |

## Build firmware

The `-D` arguments are quoted so that PowerShell passes them through unchanged.

```sh
. ~/esp/esp-idf-v6.1/export.sh        # Windows: & "$HOME\esp\esp-idf-v6.1\export.ps1"
cd firmware
idf.py --preview -B "build/mosaico-v1.2" "-DMYBOT_MOSAICO_UAC_TEST=OFF" \
  "-DSDKCONFIG=build/mosaico-v1.2/sdkconfig" \
  "-DSDKCONFIG_DEFAULTS=sdkconfig.defaults;ci/ptime60.defaults;ci/en-us.defaults" build
```

Back up the stock firmware before flashing (issue #5).
