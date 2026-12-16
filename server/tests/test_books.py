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
    if cover:
        from PIL import Image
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
    assert "\n\x04\n" in text and "\n\x07\n" in text and "\n\x05A quoted line.\n" in text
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
