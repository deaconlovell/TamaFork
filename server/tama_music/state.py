"""SQLite state: what we know about every track we've ever wanted."""
from __future__ import annotations

import sqlite3
import time
from pathlib import Path

SCHEMA = """
CREATE TABLE IF NOT EXISTS tracks (
  id          TEXT PRIMARY KEY,
  title       TEXT, artist TEXT, album TEXT, album_id TEXT,
  duration_s  INTEGER, isrc TEXT, art_url TEXT,
  status      TEXT DEFAULT 'pending',   -- pending | ok | failed | skipped
  attempts    INTEGER DEFAULT 0,
  last_error  TEXT,
  yt_id       TEXT,
  match_score REAL,
  size        INTEGER, crc32 TEXT, real_duration_s INTEGER, gain_db REAL,
  updated     REAL
);
CREATE TABLE IF NOT EXISTS meta (k TEXT PRIMARY KEY, v TEXT);
"""


class State:
    """One per thread (the dashboard API's worker opens its own)."""

    def __init__(self, path: Path):
        path.parent.mkdir(parents=True, exist_ok=True)
        self.db = sqlite3.connect(path, timeout=30)
        self.db.row_factory = sqlite3.Row
        self.db.executescript(SCHEMA)
        cols = {r[1] for r in self.db.execute("PRAGMA table_info(tracks)")}
        if "error_kind" not in cols:  # no_match | age | bot | unavailable | other
            self.db.execute("ALTER TABLE tracks ADD COLUMN error_kind TEXT")
        if "explicit" not in cols:
            self.db.execute("ALTER TABLE tracks ADD COLUMN explicit INTEGER")
        self.db.commit()

    def get_meta(self, k: str, default=None):
        r = self.db.execute("SELECT v FROM meta WHERE k=?", (k,)).fetchone()
        return r[0] if r else default

    def set_meta(self, k: str, v) -> None:
        self.db.execute("INSERT INTO meta (k,v) VALUES (?,?) ON CONFLICT(k) DO UPDATE SET v=excluded.v", (k, str(v)))
        self.db.commit()

    def upsert_meta(self, t) -> None:
        self.db.execute(
            """INSERT INTO tracks (id,title,artist,album,album_id,duration_s,isrc,art_url,explicit,updated)
               VALUES (?,?,?,?,?,?,?,?,?,?)
               ON CONFLICT(id) DO UPDATE SET title=excluded.title, artist=excluded.artist,
                 album=excluded.album, album_id=excluded.album_id, duration_s=excluded.duration_s,
                 isrc=excluded.isrc, art_url=excluded.art_url,
                 explicit=COALESCE(excluded.explicit, tracks.explicit)""",
            (t.id, t.title, t.artist, t.album, t.album_id, t.duration_s, t.isrc, t.art_url,
             None if getattr(t, "explicit", None) is None else int(t.explicit), time.time()))

    def get(self, tid: str):
        return self.db.execute("SELECT * FROM tracks WHERE id=?", (tid,)).fetchone()

    def mark_ok(self, tid: str, yt_id: str, score: float, size: int, crc: str, dur: int, gain: float | None):
        self.db.execute("""UPDATE tracks SET status='ok', yt_id=?, match_score=?, size=?, crc32=?,
                           real_duration_s=?, gain_db=?, last_error=NULL, error_kind=NULL, updated=? WHERE id=?""",
                        (yt_id, score, size, crc, dur, gain, time.time(), tid))
        self.db.commit()

    def mark_failed(self, tid: str, err: str, max_attempts: int, kind: str = "other", give_up: bool = False):
        """give_up=True: retrying on its own won't help (needs a link or a YouTube sign-in)."""
        self.db.execute("""UPDATE tracks SET attempts=attempts+1, last_error=?, error_kind=?, updated=?,
                           status=CASE WHEN ? OR attempts+1>=? THEN 'failed' ELSE 'pending' END WHERE id=?""",
                        (err[:500], kind, time.time(), int(give_up), max_attempts, tid))
        self.db.commit()

    def mark_skipped(self, tid: str, why: str):
        self.db.execute("UPDATE tracks SET status='skipped', last_error=?, updated=? WHERE id=?",
                        (why, time.time(), tid))
        self.db.commit()

    def reset(self, tid: str):
        self.db.execute("UPDATE tracks SET status='pending', attempts=0, last_error=NULL, error_kind=NULL "
                        "WHERE id=?", (tid,))
        self.db.commit()

    def forget(self, tid: str):
        self.db.execute("DELETE FROM tracks WHERE id=?", (tid,))
        self.db.commit()

    def all(self):
        return self.db.execute("SELECT * FROM tracks").fetchall()

    def commit(self):
        self.db.commit()
