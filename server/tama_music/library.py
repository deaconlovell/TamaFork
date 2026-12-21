"""The Tama's lending library: every EPUB in the book folder, converted to TBK and listed in a catalog.

LIBRARY_DIR (default /books, mounted read-only)  ->  converted once per file (cached by path+size+mtime)

public/books/
  catalog.json         {"schema":1, "version", "generated", "count", "sha1", "file":"catalog.tsv"}
  catalog.tsv          "#id title author series series_index words size added", tab-separated,
                       sorted by title (ignoring "The/A/An"); one line per book
  tbk/<id>.tbk         the book (see ebook.py)
  thumbs/<id>.565      60x90 RGB565 LE cover thumbnail
  web/<id>.jpg         cover for the dashboard
state/books/index.json  {relpath: {"size","mtime","id"|None,"error"}}, {"books": {id: meta + path, added}}
"""
from __future__ import annotations

import hashlib
import io
import json
import logging
import os
import re
import threading
import time
import zlib
from pathlib import Path

from . import ebook, names
from .config import Config
from .publish import _atomic_write


def _atomic_bytes(path, data: bytes) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_name(path.name + ".part")
    tmp.write_bytes(data)
    tmp.replace(path)

log = logging.getLogger("tama_music")

SCAN_EVERY_S = 30 * 60
OTHER_FORMATS = (".mobi", ".azw3", ".azw", ".kfx", ".pdf", ".fb2", ".cbz", ".cbr", ".docx", ".rtf", ".txt", ".lit",
                 ".pdb", ".djvu", ".m4b", ".mp3")
_lock = threading.RLock()
_wake = threading.Event()
_status: dict = {"state": "idle"}


def _ts(t: float | None = None) -> str:
    return time.strftime("%Y-%m-%d %H:%M:%S", time.localtime(t or time.time()))


def books_dir(cfg: Config) -> Path:
    return cfg.public_dir / "books"


def _index_path(cfg: Config) -> Path:
    return cfg.state_dir / "books" / "index.json"


def load_index(cfg: Config) -> dict:
    p = _index_path(cfg)
    if p.exists():
        try:
            return json.loads(p.read_text())
        except Exception:
            log.warning("books index unreadable, rebuilding")
    return {"files": {}, "books": {}, "version": 0}


def _save_index(cfg: Config, idx: dict) -> None:
    _index_path(cfg).parent.mkdir(parents=True, exist_ok=True)
    _atomic_write(_index_path(cfg), json.dumps(idx, ensure_ascii=False))


def sort_key(title: str) -> str:
    t = re.sub(r"^(the|a|an)\s+", "", (title or "").strip().lower())
    return re.sub(r"[^\w ]", "", t)


def _clean(s) -> str:
    return re.sub(r"[\t\r\n]+", " ", str(s or "")).strip()


def _write_outputs(cfg: Config, tbk: bytes, meta: dict, thumb: bytes | None, cover_src: bytes | None) -> None:
    bd = books_dir(cfg)
    for d in ("tbk", "thumbs", "web"):
        (bd / d).mkdir(parents=True, exist_ok=True)
    _atomic_bytes(bd / "tbk" / f"{meta['id']}.tbk", tbk)
    if thumb:
        _atomic_bytes(bd / "thumbs" / f"{meta['id']}.565", thumb)
    if cover_src:
        try:
            from PIL import Image, ImageOps
            im = ImageOps.fit(Image.open(io.BytesIO(cover_src)).convert("RGB"), (120, 180), Image.LANCZOS)
            buf = io.BytesIO()
            im.save(buf, "JPEG", quality=82)
            _atomic_bytes(bd / "web" / f"{meta['id']}.jpg", buf.getvalue())
        except Exception:
            pass


RAW_FIELDS = ("title", "subtitle", "full_title", "author", "authors", "series", "series_index")


