"""EXPERIMENTAL: set a book's Fable reading status (currently reading / finished) from the Tama's loans.

Fable has no public API. Its website calls its own same-origin endpoints with your signed-in session:
  PATCH https://fable.co/api/books/<fable book id>/reading-status   {"readingStatus": "currently_reading" | "finished" | ...}
  GET   https://fable.co/api/me/book-lists                            (used to test the session)
Values seen in Fable's web code: want_to_read, currently_reading, finished, did_not_finish.
Moving a book to currently_reading / finished takes it off Want to Read (they're the same "system list" slot) — to be
confirmed on the first live run. Daily % progress is NOT possible: the website has no progress endpoint (app-only).

The session is a cookies.txt export for fable.co (or a raw "Cookie:" header), uploaded on the dashboard.
config/fable_session.json  {"cookie": "...", "enabled": bool, "tested": ts, "test_ok": bool}   (mode 600)
"""
from __future__ import annotations

import json
import os
import time

import requests

from .config import Config

BASE = "https://fable.co"
UA = "Mozilla/5.0 (tama-helper; personal reading-status sync)"
STATUSES = {"want_to_read", "currently_reading", "finished", "did_not_finish"}
MATCH_MIN = 0.8


class FableWriteError(RuntimeError):
    pass


def _ts() -> str:
    return time.strftime("%Y-%m-%d %H:%M:%S")


def _path(cfg: Config):
    return cfg.config_dir / "fable_session.json"


def load(cfg: Config) -> dict:
    p = _path(cfg)
    try:
        return json.loads(p.read_text()) if p.exists() else {}
    except Exception:
        return {}


def _save(cfg: Config, d: dict) -> None:
    p = _path(cfg)
    tmp = p.with_suffix(".part")
    tmp.write_text(json.dumps(d))
    os.chmod(tmp, 0o600)
    tmp.replace(p)


def parse_cookie(text: str) -> str:
    """Netscape cookies.txt (fable.co lines) or a raw 'a=b; c=d' header -> Cookie header value."""
    text = (text or "").strip()
    if text.lower().startswith("cookie:"):
        text = text.split(":", 1)[1].strip()
    pairs = []
    for line in text.splitlines():
        if line.startswith("#HttpOnly_"):
            line = line[len("#HttpOnly_"):]
        if not line or line.startswith("#"):
            continue
        parts = line.split("\t")
        if len(parts) >= 7 and "fable.co" in parts[0]:
            pairs.append(f"{parts[5]}={parts[6].strip()}")
    if pairs:
        return "; ".join(pairs)
    if "=" in text and "\n" not in text and "\t" not in text:
        return text
    raise FableWriteError("That isn't a fable.co cookies.txt export (or a Cookie header)")


def _call(cookie: str, method: str, path: str, session=None, **kw):
    s = session or requests
    try:
        r = s.request(method, BASE + path, timeout=20, headers={
            "Cookie": cookie, "User-Agent": UA, "Accept": "application/json",
            "Origin": BASE, "Referer": BASE + "/"}, **kw)
    except requests.RequestException as e:
        raise FableWriteError(f"Can't reach Fable ({type(e).__name__})") from None
    return r


def connect(cfg: Config, cookie_text: str, session=None) -> dict:
    cookie = parse_cookie(cookie_text)
    r = _call(cookie, "GET", "/api/me/book-lists", session)
    ok = r.status_code == 200
    try:
        ok = ok and isinstance(r.json(), (dict, list))
    except ValueError:
        ok = False
    if not ok:
        raise FableWriteError(f"Fable didn't accept that sign-in (HTTP {r.status_code}). Export fresh cookies while signed in.")
    d = {"cookie": cookie, "enabled": True, "tested": _ts(), "test_ok": True}
    _save(cfg, d)
    return public_status(cfg)


def set_enabled(cfg: Config, on: bool) -> None:
    d = load(cfg)
    if not d.get("cookie"):
        raise FableWriteError("Connect Fable first")
    d["enabled"] = bool(on)
    _save(cfg, d)


def disconnect(cfg: Config) -> None:
    _path(cfg).unlink(missing_ok=True)


def enabled(cfg: Config) -> bool:
    d = load(cfg)
    return bool(d.get("cookie") and d.get("enabled"))


def public_status(cfg: Config) -> dict:
    d = load(cfg)
    return {"connected": bool(d.get("cookie")), "enabled": bool(d.get("enabled")), "tested": d.get("tested"),
            "last_error": d.get("last_error"), "last_ok": d.get("last_ok")}


def fable_id_for(cfg: Config, book: dict) -> str | None:
    """Find the Fable book for a library book: same ISBN, or a confident title + author match."""
    from . import fable
    from .shelfarr import _match_score
    st = fable._load_state(cfg)
    best, best_s = None, 0.0
    for fid, fb in st.get("books", {}).items():
        if book.get("isbn") and fb.get("isbn") and book["isbn"] == fb["isbn"]:
            return fid
        s = _match_score({"title": fb.get("title", ""), "subtitle": fb.get("subtitle"), "authors": fb.get("authors") or []},
                         {"title": book.get("title", ""), "author": book.get("author", "")})
        if s > best_s:
            best, best_s = fid, s
    return best if best_s >= MATCH_MIN else None


def set_status_for(cfg: Config, book: dict, status: str, session=None) -> dict:
    if status not in STATUSES:
        raise FableWriteError(f"unknown status {status}")
    d = load(cfg)
    if not (d.get("cookie") and d.get("enabled")):
        return {"ok": False, "skipped": "Fable link off"}
    fid = fable_id_for(cfg, book)
    if not fid:
        return {"ok": False, "skipped": "not on a watched Fable list"}
    r = _call(d["cookie"], "PATCH", f"/api/books/{fid}/reading-status", session, json={"readingStatus": status})
    ok = r.status_code in (200, 201, 204)
    if ok:
        d["last_ok"] = _ts()
        d.pop("last_error", None)
    else:
        d["last_error"] = f"{_ts()}: HTTP {r.status_code} setting {status}" + (
            " (sign-in expired? upload fresh Fable cookies)" if r.status_code in (401, 403) else "")
    _save(cfg, d)
    return {"ok": ok, "code": r.status_code, "fable_id": fid}
