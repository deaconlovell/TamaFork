# Tama Helper (tama-music): Spotify → MP3 mirror and book requests for the Tama

Runs on Ber's TrueNAS (192.168.4.64). Every night it reads **all of Ber's own Spotify playlists**,
downloads any new songs as **128 kbps MP3s** (volume-levelled), makes **album art**, deletes songs that
are on no playlist any more, and publishes everything in the same folder layout the ESP32 uses on its SD card.

```
Spotify API ─► sync container (nightly 23:00) ─► /mnt/DataTank/tama-music/public ─► web container :8484 ─► ESP32
```

## What's in this folder
| Path | What |
|---|---|
| `tama_music/` | The Python job (Spotify client, YouTube Music matcher, ffmpeg encode + levelling, album art, publisher) |
| `tests/` | Offline end-to-end tests: `python -m pytest -q tests` |
| `Dockerfile`, `entrypoint.sh`, `requirements.txt` | The container image |
| `truenas-app.yaml` | Paste into TrueNAS → Install via YAML |
| `../.github/workflows/tama-music-image.yml` | Builds the image to `ghcr.io/deaconlovell/tama-music:latest` |

## One-time setup

1. **Spotify app.** At developer.spotify.com → Dashboard → **Create app**:
   - Name: `Tama Music`. Description: anything.
   - Redirect URI: `http://127.0.0.1:8888/callback` (exactly this, then click **Add**).
   - API used: **Web API**.
   - Save, open the app's **Settings**, and copy the **Client ID** and **Client secret**.
2. **Build the image.** Commit `server/` and `.github/workflows/tama-music-image.yml` to TamaFork and push to `main`.
   GitHub Actions builds the image (about 3 min). Then, on GitHub: your profile → **Packages** → `tama-music` →
   Package settings → **Change visibility → Public**, so TrueNAS can pull it without a login.
3. **Dataset.** In TrueNAS → Datasets → DataTank → **Add Dataset**. Name `tama-music`, preset **Apps**.
   Then edit its permissions so the owner is user **apps** and group **apps** (568).
4. **Install.** Apps → Discover Apps → ⋮ → **Install via YAML**. Name it `tama-music`, paste `truenas-app.yaml`,
   fill in the Client ID and secret, then Save.
5. **Log in to Spotify (once).** Apps → tama-music → the **sync** container → **Shell**, then run:
   ```
   python -m tama_music auth
   ```
   Open the printed link, click **Agree**, and copy the address of the "can't connect to 127.0.0.1" page back into
   the shell. The first sync starts within a minute.
