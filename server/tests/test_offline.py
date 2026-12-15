"""Offline end-to-end test: fake Spotify + fake YouTube, real ffmpeg/levelling/art/publish.

Run:  python -m pytest -q tests   (from the server/ folder)
"""
from __future__ import annotations

import io
import json
import subprocess
import sys
from pathlib import Path

import pytest
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from tama_music import art as artmod, audio, sync  # noqa: E402
from tama_music.config import Config  # noqa: E402
from tama_music.matcher import Candidate, Matcher, score  # noqa: E402
from tama_music.spotify import Spotify, Track  # noqa: E402


def T(i, title, artist, dur=200, album="Alb", album_id=None):
    return Track(id=f"id{i:020d}", title=title,
                 artists=[artist], album=album, album_id=album_id or f"alb{i % 3}",
                 duration_s=dur, isrc="", art_url=f"http://art/{i % 3}", explicit=False)


class FakeSpotify:
    def __init__(self, playlists):
        self.pl = playlists  # name -> [Track]
        self.item_calls = 0
        self.quota = False

    def my_playlists(self, include_collab=True):
        if self.quota:
            from tama_music.spotify import SpotifyQuotaError
            raise SpotifyQuotaError(84654, "QUOTA_EXCEEDED")
        # like Spotify: the snapshot changes whenever the playlist's contents change
        return [{"id": n, "name": n, "snapshot_id": "s" + str(hash(tuple(t.id for t in v)))} for n, v in self.pl.items()]

    def playlist_tracks(self, pid):
        self.item_calls += 1
        return self.pl[pid]

    def liked_songs(self):
        return []


class FakeYTM:
    def search(self, q, filter=None, limit=10):
        if filter != "songs":
            return []
        title = q.split(" ", 1)[1] if " " in q else q
        return [
            {"videoId": "WRONGlive01", "title": title + " (Live)", "artists": [{"name": q.split(" ")[0]}],
             "duration_seconds": 200},
            {"videoId": "GOOD" + title.replace(" ", "")[:7], "title": title,
             "artists": [{"name": q.split(" ")[0]}], "duration_seconds": 201},
        ]


def fake_download(video_id, out_dir, cookies_file=""):
    """Instead of YouTube: a 3 s quiet sine tone (so levelling has something to boost)."""
    p = out_dir / "src.wav"
    subprocess.run(["ffmpeg", "-hide_banner", "-loglevel", "error", "-y", "-f", "lavfi", "-i",
                    "sine=frequency=440:duration=3", "-af", "volume=-24dB", str(p)], check=True)
    return p


class FakeResp:
    def __init__(self, content):
        self.content = content

    def raise_for_status(self):
        pass


class FakeSession:
    def get(self, url, timeout=30):
        b = io.BytesIO()
        Image.new("RGB", (640, 640), (200, 30, 60)).save(b, "JPEG")
        return FakeResp(b.getvalue())


@pytest.fixture
def cfg(tmp_path, monkeypatch):
    monkeypatch.setattr(audio, "download_audio", fake_download)
    monkeypatch.setattr(sync.requests, "Session", FakeSession)
    monkeypatch.setattr(sync.time, "sleep", lambda s: None)
    c = Config()
    c.data_dir = tmp_path
    c.delay_seconds = 0
    return c


def test_matcher_prefers_studio_over_live():
    m = Matcher(ytm=FakeYTM())
    c = m.find("Blue Sky", ["Artist"], 200)
    assert c and c.video_id.startswith("GOOD")


def test_score_rejects_wrong_duration():
    assert score("Song", ["A"], 200, Candidate("x", "Song", ["A"], 260, "song")) == 0.0
    assert score("Song", ["A"], 200, Candidate("x", "Song", ["A"], 203, "song")) > 0.9


def test_feat_and_remaster_normalised():
    s = score("Song (feat. Bob) - 2011 Remaster", ["A"], 200, Candidate("x", "Song", ["A"], 200, "song"))
    assert s > 0.9