def apply_names(cfg: Config, idx: dict) -> int:
    """Set each book's title/author/series/subtitle as the Tama shows them (Grimmory first, then the EPUB's own
    details, cleaned; see names.py). The converter's own values stay in book["raw"]. Returns how many changed."""
    from . import grimmory
    try:
        grim = grimmory.catalog_meta(cfg)
    except Exception:
        log.exception("Grimmory book details")
        grim = {}
    changed = 0
    for b in idx["books"].values():
        raw = b.get("raw")
        if not raw:                                      # converted before names.py: its fields are still raw
            raw = b["raw"] = {k: b.get(k) for k in RAW_FIELDS}
        s = names.shown({**raw, "path": b.get("path", "")}, grim.get(b.get("path")))
        if any(b.get(k) != v for k, v in s.items()):
            changed += 1
            b.update(s)
    return changed


def publish_catalog(cfg: Config, idx: dict) -> dict:
    rows = sorted(idx["books"].values(), key=lambda b: (sort_key(b["title"]), b["author"].lower(), b["id"]))
    lines = ["#id\ttitle\tauthor\tseries\tseries_index\twords\tsize\tadded\tsubtitle"]
    for b in rows:
        lines.append("\t".join(_clean(x) for x in (b["id"], b["title"], b["author"], b.get("series"),
                                                     b.get("series_index"), b.get("words"), b.get("size"),
                                                     (b.get("added") or "")[:10], b.get("subtitle"))))
    tsv = ("\n".join(lines) + "\n").encode("utf-8")
    sha = hashlib.sha1(tsv).hexdigest()
    bd = books_dir(cfg)
    bd.mkdir(parents=True, exist_ok=True)
    old = {}
    try:
        old = json.loads((bd / "catalog.json").read_text())
    except Exception:
        pass
    version = old.get("version", 0) + (0 if old.get("sha1") == sha else 1)
    _atomic_bytes(bd / "catalog.tsv", tsv)
    cat = {"schema": 1, "version": version, "generated": _ts(), "count": len(rows), "sha1": sha, "file": "catalog.tsv"}
    _atomic_write(bd / "catalog.json", json.dumps(cat) + "\n")
    return cat


