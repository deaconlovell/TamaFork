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
    # YouTube sign-in (Netscape cookies.txt). Only used for age-restricted / bot-check videos.
    # Default location: config/youtube_cookies.txt (uploaded from the dashboard).
    cookies_env: str = field(default_factory=lambda: os.environ.get("YT_COOKIES_FILE", ""))
    api_port: int = field(default_factory=lambda: int(os.environ.get("API_PORT", "8485")))
    # EPUB library to lend to the Tama (Grimmory's book folder, mounted read-only)
    library_dir: Path = field(default_factory=lambda: Path(os.environ.get("LIBRARY_DIR", "/books")))

    @property
    def cookies_path(self) -> Path:
        return Path(self.cookies_env) if self.cookies_env else self.config_dir / "youtube_cookies.txt"

    @property
    def cookies_file(self) -> str:
        """Path if a sign-in file exists right now (checked every time, so an upload takes effect at once)."""
        p = self.cookies_path
        return str(p) if p.exists() and p.stat().st_size > 0 else ""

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
