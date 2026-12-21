"""Grimmory link: send the Tama's reading progress and reading sessions to Grimmory (its stats and "Continue reading").

Grimmory (a Booklore fork) has no published API, but its own web app uses these (read from its source, v3.6):
  POST /api/v1/auth/login     {"username","password"}            -> {"accessToken","refreshToken","expires"}
  POST /api/v1/auth/refresh   {"refreshToken"}                   -> same
  GET  /api/v1/books                                              -> [{id, title, primaryFile:{fileName,filePath,fileSubPath}, alternativeFormats:[…]}]
  POST /api/v1/books/progress {"bookId","epubProgress":{"cfi","href","percentage" 0-100},"dateFinished"?}
       (>= 99.5 % marks the book Read; the cfi/href is where Grimmory's own reader reopens it: we send the chapter start)
  POST /api/v1/reading-sessions {"bookId","bookType":"EPUB","startTime","endTime","durationSeconds","durationFormatted",
                                 "startProgress","endProgress","progressDelta","startLocation","endLocation"}
       (no de-duplication on Grimmory's side, so each session is sent once; pushed ids live in loans.json)
Only progress and sessions are sent. Highlights and bookmarks stay on Tama Helper for now.

config/grimmory.json {"url","username","password","enabled"}  (mode 600, never published)
state/books/grimmory.json {"tokens":{…}, "map":{library path: grimmory book id}, "mapped": ts, "last_ok", "last_error"}
"""
from __future__ import annotations

import json
import logging
import os
import queue
import threading
import time

import requests

from .config import Config

log = logging.getLogger("tama_music")
_lock = threading.RLock()
_q: "queue.Queue[str]" = queue.Queue()
RETRY_S = 15 * 60
MAP_TTL_S = 30 * 60


class GrimmoryError(RuntimeError):
    pass


def _ts() -> str:
    return time.strftime("%Y-%m-%d %H:%M:%S")


def _conf_path(cfg: Config):
    return cfg.config_dir / "grimmory.json"


def _state_path(cfg: Config):
    return cfg.state_dir / "books" / "grimmory.json"


def load_conf(cfg: Config) -> dict:
    try:
        return json.loads(_conf_path(cfg).read_text())
    except Exception:
        return {}


def _save_conf(cfg: Config, d: dict) -> None:
    p = _conf_path(cfg)
    tmp = p.with_suffix(".part")
    tmp.write_text(json.dumps(d))
    os.chmod(tmp, 0o600)
    tmp.replace(p)


def load_state(cfg: Config) -> dict:
    try:
        return json.loads(_state_path(cfg).read_text())
    except Exception:
        return {}


def _save_state(cfg: Config, d: dict) -> None:
    p = _state_path(cfg)
    p.parent.mkdir(parents=True, exist_ok=True)
    tmp = p.with_suffix(".part")
    tmp.write_text(json.dumps(d))
    os.chmod(tmp, 0o600)
    tmp.replace(p)


def enabled(cfg: Config) -> bool:
    c = load_conf(cfg)
    return bool(c.get("url") and c.get("username") and c.get("enabled"))


def public_status(cfg: Config) -> dict:
    c, st = load_conf(cfg), load_state(cfg)
    return {"connected": bool(c.get("url") and c.get("username")), "enabled": bool(c.get("enabled")),
            "url": c.get("url"), "user": c.get("username"), "matched": len(st.get("map", {})),
            "mapped": st.get("mapped"), "last_ok": st.get("last_ok"), "last_error": st.get("last_error"),
            "names_read": st.get("meta_read"), "names_books": len(st.get("catalog_meta") or {}),
            "names_error": st.get("meta_error"),
            "pending": _q.qsize()}


# ---------- HTTP ----------

