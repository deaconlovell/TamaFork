"""Find the YouTube Music version of a Spotify track.

Search YouTube Music (songs first, then videos), score each result on title,
artist and duration, and accept the best one above a threshold.
"""
from __future__ import annotations

import re
import unicodedata
from dataclasses import dataclass
from difflib import SequenceMatcher

BAD_WORDS = ("live", "remix", "cover", "karaoke", "instrumental", "sped up", "slowed", "nightcore",
             "8d", "reverb", "acoustic", "demo", "tribute", "lyrics video", "1 hour", "loop")

# Censored versions. Checked on the raw title, because norm() strips "(... Edit)" parentheticals.
CLEAN_WORDS = ("clean", "radio edit", "radio version", "edited", "censored", "clean version", "explicit removed")

# Bump when matching improves: songs that failed with "no match" get a fresh try.
MATCHER_VERSION = 2

SONG_THRESHOLD = 0.62
VIDEO_THRESHOLD = 0.72


@dataclass
class Candidate:
    video_id: str
    title: str
    artists: list[str]
    duration_s: int
    kind: str  # "song" or "video"
    score: float = 0.0
    explicit: bool | None = None  # YouTube Music's "E" badge; None = unknown (videos)


def norm(s: str) -> str:
    """Lowercase, fold accents (é→e), drop punctuation. Keeps every script: Cyrillic, kana, kanji, hangul..."""
    s = unicodedata.normalize("NFKD", s or "")
    s = "".join(ch for ch in s if not unicodedata.combining(ch)).casefold()
    s = re.sub(r"\s*[\(\[][^\)\]]*(feat|ft\.|with|remaster|version|edit|mono|stereo|from)[^\)\]]*[\)\]]", " ", s)
    s = re.sub(r"\s+-\s+.*(remaster|version|edit|mono|stereo|from).*$", " ", s)
    s = re.sub(r"\b(feat|ft)\.?\b.*$", " ", s)
    s = re.sub(r"[\W_]+", " ", s)
    return " ".join(s.split())


def _latin(s: str) -> bool | None:
    """True if mostly Latin letters, False if mostly another script, None if no letters."""
    letters = [ch for ch in unicodedata.normalize("NFKD", s or "") if ch.isalpha()]
    if not letters:
        return None
    return sum(ch.isascii() for ch in letters) / len(letters) >= 0.5


def _sim(a: str, b: str) -> float:
    a, b = norm(a), norm(b)
    if not a or not b:
        return 0.0
    if a == b:
        return 1.0
    r = SequenceMatcher(None, a, b).ratio()
    if a in b or b in a:
        r = max(r, 0.85)
    return r


def _has_word(w: str, text: str) -> bool:
    return re.search(rf"\b{re.escape(w)}\b", text) is not None


def score(track_title: str, track_artists: list[str], track_dur: int, c: Candidate,
          explicit: bool | None = None) -> float:
    # duration: hard reject if way off
    d = abs((c.duration_s or 0) - track_dur)
    limit = max(10, 0.08 * track_dur)
    if not c.duration_s or d > limit:
        return 0.0
    dur_s = 1.0 - d / limit

    title_s = _sim(track_title, c.title)
    # artist: best match of any Spotify artist against any YT artist (or the YT title for videos)
    yt_artist_text = " ".join(c.artists) + (" " + c.title if c.kind == "video" else "")
    artist_s = max((_sim(a, yt_artist_text) if c.kind == "video" else
                    max((_sim(a, ya) for ya in c.artists), default=0.0))
                   for a in track_artists) if track_artists else 0.0
    if c.kind == "video":
        artist_s = max(artist_s, 1.0 if any(norm(a) and norm(a) in norm(yt_artist_text) for a in track_artists) else 0.0)

    # Same song, title in another script (二十歳の恋 vs "Hatachi no Koi", Танцевать vs "Tantsevat"):
    # trust it only when the artist matches and the length is within 3 s.
    lat_t, lat_c = _latin(track_title), _latin(c.title)
    if title_s < 0.6 and lat_t is not None and lat_c is not None and lat_t != lat_c and artist_s >= 0.9 and d <= 3:
        title_s = 0.6
    if title_s < 0.45:
        return 0.0  # right artist and length isn't enough: a different song by them is still wrong

    pen = 0.0
    lt, ct = norm(track_title), norm(c.title)
    for w in BAD_WORDS:
        if re.search(rf"\b{re.escape(w)}\b", ct) and not re.search(rf"\b{re.escape(w)}\b", lt):
            pen += 0.3
    # Never trade the explicit original for a clean/radio edit.
    raw_t, raw_c = (track_title or "").lower(), (c.title or "").lower()
    if any(_has_word(w, raw_c) and not _has_word(w, raw_t) for w in CLEAN_WORDS):
        pen += 0.5
    if explicit is True and c.explicit is False:
        pen += 0.5
    return round(0.45 * title_s + 0.30 * artist_s + 0.25 * dur_s - pen, 4)


def _cands(results: list[dict], kind: str) -> list[Candidate]:
    out = []
    for r in results:
        vid = r.get("videoId")
        if not vid:
            continue
        out.append(Candidate(vid, r.get("title", ""), [a.get("name", "") for a in r.get("artists") or []],
                             int(r.get("duration_seconds") or 0), kind,
                             explicit=r.get("isExplicit") if kind == "song" else None))
    return out


class Matcher:
    def __init__(self, ytm=None):
        if ytm is None:
            from ytmusicapi import YTMusic
            ytm = YTMusic()
        self.ytm = ytm

    def find(self, title: str, artists: list[str], duration_s: int, isrc: str = "",
             explicit: bool | None = None) -> Candidate | None:
        query = f"{artists[0] if artists else ''} {title}".strip()
        pools: list[tuple[list[Candidate], float]] = []
        if isrc:
            try:
                pools.append((_cands(self.ytm.search(isrc, filter="songs", limit=5), "song"), SONG_THRESHOLD))
            except Exception:
                pass
        pools.append((_cands(self.ytm.search(query, filter="songs", limit=10), "song"), SONG_THRESHOLD))
        best: Candidate | None = None
        for cands, thr in pools:
            for c in cands:
                c.score = score(title, artists, duration_s, c, explicit)
                if c.score >= thr and (best is None or c.score > best.score):
                    best = c
            if best and best.score >= 0.85:
                return best
        if best:
            return best
        for c in _cands(self.ytm.search(query, filter="videos", limit=10), "video"):
            c.score = score(title, artists, duration_s, c, explicit)
            if c.score >= VIDEO_THRESHOLD and (best is None or c.score > best.score):
                best = c
        return best
