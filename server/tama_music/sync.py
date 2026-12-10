"""The nightly job: Spotify -> union of tracks -> download missing -> clean up -> publish."""
from __future__ import annotations

import fcntl
import json
import logging
import time
from pathlib import Path

import requests

from . import art as artmod
from .audio import AudioError, crc32_of, make_track
from .config import Config
from .matcher import Matcher
from .publish import publish, track_rel_path
from .spotify import Spotify
from .state import State

log = logging.getLogger("tama_music")


def load_overrides(cfg: Config) -> dict[str, str]:
    """config/overrides.json: {"<spotify id>": "<youtube video id>" | "skip"}"""
    p = cfg.config_dir / "overrides.json"
    if not p.exists():
        p.write_text("{}\n")
        return {}
    try:
        data = json.loads(p.read_text())
        return {k: str(v) for k, v in data.items() if not k.startswith("_")}
    except Exception as e:
        log.warning("overrides.json unreadable (%s) — ignoring", e)
        return {}


def spotify_client(cfg: Config) -> Spotify:
    return Spotify(cfg.client_id, cfg.client_secret, cfg.redirect_uri, cfg.config_dir / "spotify_token.json")


def fetch_wanted(cfg: Config, sp: Spotify):
    """Returns (tracks_by_id, playlists[(name, snapshot, [ids])])."""
    excluded = {n.lower() for n in cfg.exclude_playlists}
    tracks: dict = {}
    playlists = []
    for p in sp.my_playlists(cfg.include_collaborative):
        if p["name"].lower() in excluded:
            log.info("skip playlist (excluded): %s", p["name"])
            continue
        items = sp.playlist_tracks(p["id"])
        if not items and (p.get("items") or p.get("tracks") or {}).get("total"):
            log.warning("playlist %r returned no items (Spotify API restriction?)", p["name"])
        ids = []
        for t in items:
            tracks.setdefault(t.id, t)
            ids.append(t.id)
        playlists.append((p["name"], p.get("snapshot_id", ""), ids))
        log.info("playlist %-30s %4d tracks", p["name"][:30], len(ids))
    if cfg.include_liked_songs:
        items = sp.liked_songs()
        for t in items:
            tracks.setdefault(t.id, t)
        playlists.append(("Liked Songs", "", [t.id for t in items]))
    return tracks, playlists


def run(cfg: Config, matcher: Matcher | None = None, sp: Spotify | None = None) -> dict:
    cfg.ensure_dirs()
    lock = open(cfg.state_dir / "sync.lock", "w")
    try:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except BlockingIOError:
        log.warning("another sync is already running")
        return {"result": "busy"}

    started = time.time()
    st = State(cfg.state_dir / "state.db")
    overrides = load_overrides(cfg)
    sp = sp or spotify_client(cfg)
    wanted, playlists = fetch_wanted(cfg, sp)
    for t in wanted.values():
        st.upsert_meta(t)
    st.commit()
    log.info("%d unique tracks across %d playlists", len(wanted), len(playlists))

    public = cfg.public_dir
    queue = []
    for tid in wanted:
        row = st.get(tid)
        ov = overrides.get(tid)
        f = public / track_rel_path(tid)
        if ov == "skip":
            if row["status"] != "skipped":
                st.mark_skipped(tid, "override: skip")
            continue
        if ov and row["status"] == "ok" and row["yt_id"] != ov:
            st.reset(tid)          # override changed -> redownload
            row = st.get(tid)
        if ov and row["status"] in ("failed", "skipped"):
            st.reset(tid)
            row = st.get(tid)
        if row["status"] == "ok" and f.exists():
            continue
        if row["status"] in ("failed", "skipped"):
            continue
        queue.append(tid)

    matcher = matcher or Matcher()
    session = requests.Session()
    done = failed = 0
    limit = cfg.max_downloads_per_run or len(queue)
    log.info("%d tracks to download (this run: up to %d)", len(queue), limit)

    def do_publish(final: bool):
        rows = {}
        for tid in wanted:
            r = st.get(tid)
            if r and r["status"] == "ok" and (public / track_rel_path(tid)).exists():
                rows[tid] = r
        stats = {"last_run_started": time.strftime("%Y-%m-%d %H:%M:%S", time.localtime(started)),
                 "last_update": time.strftime("%Y-%m-%d %H:%M:%S"),
                 "running": not final, "downloaded_this_run": done, "failed_this_run": failed,
                 "pending": max(0, len(queue) - done - failed),
                 "failed_total": sum(1 for r in st.all() if r["status"] == "failed" and r["id"] in wanted),
                 "skipped_total": sum(1 for r in st.all() if r["status"] == "skipped" and r["id"] in wanted)}
        return publish(public, rows, playlists, cfg.art_size, stats)

    do_publish(final=False)  # status.json + manifest right away
    for n, tid in enumerate(queue[:limit], 1):
        row = st.get(tid)
        t = wanted[tid]
        try:
            try:
                artmod.make_art(t.art_url, t.album_id, public / "art", cfg.art_size, session)
            except Exception as e:  # art is nice-to-have; never fail a track over it
                log.warning("art failed for %s: %s", t.album, e)
            ov = overrides.get(tid)
            if ov:
                yt_id, score = ov, 1.0
            else:
                c = matcher.find(t.title, t.artists, t.duration_s, t.isrc)
                if not c:
                    raise AudioError("no good YouTube match")
                yt_id, score = c.video_id, c.score
            dst = public / track_rel_path(tid)
            gain, dur = make_track(yt_id, dst, t.title, t.artist, t.album, bitrate=cfg.bitrate,
                                   level=cfg.level_volume, target_lufs=cfg.target_lufs,
                                   cookies_file=cfg.cookies_file)
            st.mark_ok(tid, yt_id, score, dst.stat().st_size, crc32_of(dst), dur, gain)
            done += 1
            log.info("[%d/%d] ok   %s — %s (yt %s, score %.2f)", n, limit, t.artist, t.title, yt_id, score)
        except Exception as e:
            failed += 1
            st.mark_failed(tid, f"{type(e).__name__}: {e}", cfg.max_attempts)
            log.warning("[%d/%d] FAIL %s — %s: %s", n, limit, t.artist, t.title, e)
        if n % cfg.publish_every == 0:
            do_publish(final=False)
        time.sleep(cfg.delay_seconds)

    # garbage-collect: delete files for tracks that are on no playlist any more
    removed = 0
    keep = {track_rel_path(t) for t in wanted}
    for f in (public / "tracks").rglob("*.mp3"):
        if f.relative_to(public).as_posix() not in keep:
            f.unlink()
            removed += 1
    for f in (public / "tracks").rglob("*.part"):
        f.unlink()
    albums = {t.album_id for t in wanted.values()}
    for f in (public / "art").glob("*.*"):
        if f.stem not in albums:
            f.unlink()

    manifest = do_publish(final=True)
    summary = {"result": "ok", "downloaded": done, "failed": failed, "removed": removed,
               "tracks": manifest["tracks"]["count"], "version": manifest["version"],
               "minutes": round((time.time() - started) / 60, 1)}
    log.info("done: %s", summary)
    return summary
