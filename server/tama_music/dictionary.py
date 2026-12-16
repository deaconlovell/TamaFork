"""Offline English dictionary for the Tama's reader, built from Open English WordNet (CC BY 4.0).

Built once on the server (download ~11 MB from the project's GitHub release, ~1 min), published as
public/books/dict/en.tdx + dict.json. The Tama downloads it once (or after a new edition) during the nightly sync.

TDX v1 (all integers little-endian):
  0   4  magic b"TDX1"
  4   2  version = 1
  6   2  reserved
  8   4  key_count
  12  4  offsets_off   key_count x u32: absolute offset of each key record, keys sorted bytewise
  16  4  entries_off   start of the entry blob
  20  4  entries_len
  24  4  crc32 of every byte after the 32-byte header
  28  4  reserved
  32  ..  JSON meta (source, edition, license, counts), then key records, then the offsets table, then entries

Key record:   key (UTF-8, lower case, NUL-terminated) , u8 n , n x u32 entry offset (from entries_off)
Entry:        u32 length, then text in the same codes as a TBK book (so the reader's layout engine shows it):
              "\x03lemma\n" , "\x02noun\x02\n" (part of speech) , "1. definition\n" , "\x01example\x01\n" (up to 2) , "Synonyms: x, y\n" (per meaning)
Keys are every single-word lemma plus its forms: irregular ones from WordNet and generated regular endings
(-s/-es/-ies, -ed/-ing with e-drop and consonant doubling, -er/-est). Extra non-words are harmless.

Device lookup: lower-case the word, fold ’ to ', strip surrounding punctuation and a possessive 's; binary search
the offsets table; if not found, try the part before/after a hyphen. Show every entry the key points to.
"""
from __future__ import annotations

import gzip
import io
import json
import logging
import re
import struct
import threading
import time
import zlib
from pathlib import Path
from xml.etree import ElementTree as ET

import requests

from . import ebook
from .config import Config

log = logging.getLogger("tama_music")

SOURCE_URL = "https://github.com/globalwordnet/english-wordnet/releases/download/2025-edition/english-wordnet-2025.xml.gz"
EDITION = "2025"
BUILD_VERSION = 2            # bump when the file layout or entry formatting changes
HEADER = struct.Struct("<4sHHIIIIII")
assert HEADER.size == 32
POS_NAMES = {"n": "noun", "v": "verb", "a": "adjective", "s": "adjective", "r": "adverb"}
CONTRACTIONS = {          # tapping a contraction shows its main word
    "don't": "do", "doesn't": "do", "didn't": "do", "can't": "can", "couldn't": "could", "won't": "will",
    "wouldn't": "would", "shan't": "shall", "shouldn't": "should", "mustn't": "must", "isn't": "be", "aren't": "be",
    "wasn't": "be", "weren't": "be", "ain't": "be", "hasn't": "have", "haven't": "have", "hadn't": "have",
    "needn't": "need", "mightn't": "might", "o'er": "over", "e'er": "ever", "ne'er": "never", "'tis": "be",
}
MAX_SENSES = 12              # per part of speech; very common words have 50+
_status: dict = {"state": "idle"}


def _ts() -> str:
    return time.strftime("%Y-%m-%d %H:%M:%S")


def dict_dir(cfg: Config) -> Path:
    return cfg.public_dir / "books" / "dict"


# ---------- word forms ----------

_VOWELS = set("aeiou")


def _cvc(w: str) -> bool:
    return len(w) >= 3 and w[-1] not in _VOWELS | set("wxy") and w[-2] in _VOWELS and w[-3] not in _VOWELS


def _plural(w: str) -> set:
    if w.endswith(("s", "x", "z", "ch", "sh")):
        return {w + "es"}
    if w.endswith("y") and len(w) > 1 and w[-2] not in _VOWELS:
        return {w[:-1] + "ies"}
    if w.endswith("f"):
        return {w + "s", w[:-1] + "ves"}
    if w.endswith("fe"):
        return {w + "s", w[:-2] + "ves"}
    return {w + "s"}


