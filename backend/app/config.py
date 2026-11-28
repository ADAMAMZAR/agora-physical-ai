"""Environment-backed application configuration (see CONTRACTS.md §6)."""

from __future__ import annotations

from functools import lru_cache

from pydantic_settings import BaseSettings, SettingsConfigDict


class Settings(BaseSettings):
    """Runtime settings loaded from environment variables and optional .env files."""

    model_config = SettingsConfigDict(
        env_file=(".env", "../.env"),
        env_file_encoding="utf-8",
        extra="ignore",
    )

    vision_api_key: str = ""
    vision_model: str = ""
    vision_api_base: str = "https://api.openai.com/v1"
    vision_timeout_ms: int = 3000

    llm_proxy_secret: str = ""
    public_base_url: str = ""

    agora_app_id: str = ""
    agora_customer_id: str = ""
    agora_customer_secret: str = ""
    agora_app_certificate: str = ""

    device_shared_key: str = ""
    demo_dashboard_key: str = ""

    session_ttl_seconds: int = 86400
    tier2_cooldown_ms: int = 5000
    qa_window_ms: int = 10000
    max_captures_per_session: int = 50
    sse_ping_interval_s: float = 15.0
    telemetry_offline_timeout_s: float = 3.0
    telemetry_watchdog_interval_s: float = 0.5

    @property
    def vision_configured(self) -> bool:
        """Return True when the vision model credentials are configured."""
        return bool(self.vision_api_key.strip() and self.vision_model.strip())


@lru_cache(maxsize=1)
def get_settings() -> Settings:
    """Return cached settings loaded from the environment."""
    return Settings()
