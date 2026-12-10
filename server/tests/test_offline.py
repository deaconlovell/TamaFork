"""Offline end-to-end test: fake Spotify + fake YouTube, real ffmpeg/levelling/art/publish.

Run:  python -m pytest -q tests   (from the server/ folder)
"""
from __future__ import annotations

import io
import json
import subprocess
import sys
from pathlib import Path

import pytest
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from tama_music import art as artmod, audio, sync  # noqa: E402
from tama_music.config import Config  # noqa: E402
from tama_music.matcher import Candidate, Matcher, score  # noqa: E402
from tama_music.spotify import Spotify, Track  # noqa: E402


def T(i, title, artist, dur=200, album="Alb", album_id=None):
    return Track(id=f"id{i:020d}", title=title,
                 artists=[artist], album=album, album_id=album_id or f"alb{i % 3}",
                 duration_s=dur, isrc="", art_url=f"http://art/{i % 3}")


class FakeSpotify:
    def __init__(self, playlists):
        self.pl = playlists  # name -> [Track]
        self.item_calls = 0
        self.quota = False

    def my_playlists(self, include_collab=True):
        if self.quota:
            from tama_music.spotify import SpotifyQuotaError
            raise SpotifyQuotaError(84654, "QUOTA_EXCEEDED")
        # like Spotify: the snapshot changes whenever the playlist's contents change
        return [{"id": n, "name": n, "snapshot_id": "s" + str(hash(tuple(t.id for t in v)))} for n, v in self.pl.items()]

    def playlist_tracks(self, pid):
        self.item_calls += 1
        return self.pl[pid]

    def liked_songs(self):
        return []


class FakeYTM:
    def search(self, q, filter=None, limit=10):
        if filter != "songs":
            return []
        title = q.split(" ", 1)[1] if " " in q else q
        return [
            {"videoId": "WRONGlive01", "title": title + " (Live)", "artists": [{"name": q.split(" ")[0]}],
             "duration_seconds": 200},
            {"videoId": "GOOD" + title.replace(" ", "")[:7], "title": title,
             "artists": [{"name": q.split(" ")[0]}], "duration_seconds": 201},
        ]


def fake_download(video_id, out_dir, cookies_file=""):
    """Instead of YouTube: a 3 s quiet sine tone (so levelling has something to boost)."""
    p = out_dir / "src.wav"
    subprocess.run(["ffmpeg", "-hide_banner", "-loglevel", "error", "-y", "-f", "lavfi", "-i",
                    "sine=frequency=440:duration=3", "-af", "volume=-24dB", str(p)], check=True)
    return p


class FakeResp:
    def __init__(self, content):
        self.content = content

    def raise_for_status(self):
        pass


class FakeSession:
    def get(self, url, timeout=30):
        b = io.BytesIO()
        Image.new("RGB", (640, 640), (200, 30, 60)).save(b, "JPEG")
        return FakeResp(b.getvalue())


@pytest.fixture
def cfg(tmp_path, monkeypatch):
    monkeypatch.setattr(audio, "download_audio", fake_download)
    monkeypatch.setattr(sync.requests, "Session", FakeSession)
    monkeypatch.setattr(sync.time, "sleep", lambda s: None)
    c = Config()
    c.data_dir = tmp_path
    c.delay_seconds = 0
    return c


def test_matcher_prefers_studio_over_live():
    m = Matcher(ytm=FakeYTM())
    c = m.find("Blue Sky", ["Artist"], 200)
    assert c and c.video_id.startswith("GOOD")


def test_score_rejects_wrong_duration():
    assert score("Song", ["A"], 200, Candidate("x", "Song", ["A"], 260, "song")) == 0.0
    assert score("Song", ["A"], 200, Candidate("x", "Song", ["A"], 203, "song")) > 0.9


def test_feat_and_remaster_normalised():
    s = score("Song (feat. Bob) - 2011 Remaster", ["A"], 200, Candidate("x", "Song", ["A"], 200, "song"))
    assert s > 0.9


def test_full_run_and_union_gc(cfg):
    a, b, c = T(1, "Alpha", "Ann"), T(2, "Beta", "Bob"), T(3, "Gamma", "Cat")
    sp = FakeSpotify({"Tree Sap": [a, b, c], "Chill": [b]})
    r = sync.run(cfg, matcher=Matcher(ytm=FakeYTM()), sp=sp)
    assert r["downloaded"] == 3 and r["failed"] == 0
    pub = cfg.public_dir
    man = json.loads((pub / "manifest.json").read_text())
    assert man["tracks"]["count"] == 3
    v1 = man["version"]
    lines = (pub / "tracks.tsv").read_text().splitlines()
    assert lines[0].startswith("#id") and len(lines) == 4
    ids = [l.split("\t")[0] for l in lines[1:]]
    assert ids == sorted(ids)
    gain = float(lines[1].split("\t")[5])
    assert gain > 5  # quiet source got boosted
    assert (pub / "playlists" / "tree-sap.m3u").read_text().count(".mp3") == 3
    assert (pub / "art" / "alb1.565").stat().st_size == 120 * 120 * 2
    stj = json.loads((pub / "status.json").read_text())
    assert stj["state"] == "idle" and stj["detected"] == 3 and stj["ready"] == 3 and stj["playlists"] == 2
    assert len(stj["recent"]) == 3 and stj["next_sync"] and stj["last_sync"]
    assert (pub / "index.html").exists()
    pls = json.loads((pub / "playlists.json").read_text())
    assert {p["name"]: (p["count"], p["total"]) for p in pls} == {"Tree Sap": (3, 3), "Chill": (1, 1)}
    mp3 = pub / lines[1].split("\t")[1]
    assert mp3.exists() and audio.crc32_of(mp3) == lines[1].split("\t")[3]

    # second run, nothing changed: no downloads, version unchanged, no playlist items re-fetched
    calls = sp.item_calls
    r = sync.run(cfg, matcher=Matcher(ytm=FakeYTM()), sp=sp)
    assert r["downloaded"] == 0 and sp.item_calls == calls
    assert json.loads((pub / "manifest.json").read_text())["version"] == v1

    # c removed from Tree Sap -> deleted. b removed from Tree Sap but still in Chill -> kept.
    sp.pl["Tree Sap"] = [a]
    r = sync.run(cfg, matcher=Matcher(ytm=FakeYTM()), sp=sp)
    assert r["removed"] == 1 and r["tracks"] == 2 and r["version"] == v1 + 1
    assert not (pub / "tracks" / c.id[:2].lower() / f"{c.id}.mp3").exists()
    assert (pub / "tracks" / b.id[:2].lower() / f"{b.id}.mp3").exists()


