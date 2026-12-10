"""Minimal Spotify Web API client (Authorization Code flow, refresh token stored on disk).

Written for the Feb 2026 Development Mode rules: playlist items come from
GET /playlists/{id}/items (the old /tracks path returns 403), and items are only
returned for the user's own playlists.
"""
from __future__ import annotations

import base64
import json
import secrets
import time
import urllib.parse
from dataclasses import dataclass
from pathlib import Path

import requests

API = "https://api.spotify.com/v1"
AUTH = "https://accounts.spotify.com/authorize"
TOKEN = "https://accounts.spotify.com/api/token"
SCOPES = "playlist-read-private playlist-read-collaborative user-library-read"


@dataclass
class Track:
    id: str
    title: str
    artists: list[str]
    album: str
    album_id: str
    duration_s: int
    isrc: str
    art_url: str  # largest album image, "" if none
    explicit: bool | None = None  # None = unknown (tracks cached before this field existed)

    @property
    def artist(self) -> str:
        return ", ".join(self.artists)


@dataclass
class Playlist:
    id: str
    name: str
    snapshot: str
    track_ids: list[str]


class SpotifyError(RuntimeError):
    pass


class SpotifyQuotaError(SpotifyError):
    """Spotify said "come back much later" (e.g. the daily Development Mode quota is used up)."""

    def __init__(self, retry_after: int, msg: str = ""):
        self.retry_after = retry_after
        self.retry_at = time.time() + retry_after
        super().__init__(f"Spotify rate limit: try again in {retry_after // 3600} h {retry_after % 3600 // 60} min "
                         f"({msg or 'too many requests'})")


MAX_RATE_LIMIT_WAIT = 120  # seconds; longer waits raise SpotifyQuotaError instead of sleeping