def test_full_run_and_union_gc(cfg):
    a, b, c = T(1, "Alpha", "Ann"), T(2, "Beta", "Bob"), T(3, "Gamma", "Cat")
    sp = FakeSpotify({"Tree Sap": [a, b, c], "Chill": [b]})
    r = sync.run(cfg, matcher=Matcher(ytm=FakeYTM()), sp=sp)
    assert r["downloaded"] == 3 and r["failed"] == 0
    pub = cfg.public_dir
    man = json.loads((pub / "manifest.json").read_text())
    assert man["tracks"]["count"] == 3
    v1 = man["version"]
    lines = (pub / "tracks.tsv").read_text().splitlines()
    assert lines[0].startswith("#id") and len(lines) == 4
    ids = [l.split("\t")[0] for l in lines[1:]]
    assert ids == sorted(ids)
    gain = float(lines[1].split("\t")[5])
    assert gain > 5  # quiet source got boosted
    assert (pub / "playlists" / "tree-sap.m3u").read_text().count(".mp3") == 3
    assert (pub / "art" / "alb1.565").stat().st_size == 120 * 120 * 2
    stj = json.loads((pub / "status.json").read_text())
    assert stj["state"] == "idle" and stj["detected"] == 3 and stj["ready"] == 3 and stj["playlists"] == 2
    assert len(stj["recent"]) == 3 and stj["next_sync"] and stj["last_sync"]
    assert (pub / "index.html").exists()
    pls = json.loads((pub / "playlists.json").read_text())
    assert {p["name"]: (p["count"], p["total"]) for p in pls} == {"Tree Sap": (3, 3), "Chill": (1, 1)}
    mp3 = pub / lines[1].split("\t")[1]
    assert mp3.exists() and audio.crc32_of(mp3) == lines[1].split("\t")[3]

    # second run, nothing changed: no downloads, version unchanged, no playlist items re-fetched
    calls = sp.item_calls
    r = sync.run(cfg, matcher=Matcher(ytm=FakeYTM()), sp=sp)
    assert r["downloaded"] == 0 and sp.item_calls == calls
    assert json.loads((pub / "manifest.json").read_text())["version"] == v1

    # c removed from Tree Sap -> deleted. b removed from Tree Sap but still in Chill -> kept.
    sp.pl["Tree Sap"] = [a]
    r = sync.run(cfg, matcher=Matcher(ytm=FakeYTM()), sp=sp)
    assert r["removed"] == 1 and r["tracks"] == 2 and r["version"] == v1 + 1
    assert not (pub / "tracks" / c.id[:2].lower() / f"{c.id}.mp3").exists()
    assert (pub / "tracks" / b.id[:2].lower() / f"{b.id}.mp3").exists()


def test_override_skip_and_failure(cfg, monkeypatch):
    a, b = T(1, "Alpha", "Ann"), T(2, "Nothing Matches", "Zed", dur=999)
    (cfg.config_dir).mkdir(parents=True, exist_ok=True)
    (cfg.config_dir / "overrides.json").write_text(json.dumps({a.id: "skip"}))
    r = sync.run(cfg, matcher=Matcher(ytm=FakeYTM()), sp=FakeSpotify({"P": [a, b]}))
    assert r["downloaded"] == 0 and r["failed"] == 1 and r["tracks"] == 0
    stj = json.loads((cfg.public_dir / "status.json").read_text())
    assert stj["skipped_total"] == 1 and stj["recent_failures"][0]["title"] == "Nothing Matches"
    assert stj["recent_failures"][0]["gave_up"] is False


def test_spotify_item_shape_both_versions():
    new = {"item": {"type": "track", "id": "x", "name": "N", "artists": [{"name": "A"}], "duration_ms": 1000,
                    "album": {"id": "al", "name": "Al", "images": [{"url": "s", "width": 64}, {"url": "b", "width": 640}]}}}
    old = {"track": new["item"]}
    for obj in (new, old):
        t = Spotify._track_from(obj)
        assert t.id == "x" and t.art_url == "b" and t.duration_s == 1
    assert Spotify._track_from({"item": {"type": "episode", "id": "e"}}) is None
    assert Spotify._track_from({"item": {"type": "track", "id": None, "is_local": True}}) is None


def test_quota_uses_cache_and_never_deletes(cfg):
    a, b = T(1, "Alpha", "Ann"), T(2, "Beta", "Bob")
    sp = FakeSpotify({"Tree Sap": [a]})
    sync.run(cfg, matcher=Matcher(ytm=FakeYTM()), sp=sp)
    # Spotify quota exhausted: the run must not hang, must keep files, and must report a warning
    sp.quota = True
    r = sync.run(cfg, matcher=Matcher(ytm=FakeYTM()), sp=sp)
    assert r["removed"] == 0 and r["tracks"] == 1
    st = json.loads((cfg.public_dir / "status.json").read_text())
    assert "rate limit" in st["warning"] and "Using your playlists" in st["warning"]
    assert (cfg.public_dir / "playlists" / "tree-sap.m3u").exists()
    # quota back: warning clears
    sp.quota = False
    sp.pl["Tree Sap"] = [a, b]
    r = sync.run(cfg, matcher=Matcher(ytm=FakeYTM()), sp=sp)
    assert r["downloaded"] == 1
    assert json.loads((cfg.public_dir / "status.json").read_text())["warning"] is None


def test_quota_without_cache_downloads_known_tracks(cfg):
    from tama_music.state import State
    a, b = T(1, "Alpha", "Ann"), T(2, "Beta", "Bob")
    cfg.ensure_dirs()
    st = State(cfg.state_dir / "state.db")   # tracks known from an older version (no playlist cache yet)
    st.upsert_meta(a); st.upsert_meta(b); st.commit()
    sp = FakeSpotify({"Tree Sap": [a, b]})
    sp.quota = True
    r = sync.run(cfg, matcher=Matcher(ytm=FakeYTM()), sp=sp)
    assert r["downloaded"] == 2 and r["removed"] == 0
    st = json.loads((cfg.public_dir / "status.json").read_text())
    assert "every song already known" in st["warning"]


