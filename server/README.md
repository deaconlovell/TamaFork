# tama-music: Spotify → MP3 mirror for the Tama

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
| Task | How (in the sync container's Shell) |
|---|---|
| See counts and failures | `python -m tama_music status` |
| List every failed song with its Spotify id | `python -m tama_music failures` |
| Retry all failed songs on the next run | `python -m tama_music retry` |
| Run a sync right now | `python -m tama_music run` |
| Fix a wrong match | Edit `/mnt/DataTank/tama-music/config/overrides.json`: `{"<spotify track id>": "<youtube video id>"}` |
| Never download a song | `{"<spotify track id>": "skip"}` in the same file |
| YouTube asks "confirm you're not a bot" | Export cookies from a logged-in browser to `config/youtube_cookies.txt` and uncomment `YT_COOKIES_FILE` |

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
```
Device sync (see docs/SPEC.md §20.4): GET `manifest.json`. If the version changed, stream `tracks.tsv` and merge-diff
it against the local copy. Download the missing files to `.part`, check size and CRC32, then rename. Delete what's gone,
copy the playlists, and write the local `tracks.tsv` and `manifest.json` last. The **SD card's `/music` folder = this
`public/` folder**, so the first load is just a copy with a card reader.

Notes:
- Spotify Development Mode (Feb 2026 rules) needs Premium, and only returns songs for playlists you own. That's
  why followed playlists are skipped.
- Audio comes from YouTube Music via yt-dlp, which goes against YouTube's terms. This is for personal use on Ber's own device.
