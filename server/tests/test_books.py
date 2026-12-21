"""Library -> TBK -> loans, offline."""
import io
import json
import zipfile

import pytest

from tama_music import ebook, fable, fable_write, fixes, library, loans
from tama_music.config import Config


@pytest.fixture
def cfg(tmp_path, monkeypatch):
    c = Config()
    c.data_dir = tmp_path / "data"
    c.library_dir = tmp_path / "books"
    c.library_dir.mkdir()
    c.ensure_dirs()
    return c


def make_epub(title="A Test Book", author="Ann Author", chapters=None, isbn="9780000000001", cover=True,
              drm=False) -> bytes:
    chapters = chapters or [
        ("Chapter One", "<p>It was a <em>dark</em> and stormy night. " + "Words go here. " * 40 + "</p>"
                        "<p class='break'>* * *</p><p>After the <strong>break</strong>, more text.</p>"),
        ("Chapter Two", "<p>Second chapter text with an image</p><img src='pic.png'/><p>" + "More words. " * 30 + "</p>"
                        "<blockquote><p>A quoted line.</p></blockquote><hr/><p>End — of “two”… ﬁn ↩</p>"),
    ]
    buf = io.BytesIO()
    z = zipfile.ZipFile(buf, "w")
    z.writestr("mimetype", "application/epub+zip", compress_type=zipfile.ZIP_STORED)
    z.writestr("META-INF/container.xml", '<?xml version="1.0"?><container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container"><rootfiles><rootfile full-path="OEBPS/content.opf" media-type="application/oebps-package+xml"/></rootfiles></container>')
    if drm:
        z.writestr("META-INF/encryption.xml", '<encryption><EncryptedData><EncryptionMethod Algorithm="http://www.w3.org/2001/04/xmlenc#aes128-cbc"/></EncryptedData></encryption>')
    items = "".join(f'<item id="c{i}" href="text/c{i}.xhtml" media-type="application/xhtml+xml"/>' for i in range(len(chapters)))
    spine = "".join(f'<itemref idref="c{i}"/>' for i in range(len(chapters)))
    nav = "".join(f'<li><a href="text/c{i}.xhtml">{t}</a></li>' for i, (t, _) in enumerate(chapters))
    cover_item = '<item id="cov" href="images/cover.png" media-type="image/png" properties="cover-image"/>' if cover else ""
    z.writestr("OEBPS/content.opf", f'''<?xml version="1.0"?><package xmlns="http://www.idpf.org/2007/opf" version="3.0">
<metadata xmlns:dc="http://purl.org/dc/elements/1.1/"><dc:title>{title}</dc:title><dc:creator>{author}</dc:creator>
<dc:language>en</dc:language><dc:identifier>urn:isbn:{isbn}</dc:identifier><meta name="calibre:series" content="Tests"/>
<meta name="calibre:series_index" content="2"/></metadata>
<manifest><item id="nav" href="nav.xhtml" media-type="application/xhtml+xml" properties="nav"/>{items}{cover_item}</manifest>
<spine>{spine}</spine></package>''')
    z.writestr("OEBPS/nav.xhtml", f'<html xmlns="http://www.w3.org/1999/xhtml" xmlns:epub="http://www.idpf.org/2007/ops"><body><nav epub:type="toc"><ol>{nav}</ol></nav></body></html>')
    for i, (t, body) in enumerate(chapters):
        z.writestr(f"OEBPS/text/c{i}.xhtml", f'<html xmlns="http://www.w3.org/1999/xhtml"><head><title>x</title><style>p{{}}</style></head><body><h1>{t}</h1>{body}</body></html>')
    from PIL import Image
    for name, size in (("pic.png", (600, 400)), ("p.png", (300, 400)), ("rule.png", (200, 20)), ("dot.png", (20, 20))):
        b = io.BytesIO(); Image.new("RGB", size, (30, 90, 160)).save(b, "PNG")
        z.writestr(f"OEBPS/text/{name}", b.getvalue())
    if cover:
        im = Image.new("RGB", (300, 450), (200, 30, 40))
        b = io.BytesIO(); im.save(b, "PNG")
        z.writestr("OEBPS/images/cover.png", b.getvalue())
    z.close()
    return buf.getvalue()