6. **Watch it.** Check the container logs, or open `http://192.168.4.64:8484/status.json` in a browser.
   The first full download of about 5,800 songs takes roughly a day (it's deliberately polite to YouTube).

## Day to day
Everything below is on the dashboard, **http://192.168.4.64:8484/**, under **Needs your help**:
- **No good YouTube match**: search, paste the right YouTube / YouTube Music link, *Use link*. It downloads right away.
- **Wrong version of a song** (e.g. a clean edit): *Wrong song?* under Recently added, then paste the right link.
- **Age-restricted**: these wait for a YouTube sign-in. Upload a `cookies.txt` (see below) and they retry at once.
  The sign-in is only used for videos YouTube refuses to give out anonymously, so the account is barely touched.
  If it expires, the dashboard says so; upload a fresh one.
- **Skip** a song you never want, or **Retry** one.

The matcher never swaps in a censored version: if Spotify's track is explicit, YouTube Music results marked clean
are rejected, and titles with "clean" / "radio edit" / "edited" / "censored" are penalised (unless Spotify's title
says so too). If nothing explicit is found, the song lands under *Needs your help* instead.

**Exporting the YouTube sign-in** (Chrome): install *Get cookies.txt LOCALLY*, allow it in Incognito, open an
Incognito window, sign in to YouTube (an account YouTube treats as 18+), open `https://www.youtube.com/robots.txt`
as the only tab, export (Netscape format), close the Incognito window without signing out. Upload it on the dashboard.
It is saved to `config/youtube_cookies.txt` (mode 600).

## Book requests (Fable)
The dashboard's **Book requests** section watches Fable lists (e.g. your *Want to Read*): paste a list link under
**+ Fable list**. It checks once a day (`FABLE_INTERVAL_HOURS`, default 24) and on **Check now**. The first check is a baseline;
after that, books added on Fable show up as **new** until you mark them seen. Books taken off the list show under
*Removed*. It reads the public feed behind Fable's list page (`fable.co/api/lists/<id>/books`, 100 per request);
if Fable changes it, the section shows a warning and keeps the last good copy. Data: `public/books.json`.

## Shelfarr requests
Connect Shelfarr under **Book requests → Connect Shelfarr**: its address (e.g. `http://192.168.4.64:5056`) and a
user API token from Shelfarr's **Profile → API tokens** with `search:read`, `requests:read` and `requests:write`.
The token is stored in `config/shelfarr.json` (mode 600). Requests are made as that token's user.
- Books that appear on a watched Fable list after it's connected are requested automatically (can be switched off).
  The books already on the list are not requested in bulk; each has a **Request** button.
- Matching: Shelfarr's search by ISBN, then title + author; only a confident match (≥ 0.72) is requested. Otherwise
  the book shows "No match in Shelfarr ↻" so you can request it from Shelfarr yourself or retry.
- Request statuses (searching, downloading, in library, not found, buy DRM-free…) refresh every 15 min.

## Tama lending library
The Tama borrows books from the Grimmory library folder (`/mnt/DataTank/books/library`, mounted read-only at `/books`).
- Every 30 min (and on **Rescan library**) each new or changed EPUB is converted once into a `.tbk` file the Tama can
  read without parsing EPUB: clean text with italic/bold/heading/scene-break marks, chapter list, 120×180 cover.
  Books with DRM, comics/picture books (mostly images) and non-EPUB files are left out and listed on the dashboard.
  Titles are tidied (ISBNs, edition and series tags removed; subtitle split off). Data: `state/books/index.json`.
- The catalog the Tama browses: `public/books/catalog.json` (version) + `catalog.tsv`, plus 60×90 thumbnails.
- Loans live on the server (`state/books/loans.json`): the Tama holds up to N books (3 by default, set on the Tama).
  Returning one frees a slot; its reading position is remembered and comes back if you borrow it again.
  The device API is under `/api/tama/books/` (status, checkout, return, progress). It's open on the LAN unless
  `config/tama.json` has `{"token": "…"}`, in which case the Tama must send it as `X-Tama-Token`.
- A book deleted from Grimmory while it's on the Tama stays borrowable-out until it's returned.
- **Fable status link (experimental, off by default):** paste a fable.co cookies.txt under **On the Tama → Fable status link**.
  Borrowing marks the book *Currently reading*, finishing marks it *Finished*. Only books on a watched Fable list match.
  Fable's website has no way to set reading %, so progress stays on the dashboard.
- Pictures are kept: each becomes a baseline JPEG scaled to fill the 240×320 screen (plus a sideways copy for wide
  ones), shown on its own page. Small ornaments become scene breaks.
- Highlights and bookmarks are stored with each loan (with short text anchors so they follow the text if a book is
  re-converted) and come back on the next checkout. The dashboard lists highlights per book.
- **Dictionary:** on first start the server downloads Open English WordNet 2025 (CC BY 4.0, ~11 MB, from the project's
  GitHub release) and builds `public/books/dict/en.tdx` (~17 MB, ~200k word forms). The Tama fetches it during a sync.
- **Grimmory sync (experimental):** On the Tama → Grimmory sync takes Grimmory's address and your Grimmory login
  (stored in `config/grimmory.json`, mode 600). The Tama's reading progress and reading sessions are then sent to the
  matching Grimmory book (matched by file path), so they show in Grimmory's progress and reading stats. Uses the API
  Grimmory's own web app uses (v3.6); highlights and bookmarks aren't sent.
- Format and device side: `docs/ereader-build.md`.

| Task | How (in the sync container's Shell) |
|---|---|
| See counts and failures | `python -m tama_music status` |
| List every failed song with its Spotify id | `python -m tama_music failures` |
| Retry all failed songs on the next run | `python -m tama_music retry` |
| Run a sync right now | **Sync with Spotify now** on the dashboard, or `python -m tama_music run` |
| Check the Fable lists right now | `python -m tama_music books` |
| Fix a wrong match by hand | Edit `/mnt/DataTank/tama-music/config/overrides.json`: `{"<spotify track id>": "<youtube video id>"}` (the dashboard writes this file too) |
| Never download a song | `{"<spotify track id>": "skip"}` in the same file |

## What the ESP32 sees (`public/`, served at http://192.168.4.64:8484/)
```
manifest.json          {"version": N, "tracks": {"count", "bytes", "sha1"}, "playlists": {...}, "art": {"size": 120, "format": "rgb565le"}}
tracks.tsv             "#id path size crc32 duration gain_db album_id title artist album", tab-separated, sorted by id
playlists.json         [{"name", "slug", "count", "snapshot"}]
playlists/<slug>.m3u   #EXTINF lines + ../tracks/xx/<id>.mp3 in Spotify order
tracks/<xx>/<id>.mp3   xx = first 2 chars of the Spotify id, lowercased
art/<album_id>.565     120×120 raw RGB565 little-endian (draw16bitRGBBitmap, no decoding)
art/<album_id>.jpg     same image as JPEG
status.json            last run summary (for humans)
books/catalog.json     {"schema":1, "version", "count", "sha1", "file":"catalog.tsv"}
books/catalog.tsv      "#id title author series series_index words size added subtitle", sorted by title (ignoring The/A/An)
books/tbk/<id>.tbk     a book for the reader (see docs/ereader-build.md)
books/thumbs/<id>.565  60×90 RGB565 LE thumbnail
books/dict/en.tdx      offline dictionary (see docs/ereader-build.md §6.4), dict.json = version/crc
reading.json           loans, minutes read, library scan status (for the dashboard)
```
Device sync (see docs/SPEC.md §20.4): GET `manifest.json`. If the version changed, stream `tracks.tsv` and merge-diff
it against the local copy. Download the missing files to `.part`, check size and CRC32, then rename. Delete what's gone,
copy the playlists, and write the local `tracks.tsv` and `manifest.json` last. The **SD card's `/music` folder = this
`public/` folder**, so the first load is just a copy with a card reader.

Notes:
- Spotify Development Mode (Feb 2026 rules) needs Premium, and only returns songs for playlists you own. That's
  why followed playlists are skipped.
- Audio comes from YouTube Music via yt-dlp, which goes against YouTube's terms. This is for personal use on Ber's own device.