class Spotify:
    def __init__(self, client_id: str, client_secret: str, redirect_uri: str, token_path: Path):
        if not client_id or not client_secret:
            raise SpotifyError("SPOTIFY_CLIENT_ID / SPOTIFY_CLIENT_SECRET are not set")
        self.client_id = client_id
        self.client_secret = client_secret
        self.redirect_uri = redirect_uri
        self.token_path = token_path
        self._token: dict = {}
        self.session = requests.Session()
        if token_path.exists():
            self._token = json.loads(token_path.read_text())

    # ---------- auth ----------
    def auth_url(self) -> tuple[str, str]:
        state = secrets.token_urlsafe(16)
        q = {"client_id": self.client_id, "response_type": "code", "redirect_uri": self.redirect_uri,
             "scope": SCOPES, "state": state}
        return AUTH + "?" + urllib.parse.urlencode(q), state

    def _basic(self) -> dict:
        raw = f"{self.client_id}:{self.client_secret}".encode()
        return {"Authorization": "Basic " + base64.b64encode(raw).decode()}

    def finish_auth(self, redirected_url: str, expected_state: str | None = None) -> None:
        q = urllib.parse.parse_qs(urllib.parse.urlparse(redirected_url.strip()).query)
        if "error" in q:
            raise SpotifyError("Spotify said: " + q["error"][0])
        if expected_state and q.get("state", [""])[0] != expected_state:
            raise SpotifyError("State mismatch — start the login again")
        code = q.get("code", [""])[0]
        if not code:
            raise SpotifyError("No ?code= in that URL")
        r = self.session.post(TOKEN, headers=self._basic(), data={
            "grant_type": "authorization_code", "code": code, "redirect_uri": self.redirect_uri}, timeout=30)
        if r.status_code != 200:
            raise SpotifyError(f"Token exchange failed: {r.status_code} {r.text}")
        self._save(r.json())

    def _save(self, tok: dict) -> None:
        tok = dict(tok)
        tok["expires_at"] = time.time() + int(tok.get("expires_in", 3600)) - 60
        if "refresh_token" not in tok and "refresh_token" in self._token:
            tok["refresh_token"] = self._token["refresh_token"]
        self._token = tok
        self.token_path.parent.mkdir(parents=True, exist_ok=True)
        tmp = self.token_path.with_suffix(".tmp")
        tmp.write_text(json.dumps(tok))
        tmp.replace(self.token_path)

    def _access_token(self) -> str:
        if not self._token.get("refresh_token"):
            raise SpotifyError("Not logged in — run:  python -m tama_music auth")
        if time.time() >= self._token.get("expires_at", 0):
            r = self.session.post(TOKEN, headers=self._basic(), data={
                "grant_type": "refresh_token", "refresh_token": self._token["refresh_token"]}, timeout=30)
            if r.status_code != 200:
                raise SpotifyError(f"Token refresh failed: {r.status_code} {r.text}")
            self._save(r.json())
        return self._token["access_token"]

    # ---------- requests ----------
    def get(self, url: str, params: dict | None = None) -> dict:
        if not url.startswith("http"):
            url = API + url
        for attempt in range(6):
            r = self.session.get(url, params=params, timeout=30,
                                 headers={"Authorization": "Bearer " + self._access_token()})
            if r.status_code == 429:
                wait = int(r.headers.get("Retry-After", "5") or 5)
                if wait > MAX_RATE_LIMIT_WAIT:
                    reason = ""
                    try:
                        reason = r.json().get("error", {}).get("reason", "")
                    except Exception:
                        pass
                    raise SpotifyQuotaError(wait, reason)
                time.sleep(wait + 1)
                continue
            if r.status_code >= 500:
                time.sleep(2 ** attempt)
                continue
            if r.status_code == 401:
                self._token["expires_at"] = 0
                continue
            if r.status_code != 200:
                raise SpotifyError(f"GET {url} → {r.status_code} {r.text[:200]}")
            return r.json()
        raise SpotifyError(f"GET {url} kept failing")

    def paged(self, url: str, params: dict | None = None):
        page = self.get(url, params)
        while True:
            for it in page.get("items", []):
                yield it
            if not page.get("next"):
                return
            page = self.get(page["next"])

    # ---------- high level ----------
    def me(self) -> dict:
        return self.get("/me")

    def my_playlists(self, include_collaborative: bool = True) -> list[dict]:
        me = self.me()["id"]
        out = []
        for p in self.paged("/me/playlists", {"limit": 50}):
            if not p:
                continue
            owner = (p.get("owner") or {}).get("id")
            if owner == me or (include_collaborative and p.get("collaborative")):
                out.append(p)
        return out

    @staticmethod
    def _track_from(obj: dict) -> Track | None:
        # Feb 2026 shape: item["item"]; older shape: item["track"]
        t = obj.get("item") or obj.get("track")
        if not t or t.get("type", "track") != "track" or t.get("is_local") or not t.get("id"):
            return None
        alb = t.get("album") or {}
        imgs = sorted(alb.get("images") or [], key=lambda i: (i.get("width") or 0), reverse=True)
        return Track(
            id=t["id"],
            title=t.get("name", ""),
            artists=[a.get("name", "") for a in t.get("artists") or []],
            album=alb.get("name", ""),
            album_id=alb.get("id") or "",
            duration_s=round((t.get("duration_ms") or 0) / 1000),
            isrc=(t.get("external_ids") or {}).get("isrc", ""),
            art_url=imgs[0]["url"] if imgs else "",
            explicit=bool(t.get("explicit")) if "explicit" in t else None,
        )

    def playlist_tracks(self, playlist_id: str) -> list[Track]:
        tracks = []
        for it in self.paged(f"/playlists/{playlist_id}/items", {"limit": 100, "additional_types": "track"}):
            t = self._track_from(it)
            if t:
                tracks.append(t)
        return tracks

    def liked_songs(self) -> list[Track]:
        tracks = []
        for it in self.paged("/me/tracks", {"limit": 50}):
            t = self._track_from(it)
            if t:
                tracks.append(t)
        return tracks