def test_convert_structure_and_codes():
    tbk, meta, thumb = ebook.convert(make_epub())
    m, text, cover = ebook.read_tbk(tbk)
    assert m["title"] == "A Test Book" and m["author"] == "Ann Author" and m["isbn"] == "9780000000001"
    assert m["series"] == "Tests" and m["series_index"] == "2"
    assert [c["title"] for c in m["chapters"]] == ["Chapter One", "Chapter Two"]
    raw = text.encode("utf-8")
    assert m["chapters"][0]["start"] == 0 and sum(c["len"] for c in m["chapters"]) == len(raw) == m["text_len"]
    ch2 = raw[m["chapters"][1]["start"]:].decode("utf-8")
    assert ch2.startswith("\x03Chapter Two\n")
    assert "\x01dark\x01" in text and "\x02break\x02" in text
    assert "\n\x04\n" in text and "\n\x070\n" in text and "\n\x05A quoted line.\n" in text
    pics = ebook.read_pictures(tbk)
    assert len(pics) == 1 and m["pictures"] == 1 and m["images"] == 1
    from PIL import Image
    im = Image.open(io.BytesIO(pics[0]["jpeg"]))
    assert im.format == "JPEG" and im.size == (240, 160) == (pics[0]["w"], pics[0]["h"])   # 600x400 fills the width
    side = Image.open(io.BytesIO(pics[0]["side"]))
    assert side.size == (213, 320) or side.size[1] == 320                                 # wide picture, turned sideways
    assert "End — of “two”… fin\n" in text                     # ﬁ folded, ↩ dropped
    assert cover is not None and len(cover) == 120 * 180 * 2 and len(thumb) == 60 * 90 * 2
    assert all(ord(c) in ebook.DEVICE_CHARSET or c in "\n\x01\x02\x03\x04\x05\x07" for c in text)
    # id is stable across metadata edits and renames
    tbk2, meta2, _ = ebook.convert(make_epub(title="Renamed", author="Someone Else", isbn="9781111111111"))
    assert meta2["id"] == meta["id"]


def test_drm_and_garbage_are_refused():
    with pytest.raises(ebook.EpubError, match="DRM"):
        ebook.convert(make_epub(drm=True))
    with pytest.raises(ebook.EpubError):
        ebook.convert(b"not a zip")


def test_scan_catalog_and_loans(cfg):
    (cfg.library_dir / "Ann Author").mkdir()
    (cfg.library_dir / "Ann Author" / "a.epub").write_bytes(make_epub())
    (cfg.library_dir / "b.epub").write_bytes(make_epub(title="The Zebra", author="Zed",
                                                       chapters=[("One", "<p>" + "Zebra text. " * 60 + "</p>")]))
    (cfg.library_dir / "bad.epub").write_bytes(b"junk")
    (cfg.library_dir / "x.mobi").write_bytes(b"mobi")
    r = library.scan(cfg)
    assert r["count"] == 2 and r["failed"] == 1 and r["unsupported"] == 1
    cat = json.loads((cfg.public_dir / "books" / "catalog.json").read_text())
    tsv = (cfg.public_dir / "books" / "catalog.tsv").read_text().splitlines()
    assert cat["count"] == 2 and tsv[0].startswith("#id\ttitle")
    assert [l.split("\t")[1] for l in tsv[1:]] == ["A Test Book", "The Zebra"]     # "The" ignored when sorting
    v1 = cat["version"]
    assert library.scan(cfg)["added"] == 0                                         # cached, nothing re-converted
    assert json.loads((cfg.public_dir / "books" / "catalog.json").read_text())["version"] == v1

    bid = tsv[1].split("\t")[0]
    res = loans.checkout(cfg, {"device": "tama", "id": bid, "have": []})
    data = (cfg.public_dir / res["url"]).read_bytes()
    assert res["size"] == len(data) and res["position"] == 0
    loans.progress(cfg, {"device": "tama", "books": [{"id": bid, "position": 1234, "percent": 41.5,
                                                      "last_read": "2026-12-16 21:00:00"}],
                         "sessions": [{"date": "2026-12-16", "id": bid, "minutes": 25},
                                      {"date": "2026-12-16", "id": bid, "minutes": 25}]})     # resend = same day
    loans.return_book(cfg, {"device": "tama", "id": bid, "position": 2000, "percent": 52})
    st = loans.load(cfg)["books"][bid]
    assert st["state"] == "returned" and st["minutes"] == 25
    again = loans.checkout(cfg, {"device": "tama", "id": bid, "have": []})
    assert again["position"] == 2000 and again["percent"] == 52                   # remembered
    # device reports it no longer has the book (deleted offline) -> counts as returned
    loans.status(cfg, {"device": "tama", "have": []})
    assert loans.load(cfg)["books"][bid]["state"] == "returned"
    with pytest.raises(loans.LoanError):
        loans.checkout(cfg, {"device": "tama", "id": "nope"})

    # file deleted from the library while on loan: the book stays downloadable until returned
    loans.checkout(cfg, {"device": "tama", "id": bid, "have": [bid]})
    (cfg.library_dir / "Ann Author" / "a.epub").unlink()
    library.scan(cfg)
    assert (cfg.public_dir / "books" / "tbk" / f"{bid}.tbk").exists()
    assert json.loads((cfg.public_dir / "books" / "catalog.json").read_text())["count"] == 1
    pub = json.loads((cfg.public_dir / "reading.json").read_text())
    assert pub["books"][0]["state"] == "out" and pub["library"]["count"] == 1


