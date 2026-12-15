"""Turn books on the watched Fable lists into Shelfarr requests.

config/shelfarr.json   {"url": "http://192.168.4.64:5056", "token": "shf_...", "auto": true}   (mode 600, set from the dashboard)

Shelfarr API (docs/api.md in the Shelfarr repo), with a user API token (Profile > API tokens)
that has the scopes search:read, requests:read and requests:write:
  GET  /api/v1/search?q=...&limit=5     -> {"results": [{"work_id", "title", "author", "year", "has_ebook", ...}]}
  POST /api/v1/requests                 {"work_id", "book_type": "ebook", "title", "author"}
                                        -> {"requests": [...], "errors": [...]}  (duplicates come back as errors)
  GET  /api/v1/requests?limit=100       -> {"requests": [{"id", "status", ...}]}

Each book in state/fable.json gets a "shelfarr" entry:
  {"state": "requested" | "no_match" | "duplicate" | "error", "request_id", "status", "work_id", "at", "error"}
"status" is Shelfarr's own (pending, searching, not_found, downloading, processing, completed, failed, awaiting_purchase).
"""
from __future__ import annotations

import json
import logging
import os
import queue
import re
import threading
import time

import requests

from .config import Config
from .matcher import _sim, norm
from .publish import _atomic_write

log = logging.getLogger("tama_music")

MATCH_MIN = 0.72          # title+author similarity needed to trust a Shelfarr search result
REFRESH_S = 15 * 60       # how often open requests' statuses are refreshed
OPEN = {"pending", "searching", "downloading", "processing", None}


class ShelfarrError(RuntimeError):
    pass


def _ts(t: float | None = None) -> str:
    return time.strftime("%Y-%m-%d %H:%M:%S", time.localtime(t or time.time()))


# ---------- config ----------

def _conf_path(cfg: Config):
    return cfg.config_dir / "shelfarr.json"


def load_conf(cfg: Config) -> dict | None:
    p = _conf_path(cfg)
    if not p.exists():
        return None
    try:
        c = json.loads(p.read_text())
        return c if c.get("url") and c.get("token") else None
    except Exception:
        return None


def save_conf(cfg: Config, url: str, token: str | None, auto: bool) -> dict:
    url = (url or "").strip().rstrip("/")
    if not url.startswith(("http://", "https://")):
        raise ShelfarrError("The Shelfarr address should start with http:// (e.g. http://192.168.4.64:5056)")
    old = load_conf(cfg) or {}
    token = (token or "").strip() or old.get("token")
    if not token:
        raise ShelfarrError("Paste a Shelfarr API token")
    conf = {"url": url, "token": token, "auto": bool(auto)}
    test(conf)  # raises with a readable message if it doesn't work
    p = _conf_path(cfg)
    tmp = p.with_suffix(".part")
    tmp.write_text(json.dumps(conf))
    os.chmod(tmp, 0o600)
    tmp.replace(p)
    return conf


def public_conf(conf: dict | None) -> dict:
    return {"connected": bool(conf), "url": conf.get("url") if conf else None, "auto": bool(conf and conf.get("auto"))}


# ---------- HTTP ----------

def _call(conf: dict, method: str, path: str, session=None, **kw):
    s = session or requests
    try:
        r = s.request(method, conf["url"] + path, timeout=30,
                      headers={"Authorization": f"Bearer {conf['token']}", "Accept": "application/json"}, **kw)
    except requests.RequestException as e:
        raise ShelfarrError(f"Can't reach Shelfarr at {conf['url']} ({type(e).__name__})") from None
    if r.status_code == 401:
        raise ShelfarrError("Shelfarr rejected the API token (401). Create a new one under Profile → API tokens.")
    if r.status_code == 403:
        raise ShelfarrError("The token is missing a permission. It needs search:read, requests:read and requests:write.")
    try:
        data = r.json()
    except ValueError:
        raise ShelfarrError(f"Shelfarr answered {r.status_code} without JSON (is that the right address?)") from None
    return r.status_code, data


def test(conf: dict, session=None) -> None:
    code, _ = _call(conf, "GET", "/api/v1/requests", session, params={"limit": 1})
    if code != 200:
        raise ShelfarrError(f"Shelfarr answered {code} when listing requests")
    code, data = _call(conf, "GET", "/api/v1/search", session, params={"q": "dune", "limit": 1})
    if code not in (200, 503, 502):   # 502/503 = Shelfarr's metadata provider is down, not our problem
        raise ShelfarrError(f"Shelfarr answered {code} to a test search: {data.get('errors')}")


# ---------- matching ----------