def test_spotify_long_429_raises_instead_of_sleeping(monkeypatch, tmp_path):
    from tama_music import spotify as spm

    class R:
        status_code = 429
        headers = {"Retry-After": "84654"}
        def json(self):
            return {"error": {"reason": "QUOTA_EXCEEDED"}}

    s = spm.Spotify("id", "secret", "http://127.0.0.1:8888/callback", tmp_path / "tok.json")
    s._token = {"access_token": "x", "refresh_token": "y", "expires_at": 9e18}
    monkeypatch.setattr(s.session, "get", lambda *a, **k: R())
    monkeypatch.setattr(spm.time, "sleep", lambda s: (_ for _ in ()).throw(AssertionError("slept")))
    with pytest.raises(spm.SpotifyQuotaError) as e:
        s.get("/me/playlists")
    assert e.value.retry_after == 84654 and "23 h" in str(e.value)


# ---------- explicit / clean edits ----------

def test_explicit_track_rejects_clean_versions():
    good = Candidate("e", "Song", ["A"], 200, "song", explicit=True)
    clean = Candidate("c", "Song", ["A"], 200, "song", explicit=False)
    radio = Candidate("r", "Song (Radio Edit)", ["A"], 200, "song", explicit=None)
    assert score("Song", ["A"], 200, good, explicit=True) > 0.9
    assert score("Song", ["A"], 200, clean, explicit=True) < 0.62
    assert score("Song", ["A"], 200, clean, explicit=False) > 0.9   # clean on Spotify too: fine
    assert score("Song", ["A"], 200, radio) < 0.62
    assert score("Song (Radio Edit)", ["A"], 200, radio) > 0.9      # Spotify's version is the radio edit


def test_spotify_explicit_flag_parsed():
    it = {"item": {"type": "track", "id": "x", "name": "N", "artists": [], "duration_ms": 1000, "explicit": True}}
    assert Spotify._track_from(it).explicit is True


# ---------- YouTube errors, links, sign-in ----------

def test_classify_youtube_errors():
    msg = ("ERROR: [youtube] TuvJf3SikVI: Sign in to confirm your age. This video may be inappropriate for "
           "some users. Use --cookies-from-browser or --cookies for the authentication.")
    assert audio.classify(msg) is audio.AgeRestricted
    assert audio.classify("Sign in to confirm you’re not a bot") is audio.BotCheck
    assert audio.classify("ERROR: [youtube] x: Video unavailable") is audio.Unavailable
    assert audio.classify("HTTP Error 500") is audio.AudioError


def test_parse_video_id():
    from tama_music.fixes import parse_video_id as p
    vid = "TuvJf3SikVI"
    for s in (vid, f"https://www.youtube.com/watch?v={vid}&list=RD", f"https://music.youtube.com/watch?v={vid}&si=x",
              f"youtu.be/{vid}?t=3", f"https://m.youtube.com/shorts/{vid}", f" https://youtube.com/embed/{vid} "):
        assert p(s) == vid, s
    for s in ("", "hello", "https://evil.com/watch?v=TuvJf3SikVI", "https://youtube.com/watch?v=short"):
        assert p(s) is None, s


def test_valid_cookies():
    from tama_music.fixes import valid_cookies
    good = "# Netscape HTTP Cookie File\n.youtube.com\tTRUE\t/\tTRUE\t1999999999\tSID\tabc\n"
    assert valid_cookies(good)
    assert valid_cookies("#HttpOnly_.youtube.com\tTRUE\t/\tTRUE\t0\tX\ty\n")
    assert not valid_cookies("not a cookie file") and not valid_cookies(".example.com\tTRUE\t/\tTRUE\t0\ta\tb\n")


AGE_ID = "AGEvideo123"


def age_gated_download(video_id, out_dir, cookies_file=""):
    if video_id.startswith("GOODAge") and not cookies_file:
        raise audio.AgeRestricted("[youtube] x: Sign in to confirm your age")
    return fake_download(video_id, out_dir, cookies_file)


def test_age_restricted_waits_for_signin_then_downloads(cfg, monkeypatch):
    from tama_music import fixes
    from tama_music.state import State
    monkeypatch.setattr(audio, "download_audio", age_gated_download)
    a, b = T(1, "Alpha", "Ann"), T(2, "Age Song", "Bob")
    sp = FakeSpotify({"P": [a, b]})
    r = sync.run(cfg, matcher=Matcher(ytm=FakeYTM()), sp=sp)
    assert r["downloaded"] == 1 and r["failed"] == 1
    st = State(cfg.state_dir / "state.db")
    row = st.get(b.id)
    assert row["status"] == "failed" and row["error_kind"] == "age"   # gave up at once: retrying won't help
    pr = json.loads((cfg.public_dir / "problems.json").read_text())
    assert pr["signin"]["state"] == "missing" and pr["items"][0]["kind"] == "age" and pr["by_kind"] == {"age": 1}

    with pytest.raises(fixes.BadRequest):
        fixes.action_signin(cfg, st, "garbage")
    res = fixes.action_signin(cfg, st, ".youtube.com\tTRUE\t/\tTRUE\t1999999999\tSID\tabc\n")
    assert res["retrying"] == 1 and cfg.cookies_file
    assert (cfg.cookies_path.stat().st_mode & 0o777) == 0o600
    assert fixes.drain(cfg, st, Matcher(ytm=FakeYTM())) == 1
    assert st.get(b.id)["status"] == "ok"
    man = json.loads((cfg.public_dir / "manifest.json").read_text())
    assert man["tracks"]["count"] == 2                                   # republished without Spotify
    pr = json.loads((cfg.public_dir / "problems.json").read_text())
    assert pr["signin"]["state"] == "ok" and pr["count"] == 0
    assert json.loads((cfg.public_dir / "status.json").read_text())["ready"] == 2


