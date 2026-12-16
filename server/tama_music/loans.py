"""Book loans for the Tama: check out, return, reading positions, daily progress, and the Fable status link.

The device is the source of truth for what's on it ("have"); the server remembers positions for every book
ever borrowed, so a returned book reopens where it was left.

API (all POST JSON, through the dashboard's web server at /api/tama/...; optional header X-Tama-Token):
  /api/tama/books/status     {"device"}                                   -> {"loans": [...], "catalog_version"}
  /api/tama/books/checkout   {"device","id","have":[ids]}                 -> {"ok","url","size","crc32","position","percent","title","author"}
  /api/tama/books/return     {"device","id","position","percent","finished"}
  /api/tama/books/progress   {"device","books":[{"id","position","percent","finished","last_read"}],
                              "sessions":[{"date":"YYYY-MM-DD","id","minutes"}]}

state/books/loans.json:
  {"books": {id: {"state": "out"|"returned", "position", "percent", "finished", "finished_at",
                  "checked_out_at", "returned_at", "last_read", "minutes", "device", "fable": {...}}},
   "sessions": {"YYYY-MM-DD": {id: minutes}}, "devices": {device: {"have": [ids], "seen"}}}
"""
from __future__ import annotations

import json
import logging
import threading
import time
import zlib

from .config import Config
from .publish import _atomic_write

log = logging.getLogger("tama_music")
_lock = threading.RLock()


class LoanError(ValueError):
    pass


def _ts(t: float | None = None) -> str:
    return time.strftime("%Y-%m-%d %H:%M:%S", time.localtime(t or time.time()))


def _path(cfg: Config):
    return cfg.state_dir / "books" / "loans.json"


def load(cfg: Config) -> dict:
    p = _path(cfg)
    if p.exists():
        try:
            d = json.loads(p.read_text())
            d.setdefault("books", {}); d.setdefault("sessions", {}); d.setdefault("devices", {})
            return d
        except Exception:
            log.warning("loans.json unreadable; starting fresh")
    return {"books": {}, "sessions": {}, "devices": {}}


def _save(cfg: Config, d: dict) -> None:
    _path(cfg).parent.mkdir(parents=True, exist_ok=True)
    _atomic_write(_path(cfg), json.dumps(d, ensure_ascii=False))


def on_loan_ids(cfg: Config) -> set:
    return {k for k, v in load(cfg)["books"].items() if v.get("state") == "out"}


def _dev(body: dict) -> str:
    d = str(body.get("device") or "tama")[:32]
    return "".join(c for c in d if c.isalnum() or c in "-_") or "tama"


def _num(v, lo, hi, default=0):
    try:
        v = float(v)
    except (TypeError, ValueError):
        return default
    return max(lo, min(hi, v))


def _sync_have(d: dict, device: str, have) -> None:
    """Whatever the device no longer has counts as returned (e.g. deleted on the device while offline)."""
    if not isinstance(have, list):
        return
    have = {str(x) for x in have}
    d["devices"].setdefault(device, {})["have"] = sorted(have)
    for bid, b in d["books"].items():
        if b.get("state") == "out" and b.get("device") == device and bid not in have:
            b.update(state="returned", returned_at=_ts())
    for bid in have:
        if bid in d["books"] and d["books"][bid].get("state") != "out":
            d["books"][bid].update(state="out", device=device)


def _text_crc(cfg: Config, bid: str) -> str | None:
    from . import library
    return (library.get_book(cfg, bid) or {}).get("text_crc32")


def find_anchor(text: bytes, old_pos: int, anchor: str, old_len: int | None = None) -> int:
    """Where an old position lands in re-converted text: the anchor occurrence nearest the old spot (scaled
    if the text changed length), else the scaled spot itself, snapped to the start of its paragraph."""
    guess = old_pos if not old_len else int(old_pos * len(text) / max(1, old_len))
    a = anchor.encode("utf-8") if anchor else b""
    if a:
        best, i = None, text.find(a)
        while i != -1:
            if best is None or abs(i - guess) < abs(best - guess):
                best = i
            i = text.find(a, i + 1)
        if best is not None:
            return best
    guess = max(0, min(guess, len(text)))
    nl = text.rfind(b"\n", 0, guess)
    return nl + 1 if nl >= 0 else 0


