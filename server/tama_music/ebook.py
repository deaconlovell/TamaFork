"""EPUB -> TBK ("Tama book"), the format the Tama's reader lays out itself.

TBK v1 (all integers little-endian):
  offset  size  field
  0       4     magic b"TBK1"
  4       2     version = 1
  6       2     flags (bit0 = has cover)
  8       4     meta_offset      (UTF-8 JSON, see below)
  12      4     meta_len
  16      4     text_offset      (start of the text blob)
  20      4     text_len         (bytes)
  24      4     cover_offset     (RGB565 LE, cover_w*cover_h*2 bytes; 0 if none)
  28      2     cover_w (120)
  30      2     cover_h (180)
  32      4     crc32 of every byte after the 64-byte header
  36      28    reserved (0)
  64      ...   meta JSON, then text, then cover

meta JSON: {"id","title","subtitle","full_title","author","authors":[...],"images","picture_book","series","series_index","language","isbn",
            "words","text_len","chapters":[{"title","start","len"}],"replaced_chars":N}
  chapter "start" is a byte offset into the text blob. Chapters are contiguous and cover the whole text.

Text blob: UTF-8, NFC. One paragraph per line ("\\n"). Inline codes (never otherwise present):
  \\x01 italic on/off   \\x02 bold on/off    (balanced within a paragraph)
Paragraph-type prefix (first byte of a paragraph):
  \\x03 heading          \\x04 scene break (the paragraph is just this byte)
  \\x05 block quote      \\x07 image placeholder (the paragraph is just this byte)
Characters are limited to DEVICE_CHARSET (see below); anything else is folded (é stays, ﬁ -> fi,
⸺ -> —, unknown -> "?"), counted in meta.replaced_chars.

A reading position is a byte offset into the text blob, so it survives font-size changes.
"""
from __future__ import annotations

import hashlib
import html
import io
import json
import posixpath
import re
import struct
import unicodedata
import zipfile
import zlib
from dataclasses import dataclass, field
from html.parser import HTMLParser
from urllib.parse import unquote
from xml.etree import ElementTree as ET

ITALIC, BOLD, HEADING, SCENE, QUOTE, IMAGE = "\x01", "\x02", "\x03", "\x04", "\x05", "\x07"
SRC_SEP = "\x00"                 # internal only: IMAGE + SRC_SEP + href, before pictures are numbered
PIC_W, PIC_H = 240, 320          # full-screen picture pages
PIC_QUALITY = 85
COVER_W, COVER_H = 120, 180
THUMB_W, THUMB_H = 60, 90
CONVERTER = 8          # bump to re-convert the whole library after a converter change
HEADER = struct.Struct("<4sHHIIIIIHHIIH22x")
assert HEADER.size == 64
PIC_ENTRY = struct.Struct("<IIHHIIHH")   # offset, len, w, h, side_offset, side_len, side_w, side_h (side = 0 if none)
assert PIC_ENTRY.size == 24


# ---------- device character set ----------

def _ranges(*rs):
    out = set()
    for a, b in rs:
        out.update(range(a, b + 1))
    return out


DEVICE_CHARSET = _ranges(
    (0x20, 0x7E),        # Basic Latin
    (0xA0, 0xFF),        # Latin-1 Supplement
    (0x100, 0x17F),      # Latin Extended-A
    (0x2010, 0x2027),    # dashes, quotes, bullets, ellipsis
    (0x2030, 0x203A),    # per mille, primes, angle quotes
    (0x20AC, 0x20AC),    # €
    (0x2122, 0x2122),    # ™
)
_FOLD = {
    "\u21a9": "", "\u21b5": "",   # endnote back-links
    "⸺": "——", "⸻": "———", "−": "-", "­": "",
    "​": "", "‌": "", "‍": "", "⁠": "", "﻿": "",
    " ": " ", " ": " ", " ": " ", " ": " ", " ": " ", "　": " ",
    "⁂": "* * *", "∴": "* * *", "✱": "*", "●": "•", "▪": "•",
}


