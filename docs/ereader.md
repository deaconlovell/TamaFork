# E-reader and lending library: build doc (SPEC §21)

**Status (Dec 17 2026):** server side built and live in Tama Helper: 313 books in the catalog (version 11), offline
dictionary published (build 2), Grimmory progress/session sync built but not connected yet (Ber signs in on the dashboard). Device side to build in phase 9 (§26).
**Audience:** the firmware Claude Code session. Read SPEC.md first; this doc replaces §21 and adds to §14.7, §14.8,
§16.1, §22 and §23. Items once marked [TBD] were settled with Ber (decisions 125 and 127).

---

## 1. What Ber wants

- The Tama is a **library card**, not a bookshelf. It holds at most **N books** (default **3**, Settings → Books).
- Ber **browses the whole server library on the Tama** (everything in Grimmory) and **borrows** a book. It downloads
  **right away over Wi-Fi**.
- When all slots are full, borrowing means **trading**: pick a book to **return** (it's deleted from the SD card) and the
  new one comes down. Returning an **unfinished** book asks for confirmation first.
- The **server remembers the reading position, highlights and bookmarks** of every book ever borrowed. Borrowing it
  again brings them all back.
- The **device lays out the text** (font, size and colours change on the device). The server sends clean text plus
  styling marks, and pictures sized for the screen.
- **Pictures get their own page**, as big as the screen allows.
- **Reading controls (Dec 16):** A = previous page, B = next page. The page is **saved automatically the moment it
  shows**; there's no save button. **Turning the dial moves a reading ruler** through the lines (or sentences) of the
  page and flips the page at the end (§6.2a). **Clicking the dial opens the reader menu** (font, size, colours,
  dictionary, highlighter, bookmark, …). **Dictionary** and **highlighter** pick words with the dial (§6.4, §6.5).
- Fonts and colour themes have presets **plus a Custom option** Ber can set to anything (§5).
- **Reading counts toward the Focus habit.** **Finishing a book earns coins.**
- Fable: the server can mark books *Currently reading* / *Finished* (experimental). Reading % can't be sent (§10).

## 2. Moving parts

```
Grimmory library (EPUB files)  ──►  Tama Helper (NAS)                         ──►  Tama
/mnt/DataTank/books/library         every 30 min: EPUB → .tbk, catalog            Library → Books
                                    loans, positions, highlights, bookmarks       My Books (N slots), Browse,
                                    /api/tama/books/*  (status/checkout/           reader, nightly progress POST
                                                        return/progress)
                                    offline dictionary (Open English WordNet)
                                    Fable status link (experimental)
```

Server base URL = the **Music Sync server** setting (e.g. `http://192.168.4.64:8484/`). Same server, same Wi-Fi rules.
If Settings has a token, send it as the header `X-Tama-Token` on every `/api/tama/...` call (the server accepts
anything if no token is configured there).

---

## 3. Files the server publishes (static, GET)

| Path | What |
|---|---|
| `books/catalog.json` | `{"schema":1,"version":N,"generated":"…","count":N,"sha1":"…","file":"catalog.tsv"}`. `version` only goes up when the catalog content changes. |
| `books/catalog.tsv` | UTF-8, tab-separated, one book per line, first line is a `#` header: `#id title author series series_index words size added subtitle`. **Sorted by title**, ignoring a leading The/A/An. `title` is short (ISBNs, edition tags like "(Vintage Classics)" and series tags are removed; the subtitle is split off). `size` = .tbk bytes; `added` = `YYYY-MM-DD`. Ignore extra columns added later. Comics and picture books (mostly images) are left out. Text fields never contain tabs or newlines and use only the device charset (§5). |
| `books/thumbs/<id>.565` | 60×90 RGB565 little-endian, raw (10,800 bytes). Missing if the book has no cover: draw a placeholder (title on a coloured block). |
| `books/tbk/<id>.tbk` | The book (§4). Download it only after a successful checkout. |
| `books/dict/dict.json` | `{"file":"en.tdx","size","crc32","edition":"2025","build","keys","entries","source","license"}` |
| `books/dict/en.tdx` | The offline dictionary (§6.4), ~19 MB. |

- `id` = 12 lowercase hex chars, from the book's own words. Re-tagging the file, renaming it, or a converter change that
  only moves pictures or formatting doesn't change it.
- HTTP Range is supported (Caddy), so downloads can resume.

## 4. TBK v2 file format

All integers little-endian.

| Offset | Size | Field |
|---|---|---|
| 0 | 4 | magic `"TBK2"` |
| 4 | 2 | version = 2 |
| 6 | 2 | flags: bit0 = has cover, bit1 = has pictures |
| 8 | 4 | meta_offset (always 64) |
| 12 | 4 | meta_len |
| 16 | 4 | text_offset |
| 20 | 4 | text_len (bytes) |
| 24 | 4 | cover_offset (0 if none) |
| 28 | 2 | cover_w (120, or 0) |
| 30 | 2 | cover_h (180, or 0) |
| 32 | 4 | CRC32 of every byte after the 64-byte header |
| 36 | 4 | pictures_offset: the picture table (0 if none) |
| 40 | 2 | picture_count |
| 42 | 22 | reserved, 0 |
| 64 | … | meta JSON, text blob, cover (RGB565 LE, w×h×2), picture table, picture data |

**Picture table:** `picture_count` entries of 24 bytes:
`u32 offset, u32 len, u16 w, u16 h, u32 side_offset, u32 side_len, u16 side_w, u16 side_h` (offsets are from the start
of the file; `side_len` = 0 if none). Each picture is a **baseline JPEG** already scaled to fill as much of 240×320 as
its shape allows (small pictures are scaled up), so the device only decodes and centres it (JPEGDEC, Apache-2.0, is
fast on the S3). Wide pictures also have a **sideways** copy (rotated 90° clockwise, also fitted to 240×320) when that
is at least 30% bigger on screen. Typical size 15–40 KB each.

**Meta JSON** (compact, typically 2–15 KB):
```json
{"id":"4958914643b5","title":"The Brothers Karamazov","subtitle":"","full_title":"The Brothers Karamazov",
 "author":"Fyodor Dostoevsky","authors":["Fyodor Dostoevsky"],"images":0,"pictures":0,"picture_book":false,
 "series":"","series_index":"","language":"en","isbn":"","words":358990,"text_len":1936102,"text_crc32":"…",
 "chapters":[{"title":"Book I","start":0,"len":15234}, …],"replaced_chars":0}
```
Chapters are contiguous and cover the whole text: `start` is a byte offset into the text blob.

**Text blob:** UTF-8, one paragraph per line (`\n`). Control bytes, which never appear otherwise:

| Byte | Meaning |
|---|---|
| `0x01` | italic on/off (toggles; balanced within a paragraph) |
| `0x02` | bold on/off (same) |
| `0x03` | first byte of a **heading** paragraph (render bigger/bold, centred, extra space above; start a new page if it's the first paragraph of a chapter (kept as built, Ber, decision 127)) |
| `0x04` | a **scene break** (the whole paragraph): draw a centred `* * *` or small ornament. Small decorative images in the EPUB become this. |
| `0x05` | first byte of a **block quote** paragraph: indent both sides |
| `0x07` + digits | a **picture**: the whole paragraph is `0x07` followed by the picture number in ASCII (`"\x0712"` = picture 12). See §6.2. |

Real sizes: Pride and Prejudice 0.7 MB / 123k words, Moby Dick 1.2 MB, Brothers Karamazov 1.9 MB / 359k words.
**Don't load the whole text into RAM.** Read it from SD in chunks (e.g. 8 KB windows) by byte offset.

**Reading position = a byte offset into the text blob**, always at the start of a UTF-8 character (ideally a word
start). It survives font-size changes. `percent = position * 100 / text_len`. With every saved spot (position,
bookmark) also keep an **anchor**: the first ≤ 32 bytes of text from that spot, cut at a character boundary. The
server uses anchors to move spots if a book is ever re-converted (§9).

## 5. Characters, fonts and colours

The server folds everything to this set (anything else becomes `?`, which is rare):
Basic Latin U+0020–007E, Latin-1 U+00A0–00FF, Latin Extended-A U+0100–017F, U+2010–2027 (dashes, curly quotes,
bullet, ellipsis), U+2030–203A (‰, primes, ‹ ›), € U+20AC, ™ U+2122. That's ~420 glyphs.

- **Typefaces:** **Literata** (serif, made for long-form reading) and **Atkinson Hyperlegible** (sans, very clear at
  small sizes). Both SIL OFL. 4 styles each: Regular, Italic, Bold, Bold Italic.
- **Custom typeface:** any font Ber likes. `tools/fontgen` takes a TTF/OTF (one file per style; a missing italic/bold
  falls back to slanting/emboldening Regular) and writes a font set to the SD card under
  `/books/fonts/custom/<name>/`. Every set found there appears in Font after the presets. The font's licence is Ber's
  business; fontgen just prints it.
- **Sizes:** 5 steps, e.g. 14 / 16 / 18 / 21 / 24 px, default 18; **Custom** = any whole pixel size 10–40 (fontgen
  renders it on demand for custom sizes, or ships a wider set of sizes (kept as built, Ber, decision 127)).
- Write a desktop tool `tools/fontgen/` (Python + freetype-py) that renders these glyphs to a simple binary font:
  4-bit antialiased bitmaps, per-glyph advance/offset/size, a codepoint → glyph lookup, and kerning pairs (optional).
  Output to the SD card at `/books/fonts/<face>-<style>-<size>.tfn`. ~40–80 KB per style per size, ~2 MB total.
  Load the current face and size (4 styles) into PSRAM when the reader opens.
- Draw text antialiased against the page background (blend with a 16-step lookup per colour theme). Put the OFL
  licence files in the repo.
- **Colour themes:** Day (near-black on warm white), Sepia (brown on cream), Night (light grey on black), Low light
  (dim amber on black, for bed), and **Custom**. Each theme defines 6 colours: **text, background, highlight tint,
  ruler tint, word cursor, picture-page background** (black for Night/Low light, the paper colour otherwise).
- **Custom theme:** Colours → Custom → pick any of the 6 colours. The colour editor shows a swatch and the RGB values;
  rotate changes the selected channel (R 0–31, G 0–63, B 0–31 for RGB565), click moves to the next channel, a long
  click saves; a row of 16 quick swatches comes first for speed. A live preview line shows text on the background with
  a highlighted word. Starting point = the theme that was active. Stored in `/books/state.json` (§11).
- **Custom layout** (Settings → Books → Layout, also in the reader menu under Size): side margins 0–24 px, line spacing
  1.0–1.8, paragraph indent on/off, space between paragraphs on/off (justified text was optional and is not built;
  Ber, decision 127). Each change rebuilds the page index for that layout (the index file name includes a short hash
  of face + size + layout).

## 6. Reader

**Layout:** full screen 240×320, no HUD. Text area about 220×294 (10 px side margins (kept as built, Ber, decision 127)), plus a 1-line footer:
`Ch 3 · 42%` on the left, the time on the right (kept as built, Ber, decision 127), and a small ribbon in the top-right corner when the page is
bookmarked. Paragraph indent ~1 em, no blank line between ordinary paragraphs; headings, block quotes and scene
breaks get vertical space. Ragged right, no hyphenation in v1. Break words longer than a line by characters.
Highlighted words are drawn on the theme's highlight tint.

**Pagination happens on the device**, forward from a byte offset: lay out lines until the page is full; the page's end
offset is the next page's start. Previous page is the hard part. Suggested approach:
- Keep a **page-start index** per book, face and size in `/books/lib/<id>.pg<face><size>` (uint32 offsets). Build it in
  the background a chapter at a time, starting from the current chapter. Until it covers the current spot, "previous
  page" lays out forward from the chapter start (or from the start of the previous paragraph if the chapter is huge)
  until it reaches the current page start, and uses the last page before it.
- Changing font or size: delete nothing, switch to the matching index file and find the page containing the current
  position.

### 6.1 Controls (normal reading)
| Input | Action |
|---|---|
| **B** | **Next page** |
| **A** | **Previous page** (on the first page: nothing) |
| **Rotate CW / CCW** | **Reading ruler** forward / back through the lines or sentences (§6.2a); flips the page at the ends |
| **Click** | **Reader menu** (§6.3) |
| Hold + rotate CCW | Close the book, back to My Books (the zoom-out gesture) |

- In the reader, **B is not the global shortcut** and **A is not "back"**; they only turn pages (SPEC §4.3 override).
- **Autosave:** as soon as a page (or picture page) is on screen, write its start offset and anchor to NVS for the
  current book. No button, no "save on exit". Flush `/books/state.json` on leaving the reader, before sleep, and every
  10 pages (SD writes are batched per SPEC §6.7; NVS is the source of truth until then).
- Screen timeout: while in the reader, use **3 min** instead of the normal setting (Ber, decision 125; "never" stays never).
- Reaching the **last page** shows an end card: "The End · You finished *Title*!" plus the coin reward if earned (§8),
  then marks the book finished.

### 6.2a Reading ruler
- A page opens with **no ruler**. The first CW detent puts the ruler on the **first** line (or sentence) of the page;
  each further CW detent moves it to the next one, CCW to the previous one.
- **Lines mode:** the ruler is a tinted band (theme ruler colour) behind one whole text line.
  **Sentences mode:** the tint covers exactly the words of one sentence, across as many lines as it takes; a sentence
  that started on the previous page counts as the first sentence here (only its part on this page is tinted).
- **One more CW detent on the last line/sentence flips to the next page** with the ruler on its first line/sentence.
  CCW on the first one flips to the previous page with the ruler on its **last** line/sentence. (A picture page in
  between: the ruler skips it on its own detent, i.e. one detent shows the picture page, the next lands on the first
  line after it.)
- **A / B** page turns clear the ruler (the new page opens without one). Opening the menu, dictionary or highlighter
  keeps the ruler where it was and it's back when you return.
- Setting: **Settings → Books → Reading ruler: Lines / Sentences** (default Lines), also in the reader menu.
- Sentences: split at `. ! ? …` (and those followed by a closing quote or bracket) followed by a space and the next
  word, or at a paragraph end. Don't split after common abbreviations (Mr. Mrs. Ms. Dr. St. Mt. vs. etc. e.g. i.e.
  a.m. p.m. No.) or a single capital letter + period (initials). Headings count as one sentence.
- The ruler position isn't saved; autosave stays the page start. Ruler moves count as reading activity for Focus (§8).

### 6.2 Pictures
- A picture paragraph (`0x07` + number) **always starts a new page**: the text before it ends its page early.
- The picture page is **full screen**: no footer, no margins. Decode the JPEG and centre it on the theme's picture
  background. If Settings → Books → **Turn wide pictures sideways** is on (default on (kept as built, Ber, decision 127)) and the picture has a
  sideways copy, show that instead.
- The next page turn continues with the text after the picture. Two pictures in a row = two picture pages.
- The picture page's position is the byte offset of its `0x07`, so autosave, bookmarks and Go to % all work on it.
- In dictionary / highlighter mode, picture pages are skipped over by the word cursor.

### 6.3 Reader menu (click)
**[Look: decision 135]** Chunky rows with an icon each, on a purple panel with a pink sign, six at a time; the setting is on
the right. A list over the page (rotate to move, click to choose, A = close the menu):

| Item | What it does |
|---|---|
| **Dictionary** | Start word picking for the dictionary (§6.4) |
| **Highlighter** | Start word picking for a highlight (§6.5) |
| **Bookmark this page** / **Remove bookmark** | Toggles a bookmark on the current page (toast: "Bookmarked") |
| **Reading ruler: Lines / Sentences** | Switches the ruler mode (same as the setting) |
| **Bookmarks & highlights** | One list, in book order: bookmarks (chapter + %) and highlights (first words). Click = jump there. Long click = delete (confirm). |
| **Chapters** | List; click to jump |
| **Go to %** | Number picker, 1% steps |
| **Font** | Literata / Atkinson Hyperlegible / any custom font sets on the card |
| **Size** | The size steps + Custom (any size), and Layout (margins, spacing…), with a live preview line |
| **Colours** | Day / Sepia / Night / Low light / Custom (edit the 6 colours) |
| **Book info** | Title, author, words, %, time read, highlights count |
| **Return this book** | The return flow (§7.2) |
| **Close book** | Back to My Books |

Font, size and colours apply to every book (Settings → Books holds the same values).

### 6.4 Dictionary
1. Menu → **Dictionary**. The page stays; a **word cursor** (theme cursor colour box) appears on the **first word of
   the page**.
2. **Rotate** moves the cursor one word at a time. Past the last word it turns to the next page; before the first word,
   to the previous page. A word = a run of letters, digits, apostrophes and inner hyphens; punctuation is skipped.
3. **Click** looks the word up and opens the **entry** full screen.
   - **Rotate** scrolls the entry (a few lines per detent).
   - **Click** closes it and **goes straight back to normal reading** on the same page.
   - **A** goes back to word picking instead (to look up another word).
   - No entry: a toast "No entry for 'xyz'" and stay in word picking.
4. **A** while picking words = back to normal reading.

**Dictionary file:** `/books/dict/en.tdx` (TDX v1, ~19 MB, from Open English WordNet 2025, CC BY 4.0; credit it on
the About screen). Layout:

| Offset | Size | Field |
|---|---|---|
| 0 | 4 | magic `"TDX1"` |
| 4 | 2 | version = 1 |
| 8 | 4 | key_count |
| 12 | 4 | offsets_off: key_count × u32, absolute offset of each key record, keys sorted bytewise |
| 16 | 4 | entries_off |
| 20 | 4 | entries_len |
| 24 | 4 | CRC32 of every byte after the 32-byte header |
| 32 | … | meta JSON, key records, offsets table, entries |

- Key record: the key (UTF-8, lower case, NUL-terminated), `u8 n`, then `n × u32` entry offsets (from `entries_off`).
- Entry: `u32 length`, then text in **the same codes as a book** (so the reader's layout engine draws it): a `0x03`
  headword line, then for each part of speech (commonest first) a `0x02noun0x02` line and its numbered meanings, each
  followed by up to 2 example sentences in italics (`0x01…0x01`) and a `Synonyms: …` line for that meaning. Show all
  entries a key points to, in order. Example (`melancholy`):
  ```
  melancholy
  noun
  1. a feeling of thoughtful sadness
  2. a constitutional tendency to be gloomy and depressed
  3. a humor that was once believed to be secreted by the kidneys or spleen and to cause sadness and melancholy
  Synonyms: black bile
  adjective
  1. characterized by or causing or expressing sadness
  growing more melancholy every hour            (italic)
  her melancholic smile                          (italic)
  Synonyms: melancholic
  2. grave or even gloomy in character …
  ```
- Keys include inflected forms (running → run, mice → mouse, cried → cry, happier → happy) and common contractions
  (didn't → do). Build 2: 203,542 keys, 74,441 entries, 18.8 MB.
- **Lookup:** lower-case the word, turn ’ into ', strip surrounding punctuation and a trailing `'s`; binary search the
  offsets table (~18 reads of the SD for 200k keys); if not found and the word has a hyphen, try each part.
- **If the dictionary isn't on the SD yet**, the Dictionary item shows "Dictionary not downloaded yet: it comes with
  the next sync (or copy books/dict/en.tdx to the card)".

### 6.5 Highlighter
1. Menu → **Highlighter**. The word cursor appears on the first word of the page, as in §6.4.
2. **Rotate** to the first word, **click** to set the start.
3. **Rotate** to extend (the selection is drawn live and can run onto following pages; rotating back before the start
   word does nothing), **click** to save. Toast: "Highlighted".
4. **A** at any point cancels and returns to normal reading.
- If the start word is already inside a highlight, clicking it asks "Remove this highlight?" (Yes / No) instead.
- A highlight stores `start`, `end` (byte offsets; end = just after the last word), `text` (the plain text, styling codes
  removed, up to 2000 bytes) and `created`.

## 7. Library → Books screens

**[Look: decision 135]** These screens are the "night library": the books stand on shelves as covers, and a card below says
what the chosen one is. What the controls do is unchanged; the lists drawn below are the original plan.

Library main menu: Focus Timer / **Books** / Music. Books opens **My Books**:

```
MY BOOKS            2 / 3
▶ [cover] The Brothers Karamazov   42%
  [cover] Moby Dick                 3%
  [ + Borrow a book ]
```
- Rotate to move, click a book = open the reader at its position. Click "+ Borrow a book" = **Browse**. A = back.
- Long click on a book = **Return** (same flow as in §7.2).

### 7.1 Browse (the catalog)
- **[CHANGED: decision 135]** Two shelves of three 60×90 covers; Search is the magnifier at the top left (one turn before the
  first book), Refresh catalog the last tile. Books on the Tama have a green "On Tama" ribbon. Was: rows of 60×90 thumbnail + title, author, `~N h` (words ÷ 250 wpm ÷ 60) (kept, Ber, decision 127). Three rows per
  screen. Books already on the Tama show a ✓.
- Rotate = scroll (accelerate on fast turns). **B = sort** (Title / Author / Newest) in this screen. **Long click =
  letter jump** (rotate through A–Z, click to jump). Optional **Search** row at the top using the character picker
  (§8.3), matching title or author.
- Click a book = **Detail**: bigger thumbnail, title, subtitle, author, series, length, then **Borrow**.
- The catalog list must stream from `/books/catalog.tsv` on SD (hundreds of rows). Build a small in-PSRAM index of
  line offsets (and one per sort order) when Browse opens.

### 7.2 Borrow and trade flow
```
Borrow ─► slots free? ── yes ─────────────────────────────────────────────► Checkout
             └─ no ─► "Trade which book?" (list of My Books) ─► pick one
                         └─ unfinished? ─► "You're 42% through Moby Dick. Return it?"  Yes / No
                                             └─ Yes ─► Return ─► Checkout
```
- **Return:** POST `return` (§9) with the latest position, anchor, highlights and bookmarks. Only after the server
  answers `ok` delete `/books/lib/<id>.tbk`, its `.pg*` and `.notes.json` files and free the slot. If the server can't
  be reached: "Couldn't reach the library. Try again when you're home." Nothing changes.
- **Checkout:** POST `checkout` → GET the returned `url` to `/books/lib/<id>.tbk.part` (progress bar, Range resume if
  retried) → check the file size and the CRC32 of the whole file against the response → rename → write the returned
  highlights and bookmarks to `/books/lib/<id>.notes.json` → open the book at the returned `position`.
  Toast: "Borrowed *Title*".
- Wi-Fi turns on for the flow and off afterwards (§20.1). Borrowing is immediate, not nightly, so it ignores the
  nightly battery threshold, but refuse below 15% battery (kept as built, Ber, decision 127) unless charging.
- If Ber lowers the max below what's on the Tama, nothing is returned automatically: Borrow is blocked ("Return a
  book first") until there's room.

## 8. Focus minutes and coins

**Focus (HABIT_FOCUS):** reading time adds to `todayCount` minutes, like the Focus Timer.
- Count time only while the reader is open and active: the time between inputs (page turns, ruler moves, dictionary,
  highlighter, menu), with each gap **capped at 3 min** (idle cutoff). Accumulate seconds; add whole minutes to Focus as they
  complete (so a 90 s read doesn't round to 0 over several sessions).
- **Log reading sessions** in `/books/sessions.json` for the server (§9). A session starts when a book opens (or on the
  first input after an idle gap) and ends when the reader closes, the screen sleeps, or after 3 min with no input.
  Record `id`, `start` and `end` (local time `YYYY-MM-DD HH:MM:SS`), `seconds` (active time only, idle gaps capped as
  above), `start_pos`/`end_pos` (byte offsets) and `start_percent`/`end_percent`. Skip sessions under 30 s (Ber, decision 125).
  The server turns these into daily minutes and sends them to Grimmory's reading stats (§10.1).
- Today's total shows on the Focus Timer screen as "Today's sessions: 45 min total (incl. 20 min reading)" (kept as built, Ber, decision 127).

**Finish reward:** finishing a book earns **30 coins** (Ber, decision 125) (§16.1 gains a second coin source).
- Once per book id, ever: keep rewarded ids in `/books/rewarded.txt`.
- Anti-gaming: pay only if active reading time for that book (device-side, all loans) is at least
  `words / 600` minutes (i.e. no faster than 600 wpm) (Ber, decision 125). Otherwise the book is still marked finished, no coins.
  "Go to %" and chapter jumps don't count as reading.
- Counts toward `lifetimeEarned` and `coinsEarnedThisCycle`.

## 9. Server API (POST JSON, base = server URL)

All responses are JSON. Errors: HTTP 400 `{"error":"human-readable message"}` (show it), 401 = wrong token.
`device` is a short id string, e.g. `"tama"`.

| Call | Body | Answer |
|---|---|---|
| `api/tama/books/status` | `{"device","have":[ids on the SD]}` | `{"ok","catalog_version","loans":[{"id","title","author","state":"out","position","percent","finished","last_read","minutes","highlights","bookmarks"}]}` |
| `api/tama/books/checkout` | `{"device","id","have":[ids]}` | `{"ok","url":"books/tbk/<id>.tbk","size","crc32":"8 hex, whole file","position","percent","title","author","highlights":[…],"bookmarks":[…]}` |
| `api/tama/books/return` | `{"device","id","position","anchor","percent","finished":bool,"highlights":[…],"bookmarks":[…]}` | `{"ok"}` |
| `api/tama/books/progress` | `{"device","books":[{"id","position","anchor","percent","finished","last_read":"YYYY-MM-DD HH:MM:SS","highlights":[…],"bookmarks":[…]}],"reading_sessions":[{"id","start","end","seconds","start_pos","end_pos","start_percent","end_percent"}]}` | `{"ok","finished":[ids newly finished]}` |

- Highlight: `{"start","end","text","created"}`. Bookmark: `{"pos","anchor","label","created"}` (`label` optional).
  The lists are sent **whole** and replace the server's copy; leave a key out to keep the server's copy. Up to 2000
  highlights and 500 bookmarks per book.
- `have` lets the server fix itself: any book it thinks is on the Tama but isn't in `have` is marked returned.
- `reading_sessions` are idempotent per (`id`, `start`): resending one is safe, so send every session not yet
  acknowledged and clear them after `ok`. `return` accepts `reading_sessions` too (send the book's last ones with it).
  (The older `"sessions":[{"date","id","minutes"}]` form is still accepted but carries no times, so Grimmory can't use it.)
- `position` the server returns on checkout is where Ber left off last time (0 for a new book). If the book was
  re-converted since, the server has already moved the position, bookmarks and highlights to where their anchor text
  now is, so the device uses them as given.

### 9.1 Nightly sync additions (§20.4, same Wi-Fi session as music)
1. POST `progress` with every book on the Tama (position, anchor, highlights, bookmarks) and any unsent reading sessions.
2. POST `status` with `have` (keeps the server's loan list honest).
3. GET `books/catalog.json`. If `version` changed: download `catalog.tsv` to `.part`, rename; then fetch thumbnails
   for ids that are new, and delete thumbnails for ids that are gone.
4. GET `books/dict/dict.json`. If the local copy's `crc32` differs or there is none: download `en.tdx` to `.part`
   (Range resume across nights; ~19 MB, so only while charging (Ber, decision 125)), check size and CRC, rename.
5. Show nothing unless something changed ("12 new books in the library").
Browse also offers **Refresh catalog** in its menu for when Ber wants new arrivals now.

## 10. Fable (what the server does, for context)
- The server watches Ber's Fable *Want to Read* list (daily) and requests new books in Shelfarr, which downloads them
  into Grimmory. They appear in the catalog within ~30 min of landing.
- **Experimental, off until Ber turns it on:** on checkout the server marks the book *Currently reading* on Fable, and
  when the Tama reports it finished, *Finished* (which also moves it off *Want to Read*). It uses Ber's Fable web
  session, because Fable has no public API, and only matches books that are on a watched Fable list.
- **Reading % can't go to Fable**: the website has no endpoint for it (only the phone app sets progress). The
  dashboard shows progress and highlights instead. Nothing on the device changes for any of this.

### 10.1 Grimmory (what the server does, for context)
- When Ber connects it on the dashboard (On the Tama → Grimmory sync), the server sends the Tama's **reading progress**
  (%, "finished" with its date, and the start of the current chapter, so Grimmory's own reader reopens there) and each
  **reading session** (start, end, duration, progress made: Grimmory's heatmap, reading speed and peak-hours stats) to
  Grimmory for the matching book (matched by its file in the library). Each session is sent once.
- Highlights and bookmarks are **not** sent (yet). Nothing on the device changes except logging real sessions (§8).

### 10.2 Household books (separate app, for context)
- Other people in the house request books in Shelfarr under their own accounts. A separate app, **Shelf Sync**
  (not part of the Tama), puts each person's downloads on a Grimmory shelf "My Requests · <username>" and watches their
  Fable lists. Ber's (amberpatino's) Want to Read list stays with Tama Helper.
- The Tama catalog is still **the whole library** (everyone's books). Nothing on the device changes.

## 11. SD card layout

```
/books/catalog.json              last catalog version seen
/books/catalog.tsv               the server catalog
/books/thumbs/<id>.565           60×90 thumbnails
/books/lib/<id>.tbk              borrowed books (at most N)
/books/lib/<id>.notes.json       {"highlights":[…],"bookmarks":[…]} for that book
/books/lib/<id>.pg<hash>         page-start index per face + size + layout (cache, safe to delete)
/books/fonts/*.tfn               reader fonts (from tools/fontgen)
/books/dict/en.tdx, dict.json    offline dictionary
/books/fonts/custom/<name>/      custom font sets from tools/fontgen
/books/state.json                {"max":3,"face":"literata","size":18,"theme":"day","ruler":"lines","sideways":true,
                                  "custom_theme":{"text","bg","highlight","ruler","cursor","picture_bg"} (RGB565),
                                  "layout":{"margin":10,"line_spacing":1.3,"indent":true,"para_space":false,"justify":false},
                                  "books":{id:{"position","anchor","percent","finished","last_read","seconds_read"}}}
/books/sessions.json             unsent reading sessions [{id,start,end,seconds,start_pos,end_pos,start_percent,end_percent}]
/books/rewarded.txt              book ids that already paid coins, one per line
```
Settings → **Books** (new row in §14.8): **Max books on the Tama** (1–10, default 3), **Font**, **Size**, **Colours**,
**Layout**, **Reading ruler** (Lines / Sentences), **Turn wide pictures sideways** (on), **Reading counts toward Focus** (on), **Dictionary** (status: downloaded /
not yet, size). The server and token come from Music Sync. Settings → Storage shows the book count.

## 12. Data model additions (§22)

```cpp
struct BookSlot {             // mirrors /books/state.json; current book's position also in NVS
  char     id[13];
  uint32_t position;          // byte offset into the text blob (start of the page on screen)
  char     anchor[33];        // first ≤32 bytes of text at position
  uint32_t textLen;
  uint16_t chapter;           // cached for the footer
  bool     finished;
  uint32_t lastReadTs;
  uint32_t secondsRead;       // active reading, all loans of this id on this device
};
struct Highlight { uint32_t start, end; uint32_t createdTs; /* text kept in the notes file */ };
struct Bookmark  { uint32_t pos; char anchor[33]; uint32_t createdTs; };
struct ThemeColors { uint16_t text, bg, highlight, ruler, cursor, pictureBg; };   // RGB565
struct Layout { uint8_t margin = 10; uint8_t lineSpacing10 = 13; bool indent = true, paraSpace = false, justify = false; };
enum RulerMode : uint8_t { RULER_LINES, RULER_SENTENCES };
struct BookSettings {
  uint8_t maxBooks = 3; char face[24] = "literata"; uint8_t size = 18; uint8_t theme = 0;   // theme 4 = custom
  ThemeColors custom; Layout layout; RulerMode ruler = RULER_LINES;
  bool sidewaysPictures = true; bool countsAsFocus = true;
};
enum ReaderMode : uint8_t { READ, MENU, DICT_PICK, DICT_ENTRY, HL_PICK_START, HL_PICK_END, COLOR_EDIT };
// READ also carries int16_t rulerIndex = -1 (none) for the current page
```

## 13. Build order (inside phase 9)

1. `tools/fontgen` + a font renderer test screen (both faces, all sizes and styles, the full charset, every theme).
2. TBK reader: parse the header, meta and picture table, CRC check, chunked text access by offset; unit-test on the PC
   with a real `.tbk` from the server (`http://192.168.4.64:8484/books/tbk/<id>.tbk`).
3. Layout engine and pagination (forward first, then the page-index cache), picture pages, then the reader screen,
   A/B paging and autosave.
4. Reading ruler (lines, then sentences).
5. Reader menu: font, size, colours (incl. Custom theme editor and layout), chapters, Go to %, bookmarks.
6. Word cursor, then the dictionary (TDX lookup + entry view), then the highlighter.
7. My Books and the reader wired to `/books/state.json` and the notes files.
8. Browse (catalog stream, sort, letter jump, search), detail.
9. Wi-Fi checkout / return / trade flow with error handling.
10. Focus minutes and the finish reward.
11. Nightly sync additions (progress with notes, catalog, dictionary).

Test against the emulator first (§0): add a mode that reads `.tbk` files, the catalog and `en.tdx` from a local folder.
