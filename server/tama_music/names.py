"""Titles, authors and series as the Tama shows them (catalog.tsv, checkout answers, the dashboard).

Sources, best first, field by field:
  1. Grimmory's record for the book (matched by its file), so fixes made in Grimmory reach the Tama;
  2. the EPUB's own details (what the converter read);
  3. the file name, when it reads "Author - Title.epub" (Shelfarr names files that way) and the details above are
     clearly broken: no title/author, "Unknown", the author's name as the title, a file name as the title, or the same
     author with a letter missing.
Then the same cleanup for every source: "Last, First" -> "First Last", series tags out of the title, edition tags
and ", new edition" off, a subtitle split off, ALL-CAPS titles in title case, only the device's characters.

The book id never depends on any of this (it comes from the book's words).
"""
from __future__ import annotations

import difflib
import re
import unicodedata

from .ebook import _SERIES_TAG, _SUB_JUNK, fold_text, tidy_title

_PARTICLES = {"de", "da", "del", "della", "der", "di", "du", "la", "le", "van", "von", "den", "dos", "das", "st.", "st", "mac", "bin", "al", "el", "ten", "ter"}
_SMALL = {"a", "an", "and", "as", "at", "but", "by", "for", "from", "in", "into", "nor", "of", "on", "or", "over",
          "the", "to", "up", "with", "vs", "vs."}
_NO_NAME = {"", "unknown", "unknown author", "anonymous", "various", "n/a", "none", "author"}
_NO_TITLE = {"", "untitled", "unknown", "unknown title", "title"}
_EDITION_TAIL = re.compile(r"\s*[,;:–—-]\s*(?:the\s+)?(?:new|revised|updated|expanded|special|anniversary|deluxe|"
                           r"collector'?s|definitive|first|second|third|\d+(?:st|nd|rd|th))\s+edition\s*$", re.I)
_LEAD_TAGS = re.compile(r"^((?:\s*\[[^\[\]]+\]\s*(?:[•·|:/-]\s*)?)+)(.+)$")
_TAG = re.compile(r"\[([^\[\]]*?)\s*#?\s*(\d+(?:\.\d+)?)\s*\]")
_FILE_EXT = re.compile(r"\.(epub|pdf|mobi|azw3?|kfx|fb2|txt|docx?)$", re.I)


def _plain(s) -> str:
    t, _ = fold_text(unicodedata.normalize("NFC", str(s or "")))
    return re.sub(r"\s+", " ", t).strip()


def _key(s: str) -> str:
    return re.sub(r"[\W_]+", " ", (s or "").lower()).strip()


def _sim(a: str, b: str) -> float:
    a, b = _key(a), _key(b)
    if not a or not b:
        return 0.0
    return difflib.SequenceMatcher(None, a, b).ratio()


# ---------- people ----------

def _is_initials(s: str) -> bool:
    return bool(re.fullmatch(r"(?:[A-Z]\.?\s*-?\s*){1,4}", s.strip()))


def _surname_like(s: str) -> bool:
    words = s.split()
    if len(words) == 1:
        return True
    return all(w.lower() in _PARTICLES for w in words[:-1])


def flip_name(name: str) -> str:
    """'Kuang, R. F.' -> 'R. F. Kuang'; 'Le Guin, Ursula K.' -> 'Ursula K. Le Guin'; 'Read,Bridget' -> 'Bridget Read'.
    Leaves a name alone unless it is clearly one person written backwards."""
    name = re.sub(r"\s+", " ", name or "").strip()
    m = re.fullmatch(r"([^,]+?)\s*,\s*([^,]+?)(?:\s*,\s*(Jr\.?|Sr\.?|II|III|IV))?", name)
    if not m:
        return name
    last, first, suffix = m.group(1).strip(), m.group(2).strip(), m.group(3)
    if not (_surname_like(last) or len(first.split()) == 1 or _is_initials(first)):
        return name                      # "Ezra Klein, Derek Thompson": two people, not one name backwards
    out = f"{first} {last}"
    return f"{out} {suffix}" if suffix else out


def split_people(author: str) -> list[str]:
    """One author field -> people. 'Ezra Klein, Derek Thompson' -> 2 people; 'Kuang, R. F.' -> 1 person."""
    s = re.sub(r"\s+", " ", author or "").strip()
    if not s:
        return []
    parts = [p.strip() for p in re.split(r"\s*(?:;|&|\band\b)\s*", s) if p.strip()]
    people: list[str] = []
    for p in parts:
        bits = [b.strip() for b in p.split(",") if b.strip()]
        if len(bits) == 2 and flip_name(p) != p:
            people.append(flip_name(p))
        elif len(bits) >= 2 and all(len(b.split()) >= 2 for b in bits):
            people.extend(bits)          # a list of full names
        elif len(bits) >= 2:
            people.append(flip_name(p))  # "Lastname, First, Jr." and other one-person forms
        else:
            people.append(p)
    return people


