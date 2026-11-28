# backend

FastAPI service: device sessions, vision analysis, Agent Studio summary delivery, SSE feed for the dashboard. See [CONTRACTS.md](../CONTRACTS.md) section 4.

## Run

```sh
cd backend
uv run uvicorn app.main:app --reload
```

## Test

```sh
cd backend
uv run pytest
```