def test_device_api_with_token(cfg):
    import threading
    import urllib.error
    import urllib.request
    from http.server import ThreadingHTTPServer
    (cfg.library_dir / "a.epub").write_bytes(make_epub())
    library.scan(cfg)
    (cfg.config_dir / "tama.json").write_text(json.dumps({"token": "s3cret"}))
    srv = ThreadingHTTPServer(("127.0.0.1", 0), fixes.make_handler(cfg))
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    base = f"http://127.0.0.1:{srv.server_address[1]}"

    def post(path, body, token=None):
        req = urllib.request.Request(base + path, data=json.dumps(body).encode(), method="POST",
                                     headers={"X-Tama-Token": token} if token else {})
        return json.loads(urllib.request.urlopen(req).read())
    try:
        with pytest.raises(urllib.error.HTTPError) as e:
            post("/api/tama/books/status", {})
        assert e.value.code == 401
        st = post("/api/tama/books/status", {"device": "tama", "have": []}, "s3cret")
        assert st["ok"] and st["loans"] == [] and st["catalog_version"] == 1
        bid = library.load_index(cfg)["books"].popitem()[0]
        co = post("/api/tama/books/checkout", {"device": "tama", "id": bid, "have": []}, "s3cret")
        assert co["url"] == f"books/tbk/{bid}.tbk" and len(co["crc32"]) == 8
    finally:
        srv.shutdown()


class FakeFableSite:
    def __init__(self):
        self.calls = []

    def request(self, method, url, headers=None, json=None, timeout=None):
        self.calls.append((method, url, json, headers.get("Cookie")))

        class R:
            status_code = 200 if "sid=good" in headers.get("Cookie", "") else 401
            def json(self):
                return {"results": []}
        return R()


def test_fable_status_link(cfg, monkeypatch):
    site = FakeFableSite()
    monkeypatch.setattr(fable_write.requests, "request", site.request)
    with pytest.raises(fable_write.FableWriteError, match="didn't accept"):
        fable_write.connect(cfg, ".fable.co\tTRUE\t/\tTRUE\t0\tsid\tbad\n")
    with pytest.raises(fable_write.FableWriteError, match="isn't a fable.co"):
        fable_write.connect(cfg, "hello")
    fable_write.connect(cfg, "#HttpOnly_.fable.co\tTRUE\t/\tTRUE\t0\tsid\tgood\n.youtube.com\tTRUE\t/\tTRUE\t0\tx\ty\n")
    assert (cfg.config_dir / "fable_session.json").stat().st_mode & 0o777 == 0o600
    # a Fable list book that matches the library book
    st = {"lists": {}, "books": {"fab123": {"id": "fab123", "title": "A Test Book", "authors": ["Ann Author"],
                                            "isbn": "", "status": "seen", "on_list": True}}}
    (cfg.state_dir / "fable.json").write_text(json.dumps(st))
    res = fable_write.set_status_for(cfg, {"title": "A Test Book", "author": "Ann Author"}, "currently_reading")
    assert res["ok"] and res["fable_id"] == "fab123"
    assert site.calls[-1][:3] == ("PATCH", "https://fable.co/api/books/fab123/reading-status",
                                  {"readingStatus": "currently_reading"})
    assert site.calls[-1][3] == "sid=good"                      # only fable.co cookies are sent
    assert fable_write.set_status_for(cfg, {"title": "Unrelated", "author": "Nobody"}, "finished")["skipped"]
    fable_write.set_enabled(cfg, False)
    assert fable_write.set_status_for(cfg, {"title": "A Test Book", "author": "Ann Author"}, "finished")["skipped"]