_CYR = dict(zip("абвгдеёжзийклмнопрстуфхцчшщъыьэюя",
                ["a", "b", "v", "g", "d", "e", "e", "zh", "z", "i", "y", "k", "l", "m", "n", "o", "p", "r", "s", "t",
                 "u", "f", "kh", "ts", "ch", "sh", "shch", "", "y", "", "e", "yu", "ya"]))


def _translit(s: str) -> str:
    return "".join(_CYR.get(ch, ch) for ch in (s or "").lower())


def _author_sim(a: str, b: str) -> float:
    """Same person? Tolerates initials, "Surname, First", transliteration (Tolstoy/Tolstoj/Толстой)."""
    full = _sim(a, b)
    ta, tb = norm(_translit(a)).split(), norm(_translit(b)).split()
    if not ta or not tb:
        return full
    surname = max(_sim(ta[-1], t) for t in tb if len(t) > 1) if any(len(t) > 1 for t in tb) else 0.0
    return max(full, 0.9 * surname if surname >= 0.75 else 0.0)


_EXTRAS = re.compile(r"\s*[:\-–]\s*(a novel|a memoir|a read with jenna pick|a reese'?s book club pick|"
                     r"a good morning america book club pick|an oprah'?s book club pick|a gma book club pick)\s*$", re.I)


def clean_title(t: str) -> str:
    """Drop series/edition tags and book-club blurbs: "Dungeon Crawler Carl (Dungeon Crawler Carl Book 1)" -> "Dungeon Crawler Carl"."""
    t = (t or "").strip()
    for _ in range(3):
        t2 = re.sub(r"\s*[\(\[][^\)\]]*[\)\]]\s*$", "", t)        # trailing "(...)" / "[...]"
        t2 = _EXTRAS.sub("", t2).strip()
        if t2 == t or not t2:
            break
        t = t2
    return t


def _match_score(book: dict, res: dict) -> float:
    rt = res.get("title") or ""
    t = max(_sim(book.get("title", ""), rt), _sim(clean_title(book.get("title", "")), clean_title(rt)))
    sub = book.get("subtitle")
    if sub:  # Fable keeps subtitles separate; Shelfarr's metadata often has "Title: Subtitle"
        t = max(t, _sim(f"{book['title']}: {sub}", res.get("title") or ""))
    authors = book.get("authors") or []
    a = max((_author_sim(x, res.get("author") or "") for x in authors), default=0.5)
    return 0.6 * t + 0.4 * a


def find_work(conf: dict, book: dict, session=None) -> tuple[dict | None, float]:
    """Best Shelfarr metadata result for a Fable book, or (None, best score)."""
    queries = []
    if book.get("isbn"):
        queries.append(book["isbn"])
    first = (book.get("authors") or [""])[0]
    title = clean_title(book.get("title", "")) or book.get("title", "")
    queries.append(f"{title} {first}".strip())
    queries.append(title)                       # bare title, in case the author spelling throws search off
    best, best_s = None, 0.0
    for q in queries:
        code, data = _call(conf, "GET", "/api/v1/search", session, params={"q": q, "limit": 5})
        if code in (502, 503):
            raise ShelfarrError("Shelfarr's book-info service is unreachable right now; will try again later")
        if code != 200:
            continue
        for res in data.get("results") or []:
            # (has_ebook is ignored: Shelfarr's Hardcover source always reports false)
            s = _match_score(book, res)
            if s > best_s:
                best, best_s = res, s
        if best_s >= MATCH_MIN:
            break
    return (best if best_s >= MATCH_MIN else None), round(best_s, 2)


def request_book(conf: dict, book: dict, session=None) -> dict:
    """Search + request one book. Returns the "shelfarr" entry for state."""
    now = _ts()
    try:
        res, s = find_work(conf, book, session)
        if not res:
            return {"state": "no_match", "at": now, "score": s,
                    "error": "Shelfarr's book search didn't find a confident match"}
        body = {"work_id": res["work_id"], "book_type": "ebook",
                "title": res.get("title") or book.get("title"),
                "author": res.get("author") or ", ".join(book.get("authors") or []),
                "external_source": "tama-helper-fable"}
        code, data = _call(conf, "POST", "/api/v1/requests", session, json=body)
        reqs = data.get("requests") or []
        if reqs:
            r = reqs[0]
            return {"state": "requested", "request_id": r.get("id"), "status": r.get("status"),
                    "work_id": res["work_id"], "at": now, "score": s}
        errs = "; ".join(data.get("errors") or []) or f"Shelfarr answered {code}"
        if any(w in errs.lower() for w in ("already", "duplicate", "exists", "in your library", "acquired")):
            return {"state": "duplicate", "work_id": res["work_id"], "at": now, "error": errs[:200]}
        return {"state": "error", "work_id": res["work_id"], "at": now, "error": errs[:200]}
    except ShelfarrError as e:
        return {"state": "error", "at": now, "error": str(e)}