def fold_text(s: str) -> tuple[str, int]:
    """Map text into DEVICE_CHARSET. Returns (text, how many characters had to be replaced)."""
    out, bad = [], 0
    for ch in s:
        o = ord(ch)
        if o in DEVICE_CHARSET or ch in "\n\x01\x02\x03\x04\x05\x07":
            out.append(ch)
            continue
        if ch in _FOLD:
            out.append(_FOLD[ch])
            continue
        k = unicodedata.normalize("NFKD", ch)
        k2 = "".join(c for c in k if not unicodedata.combining(c))
        if k2 and all(ord(c) in DEVICE_CHARSET for c in k2):
            out.append(k2)                  # ﬁ -> fi, ǆ -> dž, ő -> o …
            continue
        if unicodedata.category(ch).startswith(("C", "M")):
            continue                         # stray control / combining marks
        out.append("?")
        bad += 1
    return "".join(out), bad


# ---------- XHTML -> paragraphs ----------

BLOCK = {"p", "div", "section", "article", "aside", "header", "footer", "li", "dt", "dd", "tr", "figure",
         "figcaption", "pre", "address", "center", "td", "th", "table", "ul", "ol", "dl", "body", "nav"}
HEADINGS = {"h1", "h2", "h3", "h4", "h5", "h6", "hgroup"}
SKIP = {"script", "style", "head", "title", "svg", "math", "object", "audio", "video", "noscript"}
SCENE_TEXT = re.compile(r"^[\s*•·⁂✱~#◊§※—–-]{1,15}$")


class _Paragraphs(HTMLParser):
    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.paras: list[str] = []
        self.cur: list[str] = []
        self.kind = ""            # "" | HEADING | QUOTE
        self.skip = 0
        self.italic = self.bold = 0
        self.quote = 0
        self.heading = 0
        self.first_heading = None

    def _flush(self):
        text = "".join(self.cur)
        self.cur = []
        # close open styles inside the paragraph, collapse whitespace
        text = re.sub(r"[ \t\r\n\f\v]+", " ", text).strip()
        text = text.replace(ITALIC + ITALIC, "").replace(BOLD + BOLD, "")
        if text.count(ITALIC) % 2:
            text += ITALIC
        if text.count(BOLD) % 2:
            text += BOLD
        plain = text.replace(ITALIC, "").replace(BOLD, "").strip()
        if not plain:
            return
        if SCENE_TEXT.match(plain) and not plain.isalnum():
            self.paras.append(SCENE)
            return
        kind = HEADING if self.heading else (QUOTE if self.quote else "")
        if kind == HEADING:
            text = plain       # no inline styles in headings
            if self.first_heading is None:
                self.first_heading = plain
        self.paras.append(kind + text)

    def handle_starttag(self, tag, attrs):
        if tag in SKIP:
            self.skip += 1
            return
        if self.skip:
            return
        a = dict(attrs)
        cls = (a.get("class") or "").lower()
        if tag in BLOCK or tag in HEADINGS or tag == "blockquote":
            self._flush()
        if tag in HEADINGS:
            self.heading += 1
        elif tag == "blockquote":
            self.quote += 1
        elif tag in ("i", "em", "cite", "var", "dfn") or (tag == "span" and "italic" in cls):
            self.cur.append(ITALIC); self.italic += 1
        elif tag in ("b", "strong") or (tag == "span" and "bold" in cls):
            self.cur.append(BOLD); self.bold += 1
        elif tag == "br":
            self._flush()
        elif tag == "hr" or (tag in ("div", "p") and any(w in cls for w in ("scene", "break", "ornament", "space-break"))):
            self._flush()
            if not self.paras or self.paras[-1] != SCENE:
                self.paras.append(SCENE)
        elif tag in ("img", "image") and not self.heading:
            self._flush()
            src = a.get("src") or a.get("xlink:href") or a.get("href") or ""
            self.paras.append(IMAGE + SRC_SEP + src)     # resolved to a picture number in read_epub

    def handle_startendtag(self, tag, attrs):
        self.handle_starttag(tag, attrs)
        if tag not in ("br", "hr", "img", "image"):
            self.handle_endtag(tag)

    def handle_endtag(self, tag):
        if tag in SKIP:
            self.skip = max(0, self.skip - 1)
            return
        if self.skip:
            return
        if tag in ("i", "em", "cite", "var", "dfn") and self.italic:
            self.cur.append(ITALIC); self.italic -= 1
        elif tag in ("b", "strong") and self.bold:
            self.cur.append(BOLD); self.bold -= 1
        elif tag == "span":
            pass
        if tag in BLOCK or tag in HEADINGS or tag == "blockquote":
            self._flush()
        if tag in HEADINGS:
            self.heading = max(0, self.heading - 1)
        elif tag == "blockquote":
            self.quote = max(0, self.quote - 1)

    def handle_data(self, data):
        if not self.skip:
            self.cur.append(data.replace(ITALIC, "").replace(BOLD, ""))

    def close(self):
        super().close()
        self._flush()


