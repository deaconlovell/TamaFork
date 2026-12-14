"""The nightly job: Spotify -> union of tracks -> download missing -> clean up -> publish."""
from __future__ import annotations

import fcntl
import json
import logging
import shutil
import threading
import time
from collections import deque
from datetime import datetime, timedelta
from pathlib import Path

import requests

from . import art as artmod
from .audio import AudioError, NoMatch, crc32_of, make_track
from .config import Config
from .matcher import Matcher
from .publish import _atomic_write, publish, track_rel_path
from dataclasses import asdict

from .spotify import Spotify, SpotifyQuotaError, Track
from .state import State

log = logging.getLogger("tama_music")
DASHBOARD = Path(__file__).with_name("dashboard.html")


def next_run(hhmm: str, now: datetime | None = None) -> datetime:
    h, m = (int(x) for x in hhmm.split(":"))
    now = now or datetime.now()
    t = now.replace(hour=h, minute=m, second=0, microsecond=0)
    return t if t > now else t + timedelta(days=1)


def _ts(t: float | None) -> str | None:
    return time.strftime("%Y-%m-%d %H:%M:%S", time.localtime(t)) if t else None


def install_dashboard(public: Path) -> None:
    if DASHBOARD.exists():
        dst = public / "index.html"
        if not dst.exists() or dst.read_bytes() != DASHBOARD.read_bytes():
            tmp = public / "index.html.part"
            shutil.copyfile(DASHBOARD, tmp)
            tmp.replace(dst)


class Status:
    """Writes public/status.json, which the dashboard polls. Cheap enough to write after every song."""

    def __init__(self, cfg: Config):
        self.cfg = cfg
        self.path = cfg.public_dir / "status.json"
        self.data: dict = {}
        if self.path.exists():
            try:
                self.data = json.loads(self.path.read_text())
            except Exception:
                self.data = {}
        self.recent: deque = deque(self.data.get("recent", []), maxlen=12)
        self.failures: deque = deque(self.data.get("recent_failures", []), maxlen=10)

    def write(self, **kw) -> None:
        self.data.update(kw)
        self.data["recent"] = list(self.recent)
        self.data["recent_failures"] = list(self.failures)
        self.data["updated"] = _ts(time.time())
        _atomic_write(self.path, json.dumps(self.data, indent=1, ensure_ascii=False) + "\n")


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


def _cache_path(cfg: Config) -> Path:
    return cfg.state_dir / "playlists_cache.json"


def load_cache(cfg: Config) -> dict:
    """{"playlists": {id: {"name", "snapshot", "ids": [...]}}, "tracks": {id: Track-dict}, "order": [ids]}"""
    p = _cache_path(cfg)
    if p.exists():
        try:
            return json.loads(p.read_text())
        except Exception as e:
            log.warning("playlist cache unreadable (%s) — ignoring", e)
    return {"playlists": {}, "tracks": {}, "order": []}


def save_cache(cfg: Config, cache: dict) -> None:
    _atomic_write(_cache_path(cfg), json.dumps(cache, ensure_ascii=False))


def from_cache(cache: dict):
    tracks = {tid: Track(**t) for tid, t in cache.get("tracks", {}).items()}
    playlists = []
    for pid in cache.get("order", []):
        p = cache["playlists"].get(pid)
        if p:
            playlists.append((p["name"], p.get("snapshot", ""), [i for i in p["ids"] if i in tracks]))
    return tracks, playlists


EXPLICIT_REFRESH_PER_RUN = 25


