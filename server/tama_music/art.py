"""Album art for the device's Now Playing screen.

For each album we write two files next to each other in public/art/:
  <album_id>.jpg  - small baseline JPEG (for anything else that wants it)
  <album_id>.565  - raw RGB565 little-endian, size x size, ready for
                    Arduino_GFX draw16bitRGBBitmap() with no decoding
"""
from __future__ import annotations

import io
import struct
from pathlib import Path

import requests
from PIL import Image


def rgb565_bytes(img: Image.Image) -> bytes:
    px = img.convert("RGB").tobytes()
    out = bytearray(len(px) // 3 * 2)
    for i in range(0, len(px), 3):
        r, g, b = px[i], px[i + 1], px[i + 2]
        struct.pack_into("<H", out, i // 3 * 2, ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3))
    return bytes(out)


def make_art(url: str, album_id: str, art_dir: Path, size: int, session: requests.Session | None = None) -> bool:
    if not url or not album_id:
        return False
    raw_path = art_dir / f"{album_id}.565"
    jpg_path = art_dir / f"{album_id}.jpg"
    if raw_path.exists() and jpg_path.exists():
        return True
    s = session or requests
    r = s.get(url, timeout=30)
    r.raise_for_status()
    img = Image.open(io.BytesIO(r.content)).convert("RGB")
    w, h = img.size
    side = min(w, h)
    img = img.crop(((w - side) // 2, (h - side) // 2, (w - side) // 2 + side, (h - side) // 2 + side))
    img = img.resize((size, size), Image.LANCZOS)
    art_dir.mkdir(parents=True, exist_ok=True)
    tmp = jpg_path.with_suffix(".jpg.part")
    img.save(tmp, "JPEG", quality=85, progressive=False, optimize=False)
    tmp.replace(jpg_path)
    tmp = raw_path.with_suffix(".565.part")
    tmp.write_bytes(rgb565_bytes(img))
    tmp.replace(raw_path)
    return True