def test_expired_signin_is_reported(cfg, monkeypatch):
    from tama_music.state import State
    def always_age(video_id, out_dir, cookies_file=""):
        raise audio.AgeRestricted("Sign in to confirm your age")
    monkeypatch.setattr(audio, "download_audio", always_age)
    cfg.ensure_dirs()
    cfg.cookies_path.write_text(".youtube.com\tTRUE\t/\tTRUE\t0\tSID\told\n")
    sync.run(cfg, matcher=Matcher(ytm=FakeYTM()), sp=FakeSpotify({"P": [T(1, "Alpha", "Ann")]}))
    pr = json.loads((cfg.public_dir / "problems.json").read_text())
    assert pr["signin"]["state"] == "expired" and "didn't work" in pr["items"][0]["error"]


def test_manual_link_fixes_no_match(cfg):
    from tama_music import fixes
    from tama_music.state import State
    a, b = T(1, "Alpha", "Ann"), T(2, "Nothing Matches", "Zed", dur=999)
    sync.run(cfg, matcher=Matcher(ytm=FakeYTM()), sp=FakeSpotify({"P": [a, b]}))
    st = State(cfg.state_dir / "state.db")
    assert st.get(b.id)["error_kind"] == "no_match"
    with pytest.raises(fixes.BadRequest):
        fixes.action_link(cfg, st, b.id, "https://example.com/nope")
    with pytest.raises(fixes.BadRequest):
        fixes.action_link(cfg, st, "../../etc", "https://youtu.be/TuvJf3SikVI")
    fixes.action_link(cfg, st, b.id, "https://music.youtube.com/watch?v=TuvJf3SikVI&si=abc")
    assert json.loads((cfg.config_dir / "overrides.json").read_text())[b.id] == "TuvJf3SikVI"
    fixes.drain(cfg, st)
    row = st.get(b.id)
    assert row["status"] == "ok" and row["yt_id"] == "TuvJf3SikVI"
    assert json.loads((cfg.public_dir / "manifest.json").read_text())["tracks"]["count"] == 2
    pr = json.loads((cfg.public_dir / "problems.json").read_text())
    assert pr["count"] == 0 and pr["items"][0]["result"]["ok"] is True
    # skip
    fixes.action_skip(cfg, st, a.id)
    assert st.get(a.id)["status"] == "skipped"


def test_http_api(cfg):
    import threading
    import urllib.error
    import urllib.request
    from http.server import ThreadingHTTPServer
    from tama_music import fixes
    cfg.ensure_dirs()
    srv = ThreadingHTTPServer(("127.0.0.1", 0), fixes.make_handler(cfg))
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    base = f"http://127.0.0.1:{srv.server_address[1]}"
    try:
        assert json.loads(urllib.request.urlopen(base + "/api/health").read())["ok"]
        req = urllib.request.Request(base + "/api/link", data=b'{"id":"nope","url":"x"}', method="POST")
        with pytest.raises(urllib.error.HTTPError) as ei:
            urllib.request.urlopen(req)
        assert ei.value.code == 400 and "bad song id" in ei.value.read().decode()
    finally:
        srv.shutdown()


# ---------- Fable book lists ----------

LIST = "d6fa5ad8-ad54-4a12-af22-70c53f6911bb"


def fable_book(i, title=None):
    return {"book": {"id": f"b{i}", "title": title or f"Book {i}", "subtitle": "",
                     "authors": [{"name": f"Author {i}"}], "isbn": f"9780000000{i:03d}",
                     "cover_image_small": f"https://img/{i}.jpg", "url": f"/book/b{i}",
                     "published_date": "2020-01-01T00:00:00Z", "page_count": 200},
            "sort_value": i}


class FakeFable:
    """Pages like fable.co/api/lists/<id>/books (newest = highest sort first)."""
    def __init__(self, n):
        self.items = [fable_book(i) for i in range(n, 0, -1)]
        self.mode = "ok"
        self.calls = 0

    def get(self, url, params=None, headers=None, timeout=None):
        self.calls += 1
        fake = self

        class R:
            status_code = 404 if fake.mode == "404" else 200
            def raise_for_status(self): pass
            def json(self):
                if fake.mode == "html":
                    raise ValueError("not json")
                if fake.mode == "changed":
                    return {"books": []}
                off, lim = params["offset"], params["limit"]
                page = fake.items[off:off + lim]
                if fake.mode == "short" and off > 0:
                    page = []
                return {"count": len(fake.items), "results": page,
                        "next": "x" if off + lim < len(fake.items) else None}
        return R()


