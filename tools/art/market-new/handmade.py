"""Draws the accessories PixelLab kept giving a face: cat ears and eyepatch (side view, facing right),
and trims the face off the mushroom cap. Writes raw_v2/<key>.png."""
import os
from PIL import Image
here = os.path.dirname(os.path.abspath(__file__))
K = (0, 0, 0, 255)

def outline(im):
    src = im.copy(); w, h = im.size
    for y in range(h):
        for x in range(w):
            if src.getpixel((x, y))[3]: continue
            if any(0 <= x + dx < w and 0 <= y + dy < h and src.getpixel((x + dx, y + dy))[3] and src.getpixel((x + dx, y + dy)) != K
                   for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))):
                im.putpixel((x, y), K)
    return im

def inside(pts, x, y):
    c = False
    for i in range(len(pts)):
        (x1, y1), (x2, y2) = pts[i], pts[(i + 1) % len(pts)]
        if (y1 > y) != (y2 > y) and x < (x2 - x1) * (y - y1) / (y2 - y1) + x1: c = not c
    return c

# cat ears: two black triangles (the far one a little behind and darker) on a curved band
im = Image.new('RGBA', (28, 20))
def tri(pts, fill, inner=None):
    for y in range(20):
        for x in range(28):
            if inside(pts, x + .5, y + .5): im.putpixel((x, y), fill)
    if inner:
        for y in range(20):
            for x in range(28):
                if inside(inner, x + .5, y + .5): im.putpixel((x, y), (250, 140, 180, 255))
tri([(3, 16), (7, 3), (13, 15)], (60, 60, 74, 255))                             # far ear, behind
tri([(11, 17), (19, 1), (25, 16)], (40, 40, 52, 255), [(15, 15), (19, 6), (22, 15)])  # near ear, pink inside
for x in range(1, 27):                                                           # the band
    y = 17 + (abs(x - 13) // 7)
    im.putpixel((x, y), (40, 40, 52, 255)); im.putpixel((x, y - 1), (70, 70, 88, 255))
im.putpixel((18, 4), (255, 255, 255, 255)); im.putpixel((18, 5), (200, 200, 220, 255))   # shine
outline(im).save(os.path.join(here, 'raw_v2', 'cat_ears.png'))

# eyepatch: a black oval at the right, a string going back to the left
im = Image.new('RGBA', (28, 14))
for y in range(14):
    for x in range(28):
        if ((x - 20) / 6) ** 2 + ((y - 7) / 5) ** 2 <= 1: im.putpixel((x, y), (36, 36, 44, 255))
for x in range(1, 16):
    y = 4 + (15 - x) // 6
    im.putpixel((x, y), (36, 36, 44, 255))
im.putpixel((18, 4), (255, 255, 255, 255)); im.putpixel((19, 4), (190, 190, 205, 255)); im.putpixel((17, 5), (120, 120, 140, 255))
outline(im).save(os.path.join(here, 'raw_v2', 'eyepatch.png'))

# mushroom cap: keep the cap, lose the face under it
im = Image.open(os.path.join(here, 'raw_v2', 'mushroom_cap.png')).convert('RGBA')
w, h = im.size
cut = 19
cap = im.crop((0, 0, w, cut))
for x in range(w):   # close the bottom with the outline
    if cap.getpixel((x, cut - 1))[3]: cap.putpixel((x, cut - 1), K)
cap.save(os.path.join(here, 'raw_v2', 'mushroom_cap.png'))

# cowboy hat in true side profile, facing right (PixelLab kept turning it three-quarters)
P, PD, PL, BAND, GOLD, GOLDD = (240, 80, 150, 255), (186, 40, 108, 255), (255, 156, 200, 255), (110, 30, 80, 255), (252, 204, 64, 255), (206, 132, 30, 255)
im = Image.new('RGBA', (32, 24))
def fill(pts, c):
    for y in range(24):
        for x in range(32):
            if inside(pts, x + .5, y + .5): im.putpixel((x, y), c)
fill([(9, 7), (13, 5), (16, 7), (19, 5), (23, 6), (24, 18), (8, 18)], P)       # the crown, dented on top
fill([(9, 7), (13, 5), (14, 6), (11, 8), (10, 18), (8, 18)], PL)                # its lit back edge
fill([(21, 6), (23, 6), (24, 18), (22, 18)], PD)                                 # its shaded front
fill([(8, 15), (24, 15), (24, 18), (8, 18)], BAND)                               # the band
fill([(1, 15), (4, 18), (10, 19), (22, 19), (28, 18), (31, 14), (31, 17), (28, 21), (22, 22), (10, 22), (3, 21), (1, 18)], P)   # the brim, both ends turned up
fill([(3, 21), (10, 22), (22, 22), (28, 21), (28, 22), (22, 23), (10, 23), (3, 22)], PD)
for x, y in ((19, 15), (20, 14), (20, 15), (21, 15), (19, 16), (20, 16), (21, 16), (19, 17), (21, 17)):   # the star
    im.putpixel((x, y), GOLD)
im.putpixel((20, 17), GOLDD)
for x, y in ((11, 9), (11, 10), (12, 8), (4, 19), (5, 20)):   # shine
    im.putpixel((x, y), (255, 255, 255, 255))
outline(im).save(os.path.join(here, 'raw_v3', 'cowboy_hat.png'))
