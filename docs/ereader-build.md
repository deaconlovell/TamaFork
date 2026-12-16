# E-reader and lending library: build doc (SPEC §21)

**Status:** server side built (Dec 16 2026, Tama Helper). Device side to build in phase 9 (§26).
**Audience:** the firmware Claude Code session. Read SPEC.md first; this doc replaces §21 and adds to §14.7, §14.8,
§16.1, §22 and §23. Items marked **[TBD]** are suggestions: confirm with Ber.

---

## 1. What Ber wants

- The Tama is a **library card**, not a bookshelf. It holds at most **N books** (default **3**, Settings → Books).
- Ber **browses the whole server library on the Tama** (everything in Grimmory) and **borrows** a book. It downloads
  **right away over Wi-Fi**.
- When all slots are full, borrowing means **trading**: pick a book to **return** (it's deleted from the SD card) and the
  new one comes down. Returning an **unfinished** book asks for confirmation first.
- The **server remembers the reading position** of every book ever borrowed. Borrowing it again resumes there.
- The **device lays out the text** (font size changes on the device). The server sends clean text plus styling marks.
- **Reading counts toward the Focus habit.** **Finishing a book earns coins.**
- Fable: the server can mark books *Currently reading* / *Finished* (experimental). Reading % can't be sent (§10).

## 2. Moving parts

```
Grimmory library (EPUB files)  ──►  Tama Helper (NAS)                         ──►  Tama
/mnt/DataTank/books/library         every 30 min: EPUB → .tbk, catalog            Library → Books
                                    loans + positions (state/books/loans.json)    My Books (N slots), Browse,
                                    /api/tama/books/*  (status/checkout/           reader, nightly progress POST
                                                        return/progress)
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

- `id` = 12 lowercase hex chars, stable for the same text (re-tagging the file on the server doesn't change it).
- HTTP Range is supported (Caddy), so downloads can resume.

## 4. TBK v1 file format

All integers little-endian.

| Offset | Size | Field |
|---|---|---|
| 0 | 4 | magic `"TBK1"` |
| 4 | 2 | version = 1 |
| 6 | 2 | flags: bit0 = has cover |
| 8 | 4 | meta_offset (always 64) |
| 12 | 4 | meta_len |
| 16 | 4 | text_offset |
| 20 | 4 | text_len (bytes) |
| 24 | 4 | cover_offset (0 if none) |
| 28 | 2 | cover_w (120, or 0) |
| 30 | 2 | cover_h (180, or 0) |
| 32 | 4 | CRC32 of every byte after the 64-byte header |
| 36 | 28 | reserved, 0 |
| 64 | … | meta JSON, then the text blob, then the cover (RGB565 LE, w×h×2 bytes) |

**Meta JSON** (compact, typically 2–15 KB):
```json
{"id":"e7b366733d5f","title":"The Brothers Karamazov","subtitle":"","full_title":"The Brothers Karamazov","author":"Fyodor Dostoevsky","authors":["Fyodor Dostoevsky"],
 "images":0,"picture_book":false,"series":"","series_index":"","language":"en","isbn":"","words":358990,"text_len":1936102,
 "chapters":[{"title":"Book I","start":0,"len":15234}, …],"replaced_chars":0}
```
Chapters are contiguous and cover the whole text: `start` is a byte offset into the text blob.

**Text blob:** UTF-8, one paragraph per line (`\n`). Control bytes, which never appear otherwise:

| Byte | Meaning |
|---|---|
| `0x01` | italic on/off (toggles; balanced within a paragraph) |
| `0x02` | bold on/off (same) |
| `0x03` | first byte of a **heading** paragraph (render bigger/bold, centred, extra space above; start a new page if it's the first paragraph of a chapter **[TBD]**) |
| `0x04` | a **scene break** (the whole paragraph): draw a centred `* * *` or small ornament |
| `0x05` | first byte of a **block quote** paragraph: indent both sides |
| `0x07` | an **image placeholder** (the whole paragraph): draw a small "[picture]" marker, or skip |

Real sizes: Pride and Prejudice 0.7 MB / 123k words, Moby Dick 1.2 MB, Brothers Karamazov 1.9 MB / 359k words.
**Don't load the whole text into RAM.** Read it from SD in chunks (e.g. 8 KB windows) by byte offset.

**Reading position = a byte offset into the text blob**, always at the start of a UTF-8 character (ideally a word
start). It survives font-size changes. `percent = position * 100 / text_len`.

## 5. Characters and fonts

The server folds everything to this set (anything else becomes `?`, which is rare):
Basic Latin U+0020–007E, Latin-1 U+00A0–00FF, Latin Extended-A U+0100–017F, U+2010–2027 (dashes, curly quotes,
bullet, ellipsis), U+2030–203A (‰, primes, ‹ ›), € U+20AC, ™ U+2122. That's ~420 glyphs.

- Font: **Literata** (SIL OFL, made for long-form reading). Ship 4 styles: Regular, Italic, Bold, Bold Italic.
- Sizes **[TBD]**: 5 steps, e.g. 14 / 16 / 18 / 21 / 24 px. Default 18.
- Write a desktop tool `tools/fontgen/` (Python + freetype-py) that renders these glyphs to a simple binary font:
  4-bit antialiased bitmaps, per-glyph advance/offset/size, a codepoint → glyph lookup, and kerning pairs (optional).
  Output to the SD card at `/books/fonts/literata-<style>-<size>.tfn`. Estimated size: ~40–80 KB per style per size,
  about 1 MB total. Load the current size's 4 styles into PSRAM when the reader opens.
- Draw text antialiased against the page background (blend with a 16-step lookup). Put the OFL licence file in the repo.

## 6. Reader

**Layout:** full screen 240×320, no HUD. Text area about 220×294 (10 px side margins **[TBD]**), plus a 1-line footer:
`Ch 3 · 42%` on the left, the time on the right **[TBD]**. Paragraph indent ~1 em, no blank line between ordinary
paragraphs; headings, block quotes and scene breaks get vertical space. Ragged right, no hyphenation in v1. Break
words longer than a line by characters.

**Pagination happens on the device**, forward from a byte offset: lay out lines until the page is full; the page's end
offset is the next page's start. Previous page is the hard part. Suggested approach:
- Keep a **page-start index** per book and font size in `/books/lib/<id>.pg<size>` (uint32 offsets). Build it in the
  background a chapter at a time, starting from the current chapter. Until it covers the current spot, "previous
  page" lays out forward from the chapter start (or from the start of the previous paragraph if the chapter is huge)
  until it reaches the current page start, and uses the last page before it.
- Changing font size: delete nothing, just switch to the other `.pg<size>` file and find the page containing the
  current position.

**Controls:**
| Input | Action |
|---|---|
| Rotate CW / CCW | Next / previous page (one detent = one page) |
| Click | Reader menu: **Font size** (number picker over the size steps) · **Go to %** (number picker, 1% steps) · **Chapters** (list, jump) · **Return this book** · **Book info** (title, author, words, % and time read) |
| A | Save position, back to My Books |
| B | Global shortcut (save position first) |

- Save the position to NVS on every page turn (current book only, cheap), and to `/books/state.json` when leaving the
  reader, on sleep, and every 10 page turns.
- Screen timeout: while in the reader, use **3 min** instead of the normal setting **[TBD]**.
- Reaching the **last page** shows an end card: "The End · You finished *Title*!" plus the coin reward if earned (§8),
  then marks the book finished.

## 7. Library → Books screens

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
- Rows of 60×90 thumbnail + title, author, `~N h` (words ÷ 250 wpm ÷ 60) **[TBD: the wpm figure]**. Three rows per
  screen. Books already on the Tama show a ✓.
- Rotate = scroll (accelerate on fast turns). **B = sort** (Title / Author / Newest) in this screen. **Long click =
  letter jump** (rotate through A–Z, click to jump). Optional **Search** row at the top using the character picker
  (§8.3), matching title or author.
- Click a book = **Detail**: bigger thumbnail, title, author, series, length, then **Borrow**.
- The catalog list must stream from `/books/catalog.tsv` on SD (hundreds of rows). Build a small in-PSRAM index of
  line offsets (and one per sort order) when Browse opens.

### 7.2 Borrow and trade flow
```
Borrow ─► slots free? ── yes ─────────────────────────────────────────────► Checkout
             └─ no ─► "Trade which book?" (list of My Books) ─► pick one
                         └─ unfinished? ─► "You're 42% through Moby Dick. Return it?"  Yes / No
                                             └─ Yes ─► Return ─► Checkout
```
- **Return:** POST `return` (§9) with the latest position. Only after the server answers `ok` delete
  `/books/lib/<id>.tbk` and its `.pg*` files and free the slot. If the server can't be reached: "Couldn't reach the
  library. Try again when you're home." Nothing changes.
- **Checkout:** POST `checkout` → GET the returned `url` to `/books/lib/<id>.tbk.part` (progress bar, Range resume if
  retried) → check the file size and the CRC32 of the whole file against the response → rename → read the meta →
  open the book at the returned `position`. Toast: "Borrowed *Title*".
- Wi-Fi turns on for the flow and off afterwards (§20.1). Borrowing is immediate, not nightly, so it ignores the
  nightly battery threshold, but refuse below 15% battery **[TBD]** unless charging.
- If Ber lowers the max below what's on the Tama, nothing is returned automatically: Borrow is blocked ("Return a
  book first") until there's room.

## 8. Focus minutes and coins

**Focus (HABIT_FOCUS):** reading time adds to `todayCount` minutes, like the Focus Timer.
- Count time only while the reader is open and active: the time between page turns, with each gap **capped at 3 min**
  (idle cutoff). Accumulate seconds; add whole minutes to Focus as they complete (so a 90 s read doesn't round to 0
  over several sessions).
- Log each day's reading minutes per book in `/books/sessions.json` for the server (§9).
- Today's total shows on the Focus Timer screen as "Today's sessions: 45 min total (incl. 20 min reading)" **[TBD]**.

**Finish reward:** finishing a book earns **30 coins** **[TBD: the amount]** (§16.1 gains a second coin source).
- Once per book id, ever: keep rewarded ids in `/books/rewarded.txt`.
- Anti-gaming: pay only if active reading time for that book (device-side, all loans) is at least
  `words / 600` minutes (i.e. no faster than 600 wpm) **[TBD]**. Otherwise the book is still marked finished, no coins.
  "Go to %" jumps don't count as reading.
- Counts toward `lifetimeEarned` and `coinsEarnedThisCycle`.

## 9. Server API (POST JSON, base = server URL)

All responses are JSON. Errors: HTTP 400 `{"error":"human-readable message"}` (show it), 401 = wrong token.
`device` is a short id string, e.g. `"tama"`.

| Call | Body | Answer |
|---|---|---|
| `api/tama/books/status` | `{"device","have":[ids on the SD]}` | `{"ok","catalog_version","loans":[{"id","title","author","state":"out","position","percent","finished","last_read","minutes"}]}` |
| `api/tama/books/checkout` | `{"device","id","have":[ids]}` | `{"ok","url":"books/tbk/<id>.tbk","size","crc32":"8 hex, whole file","position","percent","title","author"}` |
| `api/tama/books/return` | `{"device","id","position","percent","finished":bool}` | `{"ok"}` |
| `api/tama/books/progress` | `{"device","books":[{"id","position","percent","finished","last_read":"YYYY-MM-DD HH:MM:SS"}],"sessions":[{"date":"YYYY-MM-DD","id","minutes"}]}` | `{"ok","finished":[ids newly finished]}` |

- `have` lets the server fix itself: any book it thinks is on the Tama but isn't in `have` is marked returned.
- `sessions` are idempotent per (date, id): sending the same day twice is safe (the server keeps the larger number),
  so resend all days not yet acknowledged and clear them after `ok`.
- `position` the server returns on checkout is where Ber left off last time (0 for a new book).

### 9.1 Nightly sync additions (§20.4, same Wi-Fi session as music)
1. POST `progress` with every book on the Tama and any unsent sessions.
2. POST `status` with `have` (keeps the server's loan list honest).
3. GET `books/catalog.json`. If `version` changed: download `catalog.tsv` to `.part`, rename; then fetch thumbnails
   for ids that are new, and delete thumbnails for ids that are gone.
4. Show nothing unless something changed ("12 new books in the library").
Browse also offers **Refresh catalog** in its menu for when Ber wants new arrivals now.

## 10. Fable (what the server does, for context)
- The server watches Ber's Fable *Want to Read* list (daily) and requests new books in Shelfarr, which downloads them
  into Grimmory. They appear in the catalog within ~30 min of landing.
- **Experimental, off until Ber turns it on:** on checkout the server marks the book *Currently reading* on Fable, and
  when the Tama reports it finished, *Finished* (which also moves it off *Want to Read*). It uses Ber's Fable web
  session, because Fable has no public API, and only matches books that are on a watched Fable list.
- **Reading % can't go to Fable**: the website has no endpoint for it (only the phone app sets progress). The
  dashboard shows progress instead. Nothing on the device changes for any of this.

## 11. SD card layout

```
/books/catalog.json            last catalog version seen
/books/catalog.tsv             the server catalog
/books/thumbs/<id>.565         60×90 thumbnails
/books/lib/<id>.tbk            borrowed books (at most N)
/books/lib/<id>.pg<size>       page-start index per font size (cache, safe to delete)
/books/fonts/literata-*.tfn    reader fonts (from tools/fontgen)
/books/state.json              {"max":3,"font":18,"books":{id:{"position","percent","finished","last_read","minutes_read"}}}
/books/sessions.json           unsent {date:{id:minutes}}
/books/rewarded.txt            book ids that already paid coins, one per line
```
Settings → **Books** (new row in §14.8): **Max books on the Tama** (1–10, default 3), **Default font size**,
**Reading counts toward Focus** (on). The server and token come from Music Sync. Settings → Storage shows the book count.

## 12. Data model additions (§22)

```cpp
struct BookSlot {             // mirrors /books/state.json; current book's position also in NVS
  char     id[13];
  uint32_t position;          // byte offset into the text blob
  uint32_t textLen;
  uint16_t chapter;           // cached for the footer
  bool     finished;
  uint32_t lastReadTs;
  uint32_t secondsRead;       // active reading, all loans of this id on this device
};
struct BookSettings { uint8_t maxBooks = 3; uint8_t fontSize = 18; bool countsAsFocus = true; };
```

## 13. Build order (inside phase 9)

1. `tools/fontgen` + a font renderer test screen (all sizes and styles, the full charset).
2. TBK reader: parse the header and meta, CRC check, chunked text access by offset; unit-test on the PC with a real
   `.tbk` from the server (`http://192.168.4.64:8484/books/tbk/<id>.tbk`).
3. Layout engine and pagination (forward first, then the page-index cache), then the reader screen and menu.
4. My Books and the reader wired to `/books/state.json`.
5. Browse (catalog stream, sort, letter jump, search), detail.
6. Wi-Fi checkout / return / trade flow with error handling.
7. Focus minutes and the finish reward.
8. Nightly sync additions.

Test against the emulator first (§0): add a mode that reads `.tbk` files and the catalog from a local folder.