class Client:
    def __init__(self, cfg: Config, session=None):
        self.cfg = cfg
        self.c = load_conf(cfg)
        self.s = session or requests.Session()
        self.base = (self.c.get("url") or "").rstrip("/")

    def _login(self) -> str:
        try:
            r = self.s.post(f"{self.base}/api/v1/auth/login", json={"username": self.c.get("username"),
                                                                     "password": self.c.get("password")}, timeout=20)
        except requests.RequestException as e:
            raise GrimmoryError(f"Can't reach Grimmory at {self.base} ({type(e).__name__})") from None
        if r.status_code in (401, 403):
            raise GrimmoryError("Grimmory didn't accept that username/password")
        if r.status_code != 200:
            raise GrimmoryError(f"Grimmory sign-in failed (HTTP {r.status_code})")
        tok = r.json()
        with _lock:
            st = load_state(self.cfg)
            st["tokens"] = {"access": tok.get("accessToken"), "refresh": tok.get("refreshToken"), "at": time.time()}
            _save_state(self.cfg, st)
        return tok.get("accessToken")

    def _token(self, fresh=False) -> str:
        if not fresh:
            t = load_state(self.cfg).get("tokens", {}).get("access")
            if t:
                return t
        return self._login()

    def call(self, method: str, path: str, **kw):
        for attempt in (0, 1):
            tok = self._token(fresh=attempt == 1)
            try:
                r = self.s.request(method, f"{self.base}{path}", timeout=30,
                                   headers={"Authorization": f"Bearer {tok}"}, **kw)
            except requests.RequestException as e:
                raise GrimmoryError(f"Can't reach Grimmory ({type(e).__name__})") from None
            if r.status_code in (401, 403) and attempt == 0:
                continue                      # expired token: sign in again once
            if r.status_code >= 400:
                raise GrimmoryError(f"Grimmory {method} {path.split('?')[0]} -> HTTP {r.status_code}")
            return r
        raise GrimmoryError("Grimmory refused the sign-in")


# ---------- book matching ----------

def _norm(p: str) -> str:
    return (p or "").replace("\\", "/").strip("/").lower()


def _match_paths(cfg: Config, books: list) -> dict:
    """library-relative EPUB path (as in Tama Helper's index) -> the Grimmory book record for that file."""
    from . import library
    by_tail: dict = {}
    for b in books:
        for f in [b.get("primaryFile") or {}] + list(b.get("alternativeFormats") or []):
            name = f.get("fileName") or ""
            if not name.lower().endswith(".epub"):
                continue
            sub = _norm(f.get("fileSubPath"))
            full = _norm(f.get("filePath"))
            for key in {f"{sub}/{name.lower()}".strip("/"), full, name.lower()}:
                if key:
                    by_tail.setdefault(key, b)
    out = {}
    for bk in library.load_index(cfg)["books"].values():
        rel = _norm(bk.get("path"))
        hit = by_tail.get(rel) or next((v for k, v in by_tail.items() if k.endswith("/" + rel) or rel.endswith("/" + k)), None) \
            or by_tail.get(rel.rsplit("/", 1)[-1])
        if hit:
            out[bk["path"]] = hit
    return out


def can_read(cfg: Config) -> bool:
    c = load_conf(cfg)
    return bool(c.get("url") and c.get("username") and c.get("password"))


def catalog_meta(cfg: Config, client: Client | None = None) -> dict:
    """{library path: {title, subtitle, authors, series, series_index}} from Grimmory, for the Tama's catalog.
    Uses the Grimmory sign-in saved on the dashboard (progress sync on or off). If Grimmory can't be read, the last
    good copy is returned, so the catalog doesn't flip back and forth. {} if Grimmory was never connected."""
    if not can_read(cfg):
        return {}
    try:
        client = client or Client(cfg)
        books = client.call("GET", "/api/v1/books").json()
    except Exception as e:
        log.warning("Grimmory: can't read book details for the catalog (%s); using the last copy", e)
        with _lock:
            st = load_state(cfg)
            st["meta_error"] = str(e)[:200]
            _save_state(cfg, st)
        return load_state(cfg).get("catalog_meta", {})
    meta = {}
    for path, b in _match_paths(cfg, books).items():
        m = b.get("metadata") or {}
        meta[path] = {"title": m.get("title") or "", "subtitle": m.get("subtitle") or "",
                      "authors": [a for a in (m.get("authors") or []) if isinstance(a, str)],
                      "series": m.get("seriesName") or "",
                      "series_index": "" if m.get("seriesNumber") is None else str(m.get("seriesNumber"))}
    with _lock:
        st = load_state(cfg)
        st.update(catalog_meta=meta, meta_read=_ts(), meta_error=None,
                  map={p: b["id"] for p, b in _match_paths(cfg, books).items()}, mapped=_ts(), grimmory_books=len(books))
        _save_state(cfg, st)
    return meta


