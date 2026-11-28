"""FastAPI application factory, lifespan watchdog, and healthcheck endpoint."""

from __future__ import annotations

import asyncio
from collections.abc import AsyncIterator
from contextlib import asynccontextmanager, suppress

from fastapi import FastAPI, Request

from app.config import Settings, get_settings
from app.errors import register_exception_handlers
from app.routes.demo import router as demo_router
from app.routes.sessions import router as sessions_router
from app.routes.telemetry import router as telemetry_router
from app.routes.telemetry import telemetry_watchdog_loop
from app.routes.vision import router as vision_router
from app.sse import SSEBroadcaster
from app.store import SessionStore


def create_app(
    settings: Settings | None = None,
    store: SessionStore | None = None,
    broadcaster: SSEBroadcaster | None = None,
) -> FastAPI:
    """Create and configure the FastAPI application."""
    resolved_settings = settings or get_settings()
    resolved_store = store or SessionStore(
        max_captures=resolved_settings.max_captures_per_session
    )
    resolved_broadcaster = broadcaster or SSEBroadcaster()

    @asynccontextmanager
    async def lifespan(_app: FastAPI) -> AsyncIterator[None]:
        watchdog = asyncio.create_task(
            telemetry_watchdog_loop(
                store=resolved_store,
                broadcaster=resolved_broadcaster,
                offline_timeout_s=resolved_settings.telemetry_offline_timeout_s,
                check_interval_s=resolved_settings.telemetry_watchdog_interval_s,
            )
        )
        try:
            yield
        finally:
            watchdog.cancel()
            with suppress(asyncio.CancelledError):
                await watchdog

    app = FastAPI(
        title="agora-physical-ai-backend",
        version="0.1.0",
        lifespan=lifespan,
    )
    app.state.settings = resolved_settings
    app.state.store = resolved_store
    app.state.broadcaster = resolved_broadcaster

    register_exception_handlers(app)
    app.include_router(sessions_router)
    app.include_router(vision_router)
    app.include_router(telemetry_router)
    app.include_router(demo_router)

    @app.get("/healthz")
    async def healthz(request: Request) -> dict[str, object]:
        cfg: Settings = request.app.state.settings
        return {
            "ok": True,
            "vision": "ok" if cfg.vision_configured else "error",
        }

    return app


app = create_app()
