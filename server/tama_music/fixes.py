"""Fixing problem songs from the dashboard.

public/problems.json   every song that needs attention + the YouTube sign-in state (the dashboard reads it)

A tiny HTTP API (only reachable through the dashboard's web server, at /api/...):
  POST /api/link    {"id": spotify id, "url": YouTube / YouTube Music link or 11-char video id}
  POST /api/retry   {"id": spotify id}
  POST /api/skip    {"id": spotify id}
  POST /api/signin  body = the cookies.txt file (Netscape format) exported from a signed-in browser
  POST /api/sync    start a Spotify sync now (if none is running)

Fixes are downloaded right away by one background worker, then the files the ESP32 reads are
republished (unless the nightly sync is running; it publishes them itself).
"""
from __future__ import annotations

import fcntl
import json
import logging
import os
import queue
import re
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlparse

import requests

from .config import Config
from .publish import _atomic_write, publish, track_rel_path
from .state import State

log = logging.getLogger("tama_music")

TRACK_ID = re.compile(r"^[A-Za-z0-9]{22}$")
VIDEO_ID = re.compile(r"^[A-Za-z0-9_-]{11}$")
_lock = threading.RLock()          # problems.json / overrides.json writers in this process
_jobs: "queue.Queue[tuple[str, str | None]]" = queue.Queue()
_working: dict[str, str] = {}      # id -> "queued" | "downloading"
_results: dict[str, dict] = {}     # id -> {"ok", "msg", "at"} (last manual fix per song)


def _ts(t: float | None = None) -> str:
    return time.strftime("%Y-%m-%d %H:%M:%S", time.localtime(t or time.time()))


# ---------- parsing ----------

def parse_video_id(text: str) -> str | None:
    s = (text or "").strip()
    if VIDEO_ID.match(s):
        return s
    u = urlparse(s if "://" in s else "https://" + s)
    host = (u.hostname or "").lower()
    cand = ""
    if host == "youtu.be" or host.endswith(".youtu.be"):
        cand = u.path.strip("/").split("/")[0]
    elif host == "youtube.com" or host.endswith(".youtube.com"):
        v = parse_qs(u.query).get("v")
        if v:
            cand = v[0]
        else:
            m = re.match(r"^/(shorts|embed|live|v)/([^/?#]+)", u.path)
            cand = m.group(2) if m else ""
    return cand if VIDEO_ID.match(cand) else None


def valid_cookies(text: str) -> bool:
    """Netscape cookies.txt with at least one YouTube/Google cookie line."""
    for line in text.splitlines():
        if line.startswith("#HttpOnly_"):
            line = line[len("#HttpOnly_"):]
        if not line or line.startswith("#"):
            continue
        parts = line.split("\t")
        if len(parts) >= 7 and ("youtube.com" in parts[0] or "google.com" in parts[0]):
            return True
    return False


# ---------- overrides ----------

def set_override(cfg: Config, tid: str, value: str | None) -> None:
    with _lock:
        p = cfg.config_dir / "overrides.json"
        try:
            data = json.loads(p.read_text()) if p.exists() else {}
        except Exception:
            data = {}
        if value is None:
            data.pop(tid, None)
        else:
            data[tid] = value
        _atomic_write(p, json.dumps(data, indent=1) + "\n")


# ---------- problems.json ----------

def signin_info(cfg: Config, st: State) -> dict:
    p = cfg.cookies_path
    if not cfg.cookies_file:
        return {"state": "missing"}
    state = st.get_meta("yt_signin") or "unused"   # unused | ok | expired (reset by a new upload)
    return {"state": state, "uploaded": _ts(p.stat().st_mtime), "last_used": st.get_meta("yt_signin_used")}


