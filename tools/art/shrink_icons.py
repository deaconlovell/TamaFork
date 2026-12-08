"""Shrinks the 32 px habit icons to 16 px, keeping the black outline.

Each 2x2 block becomes one pixel: transparent if most of it is, otherwise its most
common colour, with dark outline pixels winning on the silhouette's edge so the
outline stays unbroken. Then a 1-pixel dark outline is closed around the shape.
    python3 tools/art/shrink_icons.py   (writes tools/art/icons/16/*.png)
Icons in tools/art/icons/16ai/ (redrawn small by PixelLab) are used as they are.
"""
import os
from collections import Counter
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
HABITS = ['water', 'food', 'coffee', 'teeth', 'shower', 'tidy', 'focus', 'entertain', 'steps']


def dark(c):
    return c[3] >= 128 and sum(c[:3]) < 150


def shrink(im):
    src = im.convert('RGBA').load()
    out = Image.new('RGBA', (16, 16), (0, 0, 0, 0))
    o = out.load()
    for y in range(16):
        for x in range(16):
            px = [src[2 * x + dx, 2 * y + dy] for dy in (0, 1) for dx in (0, 1)]
            solid = [p for p in px if p[3] >= 128]
            if len(solid) < 2:
                continue
            darks = [p for p in solid if dark(p)]
            if darks and len(solid) < 4:   # on the edge: keep the outline
                o[x, y] = darks[0]
            else:
                o[x, y] = Counter(solid).most_common(1)[0][0]
    # close the outline: a coloured pixel touching the outside becomes outline colour
    ink = (20, 12, 28, 255)
    edge = []
    for y in range(16):
        for x in range(16):
            if o[x, y][3] < 128 or dark(o[x, y]):
                continue
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                nx, ny = x + dx, y + dy
                if not (0 <= nx < 16 and 0 <= ny < 16) or o[nx, ny][3] < 128:
                    edge.append((x, y))
                    break
    for x, y in edge:
        o[x, y] = ink
    return out


for h in HABITS:
    # a hand-picked redraw (PixelLab edit_image_pixen at 16 px) wins where there is one
    ai = os.path.join(HERE, 'icons', '16ai', h + '.png')
    im = Image.open(ai).convert('RGBA') if os.path.exists(ai) else shrink(Image.open(os.path.join(HERE, 'icons', '32', h + '.png')))
    im.save(os.path.join(HERE, 'icons', '16', h + '.png'))
print('done')