def fetch_wanted(cfg: Config, sp: Spotify, cache: dict | None = None):
    """Returns (tracks_by_id, playlists[(name, snapshot, [ids])]).

    Spotify's Development Mode has a daily request quota, so a playlist's items are only
    re-downloaded when its snapshot_id changed since the last scan (cached in state/).
    A normal night costs a handful of requests instead of hundreds.
    """
    cache = cache if cache is not None else load_cache(cfg)
    old_pl, old_tracks = cache.get("playlists", {}), cache.get("tracks", {})
    excluded = {n.lower() for n in cfg.exclude_playlists}
    tracks: dict = {}
    playlists = []
    new_pl, order = {}, []
    fetched = reused = 0
    explicit_budget = EXPLICIT_REFRESH_PER_RUN
    for p in sp.my_playlists(cfg.include_collaborative):
        if p["name"].lower() in excluded:
            log.info("skip playlist (excluded): %s", p["name"])
            continue
        pid, snap = p["id"], p.get("snapshot_id", "")
        prev = old_pl.get(pid)
        same = bool(prev and snap and prev.get("snapshot") == snap and all(i in old_tracks for i in prev["ids"]))
        if same and explicit_budget > 0 and any(old_tracks[i].get("explicit") is None for i in prev["ids"]):
            same = False  # cached before we stored the explicit flag: refresh a few playlists per run
            explicit_budget -= 1
        if same:
            ids = list(prev["ids"])
            for i in ids:
                tracks.setdefault(i, Track(**old_tracks[i]))
            reused += 1
        else:
            items = sp.playlist_tracks(pid)
            if not items and (p.get("items") or p.get("tracks") or {}).get("total"):
                log.warning("playlist %r returned no items (Spotify API restriction?)", p["name"])
            ids = []
            for t in items:
                tracks.setdefault(t.id, t)
                ids.append(t.id)
            fetched += 1
            log.info("playlist %-30s %4d tracks (changed, fetched)", p["name"][:30], len(ids))
        new_pl[pid] = {"name": p["name"], "snapshot": snap, "ids": ids}
        order.append(pid)
        playlists.append((p["name"], snap, ids))
    if cfg.include_liked_songs:
        items = sp.liked_songs()
        for t in items:
            tracks.setdefault(t.id, t)
        playlists.append(("Liked Songs", "", [t.id for t in items]))
    log.info("playlists: %d unchanged (from cache), %d fetched", reused, fetched)
    save_cache(cfg, {"playlists": new_pl, "order": order,
                     "tracks": {tid: asdict(t) for tid, t in tracks.items()}, "saved": _ts(time.time())})
    return tracks, playlists


def track_from_row(r) -> Track:
    ex = r["explicit"] if "explicit" in r.keys() else None
    return Track(id=r["id"], title=r["title"] or "", artists=(r["artist"] or "").split(", "),
                 album=r["album"] or "", album_id=r["album_id"] or "", duration_s=r["duration_s"] or 0,
                 isrc=r["isrc"] or "", art_url=r["art_url"] or "", explicit=None if ex is None else bool(ex))


def tracks_from_state(st: State) -> dict:
    """Last resort when Spotify is unavailable and there is no cache: every track we know about."""
    return {r["id"]: track_from_row(r) for r in st.all() if r["status"] != "skipped"}


def download_one(cfg: Config, st: State, t: Track, matcher, session, yt_id: str | None = None) -> dict:
    """Match (unless yt_id is given) + download + encode one track and mark it ok. Raises AudioError."""
    public = cfg.public_dir
    try:
        artmod.make_art(t.art_url, t.album_id, public / "art", cfg.art_size, session)
    except Exception as e:  # art is nice-to-have; never fail a track over it
        log.warning("art failed for %s: %s", t.album, e)
    if yt_id:
        score = 1.0
    else:
        cand = matcher.find(t.title, t.artists, t.duration_s, t.isrc, t.explicit)
        if not cand:
            raise NoMatch("no good YouTube match")
        yt_id, score = cand.video_id, cand.score
    dst = public / track_rel_path(t.id)
    used: list = []
    gain, dur = make_track(yt_id, dst, t.title, t.artist, t.album, bitrate=cfg.bitrate,
                           level=cfg.level_volume, target_lufs=cfg.target_lufs,
                           cookies_file=cfg.cookies_file, used_signin=used)
    size = dst.stat().st_size
    st.mark_ok(t.id, yt_id, score, size, crc32_of(dst), dur, gain)
    if used:
        st.set_meta("yt_signin", "ok")
        st.set_meta("yt_signin_used", _ts(time.time()))
    return {"yt_id": yt_id, "score": score, "gain": gain, "size": size, "signin": bool(used)}