def fix_case_name(n: str) -> str:
    if n.isupper() and len(re.sub(r"\W", "", n)) > 3:
        return " ".join(w.capitalize() if len(w) > 2 or not w.endswith(".") else w for w in n.lower().split())
    return n


def tidy_people(authors) -> list[str]:
    """A list of author entries (each meant to be one person) -> clean 'First Last' names."""
    out: list[str] = []
    for a in authors or []:
        for p in split_people(_plain(a)):
            p = fix_case_name(re.sub(r"\s*\((?:firm|company|organization|corporate author)\)$", "", p, flags=re.I))
            if _key(p) in _NO_NAME:
                continue
            if _key(p) not in {_key(x) for x in out}:
                out.append(p)
    return out


# ---------- titles ----------

def title_case(t: str) -> str:
    """Only for titles typed in capitals: 'THE HUNGER GAMES' -> 'The Hunger Games'."""
    letters = re.sub(r"[^A-Za-z]", "", t)
    if len(letters) < 6 or not letters.isupper() or " " not in t.strip():
        return t
    words = t.lower().split(" ")
    out = []
    for i, w in enumerate(words):
        if i and w in _SMALL and not out[-1].endswith((":", "?", "!", "—", "-")):
            out.append(w)
        else:
            out.append(re.sub(r"^([^\w]*)(\w)", lambda m: m.group(1) + m.group(2).upper(), w))
    return " ".join(out)


def _file_like(t: str) -> bool:
    """'04.Die.My.Love.2007', 'the_hunger_games' -> looks like a file name, not a title."""
    s = t.strip()
    return bool(re.fullmatch(r"[\w'’-]+(?:[._][\w'’-]+){2,}", s)) and " " not in s


def unfile(t: str) -> str:
    s = re.sub(r"[._]+", " ", t).strip()
    s = re.sub(r"^\d{1,3}\s+", "", s)                    # leading track/part number
    s = re.sub(r"\s+(?:19|20)\d{2}$", "", s)             # trailing year
    return s.strip()


def series_from_tags(title: str) -> tuple[str, str, str]:
    """'[Valdemar 11] • [Vows and Honor 01] • The Oathbound' -> ('The Oathbound', 'Vows and Honor', '1').
    Also 'Title (Series, Book 2)' / 'Title (Series #2)'. Returns (title, series, index)."""
    t = title
    m = _LEAD_TAGS.match(t)
    series = index = ""
    if m:
        tags = _TAG.findall(m.group(1))
        if tags:
            series, index = tags[-1][0].strip(), tags[-1][1]       # the last tag is the most specific series
            t = m.group(2).strip()
    m = _SERIES_TAG.search(t) or re.search(r"\s*[\(\[]([^()\[\]]+?)\s*#\s*(\d+(?:\.\d+)?)[\)\]]\s*$", t)
    if m:
        if not series:
            series, index = m.group(1).strip(), m.group(2)
        t = t[:m.start()].rstrip()
    return t, series, index


def norm_index(i) -> str:
    s = str(i or "").strip()
    if re.fullmatch(r"0*\d+(?:\.0+)?", s):
        return str(int(float(s)))
    if re.fullmatch(r"\d+\.\d+", s):
        return s.rstrip("0").rstrip(".")
    return s


def tidy_full_title(full: str) -> tuple[str, str]:
    """A whole title -> (title, subtitle), cleaned the way the Tama wants it."""
    t = _plain(full)
    t = _EDITION_TAIL.sub("", t)
    if _file_like(t):
        t = unfile(t)
    t = re.sub(r"\s+[·•|]\s+", ": ", t)                       # 'Who Cooked the Last Supper? · the Women's …'
    t = re.sub(r"([?!]):\s", r"\1 ", t)
    main, sub = tidy_title(t)
    if not sub:
        m = re.match(r"^(.{3,}?[?!])\s+(\S.{8,})$", main)        # 'Who Cooked the Last Supper? The Women's …'
        if m and len(m.group(2).split()) >= 3:
            main, sub = m.group(1), m.group(2)
    sub = _EDITION_TAIL.sub("", sub)
    if sub:
        sub = sub[0].upper() + sub[1:]
    return title_case(main.strip()), title_case(sub.strip())


# ---------- the file name ----------

def from_file_name(path: str) -> tuple[str, str]:
    """'Shelfarr/George Orwell - 1984.epub' -> ('1984', 'George Orwell'); anything else -> ('', '')."""
    name = _FILE_EXT.sub("", (path or "").replace("\\", "/").rsplit("/", 1)[-1])
    name = re.sub(r"\s*\(\d+\)$", "", name).strip()
    m = re.match(r"^(.+?)\s+[-–—]\s+(.+)$", name)
    if not m:
        return "", ""
    author, title = _plain(m.group(1)), _plain(m.group(2))
    if re.search(r"\d{3,}", author) or len(author.split()) > 6:
        return "", ""
    return title, author