def scan(cfg: Config, limit: int | None = None) -> dict:
    """Convert new/changed EPUBs, drop deleted ones (unless on loan), publish the catalog."""
    from . import loans
    lib = cfg.library_dir
    if not lib.is_dir():
        _status.update(state="no_library", message=f"Book folder {lib} isn't mounted")
        return {"error": "no library folder"}
    with _lock:
        idx = load_index(cfg)
        if idx.get("converter") != ebook.CONVERTER:      # converter improved: convert everything again
            idx["files"] = {}
            idx["converter"] = ebook.CONVERTER
        seen, added, failed, unsupported, n = set(), 0, 0, 0, 0
        unsupported_files: list[str] = []
        _status.update(state="scanning", started=_ts(), done=0)
        for root, dirs, files in os.walk(lib):
            dirs[:] = [d for d in dirs if not d.startswith(".")]
            for f in files:
                p = Path(root) / f
                rel = str(p.relative_to(lib))
                low = f.lower()
                if not low.endswith(".epub"):
                    if low.endswith(OTHER_FORMATS):
                        unsupported += 1
                        unsupported_files.append(rel)
                    continue
                seen.add(rel)
                try:
                    stt = p.stat()
                except OSError:
                    continue
                old = idx["files"].get(rel)
                if old and old.get("size") == stt.st_size and old.get("mtime") == int(stt.st_mtime):
                    continue
                if limit is not None and n >= limit:
                    continue
                n += 1
                try:
                    data = p.read_bytes()
                    book = ebook.read_epub(data)
                    tbk, meta, thumb = ebook.build_tbk(book)
                    _write_outputs(cfg, tbk, meta, thumb, book.cover)
                    prev = idx["books"].get(meta["id"]) or next(
                        (b for b in idx["books"].values() if b.get("path") == rel), None)   # same file, new id
                    if prev and prev.get("path") != rel and (lib / prev["path"]).exists():
                        log.info("library: %s is a copy of %s; skipping", rel, prev["path"])
                    meta.pop("chapters", None)
                    meta["raw"] = {k: meta.get(k) for k in RAW_FIELDS}
                    idx["books"][meta["id"]] = {**meta, "path": rel, "size": len(tbk),
                                                "added": (prev or {}).get("added") or _ts(),
                                                "has_cover": thumb is not None}
                    if old and old.get("id") and old["id"] != meta["id"]:
                        idx["books"].pop(old["id"], None)   # file's text changed: new id
                    idx["files"][rel] = {"size": stt.st_size, "mtime": int(stt.st_mtime), "id": meta["id"]}
                    added += 1
                except Exception as e:
                    idx["files"][rel] = {"size": stt.st_size, "mtime": int(stt.st_mtime), "id": None,
                                         "error": str(e)[:200]}
                    failed += 1
                    log.warning("library: can't convert %s: %s", rel, e)
                _status["done"] = added + failed
        # forget deleted files; keep their converted book while it's on loan
        on_loan = loans.on_loan_ids(cfg)
        for rel in list(idx["files"]):
            if rel not in seen:
                bid = idx["files"].pop(rel).get("id")
                if bid and not any(v.get("id") == bid for v in idx["files"].values()):
                    if bid in on_loan:
                        idx["books"].get(bid, {})["gone"] = True
                    else:
                        idx["books"].pop(bid, None)
                        for sub, ext in (("tbk", "tbk"), ("thumbs", "565"), ("web", "jpg")):
                            (books_dir(cfg) / sub / f"{bid}.{ext}").unlink(missing_ok=True)
        # drop books no file produces any more (e.g. ids changed after a converter update), unless on loan
        live = {v.get("id") for v in idx["files"].values() if v.get("id")}
        for bid in list(idx["books"]):
            if bid in live:
                continue
            if bid in on_loan:
                idx["books"][bid]["gone"] = True
                continue
            idx["books"].pop(bid)
            for sub, ext in (("tbk", "tbk"), ("thumbs", "565"), ("web", "jpg")):
                (books_dir(cfg) / sub / f"{bid}.{ext}").unlink(missing_ok=True)
        apply_names(cfg, idx)
        idx["unsupported"] = unsupported
        idx["unsupported_files"] = sorted(unsupported_files)
        idx["errors"] = {rel: v["error"] for rel, v in idx["files"].items() if v.get("error")}
        idx["scanned"] = _ts()
        _save_index(cfg, idx)
        cat = publish_catalog(cfg, {"books": {k: v for k, v in idx["books"].items()
                                              if not v.get("gone") and not v.get("picture_book")}})
        _status.update(state="idle", finished=_ts(), count=cat["count"])
        try:
            loans.write_public(cfg)
        except Exception:
            log.exception("reading.json")
        log.info("library: %d books (%d new/changed, %d failed, %d non-EPUB)", cat["count"], added, failed, unsupported)
        return {"count": cat["count"], "added": added, "failed": failed, "unsupported": unsupported,
                "version": cat["version"]}


def get_book(cfg: Config, bid: str) -> dict | None:
    return load_index(cfg)["books"].get(bid)


def status(cfg: Config) -> dict:
    idx = load_index(cfg)
    return {**_status, "count": len([b for b in idx["books"].values() if not b.get("gone") and not b.get("picture_book")]),
            "scanned": idx.get("scanned"), "unsupported": idx.get("unsupported", 0),
            "errors": len(idx.get("errors", {})), "error_list": list((idx.get("errors") or {}).items())[:20],
            "unsupported_list": (idx.get("unsupported_files") or [])[:100],
            "picture_books": sorted(f'{b["title"]} — {b["author"]}' for b in idx["books"].values()
                                    if b.get("picture_book") and not b.get("gone"))[:100],
            "library_dir": str(cfg.library_dir), "mounted": cfg.library_dir.is_dir()}


def scan_soon() -> None:
    _wake.set()


def _loop(cfg: Config) -> None:
    while True:
        try:
            scan(cfg)
        except Exception:
            log.exception("library scan failed")
            _status.update(state="error")
        _wake.wait(timeout=SCAN_EVERY_S)
        _wake.clear()


def start(cfg: Config) -> None:
    threading.Thread(target=_loop, args=(cfg,), name="library", daemon=True).start()
