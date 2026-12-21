"""Round 4: draws the devil horns and cat-eye glasses by hand in side view, facing right
(PixelLab kept giving the horns a head and the glasses a front view). Writes raw_r4/<key>.png."""
import os
from PIL import Image
here = os.path.dirname(os.path.abspath(__file__))
K = (0, 0, 0, 255)

def inside(pts, x, y):
    c = False
    for i in range(len(pts)):
        (x1, y1), (x2, y2) = pts[i], pts[(i + 1) % len(pts)]
        if (y1 > y) != (y2 > y) and x < (x2 - x1) * (y - y1) / (y2 - y1) + x1: c = not c
    return c

def poly(im, pts, c):
    w, h = im.size
    for y in range(h):
        for x in range(w):
            if inside(pts, x + .5, y + .5): im.putpixel((x, y), c)

def outline(im):
    src = im.copy(); w, h = im.size
    for y in range(h):
        for x in range(w):
            if src.getpixel((x, y))[3]: continue
            if any(0 <= x + dx < w and 0 <= y + dy < h and src.getpixel((x + dx, y + dy))[3] and src.getpixel((x + dx, y + dy)) != K
                   for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))):
                im.putpixel((x, y), K)
    return im

# devil horns: a thin black band arcing over the head, two red horns curving back (the far one smaller, darker)
im = Image.new('RGBA', (26, 20))
RED, DARK, LIGHT, FAR = (235, 35, 45, 255), (170, 20, 32, 255), (255, 130, 130, 255), (150, 20, 34, 255)
poly(im, [(4, 15), (4, 10), (2, 5), (1, 2), (5, 5), (8, 9), (9, 15)], FAR)                 # far horn, smaller, behind
poly(im, [(12, 16), (12, 10), (10, 5), (9, 1), (14, 4), (17, 8), (19, 16)], RED)         # near horn, curling back to its tip
poly(im, [(16, 9), (17, 9), (19, 16), (17, 16)], DARK)                                    # its shaded back edge
for (x, y) in ((12, 5), (13, 6), (13, 7), (14, 8)): im.putpixel((x, y), LIGHT)            # shine
for x in range(1, 25):                                                                     # thin band, dipping at both ends
    d = abs(x - 12.5)
    y = 16 + int(d * d / 40)
    im.putpixel((x, y), (45, 45, 55, 255))
outline(im).save(os.path.join(here, 'raw_r4', 'devil_horns_hand.png'))

# cat-eye glasses: a pink arm going back, the near frame (pointy at the top back corner) at the right,
# a sliver of the far frame peeking out in front of it
im = Image.new('RGBA', (28, 16))
PINK, PDARK, LENS, SHINE = (245, 90, 170, 255), (190, 50, 130, 255), (70, 50, 90, 255), (190, 170, 230, 255)
poly(im, [(23, 4), (27, 4), (27, 11), (24, 11)], PDARK)                  # far frame, peeking out ahead
poly(im, [(24, 6), (26, 6), (26, 10), (24, 10)], LENS)
poly(im, [(13, 2), (17, 4), (24, 4), (24, 11), (21, 13), (16, 13), (14, 10)], PINK)   # near frame, cat-eye point at top left
poly(im, [(16, 6), (22, 6), (22, 10), (20, 11), (17, 11), (16, 9)], LENS)
im.putpixel((18, 7), SHINE); im.putpixel((19, 7), SHINE); im.putpixel((18, 8), SHINE)
for x in range(1, 15):                                                    # the arm, a hook down at the back
    im.putpixel((x, 6), PINK)
im.putpixel((1, 7), PINK); im.putpixel((1, 8), PINK)
outline(im).save(os.path.join(here, 'raw_r4', 'cat_eye_glasses_hand.png'))
print('drawn')