# ---------- one book ----------

def _tidy_sub(sub: str) -> str:
    sub = _EDITION_TAIL.sub("", _plain(sub))
    sub = re.sub(r"\s*[\(\[](?:ISBN[:\s]*)?97[89][\d-]{10,14}[\)\]]", "", sub).strip(" :;-")
    parts = [x for x in re.split(r"\s*:\s+", sub) if x and not _SUB_JUNK.match(x)]   # 'A Novel', 'A Novel: A Novel'
    sub = ": ".join(dict.fromkeys(parts))
    return title_case(sub[:1].upper() + sub[1:]) if sub else ""


def shown(raw: dict, grim: dict | None = None) -> dict:
    """raw = the converter's fields (+ 'path'); grim = Grimmory's {title, subtitle, authors, series, series_index}.
    Returns {title, subtitle, author, authors, series, series_index} for the Tama."""
    g = grim or {}
    full = _plain(g.get("title") or raw.get("full_title") or raw.get("title") or "")
    if not g.get("title") and raw.get("subtitle") and not raw.get("full_title"):
        full = f"{_plain(raw.get('title'))}: {_plain(raw['subtitle'])}"
    full, series, index = series_from_tags(full)
    if g.get("series"):
        series, index = _plain(g["series"]), str(g.get("series_index") or index or "")
    elif raw.get("series"):
        series, index = _plain(raw["series"]), str(raw.get("series_index") or index or "")
    was_file_name = _file_like(full)
    title, subtitle = tidy_full_title(full)
    if g.get("title") and g.get("subtitle"):
        subtitle = _tidy_sub(g["subtitle"]) or subtitle      # Grimmory's subtitle, cleaned like the title
    else:
        subtitle = _tidy_sub(subtitle)

    raw_people = tidy_people(raw.get("authors") or ([raw["author"]] if raw.get("author") else []))
    people = tidy_people(g.get("authors")) or raw_people
    if raw_people and {_key(p) for p in people} == {_key(p) for p in raw_people}:
        people = raw_people                                  # same people: keep the book's own order

    f_title, f_author = from_file_name(raw.get("path", ""))
    f_people = tidy_people([f_author]) if f_author else []
    f_main = tidy_full_title(series_from_tags(f_title)[0])[0] if f_title else ""

    def names_of(ps):
        return {_key(p) for p in ps}

    def is_person(s: str) -> bool:
        s = flip_name(s)
        k = _key(s)
        return bool(k) and (k in names_of(people) or k in names_of(f_people)
                            or any(_sim(s, p) > 0.9 for p in people + f_people))

    # title and author swapped at the source ('Paulo Coelho' by 'The Alchemist'): the author field holds the title
    if f_people and len(people) == 1 and not subtitle and _key(flip_name(title)) in names_of(f_people) \
            and not any(_sim(p, fp) >= 0.8 for p in people for fp in f_people):
        title, people = tidy_full_title(people[0])[0], f_people
    # same, when only the file name has the title ('Donna Tartt' by 'The Secret History')
    if f_main and f_people and any(_sim(p, f_main) >= 0.8 for p in people) and \
            (is_person(title) or _sim(title, f_main) < 0.8):
        title, subtitle, people = f_main, "", f_people
    # "Eugenides, Jeffrey: The Virgin Suicides" / "Crush - Richard Siken": a person's name is one half of the title
    if subtitle and is_person(title):
        if not people or (f_people and _key(flip_name(title)) in names_of(f_people)):
            people = f_people or tidy_people([title])
        title, subtitle = subtitle, ""
    elif subtitle and is_person(subtitle):
        if not people or (f_people and _key(flip_name(subtitle)) in names_of(f_people)):
            people = f_people or tidy_people([subtitle])     # the title names its author: believe it
        subtitle = ""
    file_ok = bool(f_main) and (_sim(f_main, title) >= 0.8 or _key(title) in _NO_TITLE or is_person(title)
                                or _sim(f_main, full) >= 0.8)
    if f_main and was_file_name and _sim(f_main, title) >= 0.8:
        title = f_main                   # '04.Die.My.Love.2007' -> 'Die, My Love' (the file name keeps the comma)
    if f_main and (_key(title) in _NO_TITLE or is_person(title)):
        title, subtitle = f_main, subtitle if not is_person(subtitle) else ""
    if file_ok and f_people:
        if not people:
            people = f_people
        elif len(people) == len(f_people):
            # same people, one with a letter missing ('George Orwel' vs 'George Orwell'): the file name is right
            people = [fp if 0.85 <= _sim(p, fp) < 1 and len(fp) > len(p) else p for p, fp in zip(people, f_people)]
    if not title:
        title = f_main or _plain(raw.get("title")) or "Untitled"
    return {"title": title, "subtitle": subtitle, "author": ", ".join(people), "authors": people,
            "series": series, "series_index": norm_index(index) if series else ""}