def test_real_epubs_if_available():
    import glob
    files = sorted(glob.glob("/tmp/se/*.epub"))
    if not files:
        pytest.skip("no sample EPUBs")
    for f in files:
        tbk, meta, _ = ebook.convert(open(f, "rb").read())
        m, text, _ = ebook.read_tbk(tbk)
        assert len(m["chapters"]) > 20 and m["words"] > 50000


def test_titles_series_and_picture_books(cfg):
    assert ebook.tidy_title("Milk Fed (9781982142513)") == ("Milk Fed", "")
    assert ebook.tidy_title("Beloved (Vintage Classics)") == ("Beloved", "")
    assert ebook.tidy_title("The Lost Apothecary: A Novel") == ("The Lost Apothecary", "")
    assert ebook.tidy_title("Just Mercy: A Story of Justice") == ("Just Mercy", "A Story of Justice")
    assert ebook.tidy_title("Catch-22") == ("Catch-22", "")
    _, meta, _ = ebook.convert(make_epub(title="Dune (Dune Chronicles, Book 1)", isbn="9780000000002"))
    assert meta["title"] == "Dune" and meta["full_title"] == "Dune"
    assert meta["series"] == "Tests"                      # the OPF's own series wins
    comic = make_epub(title="A Comic", author="Artist",
                      chapters=[(f"Page {i}", "<img src='p.png'/><p>Pow.</p>") for i in range(30)])
    _, cm, _ = ebook.convert(comic)
    assert cm["picture_book"] and cm["images"] == 30
    (cfg.library_dir / "comic.epub").write_bytes(comic)
    (cfg.library_dir / "novel.epub").write_bytes(make_epub())
    (cfg.library_dir / "old.mobi").write_bytes(b"x")
    library.scan(cfg)
    st = library.status(cfg)
    assert st["count"] == 1 and st["picture_books"] == ["A Comic — Artist"] and st["unsupported_list"] == ["old.mobi"]
    tsv = (cfg.public_dir / "books" / "catalog.tsv").read_text().splitlines()
    assert tsv[0].endswith("\tsubtitle") and len(tsv) == 2


def test_svg_comic_counts_image_files():
    import io, zipfile
    raw = make_epub(title="SVG Comic", author="Artist",
                    chapters=[(f"P{i}", f"<svg><image href='../images/p{i}.png'/></svg><p>Ok.</p>") for i in range(25)])
    zin = zipfile.ZipFile(io.BytesIO(raw))
    out = io.BytesIO(); z = zipfile.ZipFile(out, "w")
    for it in zin.infolist():
        data = zin.read(it.filename)
        if it.filename.endswith("content.opf"):
            extra = "".join(f'<item id="p{i}" href="images/p{i}.png" media-type="image/png"/>' for i in range(25))
            data = data.replace(b"</manifest>", extra.encode() + b"</manifest>")
        z.writestr(it, data)
    z.close()
    _, meta, _ = ebook.convert(out.getvalue())
    assert meta["picture_book"]