def write_problems(cfg: Config, st: State, wanted=None) -> None:
    if wanted is None:
        wanted = _wanted(cfg)
    items = []
    for r in st.all():
        if wanted is not None and r["id"] not in wanted:
            continue
        needs = r["status"] == "failed" or (r["status"] == "pending" and (r["attempts"] or 0) > 0)
        if not needs and r["id"] not in _working and r["id"] not in _results:
            continue
        items.append({
            "id": r["id"], "artist": r["artist"], "title": r["title"], "album": r["album"],
            "album_id": r["album_id"], "duration_s": r["duration_s"],
            "explicit": None if r["explicit"] is None else bool(r["explicit"]),
            "status": r["status"], "kind": r["error_kind"] or ("other" if needs else None),
            "error": r["last_error"], "attempts": r["attempts"], "gave_up": r["status"] == "failed",
            "working": _working.get(r["id"]), "result": _results.get(r["id"]),
            "updated": _ts(r["updated"]) if r["updated"] else None,
        })
    order = {"downloading": 0, "queued": 1}
    items.sort(key=lambda i: i["updated"] or "", reverse=True)  # newest first...
    items.sort(key=lambda i: (order.get(i["working"], 2), not i["gave_up"]))  # ...within these groups
    by_kind: dict[str, int] = {}
    for i in items:
        if i["status"] != "ok" and i["kind"]:
            by_kind[i["kind"]] = by_kind.get(i["kind"], 0) + 1
    data = {"updated": _ts(), "signin": signin_info(cfg, st), "by_kind": by_kind,
            "count": sum(1 for i in items if i["status"] != "ok"), "items": items[:400]}
    with _lock:
        _atomic_write(cfg.public_dir / "problems.json", json.dumps(data, indent=1, ensure_ascii=False) + "\n")


def _wanted(cfg: Config):
    from .sync import load_wanted
    return load_wanted(cfg)


# ---------- worker ----------

def enqueue(tid: str, yt_id: str | None) -> None:
    _working[tid] = "queued"
    _results.pop(tid, None)
    _jobs.put((tid, yt_id))


class _Ctx:
    def __init__(self, matcher=None):
        self.matcher = matcher
        self.session = requests.Session()


def process_job(cfg: Config, st: State, tid: str, yt_id: str | None, ctx: _Ctx) -> None:
    from . import sync
    try:
        row = st.get(tid)
        if not row:
            return
        _working[tid] = "downloading"
        write_problems(cfg, st)
        t = sync.track_from_row(row)
        try:
            if not yt_id and ctx.matcher is None:
                from .matcher import Matcher
                ctx.matcher = Matcher()
            st.reset(tid)
            res = sync.download_one(cfg, st, t, ctx.matcher, ctx.session, yt_id=yt_id)
            _results[tid] = {"ok": True, "at": _ts(),
                             "msg": "Downloaded" + (" (used YouTube sign-in)" if res["signin"] else "")}
            log.info("dashboard fix ok: %s — %s (yt %s)", t.artist, t.title, res["yt_id"])
        except Exception as e:
            sync.record_failure(cfg, st, tid, e)
            _results[tid] = {"ok": False, "msg": (st.get(tid)["last_error"] or str(e))[:200], "at": _ts()}
            log.warning("dashboard fix failed: %s — %s: %s", t.artist, t.title, e)
    except Exception:
        log.exception("dashboard worker error")
    finally:
        _working.pop(tid, None)
        try:
            if _jobs.empty():
                republish(cfg, st)
            write_problems(cfg, st)
        except Exception:
            log.exception("republish after fix failed")


def _worker(cfg: Config) -> None:
    from . import sync
    st = State(cfg.state_dir / "state.db")
    ctx = _Ctx()
    while True:
        tid, yt_id = _jobs.get()
        # if YouTube rate-limited us recently, wait it out instead of making it worse
        since = time.time() - float(st.get_meta("yt_botcheck_at", 0) or 0)
        if since < sync.BOT_PAUSE_S:
            _working[tid] = "queued"
            write_problems(cfg, st)
            time.sleep(sync.BOT_PAUSE_S - since)
        process_job(cfg, st, tid, yt_id, ctx)
        time.sleep(cfg.delay_seconds)   # same pace as the nightly sync


