#!/usr/bin/env python3
"""Packs Twemoji's PNGs into /fonts/emoji.bin for the Tama (decision 126).

    python3 tools/fonts/make_emoji.py TWEMOJI/assets/72x72 OUT/emoji.bin [--preview PNG]

Twemoji (https://github.com/jdecked/twemoji) graphics are CC-BY 4.0, credited in CREDITS.md.

Each emoji is shrunk to 12 px (small text) and 16 px (big text), as RGB565 plus 4-bit alpha.
The file (little-endian):
    0   "TEM1"
    4   u16 count, u8 sizes[2] = 12, 16
    8   u32 keysOffset, u32 keysLen, u32 glyphsOffset, u32 glyphBytes
    24  u32 keyOff[count]          offsets into the keys blob, sorted by key (bytes, like strcmp)
    ..  keys blob                  each key: the emoji's UTF-8 with U+FE0F left out, then a 0
    ..  glyphs[count]              per size: s*s u16 colours, then s*s/2 bytes of alpha (high nibble first)
"""
import argparse
import os
import struct
import sys

from PIL import Image

SIZES = (12, 16)


def key_of(name):
    cps = [int(h, 16) for h in name.split('-')]
    return ''.join(chr(c) for c in cps if c != 0xFE0F).encode('utf-8')


def shrink(img, s):
    # premultiplied, so the see-through edges don't bring in dark fringes
    small = img.convert('RGBa').resize((s, s), Image.Resampling.BOX if 72 % s == 0 else Image.Resampling.LANCZOS)
    return small.convert('RGBA')


def glyph_bytes(img):
    out = bytearray()
    for s in SIZES:
        raw = shrink(img, s).tobytes()
        px = [tuple(raw[i:i + 4]) for i in range(0, len(raw), 4)]
        cols = bytearray()
        alpha = bytearray()
        nib = []
        for r, g, b, a in px:
            c = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)
            cols += struct.pack('<H', c)
            nib.append((a * 15 + 127) // 255)
        for i in range(0, len(nib), 2):
            alpha.append((nib[i] << 4) | nib[i + 1])
        out += cols + alpha
    return bytes(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('src', help="Twemoji's assets/72x72 folder")
    ap.add_argument('out')
    ap.add_argument('--preview', help='a PNG of every emoji at both sizes, to look over')
    a = ap.parse_args()

    entries = {}
    for f in sorted(os.listdir(a.src)):
        if not f.endswith('.png'):
            continue
        k = key_of(f[:-4])
        if k and k not in entries:
            entries[k] = os.path.join(a.src, f)
    keys = sorted(entries)
    print(f'{len(keys)} emoji', file=sys.stderr)

    blob = bytearray()
    offs = []
    for k in keys:
        offs.append(len(blob))
        blob += k + b'\0'
    per = sum(s * s * 2 + s * s // 2 for s in SIZES)
    head = 24
    keys_off = head + 4 * len(keys)
    glyphs_off = keys_off + len(blob)
    glyphs_off += (-glyphs_off) % 4

    imgs = []
    with open(a.out, 'wb') as o:
        o.write(b'TEM1' + struct.pack('<HBB', len(keys), *SIZES))
        o.write(struct.pack('<IIII', keys_off, len(blob), glyphs_off, per))
        o.write(b''.join(struct.pack('<I', x) for x in offs))
        o.write(blob)
        o.write(b'\0' * (glyphs_off - keys_off - len(blob)))
        for k in keys:
            img = Image.open(entries[k]).convert('RGBA')
            g = glyph_bytes(img)
            assert len(g) == per
            o.write(g)
            if a.preview:
                imgs.append(img)
    print(f'{os.path.getsize(a.out)} bytes', file=sys.stderr)

    if a.preview:   # each emoji at 12 and 16 px, drawn at 2x so the pixels show, on a dark background
        cols = 24
        cell = (SIZES[0] + SIZES[1] + 6) * 2
        rows = (len(imgs) + cols - 1) // cols
        sheet = Image.new('RGB', (cols * cell, rows * 36), (24, 20, 30))
        for i, img in enumerate(imgs):
            x, y = (i % cols) * cell, (i // cols) * 36
            for s in SIZES:
                im = shrink(img, s)
                im = im.resize((s * 2, s * 2), Image.Resampling.NEAREST)
                sheet.paste(im, (x + 2, y + 2), im)
                x += s * 2 + 4
        sheet.save(a.preview)


if __name__ == '__main__':
    main()