def xhtml_to_paragraphs(markup: str) -> tuple[list[str], str | None]:
    p = _Paragraphs()
    p.feed(markup)
    p.close()
    # drop images/scene breaks at the very start or end, and doubled scene breaks
    paras = p.paras
    while paras and paras[0] in (SCENE,):
        paras.pop(0)
    while paras and paras[-1] == SCENE:
        paras.pop()
    return paras, p.first_heading


# ---------- EPUB structure ----------

NS = {"opf": "http://www.idpf.org/2007/opf", "dc": "http://purl.org/dc/elements/1.1/",
      "c": "urn:oasis:names:tc:opendocument:xmlns:container", "ncx": "http://www.daisy.org/z3986/2005/ncx/",
      "x": "http://www.w3.org/1999/xhtml", "epub": "http://www.idpf.org/2007/ops"}


class EpubError(ValueError):
    pass


@dataclass
class Book:
    title: str = ""
    authors: list = field(default_factory=list)
    language: str = ""
    isbn: str = ""
    series: str = ""
    series_index: str = ""
    image_files: int = 0
    images: list = field(default_factory=list)
    chapter_src: list = field(default_factory=list)  # per chapter: {"href", "cfi"} of its EPUB spine item       # picture file bytes; paragraphs refer to them as IMAGE + index
    chapters: list = field(default_factory=list)     # [(title, [paragraphs])]
    cover: bytes | None = None                       # image file bytes


def _text(el) -> str:
    return re.sub(r"\s+", " ", "".join(el.itertext())).strip() if el is not None else ""


def _read(z: zipfile.ZipFile, name: str) -> bytes:
    try:
        return z.read(name)
    except KeyError:
        # some EPUBs get the case or URL-encoding of hrefs wrong
        low = {n.lower(): n for n in z.namelist()}
        n = low.get(unquote(name).lower())
        if n:
            return z.read(n)
        raise EpubError(f"missing file in EPUB: {name}") from None


def _decode(b: bytes) -> str:
    for enc in ("utf-8", "utf-16", "cp1252"):
        try:
            return b.decode(enc)
        except UnicodeDecodeError:
            continue
    return b.decode("utf-8", "replace")


