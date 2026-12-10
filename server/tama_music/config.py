"""Settings, read from environment variables (set in the TrueNAS app YAML)."""
from __future__ import annotations

import os
from dataclasses import dataclass, field
from pathlib import Path


def _bool(name: str, default: bool) -> bool:
    v = os.environ.get(name)
    if v is None:
        return default
    return v.strip().lower() in ("1", "true", "yes", "on")


def _list(name: str) -> list[str]:
    v = os.environ.get(name, "")
    return [x.strip() for x in v.split(",") if x.strip()]


@dataclass
class Config:
    data_dir: Path = field(default_factory=lambda: Path(os.environ.get("DATA_DIR", "/data")))
    # Spotify app (developer.spotify.com, Development Mode)
    client_id: str = field(default_factory=lambda: os.environ.get("SPOTIFY_CLIENT_ID", ""))
    client_secret: str = field(default_factory=lambda: os.environ.get("SPOTIFY_CLIENT_SECRET", ""))
    redirect_uri: str = field(default_factory=lambda: os.environ.get(
        "SPOTIFY_REDIRECT_URI", "http://127.0.0.1:8888/callback"))
    # Which playlists: own playlists (+ collaborative ones) unless excluded by name.
    include_collaborative: bool = field(default_factory=lambda: _bool("INCLUDE_COLLABORATIVE", True))
    include_liked_songs: bool = field(default_factory=lambda: _bool("INCLUDE_LIKED_SONGS", False))
    exclude_playlists: list[str] = field(default_factory=lambda: _list("EXCLUDE_PLAYLISTS"))
    # Audio
    bitrate: str = field(default_factory=lambda: os.environ.get("BITRATE", "128k"))
    level_volume: bool = field(default_factory=lambda: _bool("LEVEL_VOLUME", True))
    target_lufs: float = field(default_factory=lambda: float(os.environ.get("TARGET_LUFS", "-16")))
    art_size: int = field(default_factory=lambda: int(os.environ.get("ART_SIZE", "120")))
    # Schedule / pacing
    sync_time: str = field(default_factory=lambda: os.environ.get("SYNC_TIME", "23:00"))  # local, TZ env
    max_downloads_per_run: int = field(default_factory=lambda: int(os.environ.get("MAX_DOWNLOADS_PER_RUN", "0")))  # 0 = no limit
    delay_seconds: float = field(default_factory=lambda: float(os.environ.get("DOWNLOAD_DELAY_SECONDS", "4")))
    max_attempts: int = field(default_factory=lambda: int(os.environ.get("MAX_ATTEMPTS", "5")))
    publish_every: int = field(default_factory=lambda: int(os.environ.get("PUBLISH_EVERY", "100")))
    # Optional: Netscape cookies file for YouTube if it starts asking "confirm you're not a bot"
    cookies_file: str = field(default_factory=lambda: os.environ.get("YT_COOKIES_FILE", ""))

    @property
    def config_dir(self) -> Path:
        return self.data_dir / "config"

    @property
    def state_dir(self) -> Path:
        return self.data_dir / "state"

    @property
    def public_dir(self) -> Path:
        return self.data_dir / "public"

    def ensure_dirs(self) -> None:
        for d in (self.config_dir, self.state_dir, self.public_dir,
                  self.public_dir / "tracks", self.public_dir / "playlists", self.public_dir / "art"):
            d.mkdir(parents=True, exist_ok=True)