def _reanchor(cfg: Config, bid: str, b: dict) -> None:
    """The book was re-converted since these spots were saved: move them to where their text is now."""
    from . import ebook
    cur = _text_crc(cfg, bid)
    if not cur or not b.get("text_crc32") or b["text_crc32"] == cur:
        return
    try:
        _, text, _ = ebook.read_tbk((cfg.public_dir / "books" / "tbk" / f"{bid}.tbk").read_bytes())
    except Exception:
        return
    tb = text.encode("utf-8")
    old_len = b.get("text_len")
    b["position"] = find_anchor(tb, b.get("position", 0), b.get("anchor", ""), old_len)
    for m in b.get("bookmarks", []):
        m["pos"] = find_anchor(tb, m["pos"], m.get("anchor", ""), old_len)
    for h in b.get("highlights", []):
        ln = h["end"] - h["start"]
        h["start"] = find_anchor(tb, h["start"], h.get("text", "")[:64], old_len)
        h["end"] = h["start"] + ln
    b["text_crc32"] = cur
    b["text_len"] = len(tb)


def _public_loan(bid: str, b: dict, cat: dict | None) -> dict:
    return {"id": bid, "title": (cat or {}).get("title"), "author": (cat or {}).get("author"),
            "state": b.get("state"), "position": b.get("position", 0), "percent": b.get("percent", 0),
            "finished": bool(b.get("finished")), "last_read": b.get("last_read"),
            "minutes": b.get("minutes", 0), "checked_out_at": b.get("checked_out_at"),
            "returned_at": b.get("returned_at"), "finished_at": b.get("finished_at"),
            "highlights": b.get("highlights", []), "bookmarks": b.get("bookmarks", []), "grimmory": b.get("grimmory"),
            "has_cover": bool((cat or {}).get("has_cover")), "fable": b.get("fable")}


# ---------- actions ----------

def status(cfg: Config, body: dict) -> dict:
    from . import library
    with _lock:
        d = load(cfg)
        dev = _dev(body)
        _sync_have(d, dev, body.get("have"))
        d["devices"].setdefault(dev, {})["seen"] = _ts()
        _save(cfg, d)
    idx = library.load_index(cfg)["books"]
    cat = {}
    try:
        cat = json.loads((cfg.public_dir / "books" / "catalog.json").read_text())
    except Exception:
        pass
    return {"ok": True, "catalog_version": cat.get("version"),
            "loans": [_public_loan(k, v, idx.get(k)) for k, v in d["books"].items() if v.get("state") == "out"]}


def checkout(cfg: Config, body: dict) -> dict:
    from . import library
    bid = str(body.get("id") or "")
    book = library.get_book(cfg, bid)
    if not book:
        raise LoanError("That book isn't in the library anymore")
    tbk = cfg.public_dir / "books" / "tbk" / f"{bid}.tbk"
    if not tbk.exists():
        raise LoanError("That book's file is missing on the server; try again after the next library scan")
    data = tbk.read_bytes()
    dev = _dev(body)
    with _lock:
        d = load(cfg)
        _sync_have(d, dev, body.get("have"))
        b = d["books"].setdefault(bid, {"position": 0, "percent": 0, "minutes": 0})
        _reanchor(cfg, bid, b)
        b.update(state="out", device=dev, checked_out_at=_ts(), text_crc32=book.get("text_crc32"),
                 text_len=book.get("text_len"))
        b.pop("returned_at", None)
        _save(cfg, d)
        pos, pct = b.get("position", 0), b.get("percent", 0)
        notes = {"highlights": b.get("highlights", []), "bookmarks": b.get("bookmarks", [])}
    _fable_async(cfg, bid, "currently_reading")
    return {"ok": True, "url": f"books/tbk/{bid}.tbk", "size": len(data), "crc32": f"{zlib.crc32(data):08x}",
            "position": pos, "percent": pct, "title": book.get("title"), "author": book.get("author"), **notes}


MAX_HIGHLIGHTS, MAX_BOOKMARKS = 2000, 500
MAX_READING_SESSIONS = 20000