def _toc_titles(z, opf_dir, manifest, spine_toc_id) -> dict:
    """href (no fragment) -> first TOC title pointing at it."""
    titles = {}

    def add(href, title):
        if not href or not title:
            return
        path = posixpath.normpath(posixpath.join(opf_dir, unquote(href.split("#")[0])))
        titles.setdefault(path, re.sub(r"\s+", " ", title).strip())

    nav = next((m for m in manifest.values() if "nav" in (m["props"] or "").split()), None)
    if nav:
        try:
            root = ET.fromstring(_read(z, nav["path"]))
            nav_dir = posixpath.dirname(nav["path"])
            for navel in root.iter("{%s}nav" % NS["x"]):
                if navel.get("{%s}type" % NS["epub"]) not in (None, "toc"):
                    continue
                for a in navel.iter("{%s}a" % NS["x"]):
                    href = a.get("href")
                    if href:
                        rel = posixpath.relpath(posixpath.normpath(posixpath.join(nav_dir, href.split("#")[0])), opf_dir)
                        add(rel, _text(a))
        except Exception:
            pass
    ncx = manifest.get(spine_toc_id) or next((m for m in manifest.values() if m["type"] == "application/x-dtbncx+xml"), None)
    if ncx and not titles:
        try:
            root = ET.fromstring(_read(z, ncx["path"]))
            ncx_dir = posixpath.dirname(ncx["path"])
            for np in root.iter("{%s}navPoint" % NS["ncx"]):
                lab = np.find("ncx:navLabel/ncx:text", NS)
                con = np.find("ncx:content", NS)
                if con is not None:
                    rel = posixpath.relpath(posixpath.normpath(posixpath.join(ncx_dir, con.get("src", "").split("#")[0])), opf_dir)
                    add(rel, _text(lab))
        except Exception:
            pass
    return titles