def test_parse_fable_list_id():
    from tama_music.fable import parse_list_id
    assert parse_list_id(f"https://fable.co/book-list/{LIST}?share_id=19c8214a-a565-49d8-8eba-610b51482268") == LIST
    assert parse_list_id(LIST.upper()) == LIST and parse_list_id("https://fable.co/") is None


def test_fable_new_seen_removed(cfg):
    from tama_music import fable
    cfg.ensure_dirs()
    fable.set_lists(cfg, [LIST])
    f = FakeFable(250)                                   # 3 pages
    s = fable.check(cfg, f, sleep=lambda x: None)
    assert s[LIST] == {"count": 250, "new": 0, "removed": 0} and f.calls == 3
    pub = json.loads((cfg.public_dir / "books.json").read_text())
    assert pub["total"] == 250 and pub["new_count"] == 0       # first look = baseline, nothing "new"
    assert pub["books"][0]["title"] == "Book 250" and pub["books"][0]["url"] == "https://fable.co/book/b250"

    f.items.insert(0, fable_book(251, "Shiny New Book"))       # added on Fable
    del f.items[-1]                                            # Book 1 removed on Fable
    s = fable.check(cfg, f, sleep=lambda x: None)
    assert s[LIST] == {"count": 250, "new": 1, "removed": 1}
    pub = json.loads((cfg.public_dir / "books.json").read_text())
    assert pub["new_count"] == 1 and pub["books"][0]["title"] == "Shiny New Book"
    assert pub["books"][-1]["title"] == "Book 1" and pub["books"][-1]["status"] == "removed"

    assert fable.mark_seen(cfg) == 1
    assert json.loads((cfg.public_dir / "books.json").read_text())["new_count"] == 0


def test_fable_problems_never_lose_books(cfg):
    from tama_music import fable
    cfg.ensure_dirs()
    fable.set_lists(cfg, [LIST])
    f = FakeFable(150)
    fable.check(cfg, f, sleep=lambda x: None)
    for mode, msg in (("html", "web page"), ("changed", "changed format"), ("404", "doesn't exist")):
        f.mode = mode
        s = fable.check(cfg, f, sleep=lambda x: None)
        assert msg in s[LIST]["error"]
        pub = json.loads((cfg.public_dir / "books.json").read_text())
        assert pub["total"] == 150 and msg in pub["lists"][0]["error"]
    f.mode = "short"                                           # only page 1 arrived: no removals
    s = fable.check(cfg, f, sleep=lambda x: None)
    assert s[LIST]["removed"] == 0
    pub = json.loads((cfg.public_dir / "books.json").read_text())
    assert pub["total"] == 150 and pub["lists"][0]["incomplete"] == "got 100 of 150" and pub["lists"][0]["error"] is None


def test_books_api_actions(cfg):
    from tama_music import fixes
    cfg.ensure_dirs()
    r = fixes.action_books(cfg, "add_list", {"url": f"https://fable.co/book-list/{LIST}?share_id=x"})
    assert r["lists"] == [LIST]
    with pytest.raises(fixes.BadRequest):
        fixes.action_books(cfg, "add_list", {"url": "nope"})
    with pytest.raises(fixes.BadRequest):
        fixes.action_books(cfg, "seen", {"ids": "all"})
    assert fixes.action_books(cfg, "seen", {})["marked"] == 0
    assert fixes.action_books(cfg, "remove_list", {"url": LIST})["lists"] == []


# ---------- non-Latin titles ----------

def test_norm_keeps_other_scripts():
    from tama_music.matcher import norm
    assert norm("Танцевать") == "танцевать" and norm("二十歳の恋") == "二十歳の恋"
    assert norm("Beyoncé – Halo (Remastered 2009)") == "beyonce halo" and norm("Grüße!") == "grusse"
    assert norm("스마일리") != ""


def test_non_latin_titles_match():
    c = Candidate("v", "Танцевать", ["Molchat Doma"], 203, "song")
    assert score("Танцевать", ["Molchat Doma"], 203, c) > 0.9
    wrong = Candidate("w", "Судно", ["Molchat Doma"], 203, "song")
    assert score("Танцевать", ["Molchat Doma"], 203, wrong) < 0.62


def test_romanized_title_needs_artist_and_length():
    rom = Candidate("r", "Hatachi no Koi", ["Lamp"], 194, "song")
    assert score("二十歳の恋", ["Lamp"], 193, rom) >= 0.62
    assert score("二十歳の恋", ["Lamp"], 199, Candidate("r", "Hatachi no Koi", ["Lamp"], 199 + 6, "song")) < 0.62
    assert score("二十歳の恋", ["Lamp"], 193, Candidate("r", "Hatachi no Koi", ["Other Band"], 193, "song")) < 0.62
    # both Latin, different words: no help
    assert score("Insomnia", ["KALI"], 292, Candidate("x", "Something Else", ["KALI"], 292, "song")) < 0.62