def test_override_skip_and_failure(cfg, monkeypatch):
    a, b = T(1, "Alpha", "Ann"), T(2, "Nothing Matches", "Zed", dur=999)
    (cfg.config_dir).mkdir(parents=True, exist_ok=True)
    (cfg.config_dir / "overrides.json").write_text(json.dumps({a.id: "skip"}))
    r = sync.run(cfg, matcher=Matcher(ytm=FakeYTM()), sp=FakeSpotify({"P": [a, b]}))
    assert r["downloaded"] == 0 and r["failed"] == 1 and r["tracks"] == 0
    stj = json.loads((cfg.public_dir / "status.json").read_text())
    assert stj["skipped_total"] == 1 and stj["recent_failures"][0]["title"] == "Nothing Matches"
    assert stj["recent_failures"][0]["gave_up"] is False


def test_spotify_item_shape_both_versions():
    new = {"item": {"type": "track", "id": "x", "name": "N", "artists": [{"name": "A"}], "duration_ms": 1000,
                    "album": {"id": "al", "name": "Al", "images": [{"url": "s", "width": 64}, {"url": "b", "width": 640}]}}}
    old = {"track": new["item"]}
    for obj in (new, old):
        t = Spotify._track_from(obj)
        assert t.id == "x" and t.art_url == "b" and t.duration_s == 1
    assert Spotify._track_from({"item": {"type": "episode", "id": "e"}}) is None
    assert Spotify._track_from({"item": {"type": "track", "id": None, "is_local": True}}) is None


def test_quota_uses_cache_and_never_deletes(cfg):
    a, b = T(1, "Alpha", "Ann"), T(2, "Beta", "Bob")
    sp = FakeSpotify({"Tree Sap": [a]})
    sync.run(cfg, matcher=Matcher(ytm=FakeYTM()), sp=sp)
    # Spotify quota exhausted: the run must not hang, must keep files, and must report a warning
    sp.quota = True
    r = sync.run(cfg, matcher=Matcher(ytm=FakeYTM()), sp=sp)
    assert r["removed"] == 0 and r["tracks"] == 1
    st = json.loads((cfg.public_dir / "status.json").read_text())
    assert "rate limit" in st["warning"] and "Using your playlists" in st["warning"]
    assert (cfg.public_dir / "playlists" / "tree-sap.m3u").exists()
    # quota back: warning clears
    sp.quota = False
    sp.pl["Tree Sap"] = [a, b]
    r = sync.run(cfg, matcher=Matcher(ytm=FakeYTM()), sp=sp)
    assert r["downloaded"] == 1
    assert json.loads((cfg.public_dir / "status.json").read_text())["warning"] is None


def test_quota_without_cache_downloads_known_tracks(cfg):
    from tama_music.state import State
    a, b = T(1, "Alpha", "Ann"), T(2, "Beta", "Bob")
    cfg.ensure_dirs()
    st = State(cfg.state_dir / "state.db")   # tracks known from an older version (no playlist cache yet)
    st.upsert_meta(a); st.upsert_meta(b); st.commit()
    sp = FakeSpotify({"Tree Sap": [a, b]})
    sp.quota = True
    r = sync.run(cfg, matcher=Matcher(ytm=FakeYTM()), sp=sp)
    assert r["downloaded"] == 2 and r["removed"] == 0
    st = json.loads((cfg.public_dir / "status.json").read_text())
    assert "every song already known" in st["warning"]


def test_spotify_long_429_raises_instead_of_sleeping(monkeypatch, tmp_path):
    from tama_music import spotify as spm

    class R:
        status_code = 429
        headers = {"Retry-After": "84654"}
        def json(self):
            return {"error": {"reason": "QUOTA_EXCEEDED"}}

    s = spm.Spotify("id", "secret", "http://127.0.0.1:8888/callback", tmp_path / "tok.json")
    s._token = {"access_token": "x", "refresh_token": "y", "expires_at": 9e18}
    monkeypatch.setattr(s.session, "get", lambda *a, **k: R())
    monkeypatch.setattr(spm.time, "sleep", lambda s: (_ for _ in ()).throw(AssertionError("slept")))
    with pytest.raises(spm.SpotifyQuotaError) as e:
        s.get("/me/playlists")
    assert e.value.retry_after == 84654 and "23 h" in str(e.value)