def record_failure(cfg: Config, st: State, tid: str, e: Exception) -> str:
    """Store why a track failed. Returns the kind (no_match, age, bot, unavailable, other)."""
    kind = getattr(e, "kind", "other")
    msg = str(e)
    give_up = False
    if kind == "age":
        give_up = True  # retrying won't help until there's a (working) YouTube sign-in
        if getattr(e, "with_signin", False):
            st.set_meta("yt_signin", "expired")
            msg = "age-restricted, and the YouTube sign-in didn't work (expired?): upload a fresh one"
        else:
            msg = "age-restricted: needs a YouTube sign-in (upload one on the dashboard)"
    elif kind == "bot":
        # YouTube's "confirm you're not a bot" is a rate limit on this server, not a bad sign-in.
        st.set_meta("yt_botcheck_at", time.time())
        msg = "YouTube is rate-limiting this server (bot check); it will retry later"
    st.mark_failed(tid, msg if kind != "other" else f"{type(e).__name__}: {msg}", cfg.max_attempts, kind, give_up)
    return kind


def count_rows(st: State, wanted, playlists) -> dict:
    ok = fail = skip = 0
    size = 0
    for r in st.all():
        if r["id"] not in wanted:
            continue
        if r["status"] == "ok":
            ok += 1
            size += r["size"] or 0
        elif r["status"] == "failed":
            fail += 1
        elif r["status"] == "skipped":
            skip += 1
    return {"detected": len(wanted), "ready": ok, "failed_total": fail, "skipped_total": skip,
            "bytes": size, **({} if playlists is None else {"playlists": len(playlists)})}


def save_wanted(cfg: Config, wanted) -> None:
    _atomic_write(cfg.state_dir / "wanted.json", json.dumps(sorted(wanted)))


def load_wanted(cfg: Config) -> set | None:
    p = cfg.state_dir / "wanted.json"
    try:
        return set(json.loads(p.read_text())) if p.exists() else None
    except Exception:
        return None


BOT_STREAK = 3            # this many bot checks in a row = YouTube is rate-limiting us
BOT_PAUSE_S = 30 * 60     # back off this long, once per run; a second streak ends the run (rest retries tonight)
_sleep = time.sleep       # tests replace this

WAKE = threading.Event()   # set by the dashboard's "Sync with Spotify now"