def test_matcher_upgrade_retries_no_match(cfg):
    from tama_music.state import State
    a, b = T(1, "Alpha", "Ann"), T(2, "Nothing Matches", "Zed", dur=999)
    sp = FakeSpotify({"P": [a, b]})
    sync.run(cfg, matcher=Matcher(ytm=FakeYTM()), sp=sp)
    st = State(cfg.state_dir / "state.db")
    st.db.execute("UPDATE tracks SET status='failed', attempts=5 WHERE id=?", (b.id,)); st.db.commit()
    st.set_meta("matcher_version", 1)
    sync.run(cfg, matcher=Matcher(ytm=FakeYTM()), sp=sp)
    st = State(cfg.state_dir / "state.db")
    assert st.get(b.id)["attempts"] == 1 and st.get_meta("matcher_version") == "2"   # was reset, tried again


def test_sync_now_api(cfg):
    import fcntl
    import threading
    import urllib.request
    from http.server import ThreadingHTTPServer
    from tama_music import fixes
    cfg.ensure_dirs()
    srv = ThreadingHTTPServer(("127.0.0.1", 0), fixes.make_handler(cfg))
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    post = lambda: json.loads(urllib.request.urlopen(urllib.request.Request(
        f"http://127.0.0.1:{srv.server_address[1]}/api/sync", data=b"{}", method="POST")).read())
    try:
        sync.WAKE.clear()
        assert post()["ok"] is True and sync.WAKE.is_set()
        sync.WAKE.clear()
        with open(cfg.state_dir / "sync.lock", "w") as lock:   # a sync is running
            fcntl.flock(lock, fcntl.LOCK_EX)
            assert sync.is_running(cfg)
            r = post()
            assert r["ok"] is False and "already running" in r["msg"] and not sync.WAKE.is_set()
        assert not sync.is_running(cfg)
    finally:
        srv.shutdown()


def test_bot_checks_pause_then_stop(cfg, monkeypatch):
    from tama_music.state import State
    slept = []
    monkeypatch.setattr(sync, "_sleep", lambda s: slept.append(s))
    def bot(video_id, out_dir, cookies_file=""):
        raise audio.BotCheck("Sign in to confirm you're not a bot")
    monkeypatch.setattr(audio, "download_audio", bot)
    tracks = [T(i, f"Song {i}", "Ann") for i in range(1, 11)]
    r = sync.run(cfg, matcher=Matcher(ytm=FakeYTM()), sp=FakeSpotify({"P": tracks}))
    assert r["result"] == "stopped_early" and r["failed"] == 6          # 3, pause, 3 more, stop
    assert slept.count(sync.BOT_PAUSE_S) == 1
    st = State(cfg.state_dir / "state.db")
    assert st.get_meta("yt_signin") is None                              # not blamed on the sign-in
    rows = [st.get(t.id) for t in tracks]
    assert all(r["status"] == "pending" for r in rows)                   # all retry at the next sync
    s = json.loads((cfg.public_dir / "status.json").read_text())
    assert "stopped early" in s["warning"]


# ---------- Shelfarr ----------

class FakeShelfarr:
    """Mimics Shelfarr /api/v1 search + requests (shapes from its requests/search controllers)."""
    def __init__(self, token="shf_good", catalog=None):
        self.token = token
        self.catalog = catalog or {}          # lowercase query fragment -> list of results
        self.requests = []
        self.posts = 0

    def request(self, method, url, params=None, json=None, headers=None, timeout=None):
        fake = self
        path = url.split("/api/v1", 1)[1]

        class R:
            def __init__(self, code, data):
                self.status_code, self._d = code, data
            def json(self):
                return self._d
        if headers.get("Authorization") != f"Bearer {self.token}":
            return R(401, {"errors": ["Unauthorized"]})
        if method == "GET" and path == "/search":
            q = params["q"].lower()
            res = [r for k, rs in self.catalog.items() if k in q for r in rs]
            return R(200, {"results": res[: params.get("limit", 10)]})
        if method == "GET" and path == "/requests":
            newest = list(reversed(self.requests))[: min(int(params.get("limit", 50)), 100)]
            return R(200, {"requests": [{"id": r["id"], "status": r["status"]} for r in newest]})
        if method == "GET" and path.startswith("/requests/"):
            rid = int(path.rsplit("/", 1)[1])
            fake.one_calls = getattr(fake, "one_calls", 0) + 1
            for r in self.requests:
                if r["id"] == rid:
                    return R(200, {"id": rid, "status": r["status"]})
            return R(404, {"errors": ["not found"]})
        if method == "POST" and path == "/requests":
            fake.posts += 1
            if any(r["work_id"] == json["work_id"] for r in self.requests):
                return R(422, {"requests": [], "errors": [f"{json['title']} Ebook: Already requested"]})
            r = {"id": len(self.requests) + 1, "work_id": json["work_id"], "status": "pending"}
            self.requests.append(r)
            return R(201, {"requests": [{"id": r["id"], "status": "pending"}], "errors": []})
        return R(404, {"errors": ["not found"]})