def read_epub(data: bytes) -> Book:
    try:
        z = zipfile.ZipFile(io.BytesIO(data))
    except zipfile.BadZipFile:
        raise EpubError("not a zip/EPUB file") from None
    names = set(z.namelist())
    if "META-INF/rights.xml" in names:
        raise EpubError("DRM-protected EPUB (can't be converted)")
    if "META-INF/encryption.xml" in names:
        enc = _decode(z.read("META-INF/encryption.xml"))
        algos = set(re.findall(r'Algorithm="([^"]+)"', enc))
        font_only = {"http://www.idpf.org/2008/embedding", "http://ns.adobe.com/pdf/enc#RC"}
        if algos - font_only:
            raise EpubError("DRM-protected EPUB (can't be converted)")
    try:
        cont = ET.fromstring(_read(z, "META-INF/container.xml"))
        opf_path = cont.find(".//c:rootfile", NS).get("full-path")
    except Exception:
        raise EpubError("EPUB has no readable container.xml") from None
    opf = ET.fromstring(_read(z, opf_path))
    opf_dir = posixpath.dirname(opf_path)
    md = opf.find("opf:metadata", NS)
    b = Book()
    if md is not None:
        b.title = _text(md.find("dc:title", NS))
        creators = md.findall("dc:creator", NS)
        auth = [c for c in creators if (c.get("{%s}role" % NS["opf"]) or "aut") == "aut"] or creators
        b.authors = [_text(c) for c in auth if _text(c)]
        b.language = _text(md.find("dc:language", NS))
        for ident in md.findall("dc:identifier", NS):
            digits = re.sub(r"[^0-9Xx]", "", _text(ident))
            if len(digits) == 13 and digits[:3] in ("978", "979"):
                b.isbn = digits
                break
        colls, refines = [], {}
        for meta in md.findall("opf:meta", NS):
            name, prop = meta.get("name"), meta.get("property")
            if name == "calibre:series":
                b.series = meta.get("content") or ""
            elif name == "calibre:series_index":
                b.series_index = meta.get("content") or ""
            elif prop == "belongs-to-collection":
                colls.append(meta)
            elif prop in ("collection-type", "group-position") and meta.get("refines"):
                refines.setdefault(meta.get("refines").lstrip("#"), {})[prop] = _text(meta)
        if not b.series:
            # EPUB 3 collections: only a real series counts (Standard Ebooks also tags reading lists as "set")
            for c in colls:
                r = refines.get(c.get("id") or "", {})
                if r.get("collection-type", "series") == "series":
                    b.series, b.series_index = _text(c), r.get("group-position", "")
                    break
    manifest = {}
    for it in opf.findall("opf:manifest/opf:item", NS):
        href = it.get("href") or ""
        manifest[it.get("id")] = {"path": posixpath.normpath(posixpath.join(opf_dir, unquote(href))),
                                  "rel": posixpath.normpath(unquote(href)),
                                  "type": it.get("media-type") or "", "props": it.get("properties")}
    b.image_files = sum(1 for m in manifest.values() if m["type"].startswith("image/"))
    spine = opf.find("opf:spine", NS)
    if spine is None:
        raise EpubError("EPUB has no spine")
    titles = _toc_titles(z, opf_dir, manifest, spine.get("toc"))

    # cover
    cover_id = next((k for k, m in manifest.items() if "cover-image" in (m["props"] or "")), None)
    if not cover_id and md is not None:
        for meta in md.findall("opf:meta", NS):
            if meta.get("name") == "cover":
                cover_id = meta.get("content")
    cover_path = None
    if cover_id in manifest and manifest[cover_id]["type"].startswith("image/"):
        try:
            b.cover = _read(z, manifest[cover_id]["path"])
            cover_path = manifest[cover_id]["path"]
        except EpubError:
            pass

    pending_title = None
    carry: list[str] = []
    for spine_i, ref in enumerate(spine.findall("opf:itemref", NS)):
        m = manifest.get(ref.get("idref"))
        if not m or "html" not in m["type"] and not m["path"].endswith((".html", ".xhtml", ".htm")):
            continue
        if ref.get("linear") == "no":
            continue
        try:
            paras, first_heading = xhtml_to_paragraphs(_decode(_read(z, m["path"])))
        except EpubError:
            continue
        paras = _number_pictures(z, m["path"], paras, b, cover_path)
        if b.cover is None and len(paras) == 1 and paras[0].startswith(IMAGE):
            # an image-only first page is the cover when the EPUB doesn't label one: use it as the cover
            if paras[0][1:].isdigit() and not b.chapters:
                b.cover = b.images[int(paras[0][1:])]
            # an image-only first page is usually the cover; don't make it a chapter
            continue
        title = titles.get(m["rel"]) or titles.get(m["path"]) or first_heading
        text_chars = sum(len(p) for p in paras if p != SCENE and not p.startswith(IMAGE))
        if text_chars < 120 and not title:
            carry.extend(p for p in paras if not p.startswith(IMAGE))     # front matter scraps -> next chapter
            continue
        if text_chars < 120 and title and not carry and not paras:
            pending_title = pending_title or title
            continue
        b.chapters.append((title or pending_title or f"Section {len(b.chapters) + 1}", carry + paras))
        # where this chapter starts in the EPUB, for other readers (Grimmory): href + an EPUB CFI to its body
        b.chapter_src.append({"href": m["rel"], "cfi": f"epubcfi(/6/{2 * (spine_i + 1)}[{ref.get('idref')}]!/4)"})
        carry, pending_title = [], None
    if carry:
        if b.chapters:
            t, p = b.chapters[-1]
            b.chapters[-1] = (t, p + carry)
        else:
            b.chapters.append(("Text", carry))
            b.chapter_src.append({})
    if not b.chapters:
        raise EpubError("EPUB has no readable text")
    b.title = b.title or "Untitled"
    return b