def inflections(word: str, pos: str) -> set:
    """Regular forms. Over-generating is fine: a non-word key just points at the right lemma."""
    w = word
    out = set()
    if pos == "n":
        out |= _plural(w)
    elif pos == "v":
        out |= _plural(w)
        if w.endswith("e"):
            out |= {w + "d", (w + "ing") if w.endswith(("ee", "ye", "oe")) else w[:-1] + "ing"}
            if w.endswith("ie"):
                out.add(w[:-2] + "ying")
        elif w.endswith("y") and len(w) > 1 and w[-2] not in _VOWELS:
            out |= {w[:-1] + "ied", w + "ing"}
        else:
            out |= {w + "ed", w + "ing"}
            if _cvc(w) or w.endswith("c"):
                d = w + ("k" if w.endswith("c") else w[-1])
                out |= {d + "ed", d + "ing"}
    elif pos in ("a", "s"):
        if w.endswith("e"):
            out |= {w + "r", w + "st"}
        elif w.endswith("y") and len(w) > 1 and w[-2] not in _VOWELS:
            out |= {w[:-1] + "ier", w[:-1] + "iest"}
        else:
            out |= {w + "er", w + "est"}
            if _cvc(w):
                out |= {w + w[-1] + "er", w + w[-1] + "est"}
    return out


def norm_key(s: str) -> str:
    s = s.replace("\u2019", "'").replace("\u2018", "'").lower().strip()
    return ebook.fold_text(s)[0]


# ---------- build ----------

def parse(xml_gz: bytes) -> tuple[dict, dict, dict]:
    """-> entries {lemma_lc: [(written, pos, [synset ids], [forms])]}, synsets {id: (def, [examples], [member ids])},
          names {entry id: written form}"""
    entries: dict = {}
    synsets: dict = {}
    names: dict = {}
    for _, el in ET.iterparse(io.BytesIO(gzip.decompress(xml_gz)), events=("end",)):
        tag = el.tag
        if tag == "LexicalEntry":
            lem = el.find("Lemma")
            if lem is not None:
                written, pos = lem.get("writtenForm") or "", lem.get("partOfSpeech") or ""
                names[el.get("id")] = written
                senses = [s.get("synset") for s in el.findall("Sense")]
                forms = [f.get("writtenForm") for f in el.findall("Form") if f.get("writtenForm")]
                entries.setdefault(written.lower(), []).append((written, pos, senses, forms))
            el.clear()
        elif tag == "Synset":
            d = el.find("Definition")
            synsets[el.get("id")] = ((d.text or "").strip() if d is not None else "",
                                     [(e.text or "").strip() for e in el.findall("Example") if e.text][:2],
                                     (el.get("members") or "").split())
            el.clear()
    return entries, synsets, names


def _entry_text(lemma_lc: str, variants: list, synsets: dict, names: dict) -> str:
    variants = sorted(variants, key=lambda v: (v[0] != lemma_lc, v[0]))      # "do" before "DO"
    written = variants[0][0]
    lines = [ebook.HEADING + written]
    by_pos: dict = {}
    for w, pos, senses, _ in variants:
        p = POS_NAMES.get(pos, pos)
        lst = by_pos.setdefault(p, [])
        for sid in senses:
            if sid not in lst:
                lst.append(sid)
    for p, sids in sorted(by_pos.items(), key=lambda kv: -len(kv[1])):    # the commonest use first
        lines.append(ebook.BOLD + p + ebook.BOLD)
        n = 0
        for sid in sids[:MAX_SENSES]:
            definition, examples, members = synsets.get(sid, ("", [], []))
            if not definition:
                continue
            n += 1
            lines.append(f"{n}. {definition}")
            for ex in examples[:2]:                       # used in a sentence
                lines.append(f"{ebook.ITALIC}{ex}{ebook.ITALIC}")
            syn = []                                       # other words with this same meaning (as on en-word.net)
            for m in members:
                w = names.get(m, "")
                if w and w.lower() != lemma_lc and w not in syn:
                    syn.append(w)
            if syn:
                lines.append("Synonyms: " + ", ".join(syn[:8]))
        if len(sids) > MAX_SENSES:
            lines.append(f"(+{len(sids) - MAX_SENSES} more)")
    return ebook.fold_text("\n".join(lines) + "\n")[0]