def test_picture_rules():
    body = ("<p>Before.</p><img src='rule.png'/><p>Middle.</p><img src='dot.png'/><img src='p.png'/>"
            "<img src='p.png'/><p>After.</p><img src='missing.png'/>")
    tbk, meta, _ = ebook.convert(make_epub(chapters=[("One", body + "<p>" + "Text. " * 50 + "</p>")]))
    m, text, _ = ebook.read_tbk(tbk)
    assert "Before.\n\x04\nMiddle.\n\x070\n\x070\nAfter." in text      # ornament -> scene break, dot dropped,
    assert len(ebook.read_pictures(tbk)) == 1                              # same picture stored once, missing skipped
    assert "side" not in ebook.read_pictures(tbk)[0]                       # tall picture: no sideways copy
    # picture markers don't change the book id
    _, meta2, _ = ebook.convert(make_epub(chapters=[("One", "<p>Before.</p><p>Middle.</p><p>After.</p>"
                                                            "<p>" + "Text. " * 50 + "</p>")]))
    assert meta2["id"] == meta["id"]


def _mini_wordnet() -> bytes:
    import gzip
    xml = """<?xml version="1.0"?><LexicalResource><Lexicon id="oewn">
    <LexicalEntry id="e-run-v"><Lemma writtenForm="run" partOfSpeech="v"/><Form writtenForm="ran"/>
      <Sense id="s1" synset="ss-run-v1"/><Sense id="s2" synset="ss-run-v2"/></LexicalEntry>
    <LexicalEntry id="e-run-n"><Lemma writtenForm="run" partOfSpeech="n"/><Sense id="s3" synset="ss-run-n"/></LexicalEntry>
    <LexicalEntry id="e-sprint-v"><Lemma writtenForm="sprint" partOfSpeech="v"/><Sense id="s4" synset="ss-run-v1"/></LexicalEntry>
    <LexicalEntry id="e-do-v"><Lemma writtenForm="do" partOfSpeech="v"/><Form writtenForm="did"/><Sense id="s5" synset="ss-do"/></LexicalEntry>
    <LexicalEntry id="e-DO-n"><Lemma writtenForm="DO" partOfSpeech="n"/><Sense id="s6" synset="ss-DO"/></LexicalEntry>
    <LexicalEntry id="e-big-a"><Lemma writtenForm="big" partOfSpeech="a"/><Sense id="s7" synset="ss-big"/></LexicalEntry>
    <LexicalEntry id="e-ac-r"><Lemma writtenForm="a cappella" partOfSpeech="r"/><Sense id="s8" synset="ss-ac"/></LexicalEntry>
    <Synset id="ss-run-v1" members="e-run-v e-sprint-v" partOfSpeech="v"><Definition>move fast on foot</Definition><Example>don’t run</Example></Synset>
    <Synset id="ss-run-v2" members="e-run-v" partOfSpeech="v"><Definition>operate</Definition></Synset>
    <Synset id="ss-run-n" members="e-run-n" partOfSpeech="n"><Definition>a score in baseball</Definition></Synset>
    <Synset id="ss-do" members="e-do-v" partOfSpeech="v"><Definition>carry out an action</Definition></Synset>
    <Synset id="ss-DO" members="e-DO-n" partOfSpeech="n"><Definition>doctor of osteopathy</Definition></Synset>
    <Synset id="ss-big" members="e-big-a" partOfSpeech="a"><Definition>above average in size</Definition></Synset>
    <Synset id="ss-ac" members="e-ac-r" partOfSpeech="r"><Definition>without music</Definition></Synset>
    </Lexicon></LexicalResource>"""
    return gzip.compress(xml.encode())


def test_dictionary_build_and_lookup(cfg):
    from tama_music import dictionary
    import zlib as _z
    tdx, meta = dictionary.build(_mini_wordnet())
    assert tdx[:4] == b"TDX1" and _z.crc32(tdx[32:]) == dictionary.HEADER.unpack_from(tdx)[7]
    run = dictionary.lookup(tdx, "Running,")
    assert run and run[0].startswith("\x03run\n\x02verb\x02\n1. move fast on foot\n\x01don’t run\x01\n")
    assert "\x01don’t run\x01\nSynonyms: sprint\n2. operate\n" in run[0] and "\x02noun\x02\n1. a score in baseball" in run[0]
    assert dictionary.lookup(tdx, "ran") == run and dictionary.lookup(tdx, "Sprinted") != []
    did = dictionary.lookup(tdx, "didn’t")
    assert did and did[0].startswith("\x03do\n\x02verb\x02")              # lowercase spelling and the verb first
    assert dictionary.lookup(tdx, "bigger") and dictionary.lookup(tdx, "biggest")
    assert dictionary.lookup(tdx, "cappella") == [] and dictionary.lookup(tdx, "zzz") == []
    # the service: downloads once, then reuses the file
    class S:
        calls = 0
        def get(self, url, timeout=None):
            S.calls += 1
            class R:
                content = _mini_wordnet()
                def raise_for_status(self): pass
            return R()
    info = dictionary.ensure(cfg, session=S())
    assert info["file"] == "en.tdx" and (cfg.public_dir / "books" / "dict" / "en.tdx").stat().st_size == info["size"]
    dictionary.ensure(cfg, session=S())
    assert S.calls == 1 and dictionary.status(cfg)["ready"]


