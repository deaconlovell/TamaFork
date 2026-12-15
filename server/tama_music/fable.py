"""Watch Fable book lists (e.g. "Want to Read") and show new books on the dashboard.

Fable's list page loads its books from a public JSON feed:
  https://fable.co/api/lists/<list id>/books?limit=100&offset=N   -> {"count", "next", "results": [{"book": {...}, "sort_value"}]}
It is undocumented, so every response is checked; if the format changes the dashboard says so
instead of quietly finding nothing.

config/fable.json      {"lists": ["<list id>", ...]}   (managed from the dashboard; FABLE_LISTS env adds more)
state/fable.json       every book ever seen: status new | seen | removed, first_seen, ...
public/books.json      what the dashboard shows
"""
from __future__ import annotations

import json
import logging
import os
import re
import threading
import time

import requests

from .config import Config
from .publish import _atomic_write

log = logging.getLogger("tama_music")

FEED = "https://fable.co/api/lists/{list_id}/books"
PAGE = 100
MAX_PAGES = 60            # 6,000 books: a safety stop, not a real limit
UA = "tama-music/1.0 (personal list watcher; checks once a day)"
LIST_ID = re.compile(r"[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}", re.I)
_lock = threading.RLock()


class FableFormatError(RuntimeError):
    pass


def _ts(t: float | None = None) -> str:
    return time.strftime("%Y-%m-%d %H:%M:%S", time.localtime(t or time.time()))


def parse_list_id(text: str) -> str | None:
    """Accepts a list id or any fable.co/book-list/<id>... link."""
    m = LIST_ID.search(text or "")
    return m.group(0).lower() if m else None


# ---------- config ----------

def _config_path(cfg: Config):
    return cfg.config_dir / "fable.json"


def list_ids(cfg: Config) -> list[str]:
    ids = []
    p = _config_path(cfg)
    if p.exists():
        try:
            ids = [i for i in json.loads(p.read_text()).get("lists", []) if parse_list_id(i)]
        except Exception as e:
            log.warning("config/fable.json unreadable (%s)", e)
    for x in os.environ.get("FABLE_LISTS", "").split(","):
        i = parse_list_id(x)
        if i and i not in ids:
            ids.append(i)
    return ids


def set_lists(cfg: Config, ids: list[str]) -> None:
    with _lock:
        _atomic_write(_config_path(cfg), json.dumps({"lists": ids}, indent=1) + "\n")


# ---------- fetching ----------

def normalize(item: dict) -> dict:
    b = item.get("book")
    if not isinstance(b, dict) or not b.get("id") or not b.get("title"):
        raise FableFormatError("a list entry has no book id/title")
    authors = [a.get("name", "") for a in (b.get("authors") or []) if isinstance(a, dict) and a.get("name")]
    isbn = str(b.get("isbn") or b.get("display_isbn") or "")
    url = b.get("url") or ""
    if url.startswith("/"):
        url = "https://fable.co" + url
    series = b.get("series")
    if isinstance(series, dict):
        series = series.get("name")
    return {
        "id": str(b["id"]),
        "title": b.get("title") or "",
        "subtitle": b.get("subtitle") or "",
        "authors": authors,
        "isbn": isbn if re.fullmatch(r"97[89]\d{10}", isbn) else "",
        "cover": b.get("cover_image_small") or b.get("cover_image") or "",
        "url": url or f"https://fable.co/book/{b['id']}",
        "published": (b.get("published_date") or "")[:10],
        "pages": b.get("page_count") or None,
        "series": series if isinstance(series, str) else "",
        "sort": item.get("sort_value"),
    }


def fetch_list(list_id: str, session=None, sleep=time.sleep) -> tuple[int, list[dict]]:
    """Returns (count Fable reports, all books). Raises on network or format problems."""
    s = session or requests.Session()
    books, offset, count = [], 0, None
    for _ in range(MAX_PAGES):
        r = s.get(FEED.format(list_id=list_id), params={"limit": PAGE, "offset": offset},
                  headers={"User-Agent": UA, "Accept": "application/json"}, timeout=30)
        if r.status_code == 404:
            raise FableFormatError("Fable says this list doesn't exist (or it's private now)")
        r.raise_for_status()
        try:
            data = r.json()
        except ValueError:
            raise FableFormatError("Fable sent a web page instead of the book list (feed changed or blocked)")
        if not isinstance(data, dict) or not isinstance(data.get("results"), list) or "count" not in data:
            raise FableFormatError("Fable's list feed changed format (no count/results)")
        count = int(data["count"])
        page = [normalize(it) for it in data["results"]]
        books.extend(page)
        if not data.get("next") or not page:
            break
        offset += len(page)
        sleep(1)
    return count or 0, books


# ---------- state ----------

def _load_state(cfg: Config) -> dict:
    p = cfg.state_dir / "fable.json"
    if p.exists():
        try:
            return json.loads(p.read_text())
        except Exception as e:
            log.warning("state/fable.json unreadable (%s), starting fresh", e)
    return {"lists": {}, "books": {}}


def _save_state(cfg: Config, st: dict) -> None:
    _atomic_write(cfg.state_dir / "fable.json", json.dumps(st, ensure_ascii=False))


