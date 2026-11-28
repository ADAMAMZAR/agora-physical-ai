"""FastAPI application factory and healthcheck endpoint."""

from __future__ import annotations

from fastapi import FastAPI, Request

from app.config import Settings, get_settings
from app.errors import register_exception_handlers
from app.routes.sessions import router as sessions_router
from app.routes.vision import router as vision_router
from app.store import SessionStore


def create_app(
    settings: Settings | None = None,
    store: SessionStore | None = None,
) -> FastAPI:
    """Create and configure the FastAPI application."""
    resolved_settings = settings or get_settings()
    resolved_store = store or SessionStore(
        max_captures=resolved_settings.max_captures_per_session
    )

    app = FastAPI(title="agora-physical-ai-backend", version="0.1.0")
    app.state.settings = resolved_settings
    app.state.store = resolved_store

    register_exception_handlers(app)
    app.include_router(sessions_router)
    app.include_router(vision_router)

    @app.get("/healthz")
    async def healthz(request: Request) -> dict[str, object]:
        cfg: Settings = request.app.state.settings
        return {
            "ok": True,
            "vision": "ok" if cfg.vision_configured else "error",
        }

    return app


app = create_app()