def test_highlights_bookmarks_survive_return_and_reconversion(cfg):
    (cfg.library_dir / "a.epub").write_bytes(make_epub())
    library.scan(cfg)
    bid = next(iter(library.load_index(cfg)["books"]))
    co = loans.checkout(cfg, {"device": "tama", "id": bid, "have": []})
    _, text, _ = ebook.read_tbk((cfg.public_dir / co["url"]).read_bytes())
    tb = text.encode()
    i = tb.index(b"After the")
    hl = {"start": i, "end": i + 20, "text": tb[i:i + 20].decode()}
    j = tb.index(b"Second chapter")
    loans.progress(cfg, {"device": "tama", "books": [{"id": bid, "position": j, "anchor": "Second chapter text",
                                                      "highlights": [hl, {"start": 5, "end": 2}],
                                                      "bookmarks": [{"pos": j, "anchor": "Second chapter text"}]}]})
    loans.return_book(cfg, {"device": "tama", "id": bid, "position": j, "percent": 50})
    st = loans.load(cfg)["books"][bid]
    assert len(st["highlights"]) == 1 and len(st["bookmarks"]) == 1      # the bad highlight was dropped
    # the converter changes and the text shifts: spots follow their text
    st["text_crc32"] = "00000000"
    loans._save(cfg, {**loans.load(cfg), "books": {bid: st}})
    tb2 = b"\x03Front matter added\n" * 3 + tb
    assert loans.find_anchor(tb2, j, "Second chapter text", len(tb)) == tb2.index(b"Second chapter")
    again = loans.checkout(cfg, {"device": "tama", "id": bid, "have": []})
    assert again["position"] == j and again["highlights"][0]["start"] == i and again["bookmarks"][0]["pos"] == j
    assert loans.find_anchor(b"aaa\nbbb ccc\n", 9, "", 12) == 4                 # no anchor: start of the paragraph


def test_illustrated_books_stay_in():
    # 40 pictures with real text between them: an illustrated book, not a comic
    chapters = [(f"Plate {i}", "<img src='p.png'/><p>" + "Words about the picture. " * 30 + "</p>") for i in range(40)]
    _, meta, _ = ebook.convert(make_epub(title="Ways of Looking", chapters=chapters))
    assert not meta["picture_book"] and meta["images"] == 40


def test_converter_update_leaves_no_duplicates(cfg, monkeypatch):
    (cfg.library_dir / "a.epub").write_bytes(make_epub())
    library.scan(cfg)
    first = library.load_index(cfg)["books"]
    (bid, b), = first.items()
    # pretend an older converter made a different id for the same file
    idx = library.load_index(cfg)
    idx["books"] = {"oldid0000000": {**b, "id": "oldid0000000", "added": "2026-01-01 00:00:00"}}
    idx["files"]["a.epub"]["id"] = "oldid0000000"
    idx["converter"] = 0
    library._save_index(cfg, idx)
    (cfg.public_dir / "books" / "tbk" / "oldid0000000.tbk").write_bytes(b"x")
    library.scan(cfg)
    books = library.load_index(cfg)["books"]
    assert list(books) == [bid] and books[bid]["added"].startswith("2026-01-01")
    assert not (cfg.public_dir / "books" / "tbk" / "oldid0000000.tbk").exists()
    assert json.loads((cfg.public_dir / "books" / "catalog.json").read_text())["count"] == 1


