"""Applies Ber's pixel edits from the review page's "Copy my picks" text.

    python3 -I apply_edits.py picks.txt      (the pasted text, saved to a file)

Each line "EDIT key WxH vN mask" holds one 2-bit code per pixel, row by row, four to a byte
(lowest bits first), base64: 0 as drawn, 1 erased, 2 black. The picture is raw/<key>.png (or
raw_new/<key>.png for this round's new ones); the result goes to edited/<key>.png, and the original is
left alone, so an edit can be redone.
"""
import base64
import os
import sys

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))


def source(key):
    for d in ('raw', 'raw_new'):
        p = os.path.join(HERE, d, key + '.png')
        if os.path.exists(p):
            return p
    raise FileNotFoundError(key)


def apply(key, w, h, mask_b64, out_dir):
    im = Image.open(source(key)).convert('RGBA')
    if im.size != (w, h):
        raise ValueError(f'{key}: the edit is {w}x{h} but the picture is {im.size[0]}x{im.size[1]}')
    raw = base64.b64decode(mask_b64)
    px = im.load()
    n = 0
    for p in range(w * h):
        v = (raw[p >> 2] >> ((p & 3) * 2)) & 3
        if not v:
            continue
        x, y = p % w, p // w
        px[x, y] = (0, 0, 0, 0) if v == 1 else (0, 0, 0, 255)
        n += 1
    os.makedirs(out_dir, exist_ok=True)
    im.save(os.path.join(out_dir, key + '.png'))
    return n


def main(path):
    out = os.path.join(HERE, 'edited')
    for line in open(path, encoding='utf-8'):
        f = line.split()
        if len(f) == 5 and f[0] == 'EDIT':
            w, h = map(int, f[2].split('x'))
            n = apply(f[1], w, h, f[4], out)
            print(f'{f[1]}: {n} pixels changed')


if __name__ == '__main__':
    main(sys.argv[1])
