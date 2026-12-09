#!/usr/bin/env python3
"""Turns the frames the headless test records (shots/film-<name>/NNN.png) into GIFs
(shots/<name>.gif), so animations can be watched without the board or a window.

  bash tools/emu/tama/build.sh test tools/emu/tama/shots films
  python3 tools/emu/tama/make_gifs.py tools/emu/tama/shots

Needs Pillow (MSYS2: pacman -S mingw-w64-ucrt-x86_64-python-pillow).
"""
import glob
import os
import sys

from PIL import Image

shots = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), "shots")
for d in sorted(glob.glob(os.path.join(shots, "film-*"))):
    files = sorted(glob.glob(os.path.join(d, "*.png")))
    if not files:
        continue
    frames = [Image.open(f).convert("RGB") for f in files]
    step = 50 if "zoom" in d or "attic" in d or "film-tr-" in d else 100 if "home" in d else 80  # the ms between frames, as the test recorded them
    out = os.path.join(shots, os.path.basename(d)[5:] + ".gif")
    frames[0].save(out, save_all=True, append_images=frames[1:], duration=step, loop=0, optimize=True)
    print(f"{out}: {len(frames)} frames, {os.path.getsize(out) // 1024} KB")