def build_map(cfg: Config, client: Client | None = None) -> dict:
    """library-relative EPUB path -> Grimmory book id, matched on the file's path (both read the same folder)."""
    from . import library
    client = client or Client(cfg)
    books = client.call("GET", "/api/v1/books").json()
    by_tail: dict = {}
    for b in books:
        for f in [b.get("primaryFile") or {}] + list(b.get("alternativeFormats") or []):
            name = f.get("fileName") or ""
            if not name.lower().endswith(".epub"):
                continue
            sub = _norm(f.get("fileSubPath"))
            full = _norm(f.get("filePath"))
            for key in {f"{sub}/{name.lower()}".strip("/"), full, name.lower()}:
                if key:
                    by_tail.setdefault(key, b["id"])
    mp = {}
    for bid, bk in library.load_index(cfg)["books"].items():
        rel = _norm(bk.get("path"))
        gid = by_tail.get(rel) or next((v for k, v in by_tail.items() if k.endswith("/" + rel) or rel.endswith("/" + k)), None) \
            or by_tail.get(rel.rsplit("/", 1)[-1])
        if gid:
            mp[bk["path"]] = gid
    with _lock:
        st = load_state(cfg)
        st.update(map=mp, mapped=_ts(), grimmory_books=len(books))
        _save_state(cfg, st)
    return mp


def grimmory_id(cfg: Config, tama_id: str, client: Client | None = None) -> int | None:
    from . import library
    bk = library.get_book(cfg, tama_id)
    if not bk:
        return None
    st = load_state(cfg)
    gid = st.get("map", {}).get(bk.get("path"))
    stale = not st.get("mapped") or time.time() - time.mktime(time.strptime(st["mapped"], "%Y-%m-%d %H:%M:%S")) > MAP_TTL_S
    if gid is None and stale:
        gid = build_map(cfg, client).get(bk.get("path"))
    return gid


def _chapter_at(meta_chapters: list, pos: int) -> dict:
    cur = {}
    for c in meta_chapters or []:
        if c.get("start", 0) <= pos:
            cur = c
        else:
            break
    return cur


def _chapters(cfg: Config, tama_id: str) -> list:
    from . import ebook
    try:
        meta, _, _ = ebook.read_tbk((cfg.public_dir / "books" / "tbk" / f"{tama_id}.tbk").read_bytes())
        return meta.get("chapters", [])
    except Exception:
        return []


def _iso(ts: str) -> str:
    """'YYYY-MM-DD HH:MM:SS' local (or ISO with offset) -> UTC ISO-8601 'Z' for Grimmory's Instant fields."""
    ts = str(ts or "").strip()
    try:
        if "T" in ts and (ts.endswith("Z") or "+" in ts[10:] or "-" in ts[10:]):
            from datetime import datetime, timezone
            return datetime.fromisoformat(ts.replace("Z", "+00:00")).astimezone(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
        t = time.mktime(time.strptime(ts[:19].replace("T", " "), "%Y-%m-%d %H:%M:%S"))
        return time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(t))
    except Exception:
        return time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())


