#!/usr/bin/env python3
"""Draws the Market's patterned wallpaper and flooring tiles (decision 128).

    python3 tools/art/room/make_patterns.py      -> tools/art/room/patterns/{wall,floor}_<key>.png

Each is a 32x32 tile that repeats without a seam, in the candy-bright look: bold colours, a
darker edge on every shape, a light pixel of shine. make_room.py builds them into room_data.h.
"""
import math
import os
import random

from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, 'patterns')
T = 32


def tile(bg):
    return Image.new('RGB', (T, T), bg)


def put(im, x, y, c):
    im.putpixel((x % T, y % T), c)


def disc(im, cx, cy, r, fill, edge=None, shine=None):
    for y in range(-r - 1, r + 2):
        for x in range(-r - 1, r + 2):
            d = math.hypot(x, y)
            if d <= r - 0.6:
                put(im, cx + x, cy + y, fill)
            elif edge and d <= r + 0.4:
                put(im, cx + x, cy + y, edge)
    if shine:
        put(im, cx - r // 2, cy - r // 2, shine)


def star(im, cx, cy, r, fill, edge):
    pts = []
    for k in range(10):
        a = -math.pi / 2 + k * math.pi / 5
        rr = r if k % 2 == 0 else r * 0.45
        pts.append((cx + rr * math.cos(a), cy + rr * math.sin(a)))
    for y in range(-r - 1, r + 2):
        for x in range(-r - 1, r + 2):
            if inside(pts, cx + x + 0.5, cy + y + 0.5):
                put(im, cx + x, cy + y, fill)
    # an edge: star pixels with a background neighbour
    src = im.copy()
    for y in range(-r - 2, r + 3):
        for x in range(-r - 2, r + 3):
            px, py = (cx + x) % T, (cy + y) % T
            if not inside(pts, cx + x + 0.5, cy + y + 0.5):
                continue
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                if not inside(pts, cx + x + dx + 0.5, cy + y + dy + 0.5):
                    put(im, cx + x, cy + y, edge)
                    break


def inside(pts, x, y):
    n, c = len(pts), False
    for i in range(n):
        x1, y1 = pts[i]
        x2, y2 = pts[(i + 1) % n]
        if (y1 > y) != (y2 > y) and x < (x2 - x1) * (y - y1) / (y2 - y1) + x1:
            c = not c
    return c


WALLS = {}
FLOORS = {}


def wall(key, name):
    def deco(f):
        WALLS[key] = (name, f)
        return f
    return deco


def floor(key, name):
    def deco(f):
        FLOORS[key] = (name, f)
        return f
    return deco


@wall('stripe', 'Candy Stripe')
def _():
    im = tile((255, 214, 228))
    for x in range(T):
        if x % 16 < 8:
            for y in range(T):
                put(im, x, y, (246, 120, 168) if x % 16 not in (0, 7) else (226, 92, 146))
        elif x % 16 == 11:
            for y in range(T):
                put(im, x, y, (255, 255, 255))
    return im


@wall('dots', 'Polka Dot')
def _():
    im = tile((150, 226, 200))
    for cx, cy in ((8, 8), (24, 24)):
        disc(im, cx, cy, 4, (255, 255, 255), (96, 186, 160))
    return im


@wall('starry', 'Starry Night')
def _():
    im = tile((40, 44, 104))
    star(im, 9, 10, 6, (255, 220, 90), (214, 150, 40))
    star(im, 25, 25, 4, (255, 236, 150), (214, 150, 40))
    for x, y in ((24, 6), (4, 26), (16, 20), (29, 14)):
        put(im, x, y, (200, 210, 255))
    return im


@wall('floral', 'Floral')
def _():
    im = tile((255, 244, 222))
    for cx, cy, petal in ((8, 9, (250, 140, 170)), (24, 25, (250, 190, 90))):
        for dx, dy in ((0, -3), (3, 0), (0, 3), (-3, 0)):
            disc(im, cx + dx, cy + dy, 2, petal, (210, 100, 130) if petal[1] < 160 else (215, 140, 50))
        disc(im, cx, cy, 1, (255, 230, 90), None)
    for cx, cy in ((24, 8), (8, 24)):   # little leaves between
        put(im, cx, cy, (110, 190, 110)); put(im, cx + 1, cy - 1, (110, 190, 110)); put(im, cx - 1, cy + 1, (80, 150, 90))
    return im


@wall('brick', 'Brick')
def _():
    im = tile((228, 222, 210))   # mortar
    for row in range(4):
        y0 = row * 8
        off = 0 if row % 2 == 0 else 8
        for b in range(2):
            x0 = off + b * 16
            for y in range(y0 + 1, y0 + 8):
                for x in range(x0 + 1, x0 + 16):
                    c = (196, 92, 76)
                    if y == y0 + 1: c = (220, 120, 100)
                    elif y == y0 + 7: c = (160, 70, 60)
                    put(im, x, y, c)
    return im


@wall('gingham', 'Gingham')
def _():
    im = tile((255, 255, 255))
    for y in range(T):
        for x in range(T):
            a, b = x % 8 < 4, y % 8 < 4
            if a and b: c = (176, 150, 230)
            elif a or b: c = (216, 200, 246)
            else: c = (255, 255, 255)
            put(im, x, y, c)
    return im


@floor('checker', 'Checker Tile')
def _():
    im = tile((255, 255, 255))
    for y in range(T):
        for x in range(T):
            pink = (x // 16 + y // 16) % 2
            c = (250, 150, 186) if pink else (255, 246, 250)
            if x % 16 == 15 or y % 16 == 15: c = (214, 110, 150) if pink else (220, 206, 214)
            put(im, x, y, c)
    return im


@floor('carpet', 'Carpet')
def _():
    rnd = random.Random(7)
    im = tile((70, 170, 180))
    for _ in range(90):
        put(im, rnd.randrange(T), rnd.randrange(T), rnd.choice([(90, 196, 204), (52, 140, 152)]))
    return im


@floor('grass', 'Grass')
def _():
    rnd = random.Random(3)
    im = tile((110, 196, 90))
    for _ in range(40):
        x, y = rnd.randrange(T), rnd.randrange(T)
        put(im, x, y, (150, 222, 110)); put(im, x, y + 1, (80, 160, 70))
    for x, y in ((6, 6), (22, 18)):   # a daisy or two
        put(im, x, y, (255, 230, 90))
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            put(im, x + dx, y + dy, (255, 255, 255))
    return im


@floor('stone', 'Stone')
def _():
    im = tile((120, 120, 132))   # the grout
    stones = [(1, 1, 14, 10), (16, 1, 31, 14), (1, 12, 12, 31), (14, 16, 31, 31), (14, 12, 14, 14)]
    shades = [(196, 196, 206), (176, 180, 196), (204, 198, 192), (186, 186, 200)]
    for i, (x0, y0, x1, y1) in enumerate(stones[:4]):
        for y in range(y0, y1):
            for x in range(x0, x1):
                c = shades[i]
                if y == y0 or x == x0: c = tuple(min(255, v + 24) for v in c)
                put(im, x, y, c)
    return im


@floor('cloud', 'Cloud')
def _():
    im = tile((160, 214, 255))
    for cx, cy in ((9, 10), (25, 26)):
        for dx, r in ((-4, 3), (0, 4), (4, 3)):
            disc(im, cx + dx, cy, r, (255, 255, 255), None)
        for x in range(cx - 7, cx + 8):
            put(im, x, cy + 4, (214, 232, 255))
    return im


@wall('hearts', 'Little Hearts')
def _():
    im = tile((255, 232, 238))
    for cx, cy in ((8, 9), (24, 25)):
        for dx, dy in ((-2, 0), (2, 0)):
            disc(im, cx + dx, cy + dy, 2, (240, 84, 128), None)
        for k in range(5):   # the point
            for x in range(-4 + k, 5 - k):
                put(im, cx + x, cy + 1 + k, (240, 84, 128))
        put(im, cx - 2, cy - 1, (255, 200, 214))
    return im


@wall('plaid', 'Plaid')
def _():
    im = tile((196, 222, 255))
    for y in range(T):
        for x in range(T):
            a, b = x % 16 in (2, 3, 4, 5), y % 16 in (2, 3, 4, 5)
            if a and b: c = (90, 120, 200)
            elif a or b: c = (140, 170, 236)
            elif x % 16 == 11 or y % 16 == 11: c = (255, 255, 255)
            else: continue
            put(im, x, y, c)
    return im


@wall('scallop', 'Scallop')
def _():
    im = tile((255, 226, 170))
    for row in range(4):
        y0 = row * 8
        off = 0 if row % 2 == 0 else 8
        for b in range(2):
            cx = off + b * 16 + 8
            for y in range(8):
                for x in range(-8, 8):
                    if (x / 8) ** 2 + ((y - 8) / 8) ** 2 <= 1 and (x / 8) ** 2 + ((y - 8) / 8) ** 2 > 0.72:
                        put(im, cx + x, y0 + y, (240, 160, 80))
    return im


@floor('herringbone', 'Herringbone')
def _():
    im = tile((200, 140, 90))
    shades = [(214, 156, 102), (186, 126, 80), (226, 170, 116)]
    for y in range(T):
        for x in range(T):
            k = (x // 4 + y // 4) % 2
            d = (x + y) % 16 if k else (x - y) % 16
            c = shades[(d // 8 + k) % 3]
            if d % 8 == 7: c = (150, 96, 60)
            put(im, x, y, c)
    return im


@floor('terrazzo', 'Terrazzo')
def _():
    rnd = random.Random(11)
    im = tile((240, 236, 230))
    for _ in range(26):
        x, y = rnd.randrange(T), rnd.randrange(T)
        c = rnd.choice([(250, 150, 160), (120, 200, 190), (255, 204, 90), (150, 160, 220)])
        for dx, dy in ((0, 0), (1, 0), (0, 1)) if rnd.random() < .6 else ((0, 0), (1, 0), (0, 1), (1, 1)):
            put(im, x + dx, y + dy, c)
    return im


@wall('waves', 'Ocean Waves')
def _():
    im = tile((150, 214, 240))
    for band, (c, e) in enumerate((((70, 150, 220), (40, 110, 190)), ((255, 255, 255), (200, 230, 245)))):
        for x in range(T):
            y0 = 8 + band * 16 + round(3 * math.sin(x / T * 2 * math.pi * 2))
            for y in range(y0, y0 + 4):
                put(im, x, y, c)
            put(im, x, y0 - 1, e)
    for x, y in ((6, 3), (22, 18)):
        put(im, x, y, (255, 255, 255))
    return im


@wall('clouds', 'Sky Clouds')
def _():
    im = tile((170, 214, 255))
    for cx, cy in ((9, 9), (25, 25)):
        for dx, r in ((-3, 3), (0, 4), (4, 3)):
            disc(im, cx + dx, cy, r, (255, 255, 255), (190, 214, 240))
        for dx in range(-5, 7):
            put(im, cx + dx, cy + 3, (220, 234, 250))
    return im


@wall('argyle', 'Argyle')
def _():
    im = tile((180, 150, 230))
    for y in range(T):
        for x in range(T):
            d = abs((x % 16) - 8) + abs((y % 16) - 8)
            if d < 8:
                put(im, x, y, (240, 150, 200) if ((x // 16) + (y // 16)) % 2 else (130, 110, 200))
            if (x - y) % 16 == 0 or (x + y) % 16 == 0:
                put(im, x, y, (255, 255, 255))
    return im


@floor('planks', 'Wood Planks')
def _():
    im = tile((222, 160, 100))
    rnd = random.Random(5)
    for row in range(4):
        y0 = row * 8
        c = rnd.choice([(222, 160, 100), (232, 176, 116), (208, 146, 88)])
        for y in range(y0, y0 + 7):
            for x in range(T):
                put(im, x, y, c)
        for x in range(T):
            put(im, x, y0 + 7, (150, 96, 56))
        seam = (row * 13) % T
        for y in range(y0, y0 + 7):
            put(im, seam, y, (150, 96, 56))
        put(im, (seam + 6) % T, y0 + 3, (190, 126, 74))
    return im


@floor('hex', 'Honey Tile')
def _():
    im = tile((255, 210, 110))
    for y in range(T):
        for x in range(T):
            # a hexagon grid: 16 wide, offset every other row of 8
            row = y // 8
            xx = (x + (8 if row % 2 else 0)) % 16
            yy = y % 8
            if yy == 0 or (xx in (0, 15) and yy > 0) or (yy in (1, 7) and xx in (1, 14)):
                put(im, x, y, (220, 150, 50))
            elif yy == 2 and 3 <= xx <= 5:
                put(im, x, y, (255, 240, 180))
    return im


def main():
    os.makedirs(OUT, exist_ok=True)
    for key, (name, f) in WALLS.items():
        f().save(os.path.join(OUT, f'wall_{key}.png'))
    for key, (name, f) in FLOORS.items():
        f().save(os.path.join(OUT, f'floor_{key}.png'))
    print(len(WALLS), 'wallpapers,', len(FLOORS), 'floors in', OUT)
    write_header()


def rgb565(c):
    r, g, b = c[:3]
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def write_header():
    """firmware/tama/room_patterns.h: every tile as RGB565, walls then floors, in the order above
    (the Market's item styles count on it: wallpaper style = ROOM_WALLPAPERS + its place here)."""
    out = ['// Generated by tools/art/room/make_patterns.py. Do not edit.', '#pragma once', '#include <stdint.h>', '',
           f'#define PATTERN_T {T}', f'#define PATTERN_WALLS {len(WALLS)}', f'#define PATTERN_FLOORS {len(FLOORS)}', '']
    for label, table in (('PATTERN_WALL', WALLS), ('PATTERN_FLOOR', FLOORS)):
        out.append(f'static const uint16_t {label}[{len(table)}][{T * T}] = {{')
        for key, (name, f) in table.items():
            im = f().convert('RGB')
            vals = [rgb565(im.getpixel((x, y))) for y in range(T) for x in range(T)]
            out.append(f'  {{  // {name}')
            for k in range(0, len(vals), 16):
                out.append('    ' + ','.join(f'0x{v:04X}' for v in vals[k:k + 16]) + ',')
            out.append('  },')
        out.append('};')
        out.append(f'static const char *const {label}_NAMES[] = {{' + ', '.join(f'"{n}"' for n, _ in table.values()) + '};')
        out.append('')
    path = os.path.join(HERE, '..', '..', '..', 'firmware', 'tama', 'room_patterns.h')
    open(path, 'w', newline='\n').write('\n'.join(out) + '\n')
    print('wrote', os.path.normpath(path))


if __name__ == '__main__':
    main()
