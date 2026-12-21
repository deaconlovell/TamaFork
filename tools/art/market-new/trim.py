"""Hand edits to the redone wearables (Ber's notes, decision 128): cut away what would sit behind the
pet's head or neck, and give the side-view glasses their far lens. Reads raw_v2/, writes raw_v3/.

    python3 -I trim.py
"""
import os
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
SRC, OUT = os.path.join(HERE, 'raw_v2'), os.path.join(HERE, 'raw_v3')
K = (0, 0, 0, 255)
CLEAR = (0, 0, 0, 0)


def inside(pts, x, y):
    c = False
    for i in range(len(pts)):
        (x1, y1), (x2, y2) = pts[i], pts[(i + 1) % len(pts)]
        if (y1 > y) != (y2 > y) and x < (x2 - x1) * (y - y1) / (y2 - y1) + x1:
            c = not c
    return c


def cut(im, *polys):
    """Clears every pixel inside any polygon, then outlines the new edge in black."""
    w, h = im.size
    gone = set()
    for y in range(h):
        for x in range(w):
            if im.getpixel((x, y))[3] and any(inside(p, x + .5, y + .5) for p in polys):
                im.putpixel((x, y), CLEAR)
                gone.add((x, y))
    edge = []
    for y in range(h):
        for x in range(w):
            p = im.getpixel((x, y))
            if p[3] and p[:3] != (0, 0, 0) and any((x + dx, y + dy) in gone for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))):
                edge.append((x, y))
    for x, y in edge:
        im.putpixel((x, y), K)
    # crumbs: any piece of fewer than 6 pixels left over by the cut goes
    seen = set()
    for y in range(h):
        for x in range(w):
            if (x, y) in seen or not im.getpixel((x, y))[3]: continue
            part, todo = [], [(x, y)]
            seen.add((x, y))
            while todo:
                a, b = todo.pop(); part.append((a, b))
                for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    q = (a + dx, b + dy)
                    if 0 <= q[0] < w and 0 <= q[1] < h and q not in seen and im.getpixel(q)[3]:
                        seen.add(q); todo.append(q)
            if len(part) < 6:
                for q in part: im.putpixel(q, CLEAR)
    # a lone outline pixel with nothing coloured next to it is a crumb: clear it
    for y in range(h):
        for x in range(w):
            p = im.getpixel((x, y))
            if p[3] and p[:3] == (0, 0, 0):
                n = [im.getpixel((x + dx, y + dy)) for dx in (-1, 0, 1) for dy in (-1, 0, 1)
                     if (dx or dy) and 0 <= x + dx < w and 0 <= y + dy < h]
                if not any(q[3] and q[:3] != (0, 0, 0) for q in n):
                    im.putpixel((x, y), CLEAR)
    return im


def rect(x0, y0, x1, y1):   # inclusive pixel box as a polygon
    return [(x0, y0), (x1 + 1, y0), (x1 + 1, y1 + 1), (x0, y1 + 1)]


def far_lens(im, box, shift, shade=0.8):
    """The far eye's lens: the near lens (box, inclusive) squeezed to half its width and a little
    shorter, a touch darker, peeking out past the near lens's right side, behind it."""
    x0, y0, x1, y1 = box
    lens = im.crop((x0, y0, x1 + 1, y1 + 1))
    w, h = lens.size
    small = lens.resize((max(4, w // 2), max(4, h * 7 // 8)), Image.Resampling.NEAREST)
    px = small.load()
    for y in range(small.height):
        for x in range(small.width):
            r, g, b, a = px[x, y]
            if a: px[x, y] = (int(r * shade), int(g * shade), int(b * shade), a)
    W = max(im.width, x1 + 1 + shift + 1)
    out = Image.new('RGBA', (W, im.height))
    out.alpha_composite(small, (x1 + 1 + shift - small.width, y0 + (h - small.height) // 2))
    out.alpha_composite(im, (0, 0))
    return out


def load(k):
    return Image.open(os.path.join(SRC, k + '.png')).convert('RGBA')


def main():
    os.makedirs(OUT, exist_ok=True)
    jobs = {
        # bands: only the arc over the head; the sides go down behind the face
        'bunny_ears': lambda im: cut(im, rect(0, 20, 31, 31)),
        'devil_horns': lambda im: cut(im, rect(0, 22, 31, 31)),
        # the frog hat's inside back, at the lower left
        'frog_hat': lambda im: cut(im, [(0, 17), (10, 19), (23, 21), (31, 21), (31, 31), (0, 31)]),
        # the pirate hat's stray eye and shadow under the brim
        'pirate_hat': lambda im: cut(im, rect(8, 18, 22, 31), rect(0, 22, 31, 31)),
        # the sleep mask's ribbon goes round the back of the head
        'sleep_mask': lambda im: cut(im, rect(0, 0, 4, 31)),
        # necklaces: the strand behind the neck is hidden
        'pearls': lambda im: cut(im, rect(15, 0, 31, 18)),
        'lei': lambda im: cut(im, rect(14, 0, 31, 17)),
        'spike_collar': lambda im: cut(im, rect(6, 0, 21, 9)),
        'necktie': lambda im: cut(im, rect(0, 7, 9, 31)),
        'bandana': lambda im: cut(im, rect(9, 0, 26, 8)),
        # glasses: a far lens behind the near one, like the shop's sunglasses
        'star_glasses': lambda im: far_lens(im, (16, 9, 29, 23), 4),
        'round_specs': lambda im: far_lens(im, (17, 8, 30, 23), 4),
        'monocle': lambda im: far_lens(im, (14, 4, 30, 26), 4),
        'pixel_shades': lambda im: far_lens(im, (13, 5, 30, 27), 4),
    }
    for k, f in jobs.items():
        f(load(k)).save(os.path.join(OUT, k + '.png'))
    print(len(jobs), 'edited into', OUT)


if __name__ == '__main__':
    main()
