"""Write the files the ESP32 reads. Everything is written to a temp name and renamed,
and manifest.json goes last, so the device never sees a half-finished update.

public/
  manifest.json         small: version + hashes; the device checks this first
  tracks.tsv            one line per track, sorted by id (byte order) -> device merge-diffs line by line
  playlists.json        [{name, slug, count, snapshot}]
  playlists/<slug>.m3u  tracks in Spotify order (relative paths)
  tracks/<xx>/<id>.mp3  xx = first two chars of the id, lowercased
  art/<album_id>.565|.jpg
  status.json           live progress (written by sync.py) - read by the dashboard
  index.html            the dashboard page
"""
from __future__ import annotations

import hashlib
import json
import re
import time
import unicodedata
from pathlib import Path

TSV_HEADER = "#id\tpath\tsize\tcrc32\tduration\tgain_db\talbum_id\ttitle\tartist\talbum"


def track_rel_path(tid: str) -> str:
    return f"tracks/{tid[:2].lower()}/{tid}.mp3"


def clean(s) -> str:
    return re.sub(r"[\t\r\n]+", " ", str(s or "")).strip()


def slugify(name: str, taken: set[str]) -> str:
    s = unicodedata.normalize("NFKD", name).encode("ascii", "ignore").decode().lower()
    s = re.sub(r"[^a-z0-9]+", "-", s).strip("-")[:40] or "playlist"
    base, n = s, 2
    while s in taken:
        s = f"{base}-{n}"
        n += 1
    taken.add(s)
    return s


def _atomic_write(path: Path, data: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_name(path.name + ".part")
    tmp.write_text(data, encoding="utf-8", newline="\n")
    tmp.replace(path)


def _sha1(s: str) -> str:
    return hashlib.sha1(s.encode("utf-8")).hexdigest()


def publish(public: Path, rows: dict, playlists: list, art_size: int) -> dict:
    """rows: id -> sqlite Row (status ok and file present). playlists: list of (name, snapshot, [ids])."""
    lines = [TSV_HEADER]
    total_bytes = 0
    for tid in sorted(rows):  # byte order (Python str order == byte order for ASCII ids)
        r = rows[tid]
        gain = "" if r["gain_db"] is None else f"{r['gain_db']:.2f}"
        lines.append("\t".join([tid, track_rel_path(tid), str(r["size"]), r["crc32"],
                                str(r["real_duration_s"] or r["duration_s"] or 0), gain,
                                clean(r["album_id"]), clean(r["title"]), clean(r["artist"]), clean(r["album"])]))
        total_bytes += r["size"] or 0
    tsv = "\n".join(lines) + "\n"

    taken: set[str] = set()
    pl_meta = []
    m3us: dict[str, str] = {}
    keep_playlists = playlists is None  # Spotify unavailable: leave the existing playlist files alone
    for name, snapshot, ids in (playlists or []):
        slug = slugify(name, taken)
        present = [i for i in ids if i in rows]
        out = ["#EXTM3U", f"#PLAYLIST:{clean(name)}"]
        for i in present:
            r = rows[i]
            out.append(f"#EXTINF:{r['real_duration_s'] or r['duration_s'] or 0},{clean(r['artist'])} - {clean(r['title'])}")
            out.append("../" + track_rel_path(i))
        m3us[slug] = "\n".join(out) + "\n"
        pl_meta.append({"name": name, "slug": slug, "count": len(present), "total": len(ids), "snapshot": snapshot})
    pl_json = json.dumps(pl_meta, ensure_ascii=False, indent=1)

    manifest_path = public / "manifest.json"
    old = {}
    if manifest_path.exists():
        try:
            old = json.loads(manifest_path.read_text())
        except Exception:
            old = {}
    pl_hash = _sha1(pl_json + "".join(m3us[k] for k in sorted(m3us)))
    if keep_playlists:
        pl_hash = old.get("playlists", {}).get("sha1", pl_hash)
        try:
            pl_meta = json.loads((public / "playlists.json").read_text())
        except Exception:
            pl_meta = []
    tsv_hash = _sha1(tsv)
    changed = (old.get("tracks", {}).get("sha1") != tsv_hash or old.get("playlists", {}).get("sha1") != pl_hash)
    version = int(old.get("version", 0)) + (1 if changed else 0)

    # write playlists (and remove stale m3u files), then tracks, then manifest last
    pdir = public / "playlists"
    pdir.mkdir(parents=True, exist_ok=True)
    if not keep_playlists:
        for slug, text in m3us.items():
            _atomic_write(pdir / f"{slug}.m3u", text)
        for f in pdir.glob("*.m3u"):
            if f.stem not in m3us:
                f.unlink()
        _atomic_write(public / "playlists.json", pl_json + "\n")
    _atomic_write(public / "tracks.tsv", tsv)
    manifest = {
        "schema": 1,
        "version": version,
        "generated": time.strftime("%Y-%m-%dT%H:%M:%S%z"),
        "tracks": {"count": len(rows), "bytes": total_bytes, "sha1": tsv_hash, "file": "tracks.tsv"},
        "playlists": {"count": len(pl_meta), "sha1": pl_hash, "file": "playlists.json"},
        "art": {"size": art_size, "format": "rgb565le", "dir": "art"},
    }
    _atomic_write(manifest_path, json.dumps(manifest, indent=1) + "\n")
    return manifest