def is_running(cfg: Config) -> bool:
    p = cfg.state_dir / "sync.lock"
    if not p.exists():
        return False
    with open(p, "a") as f:
        try:
            fcntl.flock(f, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError:
            return True
        fcntl.flock(f, fcntl.LOCK_UN)
    return False


def run(cfg: Config, matcher: Matcher | None = None, sp: Spotify | None = None, trigger: str = "manual") -> dict:
    cfg.ensure_dirs()
    install_dashboard(cfg.public_dir)
    lock = open(cfg.state_dir / "sync.lock", "w")
    try:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except BlockingIOError:
        log.warning("another sync is already running")
        lock.close()
        return {"result": "busy"}
    try:
        return _run(cfg, matcher, sp, trigger)
    finally:
        fcntl.flock(lock, fcntl.LOCK_UN)
        lock.close()


def _run(cfg: Config, matcher, sp, trigger: str = "manual") -> dict:

    started = time.time()
    status = Status(cfg)
    status.write(state="checking", run_started=_ts(started), next_sync=None, error=None, trigger=trigger,
                 downloaded_this_run=0, failed_this_run=0, current=None)
    st = State(cfg.state_dir / "state.db")
    from .matcher import MATCHER_VERSION
    if int(st.get_meta("matcher_version", 1) or 1) < MATCHER_VERSION:
        n = 0
        for r in st.all():
            if r["error_kind"] == "no_match" and r["status"] in ("failed", "pending"):
                st.reset(r["id"])
                n += 1
        st.set_meta("matcher_version", MATCHER_VERSION)
        log.info("matcher improved (v%d): retrying %d songs that had no match", MATCHER_VERSION, n)
    overrides = load_overrides(cfg)
    warning = None
    retry_at = None
    offline = False  # True = we couldn't read playlists: don't delete anything, keep old playlist files
    try:
        sp = sp or spotify_client(cfg)
        wanted, playlists = fetch_wanted(cfg, sp)
    except SpotifyQuotaError as e:
        retry_at = e.retry_at + 300
        cache = load_cache(cfg)
        if cache.get("order"):
            wanted, playlists = from_cache(cache)
            warning = (f"{e}. Using your playlists as of {cache.get('saved', 'the last scan')}; "
                       f"downloads continue.")
        else:
            wanted, playlists, offline = tracks_from_state(st), None, True
            warning = (f"{e}. Downloading every song already known; playlists will update "
                       f"after Spotify's limit resets.")
        log.warning(warning)
    except Exception as e:
        status.write(state="error", error=f"Spotify: {e}",
                     next_sync=_ts(next_run(cfg.sync_time).timestamp()))
        raise
    status.write(warning=warning)
    for t in wanted.values():
        st.upsert_meta(t)
    st.commit()
    log.info("%d unique tracks across %s playlists", len(wanted), "?" if playlists is None else len(playlists))

    save_wanted(cfg, wanted)
    from . import fixes
    public = cfg.public_dir
    signin_mtime = Path(cfg.cookies_file).stat().st_mtime if cfg.cookies_file else 0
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
        if (row["status"] == "failed" and row["error_kind"] in ("age", "bot")
                and signin_mtime > (row["updated"] or 0)):
            st.reset(tid)          # a (new) YouTube sign-in was uploaded since it failed
            row = st.get(tid)
        if row["status"] == "ok" and f.exists():
            continue
        if row["status"] in ("failed", "skipped"):
            continue
        queue.append(tid)

    matcher = matcher or Matcher()
    session = requests.Session()
    done = failed = 0
    ready_bytes = 0
    limit = cfg.max_downloads_per_run or len(queue)
    log.info("%d tracks to download (this run: up to %d)", len(queue), limit)

    def counts() -> dict:
        return count_rows(st, wanted, playlists)

    def do_publish(final: bool):
        rows = {}
        for tid in wanted:
            r = st.get(tid)
            if r and r["status"] == "ok" and (public / track_rel_path(tid)).exists():
                rows[tid] = r
        return publish(public, rows, playlists, cfg.art_size)

    fixes.write_problems(cfg, st, wanted)
    manifest = do_publish(final=False)  # manifest right away, so the dashboard has playlists from minute one
    c = counts()  # before this run's downloads; during the run ready = c["ready"] + done
    loop_start = time.time()
    bot_streak, paused_once, stopped_early = 0, False, False
    status.write(state="downloading" if queue else "finishing", manifest_version=manifest["version"],
                 queue=len(queue), downloaded_this_run=0, failed_this_run=0, pending=len(queue),
                 rate_per_hour=None, eta_seconds=None, eta_at=None, current=None, **c)

    for n, tid in enumerate(queue[:limit], 1):
        t = wanted[tid]
        status.write(current={"artist": t.artist, "title": t.title, "album_id": t.album_id, "n": n, "of": limit})
        row = st.get(tid)
        if row["status"] == "ok" and (public / track_rel_path(tid)).exists():
            continue  # fixed from the dashboard meanwhile
        ov = load_overrides(cfg).get(tid)  # re-read: links pasted on the dashboard apply right away
        if ov == "skip":
            st.mark_skipped(tid, "override: skip")
            continue
        try:
            res = download_one(cfg, st, t, matcher, session, yt_id=ov or None)
            bot_streak = 0
            done += 1
            ready_bytes += res["size"]
            gain, score = res["gain"], res["score"]
            status.recent.appendleft({"id": tid, "artist": t.artist, "title": t.title, "album": t.album,
                                      "album_id": t.album_id, "score": round(score, 2),
                                      "gain_db": None if gain is None else round(gain, 1),
                                      "signin": res["signin"], "at": _ts(time.time())})
            log.info("[%d/%d] ok   %s — %s (yt %s, score %.2f%s)", n, limit, t.artist, t.title, res["yt_id"],
                     score, ", used YouTube sign-in" if res["signin"] else "")
        except Exception as e:
            failed += 1
            kind = record_failure(cfg, st, tid, e)
            row = st.get(tid)
            status.failures.appendleft({"artist": t.artist, "title": t.title, "id": tid, "kind": kind,
                                        "error": (row["last_error"] or str(e))[:160], "attempts": row["attempts"],
                                        "gave_up": row["status"] == "failed", "at": _ts(time.time())})
            log.warning("[%d/%d] FAIL %s — %s: [%s] %s", n, limit, t.artist, t.title, kind, e)
            fixes.write_problems(cfg, st, wanted)
            bot_streak = bot_streak + 1 if kind == "bot" else 0
            if bot_streak >= BOT_STREAK:
                if paused_once:
                    log.warning("YouTube is still rate-limiting; stopping this run, the rest retry tonight")
                    status.write(warning="YouTube kept rate-limiting this server, so this sync stopped early. "
                                         "The remaining songs retry at the next sync.")
                    stopped_early = True
                    break
                paused_once, bot_streak = True, 0
                resume = time.time() + BOT_PAUSE_S
                log.warning("YouTube is rate-limiting (bot check %d× in a row); pausing %d min", BOT_STREAK,
                            BOT_PAUSE_S // 60)
                status.write(state="paused", resume_at=_ts(resume), current=None,
                             warning=f"YouTube is rate-limiting this server, so downloads are paused until "
                                     f"{time.strftime('%H:%M', time.localtime(resume))}. Nothing to do; it resumes by itself.")
                _sleep(BOT_PAUSE_S)
                status.write(state="downloading", resume_at=None, warning=warning)
                continue

        elapsed = max(1.0, time.time() - loop_start)
        rate = n / elapsed * 3600
        remaining = limit - n
        eta = remaining / (n / elapsed) if n else None
        status.write(downloaded_this_run=done, failed_this_run=failed, pending=len(queue) - n,
                     rate_per_hour=round(rate, 1), eta_seconds=int(eta) if eta is not None else None,
                     eta_at=_ts(time.time() + eta) if eta is not None else None,
                     ready=c["ready"] + done, bytes=c["bytes"] + ready_bytes)
        if n % cfg.publish_every == 0:
            manifest = do_publish(final=False)
            status.write(manifest_version=manifest["version"])
        _sleep(cfg.delay_seconds)

    # garbage-collect: delete files for tracks that are on no playlist any more
    status.write(state="finishing", current=None)
    removed = 0
    for f in (public / "tracks").rglob("*.part"):
        f.unlink()
    if not offline and warning is None:  # only delete when we know the playlists are current
        keep = {track_rel_path(t) for t in wanted}
        for f in (public / "tracks").rglob("*.mp3"):
            if f.relative_to(public).as_posix() not in keep:
                f.unlink()
                removed += 1
        albums = {t.album_id for t in wanted.values()}
        for f in (public / "art").glob("*.*"):
            if f.stem not in albums:
                f.unlink()

    manifest = do_publish(final=True)
    finished = time.time()
    summary = {"result": "stopped_early" if stopped_early else "ok", "downloaded": done, "failed": failed, "removed": removed,
               "tracks": manifest["tracks"]["count"], "version": manifest["version"],
               "minutes": round((finished - started) / 60, 1), "spotify_retry_at": retry_at}
    nxt = next_run(cfg.sync_time).timestamp()
    if retry_at and retry_at < nxt:
        nxt = retry_at
    status.write(state="idle", current=None, pending=max(0, len(queue) - limit), eta_seconds=None, eta_at=None,
                 last_sync=_ts(finished), last_result=summary, manifest_version=manifest["version"],
                 next_sync=_ts(nxt), removed_this_run=removed, **counts())
    fixes.write_problems(cfg, st, wanted)
    log.info("done: %s", summary)
    return summary