def drain(cfg: Config, st: State, matcher=None) -> int:
    """Process queued fixes in this thread (tests / CLI)."""
    ctx, n = _Ctx(matcher), 0
    while not _jobs.empty():
        tid, yt_id = _jobs.get()
        process_job(cfg, st, tid, yt_id, ctx)
        n += 1
    return n


def republish(cfg: Config, st: State) -> bool:
    """Rebuild the device files from what's on disk, without asking Spotify. Skipped while a sync runs."""
    from . import sync
    lock = open(cfg.state_dir / "sync.lock", "w")
    try:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except BlockingIOError:
        lock.close()
        return False  # the running sync publishes these tracks itself
    try:
        cache = sync.load_cache(cfg)
        if cache.get("order"):
            wanted, playlists = sync.from_cache(cache)
        else:
            wanted, playlists = sync.tracks_from_state(st), None
        rows = {}
        for tid in wanted:
            r = st.get(tid)
            if r and r["status"] == "ok" and (cfg.public_dir / track_rel_path(tid)).exists():
                rows[tid] = r
        man = publish(cfg.public_dir, rows, playlists, cfg.art_size)
        sync.Status(cfg).write(manifest_version=man["version"], **sync.count_rows(st, wanted, playlists))
        return True
    finally:
        fcntl.flock(lock, fcntl.LOCK_UN)
        lock.close()


# ---------- actions (also used by tests) ----------

class BadRequest(ValueError):
    pass


def _need_track(st: State, tid: str):
    if not isinstance(tid, str) or not TRACK_ID.match(tid):
        raise BadRequest("bad song id")
    row = st.get(tid)
    if not row:
        raise BadRequest("unknown song")
    return row


def action_link(cfg: Config, st: State, tid: str, url: str) -> dict:
    _need_track(st, tid)
    vid = parse_video_id(url)
    if not vid:
        raise BadRequest("That doesn't look like a YouTube link")
    set_override(cfg, tid, vid)
    enqueue(tid, vid)
    write_problems(cfg, st)
    return {"ok": True, "video_id": vid}


def action_retry(cfg: Config, st: State, tid: str) -> dict:
    _need_track(st, tid)
    from .sync import load_overrides
    ov = load_overrides(cfg).get(tid)
    if ov == "skip":
        set_override(cfg, tid, None)
        ov = None
    st.reset(tid)
    enqueue(tid, ov or None)
    write_problems(cfg, st)
    return {"ok": True}


def action_skip(cfg: Config, st: State, tid: str) -> dict:
    _need_track(st, tid)
    set_override(cfg, tid, "skip")
    st.mark_skipped(tid, "skipped from the dashboard")
    _results[tid] = {"ok": True, "msg": "Skipped", "at": _ts()}
    write_problems(cfg, st)
    return {"ok": True}


def action_signin(cfg: Config, st: State, text: str) -> dict:
    if not valid_cookies(text):
        raise BadRequest("That isn't a cookies.txt export with YouTube cookies in it")
    p = cfg.cookies_path
    tmp = p.with_suffix(".part")
    tmp.write_text(text)
    os.chmod(tmp, 0o600)
    tmp.replace(p)
    st.set_meta("yt_signin", "unused")
    n = 0
    for r in st.all():
        if r["error_kind"] in ("age", "bot") and r["status"] in ("failed", "pending"):
            st.reset(r["id"])
            enqueue(r["id"], None)
            n += 1
    write_problems(cfg, st)
    return {"ok": True, "retrying": n}


