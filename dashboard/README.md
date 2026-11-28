# dashboard

Judge demo dashboard (Vite + React + Tailwind): live camera capture, distance, SAFE/HAZARD badge, AI transcript. See [CONTRACTS.md](../CONTRACTS.md) section 4.5.

## Run

```sh
cd dashboard
npm install
npm run dev
```

Reads `VITE_API_BASE` and `VITE_DEMO_KEY`. Append `?mock=1` to replay `src/mock/events.json` offline without a running backend.
