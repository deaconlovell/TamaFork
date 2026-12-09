#!/usr/bin/env python3
"""Lays out the accessory test shots (core_test with WEAR_SHEETS=1 writes shots/ws/<item>-<dex>-<stage>.png)
as one sheet per accessory: ten creatures across, baby / little guy / adult down.

  python3 tools/art/wear_sheets.py tools/emu/tama/shots OUTDIR
"""
import os
import re
import sys

from PIL import Image, ImageDraw

shots, out = sys.argv[1], sys.argv[2]
os.makedirs(out, exist_ok=True)
names = re.findall(r'"([^"]*)"', open(os.path.join(os.path.dirname(__file__), "../../firmware/tama/species.h")).read())
ITEMS = {1: "party-hat", 3: "top-hat", 4: "flower-crown", 5: "crown", 2: "sunglasses", 47: "heart-glasses",
         6: "scarf", 8: "bow-tie", 7: "gold-chain"}
DEX = [1, 5, 9, 33, 69, 81, 193, 205, 301, 377]
STAGES = ["Baby", "Little guy", "Adult"]
CW, CH, TOP, LEFT = 150, 170, 20, 70
for item, label in ITEMS.items():
    sheet = Image.new("RGB", (LEFT + CW * len(DEX), TOP + CH * 3), (40, 40, 56))
    d = ImageDraw.Draw(sheet)
    for i, dex in enumerate(DEX):
        d.text((LEFT + i * CW + 6, 4), names[dex], fill=(255, 255, 255))
        for st in range(3):
            f = os.path.join(shots, "ws", f"{item}-{dex}-{st}.png")
            if not os.path.exists(f):
                continue
            cell = Image.open(f).convert("RGB").crop((45, 55, 45 + CW - 2, 55 + CH - 2))
            sheet.paste(cell, (LEFT + i * CW, TOP + st * CH))
    for st in range(3):
        d.text((6, TOP + st * CH + CH // 2), STAGES[st], fill=(255, 255, 255))
    sheet.save(os.path.join(out, f"wear-{label}.png"))
    print(label)