def shelf_catalog():
    return {
        "9780000000251": [{"work_id": "openlibrary:OL251W", "title": "Shiny New Book", "author": "Author 251", "has_ebook": True}],
        "book 10 author 10": [{"work_id": "openlibrary:OL10W", "title": "Book 10", "author": "Author 10", "has_ebook": True},
                              {"work_id": "openlibrary:OLxW", "title": "Book 10 Companion", "author": "Someone", "has_ebook": True}],
        "book 11": [{"work_id": "hardcover:99", "title": "Totally Different", "author": "Nobody", "has_ebook": True}],
    }


def test_shelfarr_connect_rejects_bad_token(cfg, monkeypatch):
    from tama_music import shelfarr
    cfg.ensure_dirs()
    fake = FakeShelfarr()
    monkeypatch.setattr(shelfarr.requests, "request", fake.request)
    with pytest.raises(shelfarr.ShelfarrError, match="rejected the API token"):
        shelfarr.save_conf(cfg, "http://nas:5056", "shf_wrong", True)
    with pytest.raises(shelfarr.ShelfarrError, match="http://"):
        shelfarr.save_conf(cfg, "nas:5056", "shf_good", True)
    conf = shelfarr.save_conf(cfg, "http://nas:5056/", "shf_good", True)
    assert conf["url"] == "http://nas:5056" and (cfg.config_dir / "shelfarr.json").stat().st_mode & 0o777 == 0o600
    # saving again without a token keeps the stored one
    assert shelfarr.save_conf(cfg, "http://nas:5056", "", False)["token"] == "shf_good"


def test_fable_new_books_become_shelfarr_requests(cfg, monkeypatch):
    from tama_music import fable, shelfarr
    cfg.ensure_dirs()
    fake = FakeShelfarr(catalog=shelf_catalog())
    monkeypatch.setattr(shelfarr.requests, "request", fake.request)
    shelfarr.save_conf(cfg, "http://nas:5056", "shf_good", True)
    fable.set_lists(cfg, [LIST])
    f = FakeFable(20)
    fable.check(cfg, f, sleep=lambda x: None)               # baseline: nothing requested
    assert shelfarr.drain(cfg, fake) == 0 and fake.posts == 0

    f.items.insert(0, fable_book(251, "Shiny New Book"))     # added on Fable -> auto request (matched by ISBN)
    fable.check(cfg, f, sleep=lambda x: None)
    assert shelfarr.drain(cfg, fake) == 1
    pub = json.loads((cfg.public_dir / "books.json").read_text())
    new = pub["books"][0]
    assert new["shelfarr"]["state"] == "requested" and new["shelfarr"]["work_id"] == "openlibrary:OL251W"
    assert "token" not in json.dumps(pub) and pub["shelfarr"]["connected"] is True

    # manual requests from the dashboard: one good match, one bad match
    from tama_music import fixes
    assert fixes.action_books(cfg, "request", {"ids": ["b10", "b11"]})["queued"] == 2
    shelfarr.drain(cfg, fake)
    st = json.loads((cfg.state_dir / "fable.json").read_text())["books"]
    assert st["b10"]["shelfarr"]["work_id"] == "openlibrary:OL10W"           # not the "Companion"
    assert st["b11"]["shelfarr"]["state"] == "no_match"                       # wrong book is never requested
    assert fake.posts == 2

    # asking again for b10 -> Shelfarr says duplicate; we record it, not an error
    st_all = json.loads((cfg.state_dir / "fable.json").read_text())
    st_all["books"]["b10"].pop("shelfarr")
    (cfg.state_dir / "fable.json").write_text(json.dumps(st_all))
    fixes.action_books(cfg, "request", {"ids": ["b10"]}); shelfarr.drain(cfg, fake)
    assert json.loads((cfg.state_dir / "fable.json").read_text())["books"]["b10"]["shelfarr"]["state"] == "duplicate"

    # status refresh
    fake.requests[0]["status"] = "completed"
    assert shelfarr.refresh_statuses(cfg, shelfarr.load_conf(cfg), fake) == 1
    pub = json.loads((cfg.public_dir / "books.json").read_text())
    assert pub["books"][0]["shelfarr"]["status"] == "completed" and pub["shelfarr"]["counts"]["completed"] == 1

    # a later Fable check keeps the request info
    fable.check(cfg, f, sleep=lambda x: None)
    assert json.loads((cfg.state_dir / "fable.json").read_text())["books"]["b251"]["shelfarr"]["status"] == "completed"


def test_request_needs_connection_and_valid_ids(cfg):
    from tama_music import fixes
    cfg.ensure_dirs()
    with pytest.raises(fixes.BadRequest, match="Connect Shelfarr"):
        fixes.action_books(cfg, "request", {"ids": ["b1"]})