def _number_pictures(z, doc_path: str, paras: list, b: Book, cover_path: str | None) -> list:
    """IMAGE+SRC_SEP+href -> IMAGE+<n>, reading each picture once. Pictures that are the cover or can't be read are dropped."""
    out, seen = [], getattr(b, "_pic_index", None)
    if seen is None:
        seen = b._pic_index = {}
    for p in paras:
        if not p.startswith(IMAGE + SRC_SEP):
            out.append(p)
            continue
        href = unquote(p[2:].split("#")[0].strip())
        if not href or href.startswith("data:"):
            continue
        path = posixpath.normpath(posixpath.join(posixpath.dirname(doc_path), href))
        if path == cover_path:
            continue
        if path not in seen:
            try:
                data = _read(z, path)
            except EpubError:
                seen[path] = None
            else:
                seen[path] = len(b.images)
                b.images.append(data)
        n = seen.get(path)
        if n is not None:
            out.append(f"{IMAGE}{n}")
    return out


def _fit(im, w: int, h: int):
    from PIL import Image
    s = min(w / im.width, h / im.height)
    return im.resize((max(1, round(im.width * s)), max(1, round(im.height * s))), Image.LANCZOS)


def _jpeg(im) -> bytes:
    buf = io.BytesIO()
    im.save(buf, "JPEG", quality=PIC_QUALITY, optimize=True, progressive=False)   # baseline: JPEGDEC on the ESP32
    return buf.getvalue()


def prepare_pictures(raw: list) -> list:
    """Each picture -> ("pic", {jpeg, w, h, side?}) | ("scene", None) for small ornaments | ("drop", None) for tiny ones.
    Pictures are scaled to fill as much of the 240x320 screen as possible (up or down); wide ones also get a
    sideways copy so the Tama can show them rotated."""
    from PIL import Image, ImageOps
    out = []
    for data in raw:
        if data is None:                         # not placed anywhere in the text (e.g. folded front matter)
            out.append(("drop", None))
            continue
        try:
            im = Image.open(io.BytesIO(data))
            im = ImageOps.exif_transpose(im)
            if im.mode in ("RGBA", "LA", "P"):
                im = im.convert("RGBA")
                bg = Image.new("RGB", im.size, (255, 255, 255))
                bg.paste(im, mask=im.split()[-1])
                im = bg
            else:
                im = im.convert("RGB")
        except Exception:
            out.append(("drop", None))
            continue
        w, h = im.size
        if max(w, h) < 48:
            out.append(("drop", None))
            continue
        if h <= 60 and w <= 240:
            out.append(("scene", None))          # a decorative rule or ornament between sections
            continue
        pic = _fit(im, PIC_W, PIC_H)
        entry = {"jpeg": _jpeg(pic), "w": pic.width, "h": pic.height}
        if w > h * 1.15:
            side = _fit(im.rotate(-90, expand=True), PIC_W, PIC_H)
            if side.width * side.height > pic.width * pic.height * 1.3:
                entry.update(side=_jpeg(side), side_w=side.width, side_h=side.height)
        out.append(("pic", entry))
    return out


# ---------- covers ----------

def rgb565(img_bytes: bytes, w: int, h: int) -> bytes:
    from PIL import Image, ImageOps
    im = Image.open(io.BytesIO(img_bytes)).convert("RGB")
    im = ImageOps.fit(im, (w, h), Image.LANCZOS, centering=(0.5, 0.4))
    out = bytearray(w * h * 2)
    raw = im.tobytes()
    for i in range(w * h):
        r, g, bl = raw[3 * i], raw[3 * i + 1], raw[3 * i + 2]
        struct.pack_into("<H", out, 2 * i, ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (bl >> 3))
    return bytes(out)


# ---------- TBK ----------

def book_id(text: str) -> str:
    """Stable id from the book's own text (survives renames, metadata edits and picture renumbering)."""
    core = re.sub(r"[\W_]+", "", re.sub(IMAGE + r"\d+", "", text).lower())[:30000]   # window after stripping marks
    return hashlib.sha1(core.encode("utf-8")).hexdigest()[:12]


_TITLE_JUNK = re.compile(
    r"\s*[\(\[](?:(?:ISBN[:\s]*)?97[89][\d-]{10,14}|[^()\[\]]*\b(?:classics?|edition|ed\.|anniversary|"
    r"unabridged|illustrated|annotated|reprint|paperback|hardcover|ebook|e-book|kindle)\b[^()\[\]]*)[\)\]]\s*$", re.I)