def _take_reading_sessions(d: dict, body: dict) -> set:
    """Real reading sessions from the Tama: {"id","start","end","seconds","start_pos","end_pos","start_percent",
    "end_percent"} (times "YYYY-MM-DD HH:MM:SS" local). Idempotent on (id, start). Also feeds the per-day minutes."""
    items = body.get("reading_sessions")
    if not isinstance(items, list):
        return set()
    have = {r["uid"] for r in d.setdefault("reading_sessions", [])}
    touched, per_day = set(), {}
    for s in items[:2000]:
        if not isinstance(s, dict):
            continue
        bid, start, end = str(s.get("id") or ""), str(s.get("start") or "")[:19], str(s.get("end") or "")[:19]
        secs = int(_num(s.get("seconds"), 0, 24 * 3600))
        if not bid or len(start) < 19 or len(end) < 19 or secs <= 0:
            continue
        uid = f"{bid}|{start}"
        rec = {"uid": uid, "id": bid, "start": start, "end": end, "seconds": secs,
               "start_pos": int(_num(s.get("start_pos"), 0, 2 ** 31)), "end_pos": int(_num(s.get("end_pos"), 0, 2 ** 31)),
               "start_percent": round(_num(s.get("start_percent"), 0, 100), 1),
               "end_percent": round(_num(s.get("end_percent"), 0, 100), 1)}
        if uid in have:
            d["reading_sessions"] = [rec if r["uid"] == uid else r for r in d["reading_sessions"]]
        else:
            d["reading_sessions"].append(rec)
            have.add(uid)
        touched.add(bid)
    d["reading_sessions"] = d["reading_sessions"][-MAX_READING_SESSIONS:]
    for r in d["reading_sessions"]:
        if r["id"] in touched:
            per_day.setdefault(r["start"][:10], {}).setdefault(r["id"], 0)
            per_day[r["start"][:10]][r["id"]] += r["seconds"]
    for day, books in per_day.items():
        for bid, secs in books.items():
            prev = d["sessions"].setdefault(day, {}).get(bid, 0)
            d["sessions"][day][bid] = max(prev, secs // 60)
    return touched


def _anchor(v) -> str:
    return str(v or "")[:64]


def _clean_notes(item: dict, b: dict) -> None:
    """The Tama sends its full lists; they replace what's stored. Every spot carries a short text anchor."""
    if isinstance(item.get("highlights"), list):
        out = []
        for h in item["highlights"][:MAX_HIGHLIGHTS]:
            if not isinstance(h, dict):
                continue
            st, en = int(_num(h.get("start"), 0, 2 ** 31)), int(_num(h.get("end"), 0, 2 ** 31))
            if en <= st:
                continue
            out.append({"start": st, "end": en, "text": str(h.get("text") or "")[:2000],
                        "created": str(h.get("created") or _ts())[:19]})
        b["highlights"] = out
    if isinstance(item.get("bookmarks"), list):
        out = []
        for m in item["bookmarks"][:MAX_BOOKMARKS]:
            if isinstance(m, dict):
                out.append({"pos": int(_num(m.get("pos"), 0, 2 ** 31)), "anchor": _anchor(m.get("anchor")),
                            "label": str(m.get("label") or "")[:80], "created": str(m.get("created") or _ts())[:19]})
        b["bookmarks"] = out


def _apply_progress(b: dict, item: dict, text_crc: str | None = None) -> bool:
    """Returns True if the book was newly finished."""
    _clean_notes(item, b)        # (offsets refer to the copy the Tama got at checkout; text_crc32 stays as recorded then)
    if "anchor" in item:
        b["anchor"] = _anchor(item.get("anchor"))
    if "position" in item:
        b["position"] = int(_num(item.get("position"), 0, 2 ** 31))
    if "percent" in item:
        b["percent"] = round(_num(item.get("percent"), 0, 100), 1)
    if item.get("last_read"):
        b["last_read"] = str(item["last_read"])[:19]
    newly = bool(item.get("finished")) and not b.get("finished")
    if newly:
        b["finished"] = True
        b["finished_at"] = _ts()
    return newly


def return_book(cfg: Config, body: dict) -> dict:
    bid = str(body.get("id") or "")
    with _lock:
        d = load(cfg)
        b = d["books"].get(bid)
        if not b:
            raise LoanError("That book isn't checked out")
        newly = _apply_progress(b, body, _text_crc(cfg, bid))
        _take_reading_sessions(d, body)
        _recount_minutes(d)
        b.update(state="returned", returned_at=_ts())
        devinfo = d["devices"].get(_dev(body), {})
        if "have" in devinfo:
            devinfo["have"] = [x for x in devinfo["have"] if x != bid]
        _save(cfg, d)
    if newly:
        _fable_async(cfg, bid, "finished")
    _grimmory(cfg, {bid})
    return {"ok": True}


def progress(cfg: Config, body: dict) -> dict:
    finished = []
    with _lock:
        d = load(cfg)
        dev = _dev(body)
        for item in body.get("books") or []:
            if not isinstance(item, dict):
                continue
            bid = str(item.get("id") or "")
            b = d["books"].get(bid)
            if not b:
                continue
            if _apply_progress(b, item, _text_crc(cfg, bid)):
                finished.append(bid)
        for s in body.get("sessions") or []:
            if not isinstance(s, dict):
                continue
            day, bid = str(s.get("date") or "")[:10], str(s.get("id") or "")
            mins = int(_num(s.get("minutes"), 0, 24 * 60))
            if len(day) == 10 and bid and mins:
                prev = d["sessions"].setdefault(day, {}).get(bid, 0)
                d["sessions"][day][bid] = max(prev, mins)     # re-sending the same day is idempotent
        touched = _take_reading_sessions(d, body)
        _recount_minutes(d)
        d["devices"].setdefault(dev, {})["seen"] = _ts()
        d["devices"][dev]["last_progress"] = _ts()
        _save(cfg, d)
    for bid in finished:
        _fable_async(cfg, bid, "finished")
    _grimmory(cfg, touched | {str(i.get("id")) for i in body.get("books") or [] if isinstance(i, dict)})
    return {"ok": True, "finished": finished}


def _recount_minutes(d: dict) -> None:
    totals: dict[str, int] = {}
    for day in d["sessions"].values():
        for bid, m in day.items():
            totals[bid] = totals.get(bid, 0) + m
    for bid, m in totals.items():
        if bid in d["books"]:
            d["books"][bid]["minutes"] = m


def _grimmory(cfg: Config, ids) -> None:
    from . import grimmory
    for bid in ids:
        if bid:
            grimmory.enqueue(cfg, bid)


# ---------- Fable status link (experimental) ----------

def _fable_async(cfg: Config, bid: str, status_value: str) -> None:
    from . import fable_write
    if not fable_write.enabled(cfg):
        return
    threading.Thread(target=_fable_set, args=(cfg, bid, status_value), daemon=True).start()


def _fable_set(cfg: Config, bid: str, status_value: str) -> None:
    from . import fable_write, library
    book = library.get_book(cfg, bid) or {}
    try:
        res = fable_write.set_status_for(cfg, book, status_value)
    except Exception as e:
        res = {"ok": False, "error": str(e)[:200]}
    with _lock:
        d = load(cfg)
        if bid in d["books"]:
            d["books"][bid]["fable"] = {**res, "status": status_value, "at": _ts()}
            _save(cfg, d)


# ---------- dashboard ----------

def write_public(cfg: Config) -> None:
    from . import fable_write, library
    d = load(cfg)
    idx = library.load_index(cfg)["books"]
    books = [_public_loan(k, v, idx.get(k)) for k, v in d["books"].items()]
    books.sort(key=lambda b: (b["state"] != "out", -(time.mktime(time.strptime(b["last_read"][:19], "%Y-%m-%d %H:%M:%S"))
                                                     if b.get("last_read") and len(b["last_read"]) >= 19 else 0)))
    today = time.strftime("%Y-%m-%d")
    week = [time.strftime("%Y-%m-%d", time.localtime(time.time() - 86400 * i)) for i in range(7)]
    mins_week = sum(sum(d["sessions"].get(day, {}).values()) for day in week)
    from . import dictionary, grimmory
    out = {"grimmory": grimmory.public_status(cfg),"updated": _ts(), "library": library.status(cfg), "fable": fable_write.public_status(cfg),
           "dictionary": dictionary.status(cfg),
           "devices": d["devices"], "books": books[:200],
           "minutes_today": sum(d["sessions"].get(today, {}).values()), "minutes_week": mins_week,
           "finished_count": sum(1 for b in d["books"].values() if b.get("finished"))}
    _atomic_write(cfg.public_dir / "reading.json", json.dumps(out, ensure_ascii=False) + "\n")