def test_request_not_shown_as_queued_after_it_finishes(cfg, monkeypatch):
    from tama_music import fable, fixes, shelfarr
    cfg.ensure_dirs()
    fake = FakeShelfarr(catalog=shelf_catalog())
    monkeypatch.setattr(shelfarr.requests, "request", fake.request)
    shelfarr.save_conf(cfg, "http://nas:5056", "shf_good", False)
    fable.set_lists(cfg, [LIST]); fable.check(cfg, FakeFable(12), sleep=lambda x: None)
    fixes.action_books(cfg, "request", {"ids": ["b10"]})
    assert json.loads((cfg.public_dir / "books.json").read_text())["shelfarr"]["queued"] == ["b10"]
    shelfarr.drain(cfg, fake)
    assert json.loads((cfg.public_dir / "books.json").read_text())["shelfarr"]["queued"] == []


def test_shelfarr_author_matching_handles_classics():
    from tama_music.shelfarr import MATCH_MIN, _author_sim, _match_score
    book = lambda t, a: {"title": t, "authors": a}
    res = lambda t, a: {"title": t, "author": a}
    assert _match_score(book("Anna Karenina", ["Leo Tolstoy", "Rosamund Bartlett"]), res("Anna Karenina", "Lev Nikolaevič Tolstoj")) >= MATCH_MIN
    assert _match_score(book("Anna Karenina", ["Leo Tolstoy"]), res("Anna Karenina", "Лев Толстой")) >= MATCH_MIN
    assert _match_score(book("The Brothers Karamazov", ["Fyodor Dostoevsky"]), res("The Brothers Karamazov", "Fyodor Dostoyevsky")) >= MATCH_MIN
    assert _match_score(book("The Master and Margarita", ["Mikhail Bulgakov"]), res("The Master and Margarita", "Bulgakov, Mikhail")) >= MATCH_MIN
    # same title, different author: still rejected
    assert _match_score(book("Lie With Me", ["Philippe Besson"]), res("Lie With Me", "Sabine Durrant")) < MATCH_MIN
    assert _match_score(book("Beloved", ["Toni Morrison"]), res("Beloved", "Danielle Steel")) < MATCH_MIN
    assert _author_sim("Ursula Parrott", "Ursula Parrott") == 1.0


def test_status_refresh_reaches_older_requests(cfg, monkeypatch):
    from tama_music import fable, fixes, shelfarr
    cfg.ensure_dirs()
    cat = {f"book {i} author {i}": [{"work_id": f"ol:W{i}", "title": f"Book {i}", "author": f"Author {i}", "has_ebook": True}]
           for i in range(1, 151)}
    fake = FakeShelfarr(catalog=cat)
    monkeypatch.setattr(shelfarr.requests, "request", fake.request)
    shelfarr.save_conf(cfg, "http://nas:5056", "shf_good", False)
    fable.set_lists(cfg, [LIST]); fable.check(cfg, FakeFable(150), sleep=lambda x: None)
    for i in range(0, 150, 50):
        fixes.action_books(cfg, "request", {"ids": [f"b{n}" for n in range(i + 1, i + 51)]})
    shelfarr.drain(cfg, fake)
    assert len(fake.requests) == 150
    for r in fake.requests:
        r["status"] = "completed"
    monkeypatch.setattr(shelfarr, "REFRESH_ONE_BY_ONE", 30)
    shelfarr.refresh_statuses(cfg, shelfarr.load_conf(cfg), fake)      # 100 via the list + 30 one by one
    books = json.loads((cfg.state_dir / "fable.json").read_text())["books"].values()
    assert sum(1 for b in books if b["shelfarr"].get("status") == "completed") == 130
    shelfarr.refresh_statuses(cfg, shelfarr.load_conf(cfg), fake)      # the rest next time
    books = json.loads((cfg.state_dir / "fable.json").read_text())["books"].values()
    assert all(b["shelfarr"].get("status") == "completed" for b in books)


def test_shelfarr_title_cleanup_and_has_ebook_ignored():
    from tama_music.shelfarr import MATCH_MIN, _match_score, clean_title
    assert clean_title("Dungeon Crawler Carl (Dungeon Crawler Carl Book 1)") == "Dungeon Crawler Carl"
    assert clean_title("God of Fury (Legacy of Gods, 5)") == "God of Fury"
    assert clean_title("Good Material: A Read with Jenna Pick") == "Good Material"
    assert clean_title("The Wizard in Indigo (alpha) (Colors of Magic, #2)") == "The Wizard in Indigo"
    assert clean_title("(Untitled)") == "(Untitled)"
    b = {"title": "Dungeon Crawler Carl (Dungeon Crawler Carl Book 1)", "authors": ["Matt Dinniman"]}
    assert _match_score(b, {"title": "Dungeon Crawler Carl", "author": "Matt Dinniman", "has_ebook": False}) >= MATCH_MIN
    assert _match_score(b, {"title": "Carl's Doomsday Scenario", "author": "Matt Dinniman"}) < MATCH_MIN