def action_books(cfg: Config, what: str, body: dict) -> dict:
    from . import fable
    if what == "seen":
        ids = body.get("ids")
        if ids is not None and (not isinstance(ids, list) or not all(isinstance(i, str) for i in ids)):
            raise BadRequest("ids must be a list")
        return {"ok": True, "marked": fable.mark_seen(cfg, ids)}
    if what == "check":
        fable.check_soon()
        return {"ok": True}
    if what in ("add_list", "remove_list"):
        lid = fable.parse_list_id(str(body.get("url", "")))
        if not lid:
            raise BadRequest("That doesn't look like a Fable list link")
        ids = fable.list_ids(cfg)
        if what == "add_list" and lid not in ids:
            ids.append(lid)
        if what == "remove_list":
            ids = [i for i in ids if i != lid]
        fable.set_lists(cfg, ids)
        fable.write_public(cfg)
        fable.check_soon()
        return {"ok": True, "lists": ids}
    if what == "library_rescan":
        from . import library
        library.scan_soon()
        return {"ok": True}
    if what in ("grimmory_connect", "grimmory_enable", "grimmory_disconnect"):
        from . import grimmory, loans
        try:
            if what == "grimmory_connect":
                grimmory.connect(cfg, str(body.get("url", "")), str(body.get("username", "")), str(body.get("password", "")))
            elif what == "grimmory_enable":
                grimmory.set_enabled(cfg, bool(body.get("on")))
            else:
                grimmory.disconnect(cfg)
        except grimmory.GrimmoryError as e:
            raise BadRequest(str(e))
        loans.write_public(cfg)
        return {"ok": True, "grimmory": grimmory.public_status(cfg)}
    if what in ("fable_connect", "fable_enable", "fable_disconnect"):
        from . import fable_write, loans
        try:
            if what == "fable_connect":
                fable_write.connect(cfg, str(body.get("cookie", "")))
            elif what == "fable_enable":
                fable_write.set_enabled(cfg, bool(body.get("on")))
            else:
                fable_write.disconnect(cfg)
        except fable_write.FableWriteError as e:
            raise BadRequest(str(e))
        loans.write_public(cfg)
        return {"ok": True, "fable": fable_write.public_status(cfg)}
    if what == "shelfarr_connect":
        from . import shelfarr
        try:
            conf = shelfarr.save_conf(cfg, str(body.get("url", "")), body.get("token"), bool(body.get("auto", True)))
        except shelfarr.ShelfarrError as e:
            raise BadRequest(str(e))
        fable.write_public(cfg)
        return {"ok": True, "shelfarr": shelfarr.public_conf(conf)}
    if what == "shelfarr_disconnect":
        p = cfg.config_dir / "shelfarr.json"
        if p.exists():
            p.unlink()
        fable.write_public(cfg)
        return {"ok": True}
    if what == "request":
        from . import shelfarr
        if not shelfarr.load_conf(cfg):
            raise BadRequest("Connect Shelfarr first")
        ids = body.get("ids")
        if not isinstance(ids, list) or not ids or not all(isinstance(i, str) for i in ids) or len(ids) > 50:
            raise BadRequest("ids must be a list of 1–50 book ids")
        with fable._lock:
            st = fable._load_state(cfg)
            for i in ids:   # a manual (re)request replaces an earlier no-match/error result
                if i in st["books"] and (st["books"][i].get("shelfarr") or {}).get("state") in ("no_match", "error"):
                    st["books"][i].pop("shelfarr")
            fable._save_state(cfg, st)
        n = shelfarr.enqueue([i for i in ids if i in st["books"]])
        fable.write_public(cfg)
        return {"ok": True, "queued": n}
    if what == "shelfarr_refresh":
        from . import shelfarr
        conf = shelfarr.load_conf(cfg)
        if not conf:
            raise BadRequest("Connect Shelfarr first")
        try:
            return {"ok": True, "changed": shelfarr.refresh_statuses(cfg, conf)}
        except shelfarr.ShelfarrError as e:
            raise BadRequest(str(e))
    raise BadRequest("unknown books action")


def tama_token(cfg: Config) -> str:
    """Optional shared secret for the Tama's book API (config/tama.json {"token": "..."}); empty = open on the LAN."""
    try:
        return str(json.loads((cfg.config_dir / "tama.json").read_text()).get("token") or "")
    except Exception:
        return ""


# ---------- HTTP ----------