def _fmt_dur(sec: int) -> str:
    h, m = divmod(max(0, sec) // 60, 60)
    return f"{h}h {m}m" if h else f"{m}m"


# ---------- pushing ----------

def push_book(cfg: Config, tama_id: str, client: Client | None = None) -> dict:
    """Send this book's latest progress, then any reading sessions not sent yet."""
    from . import loans
    client = client or Client(cfg)
    gid = grimmory_id(cfg, tama_id, client)
    if not gid:
        return {"ok": False, "skipped": "not found in Grimmory"}
    chapters = _chapters(cfg, tama_id)
    d = loans.load(cfg)
    b = d["books"].get(tama_id) or {}
    out = {"ok": True, "grimmory_id": gid, "sessions": 0}
    pct = float(b.get("percent") or 0)
    if b.get("finished"):
        pct = 100.0
    sent = b.get("grimmory_sent") or {}
    if (sent.get("percent"), sent.get("finished")) != (pct, bool(b.get("finished"))):
        ch = _chapter_at(chapters, int(b.get("position") or 0))
        body = {"bookId": gid, "epubProgress": {"percentage": round(pct, 1), "cfi": ch.get("cfi"), "href": ch.get("href")}}
        if b.get("finished") and b.get("finished_at"):
            body["dateFinished"] = _iso(b["finished_at"])
        client.call("POST", "/api/v1/books/progress", json=body)
        sent = {"percent": pct, "finished": bool(b.get("finished")), "at": _ts()}
        out["progress"] = pct
    pushed = set(b.get("grimmory_sessions") or [])
    todo = [s for s in d.get("reading_sessions", []) if s.get("id") == tama_id and s["uid"] not in pushed]
    for s in todo:
        c0, c1 = _chapter_at(chapters, s.get("start_pos", 0)), _chapter_at(chapters, s.get("end_pos", 0))
        sp, ep = float(s.get("start_percent") or 0), float(s.get("end_percent") or 0)
        client.call("POST", "/api/v1/reading-sessions", json={
            "bookId": gid, "bookType": "EPUB", "startTime": _iso(s["start"]), "endTime": _iso(s["end"]),
            "durationSeconds": int(s.get("seconds") or 0), "durationFormatted": _fmt_dur(int(s.get("seconds") or 0)),
            "startProgress": round(sp, 1), "endProgress": round(ep, 1), "progressDelta": round(ep - sp, 1),
            "startLocation": c0.get("cfi"), "endLocation": c1.get("cfi")})
        pushed.add(s["uid"])
        out["sessions"] += 1
        with loans._lock:                       # record each one as it goes, so a failure mid-way never resends
            d2 = loans.load(cfg)
            d2["books"].setdefault(tama_id, {})["grimmory_sessions"] = sorted(pushed)
            loans._save(cfg, d2)
    with loans._lock:
        d2 = loans.load(cfg)
        bb = d2["books"].setdefault(tama_id, {})
        bb["grimmory_sent"] = sent
        bb["grimmory_sessions"] = sorted(pushed)
        bb["grimmory"] = {"ok": True, "at": _ts(), "id": gid}
        loans._save(cfg, d2)
    with _lock:
        st = load_state(cfg)
        st["last_ok"] = _ts()
        st.pop("last_error", None)
        _save_state(cfg, st)
    return out


def enqueue(cfg: Config, tama_id: str) -> None:
    if enabled(cfg):
        _q.put(tama_id)


def _worker(cfg: Config) -> None:
    retry: set = set()
    last_retry = time.time()
    while True:
        try:
            tid = _q.get(timeout=60)
        except queue.Empty:
            tid = None
        if tid is None and retry and time.time() - last_retry > RETRY_S:
            for t in list(retry):
                _q.put(t)
            retry.clear()
            last_retry = time.time()
            continue
        if tid is None or not enabled(cfg):
            continue
        try:
            push_book(cfg, tid)
            retry.discard(tid)
        except Exception as e:
            retry.add(tid)
            with _lock:
                st = load_state(cfg)
                st["last_error"] = f"{_ts()}: {str(e)[:200]}"
                _save_state(cfg, st)
            log.warning("grimmory: %s", e)


def start(cfg: Config) -> None:
    threading.Thread(target=_worker, args=(cfg,), name="grimmory", daemon=True).start()
    if enabled(cfg):                                # catch up on anything not sent before a restart
        from . import loans
        for tid in loans.load(cfg)["books"]:
            _q.put(tid)


# ---------- dashboard actions ----------

def connect(cfg: Config, url: str, username: str, password: str, session=None) -> dict:
    url = (url or "").strip().rstrip("/")
    if not url.startswith(("http://", "https://")):
        raise GrimmoryError("Enter Grimmory's address, e.g. http://192.168.4.64:6060")
    old = load_conf(cfg)
    if not password and old.get("username") == username:
        password = old.get("password", "")        # keep the saved one
    if not username or not password:
        raise GrimmoryError("Enter your Grimmory username and password")
    _save_conf(cfg, {"url": url, "username": username, "password": password, "enabled": True})
    with _lock:
        st = load_state(cfg)
        st.pop("tokens", None)
        _save_state(cfg, st)
    try:
        client = Client(cfg, session)
        client._login()
        build_map(cfg, client)
    except GrimmoryError:
        _save_conf(cfg, {**load_conf(cfg), "enabled": False})
        raise
    from . import library, loans
    for tid in loans.load(cfg)["books"]:
        enqueue(cfg, tid)
    library.scan_soon()                           # take the catalog's names from Grimmory now
    return public_status(cfg)


def set_enabled(cfg: Config, on: bool) -> None:
    c = load_conf(cfg)
    if not c.get("url"):
        raise GrimmoryError("Connect Grimmory first")
    c["enabled"] = bool(on)
    _save_conf(cfg, c)


def disconnect(cfg: Config) -> None:
    _conf_path(cfg).unlink(missing_ok=True)
    _state_path(cfg).unlink(missing_ok=True)