def test_unplaced_pictures_are_not_stored():
    # a picture only on a short front-matter page gets folded away with that page; it mustn't be stored
    chapters = [("", "<p>Copyright.</p><img src='pic.png'/>"), ("One", "<p>" + "Real text. " * 60 + "</p>")]
    tbk, meta, _ = ebook.convert(make_epub(chapters=chapters))
    assert ebook.read_pictures(tbk) == [] and meta["pictures"] == 0


class FakeGrimmory:
    """Just enough of Grimmory v3.6's API: login, refresh-on-401, books list, progress, reading sessions."""
    def __init__(self, files):
        self.files = files          # [(grimmory id, fileSubPath, fileName)]
        self.calls, self.progress, self.sessions = [], [], []
        self.token_ok = "t1"

    def post(self, url, json=None, timeout=None):
        return self.request("POST", url, json=json)

    def request(self, method, url, headers=None, json=None, timeout=None):
        path = url.split("6060", 1)[1]
        self.calls.append((method, path))

        class R:
            def __init__(s, code, body=None): s.status_code, s._b = code, body
            def json(s): return s._b
        if path == "/api/v1/auth/login":
            if json != {"username": "ber", "password": "pw"}:
                return R(401)
            return R(200, {"accessToken": self.token_ok, "refreshToken": "r", "expires": 0})
        if (headers or {}).get("Authorization") != f"Bearer {self.token_ok}":
            return R(401)
        if path == "/api/v1/books":
            return R(200, [{"id": gid, "title": "x", "primaryFile": {"fileName": name, "fileSubPath": sub,
                                                                    "filePath": f"/books/{sub}/{name}"}}
                           for gid, sub, name in self.files])
        if path == "/api/v1/books/progress":
            self.progress.append(json); return R(204)
        if path == "/api/v1/reading-sessions":
            self.sessions.append(json); return R(200)
        return R(404)


def test_grimmory_progress_and_sessions(cfg):
    from tama_music import grimmory
    (cfg.library_dir / "Ann Author" / "A Test Book").mkdir(parents=True)
    (cfg.library_dir / "Ann Author" / "A Test Book" / "A Test Book.epub").write_bytes(make_epub())
    library.scan(cfg)
    bid = next(iter(library.load_index(cfg)["books"]))
    fake = FakeGrimmory([(77, "Ann Author/A Test Book", "A Test Book.epub"), (78, "Other", "Other.epub")])
    with pytest.raises(grimmory.GrimmoryError, match="didn't accept"):
        grimmory.connect(cfg, "http://nas:6060", "ber", "wrong", session=fake)
    st = grimmory.connect(cfg, "http://nas:6060/", "ber", "pw", session=fake)
    assert st["matched"] == 1 and (cfg.config_dir / "grimmory.json").stat().st_mode & 0o777 == 0o600
    assert "pw" not in json.dumps(grimmory.public_status(cfg))
    loans.checkout(cfg, {"device": "tama", "id": bid, "have": []})
    _, text, _ = ebook.read_tbk((cfg.public_dir / "books" / "tbk" / f"{bid}.tbk").read_bytes())
    ch2 = text.encode().index(b"\x03Chapter Two")
    sess = {"id": bid, "start": "2026-12-16 21:00:00", "end": "2026-12-16 21:30:00", "seconds": 1500,
            "start_pos": 0, "end_pos": ch2 + 5, "start_percent": 0, "end_percent": 55}
    loans.progress(cfg, {"device": "tama", "books": [{"id": bid, "position": ch2 + 5, "percent": 55}],
                         "reading_sessions": [sess, sess]})                       # duplicate in one post
    assert loans.load(cfg)["sessions"]["2026-12-16"][bid] == 25                  # minutes from the real session
    client = grimmory.Client(cfg, fake)
    r = grimmory.push_book(cfg, bid, client)
    assert r == {"ok": True, "grimmory_id": 77, "sessions": 1, "progress": 55.0}
    p = fake.progress[-1]
    assert p["bookId"] == 77 and p["epubProgress"]["percentage"] == 55.0
    assert p["epubProgress"]["href"] == "text/c1.xhtml" and p["epubProgress"]["cfi"].startswith("epubcfi(/6/")
    s = fake.sessions[-1]
    assert s["bookType"] == "EPUB" and s["durationSeconds"] == 1500 and s["progressDelta"] == 55.0
    assert s["startTime"].endswith("Z") and s["endLocation"] == p["epubProgress"]["cfi"]
    # nothing new: nothing re-sent; the same session posted again later isn't re-sent either
    n = len(fake.calls)
    loans.progress(cfg, {"device": "tama", "books": [{"id": bid, "position": ch2 + 5, "percent": 55}],
                         "reading_sessions": [sess]})
    assert grimmory.push_book(cfg, bid, client) == {"ok": True, "grimmory_id": 77, "sessions": 0}
    assert all(c[1] not in ("/api/v1/books/progress", "/api/v1/reading-sessions") for c in fake.calls[n:])
    # finishing marks it read, with a finished date; an expired token signs in again once
    fake.token_ok = "t2"
    loans.return_book(cfg, {"device": "tama", "id": bid, "position": len(text.encode()) - 3, "percent": 100,
                            "finished": True})
    grimmory.push_book(cfg, bid, client)
    assert fake.progress[-1]["epubProgress"]["percentage"] == 100.0 and fake.progress[-1]["dateFinished"].endswith("Z")
    assert len(fake.sessions) == 1
    # a book Grimmory doesn't have is skipped, not an error
    (cfg.library_dir / "loose.epub").write_bytes(make_epub(title="Loose", chapters=[("One", "<p>" + "Loose. " * 80 + "</p>")]))
    library.scan(cfg)
    other = next(k for k in library.load_index(cfg)["books"] if k != bid)
    assert grimmory.push_book(cfg, other, client)["skipped"]