def build(xml_gz: bytes) -> tuple[bytes, dict]:
    entries, synsets, names = parse(xml_gz)
    blob = bytearray()
    entry_off: dict = {}
    keys: dict = {}
    for lemma_lc, variants in entries.items():
        if " " in lemma_lc or not lemma_lc:
            continue                                   # multi-word phrases can't be picked one word at a time
        text = _entry_text(lemma_lc, variants, synsets, names).encode("utf-8")
        off = len(blob)
        blob += struct.pack("<I", len(text)) + text
        entry_off[lemma_lc] = off
        forms = {lemma_lc}
        for written, pos, _, irregular in variants:
            forms |= {f.lower() for f in irregular}
            if re.fullmatch(r"[a-z][a-z'-]*", lemma_lc):
                forms |= inflections(lemma_lc, pos)
        for f in forms:
            k = norm_key(f)
            if k:
                lst = keys.setdefault(k, [])
                if off not in lst:
                    lst.append(off)
    for form, lemma in CONTRACTIONS.items():
        if lemma in entry_off:
            keys.setdefault(form, []).append(entry_off[lemma])
    # the exact lemma first, then the rest
    for k, lst in keys.items():
        if k in entry_off and lst[0] != entry_off[k]:
            lst.remove(entry_off[k])
            lst.insert(0, entry_off[k])
    meta = {"source": "Open English WordNet", "edition": EDITION, "license": "CC BY 4.0",
            "url": "https://en-word.net/", "keys": len(keys), "entries": len(entry_off), "build": BUILD_VERSION}
    mj = json.dumps(meta).encode()
    records, rec_offs = bytearray(), []
    base = HEADER.size + len(mj)
    for k in sorted(keys, key=lambda s: s.encode("utf-8")):
        lst = keys[k][:255]
        rec_offs.append(base + len(records))
        records += k.encode("utf-8") + b"\0" + bytes([len(lst)]) + b"".join(struct.pack("<I", o) for o in lst)
    offsets_off = base + len(records)
    table = b"".join(struct.pack("<I", o) for o in rec_offs)
    entries_off = offsets_off + len(table)
    body = mj + bytes(records) + table + bytes(blob)
    head = HEADER.pack(b"TDX1", 1, 0, len(rec_offs), offsets_off, entries_off, len(blob), zlib.crc32(body), 0)
    return head + body, meta


def lookup(tdx: bytes, word: str) -> list[str]:
    """Reference lookup, the same steps the Tama does (used by tests and the dashboard)."""
    magic, ver, _, n, offs, eoff, elen, crc, _ = HEADER.unpack_from(tdx)
    w = norm_key(word).strip(".,;:!?\"()[]{}*_'")
    if w.endswith("'s"):
        w = w[:-2]
    tries = [w] + ([p for p in w.split("-") if p] if "-" in w else [])

    def key_at(i):
        o = struct.unpack_from("<I", tdx, offs + 4 * i)[0]
        end = tdx.index(b"\0", o)
        return tdx[o:end], end + 1

    for t in tries:
        tb = t.encode("utf-8")
        lo, hi = 0, n - 1
        while lo <= hi:
            mid = (lo + hi) // 2
            k, after = key_at(mid)
            if k == tb:
                cnt = tdx[after]
                out = []
                for j in range(cnt):
                    eo = struct.unpack_from("<I", tdx, after + 1 + 4 * j)[0]
                    ln = struct.unpack_from("<I", tdx, eoff + eo)[0]
                    out.append(tdx[eoff + eo + 4:eoff + eo + 4 + ln].decode("utf-8"))
                return out
            if k < tb:
                lo = mid + 1
            else:
                hi = mid - 1
    return []


# ---------- service ----------

def status(cfg: Config) -> dict:
    try:
        info = json.loads((dict_dir(cfg) / "dict.json").read_text())
    except Exception:
        info = {}
    return {**_status, **({"ready": True, **info} if info else {"ready": False})}


def ensure(cfg: Config, session=None) -> dict:
    d = dict_dir(cfg)
    try:
        info = json.loads((d / "dict.json").read_text())
        if info.get("build") == BUILD_VERSION and info.get("edition") == EDITION and (d / info["file"]).exists():
            return info
    except Exception:
        pass
    _status.update(state="downloading", started=_ts())
    log.info("dictionary: downloading Open English WordNet %s", EDITION)
    r = (session or requests).get(SOURCE_URL, timeout=300)
    r.raise_for_status()
    _status.update(state="building")
    data, meta = build(r.content)
    d.mkdir(parents=True, exist_ok=True)
    tmp = d / "en.tdx.part"
    tmp.write_bytes(data)
    tmp.replace(d / "en.tdx")
    info = {**meta, "file": "en.tdx", "size": len(data), "crc32": f"{zlib.crc32(data):08x}", "built": _ts()}
    (d / "dict.json").write_text(json.dumps(info) + "\n")
    _status.update(state="idle", finished=_ts())
    try:
        from . import loans
        loans.write_public(cfg)            # refresh the dashboard now, not at the next library scan
    except Exception:
        pass
    log.info("dictionary: %d words, %d entries, %.1f MB", meta["keys"], meta["entries"], len(data) / 1e6)
    return info


def start(cfg: Config) -> None:
    def run():
        for attempt in range(5):
            try:
                ensure(cfg)
                return
            except Exception as e:
                _status.update(state="error", error=str(e)[:200])
                log.warning("dictionary build failed (%s); retrying in %d min", e, 10 * (attempt + 1))
                time.sleep(600 * (attempt + 1))
    threading.Thread(target=run, name="dictionary", daemon=True).start()