def check(cfg: Config, session=None, sleep=time.sleep) -> dict:
    """Fetch every configured list, record new/removed books, write public/books.json."""
    with _lock:
        cfg.ensure_dirs()
        st = _load_state(cfg)
        now = time.time()
        summary = {}
        for lid in list_ids(cfg):
            meta = st["lists"].setdefault(lid, {"first_check": None})
            try:
                count, books = fetch_list(lid, session, sleep)
            except Exception as e:
                meta.update(error=str(e)[:200], last_try=_ts(now))
                log.warning("Fable list %s: %s", lid, e)
                summary[lid] = {"error": str(e)}
                continue
            baseline = meta.get("first_check") is None   # first look: everything is "already there"
            seen_now = set()
            new = 0
            for b in books:
                seen_now.add(b["id"])
                old = st["books"].get(b["id"])
                lists = set(old.get("lists", [])) if old else set()
                lists.add(lid)
                if old is None:
                    status = "seen" if baseline else "new"
                    new += status == "new"
                    st["books"][b["id"]] = {**b, "lists": sorted(lists), "status": status,
                                           "first_seen": _ts(now), "on_list": True}
                else:
                    keep = {k: old[k] for k in ("status", "first_seen", "shelfarr") if k in old}
                    if keep.get("status") == "removed":
                        keep["status"] = "seen"
                    st["books"][b["id"]] = {**b, **keep, "lists": sorted(lists), "on_list": True}
            complete = len(books) >= count   # only trust removals when we got the whole list
            removed = 0
            if complete:
                for bid, b in st["books"].items():
                    if lid in b.get("lists", []) and bid not in seen_now:
                        b["lists"] = [x for x in b["lists"] if x != lid]
                        if not b["lists"] and b.get("on_list"):
                            b["on_list"] = False
                            b["status"] = "removed"
                            b["removed_at"] = _ts(now)
                            removed += 1
            meta.update(count=count, fetched=len(books), last_check=_ts(now), error=None,
                        first_check=meta.get("first_check") or _ts(now),
                        incomplete=None if complete else f"got {len(books)} of {count}")
            summary[lid] = {"count": count, "new": new, "removed": removed}
            log.info("Fable list %s: %d books, %d new, %d removed%s", lid, count, new, removed,
                     "" if complete else " (incomplete fetch, removals skipped)")
        # forget lists that were removed from the config
        for lid in list(st["lists"]):
            if lid not in list_ids(cfg):
                st["lists"].pop(lid)
        st["checked"] = _ts(now)
        _save_state(cfg, st)
        write_public(cfg, st)
    # new books → Shelfarr requests (only books detected as new; never the baseline list)
    from . import shelfarr
    conf = shelfarr.load_conf(cfg)
    if conf and conf.get("auto"):
        todo = [bid for bid, b in st["books"].items()
                if b.get("status") == "new" and b.get("on_list") and not b.get("shelfarr")]
        if todo:
            log.info("Shelfarr: requesting %d new book(s) from Fable", shelfarr.enqueue(todo))
    return summary


def write_public(cfg: Config, st: dict | None = None) -> None:
    with _lock:
        st = st or _load_state(cfg)
        ids = list_ids(cfg)
        books = [b for b in st["books"].values() if b.get("on_list") or b.get("status") == "removed"]
        books = [b for b in books if b.get("status") == "removed" or set(b.get("lists", [])) & set(ids)]
        # new (newest detection first), then the rest of the list in Fable's order, then removed
        new_books = sorted((b for b in books if b.get("status") == "new"),
                           key=lambda b: (b.get("first_seen") or "", b.get("sort") or 0), reverse=True)
        seen = sorted((b for b in books if b.get("status") == "seen"), key=lambda b: -(b.get("sort") or 0))
        gone = sorted((b for b in books if b.get("status") == "removed"),
                      key=lambda b: b.get("removed_at") or "", reverse=True)
        rest = seen + gone
        lists = [{"id": i, **{k: v for k, v in st["lists"].get(i, {}).items()},
                  "url": f"https://fable.co/book-list/{i}"} for i in ids]
        from . import shelfarr
        sconf = shelfarr.load_conf(cfg)
        reqd = [b for b in books if b.get("shelfarr")]
        counts: dict[str, int] = {}
        for b in reqd:
            sh = b["shelfarr"]
            k = sh.get("status") or sh.get("state")
            counts[k] = counts.get(k, 0) + 1
        _atomic_write(cfg.public_dir / "books.json", json.dumps({
            "shelfarr": {**shelfarr.public_conf(sconf), "counts": counts, "queued": shelfarr.queued_ids(),
                         "refreshed": st.get("shelfarr_refreshed")},
            "updated": _ts(), "checked": st.get("checked"), "lists": lists,
            "next_check": _ts(time.mktime(time.strptime(st["checked"], "%Y-%m-%d %H:%M:%S")) + interval_hours() * 3600)
                          if st.get("checked") else None,
            "total": sum(1 for b in books if b.get("on_list")), "new_count": len(new_books),
            "books": new_books + rest}, ensure_ascii=False) + "\n")


def mark_seen(cfg: Config, ids: list[str] | None = None) -> int:
    """ids=None: mark every new book as seen."""
    with _lock:
        st = _load_state(cfg)
        n = 0
        for bid, b in st["books"].items():
            if b.get("status") == "new" and (ids is None or bid in ids):
                b["status"] = "seen"
                n += 1
        _save_state(cfg, st)
        write_public(cfg, st)
        return n


# ---------- background ----------

def interval_hours() -> float:
    return float(os.environ.get("FABLE_INTERVAL_HOURS", "24"))


_wake = threading.Event()


def check_soon() -> None:
    _wake.set()


def _loop(cfg: Config) -> None:
    session = requests.Session()
    while True:
        try:
            if list_ids(cfg):
                check(cfg, session)
            else:
                write_public(cfg)
        except Exception:
            log.exception("Fable check failed")
        _wake.wait(timeout=interval_hours() * 3600)
        _wake.clear()


def start(cfg: Config) -> None:
    threading.Thread(target=_loop, args=(cfg,), name="fable", daemon=True).start()