_SERIES_TAG = re.compile(r"\s*[\(\[]([^()\[\]]+?),?\s+(?:Book|Vol\.?|Volume|Part|No\.|#)\s*(\d+(?:\.\d+)?)[\)\]]\s*$", re.I)
_SUB_JUNK = re.compile(r"^(?:a|the)\s+(?:novel|memoir|novella|thriller|romance|novel in stories)$", re.I)


def tidy_title(title: str) -> tuple[str, str]:
    """'Milk Fed (9781982142513)' -> ('Milk Fed', ''); 'Just Mercy: A Story of Justice' -> ('Just Mercy', 'A Story of Justice').
    Strips ISBNs and edition tags; splits off a subtitle so list rows stay short."""
    t = re.sub(r"\s+", " ", title or "").strip()
    for _ in range(3):
        t2 = _TITLE_JUNK.sub("", t)
        if t2 == t:
            break
        t = t2
    t = re.sub(r"\s+:\s*", ": ", t)
    main, sub = t, ""
    m = re.match(r"^(.{2,}?)(?::\s+| - | — )(.+)$", t)
    if m and len(m.group(1)) >= 3:
        main, sub = m.group(1).strip(), m.group(2).strip()
    if _SUB_JUNK.match(sub):
        sub = ""
    return (main or title or "").strip(), sub