MAX_BODY = 1 << 20


def make_handler(cfg: Config):
    local = threading.local()

    def state() -> State:
        if not hasattr(local, "st"):
            local.st = State(cfg.state_dir / "state.db")
        return local.st

    class Handler(BaseHTTPRequestHandler):
        def log_message(self, fmt, *args):
            log.debug("api: " + fmt, *args)

        def _send(self, code: int, obj: dict):
            body = json.dumps(obj).encode()
            self.send_response(code)
            self.send_header("Content-Type", "application/json")
            self.send_header("Cache-Control", "no-store")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self):
            if self.path.split("?")[0].rstrip("/") == "/api/health":
                return self._send(200, {"ok": True, "queued": _jobs.qsize()})
            self._send(404, {"error": "not found"})

        def do_POST(self):
            n = int(self.headers.get("Content-Length") or 0)
            if n > MAX_BODY:
                return self._send(413, {"error": "too big"})
            raw = self.rfile.read(n).decode("utf-8", "replace")
            path = self.path.split("?")[0].rstrip("/")
            st = state()
            try:
                if path == "/api/signin":
                    return self._send(200, action_signin(cfg, st, raw))
                try:
                    body = json.loads(raw or "{}")
                except ValueError:
                    raise BadRequest("bad JSON")
                if path == "/api/link":
                    return self._send(200, action_link(cfg, st, body.get("id"), body.get("url", "")))
                if path == "/api/retry":
                    return self._send(200, action_retry(cfg, st, body.get("id")))
                if path == "/api/skip":
                    return self._send(200, action_skip(cfg, st, body.get("id")))
                if path.startswith("/api/tama/books/"):
                    from . import loans
                    want = tama_token(cfg)
                    if want and self.headers.get("X-Tama-Token") != want:
                        return self._send(401, {"error": "wrong or missing X-Tama-Token"})
                    fn = {"status": loans.status, "checkout": loans.checkout, "return": loans.return_book,
                          "progress": loans.progress}.get(path.rsplit("/", 1)[1])
                    if not fn:
                        return self._send(404, {"error": "not found"})
                    try:
                        res = fn(cfg, body)
                    except loans.LoanError as e:
                        raise BadRequest(str(e))
                    loans.write_public(cfg)
                    return self._send(200, res)
                if path == "/api/sync":
                    from . import sync as _sync
                    if _sync.is_running(cfg):
                        return self._send(200, {"ok": False, "msg": "A sync is already running"})
                    _sync.WAKE.set()
                    return self._send(200, {"ok": True, "msg": "Sync starting"})
                if path.startswith("/api/books/"):
                    return self._send(200, action_books(cfg, path[len("/api/books/"):], body))
                self._send(404, {"error": "not found"})
            except BadRequest as e:
                self._send(400, {"error": str(e)})
            except Exception as e:
                log.exception("api error")
                self._send(500, {"error": str(e)[:200]})

    return Handler


def start(cfg: Config) -> None:
    """Start the API server and the fix worker in background threads (serve mode)."""
    cfg.ensure_dirs()
    try:  # one-time: bot checks used to be mislabelled as an expired sign-in
        st0 = State(cfg.state_dir / "state.db")
        if st0.get_meta("signin_label_fix") is None:
            if st0.get_meta("yt_signin") == "expired":
                st0.set_meta("yt_signin", "unused")
            st0.set_meta("signin_label_fix", 1)
    except Exception:
        log.exception("sign-in label fix failed")
    threading.Thread(target=_worker, args=(cfg,), name="fix-worker", daemon=True).start()
    srv = ThreadingHTTPServer(("0.0.0.0", cfg.api_port), make_handler(cfg))
    threading.Thread(target=srv.serve_forever, name="api", daemon=True).start()
    try:
        write_problems(cfg, State(cfg.state_dir / "state.db"))
    except Exception:
        log.exception("could not write problems.json")
    log.info("dashboard API listening on :%d", cfg.api_port)