def test_unlabelled_cover_page_becomes_the_cover():
    chapters = [("", "<img src='p.png'/>"), ("One", "<p>" + "Real text. " * 60 + "</p>")]
    tbk, meta, thumb = ebook.convert(make_epub(cover=False, chapters=chapters))
    m, text, cover = ebook.read_tbk(tbk)
    assert cover is not None and thumb is not None and meta["pictures"] == 0      # cover, not a picture page
    assert text.startswith("\x03One")


def test_catalog_names_from_grimmory_keep_ids_and_version(cfg, monkeypatch):
    from tama_music import grimmory
    d = cfg.library_dir / "George Orwell" / "1984"
    d.mkdir(parents=True)
    (d / "George Orwell - 1984.epub").write_bytes(make_epub(title="1984", author="George Orwel"))
    d2 = cfg.library_dir / "R. F. Kuang"
    d2.mkdir()
    (d2 / "R. F. Kuang - Babel.epub").write_bytes(make_epub(
        title="Babel : Or the Necessity of Violence (9780063021440)", author="Kuang, R. F.",
        chapters=[("One", "<p>" + "Other words entirely. " * 60 + "</p>")]))
    monkeypatch.setattr(grimmory, "catalog_meta", lambda c: {})
    library.scan(cfg)
    rows = (cfg.public_dir / "books" / "catalog.tsv").read_text().splitlines()[1:]
    v1 = json.loads((cfg.public_dir / "books" / "catalog.json").read_text())["version"]
    got = {r.split("\t")[1]: r.split("\t") for r in rows}
    assert got["1984"][2] == "George Orwell" and got["Babel"][2] == "R. F. Kuang"
    ids = {r.split("\t")[0] for r in rows}
    # Ber renames a book in Grimmory: the catalog follows, ids stay, version goes up once
    monkeypatch.setattr(grimmory, "catalog_meta", lambda c: {
        "George Orwell/1984/George Orwell - 1984.epub": {"title": "Nineteen Eighty-Four", "subtitle": "",
                                                        "authors": ["Orwell, George"], "series": "", "series_index": ""}})
    library.scan(cfg)
    library.scan(cfg)
    rows = (cfg.public_dir / "books" / "catalog.tsv").read_text().splitlines()[1:]
    assert {r.split("\t")[0] for r in rows} == ids
    assert [r.split("\t")[1] for r in rows] == ["Babel", "Nineteen Eighty-Four"]       # sorted by the new titles
    assert json.loads((cfg.public_dir / "books" / "catalog.json").read_text())["version"] == v1 + 1
    bid = next(r.split("\t")[0] for r in rows if r.split("\t")[1] == "Babel")
    assert library.get_book(cfg, bid)["raw"]["author"] == "Kuang, R. F."            # the file's own value is kept