def build_tbk(b: Book) -> tuple[bytes, dict, bytes | None]:
    """Returns (tbk bytes, meta dict, thumbnail rgb565 or None)."""
    used = {int(p[1:]) for _, paras in b.chapters for p in paras if p.startswith(IMAGE) and p[1:].isdigit()}
    prepared = prepare_pictures([d if i in used else None for i, d in enumerate(b.images)])
    pics: list[dict] = []
    renum: dict[int, str] = {}
    for i, (kind, entry) in enumerate(prepared):
        if kind == "pic":
            renum[i] = f"{IMAGE}{len(pics)}"
            pics.append(entry)
        elif kind == "scene":
            renum[i] = SCENE

    def _pics(paras):
        out = []
        for p in paras:
            if p.startswith(IMAGE):
                p = renum.get(int(p[1:] or -1))
                if p is None or (p == SCENE and (not out or out[-1] == SCENE)):
                    continue
            out.append(p)
        while out and out[-1] == SCENE:
            out.pop()
        return out

    parts, chapters, replaced, pos, words, pic_pages = [], [], 0, 0, 0, 0
    for title, paras in b.chapters:
        paras = _pics(paras) or [" "]
        pic_pages += sum(1 for p in paras if p.startswith(IMAGE))
        body, n = fold_text("\n".join(unicodedata.normalize("NFC", p) for p in paras) + "\n")
        body = re.sub(r" {2,}", " ", re.sub(r" +\n", "\n", body))   # tidy gaps left by dropped symbols
        replaced += n
        enc = body.encode("utf-8")
        t, _ = fold_text(unicodedata.normalize("NFC", title))
        src = b.chapter_src[len(chapters)] if len(chapters) < len(b.chapter_src) else {}
        chapters.append({"title": t[:120], "start": pos, "len": len(enc), **src})
        parts.append(enc)
        pos += len(enc)
        words += len(re.findall(r"\w+", body))
    text = b"".join(parts)
    cover = thumb = None
    if b.cover:
        try:
            cover = rgb565(b.cover, COVER_W, COVER_H)
            thumb = rgb565(b.cover, THUMB_W, THUMB_H)
        except Exception:
            cover = thumb = None
    full_title, _ = fold_text(unicodedata.normalize("NFC", b.title))
    series, series_index = b.series, b.series_index
    m = _SERIES_TAG.search(full_title)
    if m:
        full_title = full_title[:m.start()].rstrip()
        if not series:
            series, series_index = m.group(1).strip(), m.group(2)
    title, subtitle = tidy_title(full_title)
    authors = [fold_text(unicodedata.normalize("NFC", a))[0] for a in b.authors]
    images = pic_pages
    # comics / picture books: mostly images, so a text reader can't do them justice
    npics = max(images, b.image_files - (1 if b.cover else 0))   # comics often use SVG pages, so count image files too
    # pictures now get their own pages, so only books with almost no text of their own (comics) are left out
    picture_book = (npics >= 5 and words < 1500) or (npics >= 20 and words < npics * 40)
    meta = {"id": book_id(text.decode("utf-8")), "title": title, "subtitle": subtitle, "full_title": full_title,
            "author": ", ".join(authors), "authors": authors, "images": images, "pictures": len(pics), "picture_book": picture_book,
            "series": series, "series_index": series_index, "language": b.language, "isbn": b.isbn,
            "words": words, "text_len": len(text), "text_crc32": f"{zlib.crc32(text):08x}", "chapters": chapters, "replaced_chars": replaced}
    if picture_book:
        pics = []                                    # left out of the catalog anyway; don't carry the pictures
    mj = json.dumps(meta, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
    meta_off = HEADER.size
    text_off = meta_off + len(mj)
    cover_off = text_off + len(text) if cover else 0
    pics_off = text_off + len(text) + (len(cover) if cover else 0)
    table, blobs = bytearray(), bytearray()
    data_off = pics_off + PIC_ENTRY.size * len(pics)
    for e in pics:
        off = data_off + len(blobs)
        blobs += e["jpeg"]
        soff = slen = 0
        if e.get("side"):
            soff, slen = data_off + len(blobs), len(e["side"])
            blobs += e["side"]
        table += PIC_ENTRY.pack(off, len(e["jpeg"]), e["w"], e["h"], soff, slen, e.get("side_w", 0), e.get("side_h", 0))
    body = mj + text + (cover or b"") + bytes(table) + bytes(blobs)
    flags = (1 if cover else 0) | (2 if pics else 0)
    head = HEADER.pack(b"TBK2", 2, flags, meta_off, len(mj), text_off, len(text),
                       cover_off, COVER_W if cover else 0, COVER_H if cover else 0, zlib.crc32(body),
                       pics_off if pics else 0, len(pics))
    return head + body, meta, thumb


def read_pictures(data: bytes) -> list[dict]:
    """[{jpeg, w, h, side?, side_w?, side_h?}] from a TBK v2 (tests / dashboard)."""
    h = HEADER.unpack_from(data)
    po, pn = h[11], h[12]
    out = []
    for i in range(pn):
        off, ln, w, hh, so, sl, sw, sh = PIC_ENTRY.unpack_from(data, po + i * PIC_ENTRY.size)
        e = {"jpeg": data[off:off + ln], "w": w, "h": hh}
        if sl:
            e.update(side=data[so:so + sl], side_w=sw, side_h=sh)
        out.append(e)
    return out


def read_tbk(data: bytes) -> tuple[dict, str, bytes | None]:
    """Parse a TBK (used by tests and the dashboard)."""
    magic, ver, flags, mo, ml, to, tl, co, cw, ch, crc, _po, _pn = HEADER.unpack_from(data)
    if magic != b"TBK2" or ver != 2:
        raise ValueError("not a TBK v2 file")
    if zlib.crc32(data[HEADER.size:]) != crc:
        raise ValueError("TBK checksum mismatch")
    meta = json.loads(data[mo:mo + ml])
    text = data[to:to + tl].decode("utf-8")
    cover = data[co:co + cw * ch * 2] if flags & 1 else None
    return meta, text, cover


def convert(epub_bytes: bytes) -> tuple[bytes, dict, bytes | None]:
    return build_tbk(read_epub(epub_bytes))