REFRESH_ONE_BY_ONE = 80   # open requests checked individually per refresh (the list endpoint caps at 100)


def refresh_statuses(cfg: Config, conf: dict, session=None) -> int:
    """Update the Shelfarr status of every book we requested. Returns how many changed.

    GET /api/v1/requests returns at most the 100 newest, so open requests outside that window
    are checked one by one with GET /api/v1/requests/:id (oldest-checked first, capped per run)."""
    from . import fable
    code, data = _call(conf, "GET", "/api/v1/requests", session, params={"limit": 100})
    if code != 200:
        raise ShelfarrError(f"Shelfarr answered {code} when listing requests")
    by_id = {r.get("id"): r.get("status") for r in data.get("requests") or []}
    with fable._lock:
        st = fable._load_state(cfg)
        missing = sorted(((b["shelfarr"].get("status_at") or "", b["shelfarr"]["request_id"])
                          for b in st["books"].values()
                          if (b.get("shelfarr") or {}).get("request_id") and b["shelfarr"]["request_id"] not in by_id
                          and b["shelfarr"].get("status") not in ("completed", "failed")))
    for _, rid in missing[:REFRESH_ONE_BY_ONE]:
        try:
            c, one = _call(conf, "GET", f"/api/v1/requests/{rid}", session)
        except ShelfarrError:
            break
        if c == 200:
            by_id[rid] = one.get("status")
        elif c == 404:
            by_id[rid] = "cancelled"   # deleted/cancelled in Shelfarr
    changed = 0
    now = _ts()
    with fable._lock:
        st = fable._load_state(cfg)
        for b in st["books"].values():
            sh = b.get("shelfarr") or {}
            rid = sh.get("request_id")
            if rid in by_id:
                sh["status_at"] = now
                if by_id[rid] != sh.get("status"):
                    sh["status"] = by_id[rid]
                    changed += 1
        st["shelfarr_refreshed"] = now
        fable._save_state(cfg, st)
        fable.write_public(cfg, st)
    return changed


# ---------- background worker ----------

_jobs: "queue.Queue[str]" = queue.Queue()
_queued: set[str] = set()


def enqueue(book_ids) -> int:
    n = 0
    for bid in book_ids:
        if bid not in _queued:
            _queued.add(bid)
            _jobs.put(bid)
            n += 1
    return n


def queued_ids() -> list[str]:
    return sorted(_queued)


def process(cfg: Config, bid: str, session=None) -> dict | None:
    from . import fable
    conf = load_conf(cfg)
    if not conf:
        return None
    with fable._lock:
        book = fable._load_state(cfg)["books"].get(bid)
    if not book:
        return None
    entry = request_book(conf, book, session)
    _queued.discard(bid)   # before writing books.json, so the dashboard stops showing "Requesting…"
    with fable._lock:
        st = fable._load_state(cfg)
        if bid in st["books"]:
            st["books"][bid]["shelfarr"] = entry
            fable._save_state(cfg, st)
            fable.write_public(cfg, st)
    log.info("Shelfarr: %s — %s", book.get("title"), entry.get("state") + (f" ({entry.get('error')})" if entry.get("error") else ""))
    return entry


def drain(cfg: Config, session=None) -> int:
    n = 0
    while not _jobs.empty():
        bid = _jobs.get()
        try:
            process(cfg, bid, session)
        finally:
            _queued.discard(bid)
        n += 1
    return n


def _worker(cfg: Config) -> None:
    session = requests.Session()
    last_refresh = 0.0
    while True:
        try:
            bid = _jobs.get(timeout=60)
        except queue.Empty:
            bid = None
        if bid:
            try:
                process(cfg, bid, session)
            except Exception:
                log.exception("Shelfarr request failed")
            finally:
                _queued.discard(bid)
            time.sleep(2)   # be gentle with Shelfarr's metadata providers
            continue
        conf = load_conf(cfg)
        if conf and time.time() - last_refresh > REFRESH_S:
            last_refresh = time.time()
            try:
                refresh_statuses(cfg, conf, session)
            except Exception as e:
                log.warning("Shelfarr status refresh failed: %s", e)


def start(cfg: Config) -> None:
    threading.Thread(target=_worker, args=(cfg,), name="shelfarr", daemon=True).start()
