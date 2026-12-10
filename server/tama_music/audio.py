"""Download from YouTube, then make a clean 128 kbps CBR MP3 (optionally loudness-levelled)."""
from __future__ import annotations

import re
import subprocess
import tempfile
import zlib
from pathlib import Path

MAX_BOOST_DB = 10.0
MAX_CUT_DB = -20.0


class AudioError(RuntimeError):
    kind = "other"


class NoMatch(AudioError):
    kind = "no_match"


class AgeRestricted(AudioError):
    kind = "age"


class BotCheck(AudioError):
    kind = "bot"


class Unavailable(AudioError):
    kind = "unavailable"


def classify(msg: str) -> type[AudioError]:
    m = (msg or "").lower()
    if "confirm your age" in m or "age-restricted" in m or "age restricted" in m or "inappropriate for some users" in m:
        return AgeRestricted
    if "not a bot" in m:
        return BotCheck
    if any(w in m for w in ("video unavailable", "private video", "has been removed", "not available",
                            "terminated", "copyright claim")):
        return Unavailable
    return AudioError


def _short(msg: str) -> str:
    msg = (msg or "").replace("ERROR: ", "").strip()
    return msg.split(". Use --cookies")[0][:200]


def download_audio(video_id: str, out_dir: Path, cookies_file: str = "") -> Path:
    import yt_dlp
    opts = {
        "format": "bestaudio/best",
        "outtmpl": str(out_dir / "src.%(ext)s"),
        "quiet": True,
        "no_warnings": True,
        "noplaylist": True,
        "retries": 3,
        "socket_timeout": 30,
    }
    if cookies_file:
        opts["cookiefile"] = cookies_file
    try:
        with yt_dlp.YoutubeDL(opts) as ydl:
            ydl.download([f"https://music.youtube.com/watch?v={video_id}"])
    except Exception as e:  # yt_dlp.utils.DownloadError and friends
        raise classify(str(e))(_short(str(e))) from None
    files = [p for p in out_dir.iterdir() if p.name.startswith("src.")]
    if not files:
        raise AudioError("yt-dlp produced no file")
    return files[0]


def measure_lufs(src: Path) -> float | None:
    """Integrated loudness via ffmpeg's ebur128 filter."""
    p = subprocess.run(["ffmpeg", "-hide_banner", "-nostats", "-i", str(src), "-vn",
                        "-af", "ebur128=framelog=quiet", "-f", "null", "-"],
                       capture_output=True, text=True)
    m = re.findall(r"I:\s+(-?\d+(?:\.\d+)?)\s+LUFS", p.stderr)
    return float(m[-1]) if m else None


def probe_duration(path: Path) -> int:
    p = subprocess.run(["ffprobe", "-v", "error", "-show_entries", "format=duration",
                        "-of", "default=nw=1:nk=1", str(path)], capture_output=True, text=True)
    try:
        return round(float(p.stdout.strip()))
    except ValueError:
        return 0


def encode_mp3(src: Path, dst: Path, title: str, artist: str, album: str,
               bitrate: str = "128k", gain_db: float | None = None) -> None:
    af = []
    if gain_db is not None and abs(gain_db) >= 0.1:
        af.append(f"volume={gain_db:.2f}dB")
        af.append("alimiter=limit=0.966:level=0")  # catch peaks after a boost (~-0.3 dBFS)
    cmd = ["ffmpeg", "-hide_banner", "-loglevel", "error", "-y", "-i", str(src),
           "-vn", "-map_metadata", "-1", "-ac", "2", "-ar", "44100"]
    if af:
        cmd += ["-af", ",".join(af)]
    cmd += ["-codec:a", "libmp3lame", "-b:a", bitrate, "-id3v2_version", "3",
            "-metadata", f"title={title}", "-metadata", f"artist={artist}", "-metadata", f"album={album}",
            str(dst)]
    p = subprocess.run(cmd, capture_output=True, text=True)
    if p.returncode != 0 or not dst.exists():
        raise AudioError("ffmpeg failed: " + p.stderr[-300:])


def gain_for(lufs: float | None, target: float) -> float | None:
    if lufs is None or lufs < -70:
        return None
    return max(MAX_CUT_DB, min(MAX_BOOST_DB, target - lufs))


def crc32_of(path: Path) -> str:
    crc = 0
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            crc = zlib.crc32(chunk, crc)
    return f"{crc & 0xFFFFFFFF:08x}"


def make_track(video_id: str, dst: Path, title: str, artist: str, album: str, *,
               bitrate: str, level: bool, target_lufs: float, cookies_file: str = "",
               used_signin: list | None = None) -> tuple[float | None, int]:
    """Download + encode into dst atomically. Returns (gain_db, duration_s).
    If the YouTube sign-in was needed, its reason is appended to used_signin."""
    used_signin = used_signin if used_signin is not None else []
    dst.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="tm-") as td:
        td = Path(td)
        try:
            # Anonymous first; the YouTube sign-in is only used when YouTube demands it,
            # so the account is barely touched.
            src = download_audio(video_id, td)
        except (AgeRestricted, BotCheck) as e:
            if not cookies_file:
                raise
            for leftover in td.glob("src.*"):
                leftover.unlink()
            try:
                src = download_audio(video_id, td, cookies_file)
            except AudioError as e2:
                e2.with_signin = True  # the sign-in didn't help: probably expired
                raise
            used_signin.append(type(e).kind)
        gain = gain_for(measure_lufs(src), target_lufs) if level else None
        tmp = td / "out.mp3"
        encode_mp3(src, tmp, title, artist, album, bitrate, gain)
        dur = probe_duration(tmp)
        part = dst.with_suffix(".mp3.part")
        part.write_bytes(tmp.read_bytes())
        part.replace(dst)
    return gain, dur
