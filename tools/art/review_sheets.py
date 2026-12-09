#!/usr/bin/env python3
"""Packs the sprite review renders (core_test with REVIEW_SHEETS=1 writes shots/rv/<dex>-<stage>.png)
into atlases for the review page: 20 creatures a picture, baby / little guy / adult across.

  python3 tools/art/review_sheets.py tools/emu/tama/shots OUTDIR
"""
import json
import os
import re
import sys

from PIL import Image

shots, out = sys.argv[1], sys.argv[2]
os.makedirs(out, exist_ok=True)
names = re.findall(r'"([^"]*)"', open(os.path.join(os.path.dirname(__file__), "../../firmware/tama/species.h")).read())
CROP = (60, 108, 184, 224)          # every creature fits in here (checked over all of them)
CW, CH = CROP[2] - CROP[0], CROP[3] - CROP[1]
PER = 20
dexes = list(range(1, len(names)))
for a in range(0, len(dexes), PER):
    group = dexes[a:a + PER]
    atlas = Image.new("RGB", (CW * 3, CH * len(group)), (152, 156, 152))
    for r, dex in enumerate(group):
        for st in range(3):
            f = os.path.join(shots, "rv", f"{dex}-{st}.png")
            if os.path.exists(f):
                atlas.paste(Image.open(f).convert("RGB").crop(CROP), (st * CW, r * CH))
    atlas.save(os.path.join(out, f"atlas{a // PER:02d}.png"), optimize=True)
json.dump({"cw": CW, "ch": CH, "per": PER, "names": names[1:]}, open(os.path.join(out, "species.json"), "w"))
print(len(dexes), "creatures,", (len(dexes) + PER - 1) // PER, "atlases")
