#!/usr/bin/env python3
"""Makes tests/sd/books/lib/a0b1c2d3e4f5.tbk: a small made-up book in Tama Helper's TBK v2 format
(docs/ereader.md §4) for the emulator's tests, using every feature: chapters, italic, bold, headings,
a scene break, a block quote, two pictures (one wide, with a sideways copy), a cover, and
characters outside ASCII. Run it from MSYS2's UCRT64 python (needs Pillow).
"""
import io, json, os, struct, zlib
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, 'sd', 'books', 'lib', 'a0b1c2d3e4f5.tbk')
I, B, H, BRK, Q, PIC = '\x01', '\x02', '\x03', '\x04', '\x05', '\x07'

WORDS = ('the kettle sang while the cat slept on the warm stones and the rain kept time on the roof '
         'as Mr. Pell wrote letters nobody would read until spring came back to the valley again').split()


def para(n, seed):
    """n words of made-up prose, with sentences."""
    out, k = [], seed
    for i in range(n):
        w = WORDS[(k * 7 + i * 3) % len(WORDS)]
        if not out or out[-1].endswith('.'): w = w.capitalize()
        out.append(w + ('.' if (i + seed) % 11 == 10 else ''))
    s = ' '.join(out)
    return s if s.endswith('.') else s + '.'


def picture(w, h, label, color):
    im = Image.new('RGB', (w, h), color)
    d = ImageDraw.Draw(im)
    for i in range(0, w, 20): d.line([(i, 0), (i, h)], fill=(255, 255, 255), width=1)
    d.rectangle([4, 4, w - 5, h - 5], outline=(0, 0, 0), width=3)
    d.text((12, 12), label, fill=(0, 0, 0))
    b = io.BytesIO(); im.save(b, 'JPEG', quality=80, progressive=False)
    return b.getvalue()


chapters_src = [
    ('Chapter One', [
        H + 'Chapter One',
        para(60, 1),
        'It was ' + I + 'not' + I + ' a quiet day, said Ms. Ada \u201cAddie\u201d Mor\u00e9 \u2014 caf\u00e9 owner, na\u00efve about cats\u2026',
        para(80, 2),
        BRK,
        Q + 'A block quote, set in on both sides: ' + para(30, 3),
        para(90, 4) + ' ' + B + 'Bold words' + B + ' end it.',
    ]),
    ('Chapter Two', [
        H + 'Chapter Two',
        para(40, 5),
        PIC + '0',
        para(120, 6),
        PIC + '1',
        PIC + '0',
        para(150, 7),
        'Pneumonoultramicroscopicsilicovolcanoconiosisisalongwordthatwontfitononelineatall ends the chapter.',
    ]),
    ('Chapter Three', [
        H + 'Chapter Three',
    ] + [para(70 + i * 9, 8 + i) for i in range(14)] + ['The End.']),
]

text = b''
chapters = []
for title, paras in chapters_src:
    start = len(text)
    for p in paras: text += (p + '\n').encode('utf-8')
    chapters.append({'title': title, 'start': start, 'len': len(text) - start})

cover = Image.new('RGB', (120, 180), (200, 80, 60))
ImageDraw.Draw(cover).text((10, 80), 'TEST BOOK', fill=(255, 255, 255))
cover565 = b''.join(struct.pack('<H', ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)) for r, g, b in zip(*[iter(cover.tobytes())] * 3))

tall = picture(200, 300, 'tall picture', (120, 180, 220))
wide = picture(240, 135, 'wide picture', (220, 200, 120))
wide_side = picture(240, 320, 'wide, sideways', (220, 200, 120))
pics = [(tall, 200, 300, None), (wide, 240, 135, (wide_side, 240, 320))]

meta = {'id': 'a0b1c2d3e4f5', 'title': 'The Test Book', 'subtitle': '', 'full_title': 'The Test Book',
        'author': 'Tama Tests', 'authors': ['Tama Tests'], 'images': 2, 'pictures': 2, 'picture_book': False,
        'series': '', 'series_index': '', 'language': 'en', 'isbn': '',
        'words': len(text.decode('utf-8').split()), 'text_len': len(text),
        'text_crc32': '%08x' % zlib.crc32(text), 'chapters': chapters, 'replaced_chars': 0}
mb = json.dumps(meta, separators=(',', ':')).encode()

body = bytearray()
meta_off = 64; body += mb
text_off = 64 + len(body); body += text
cover_off = 64 + len(body); body += cover565
pic_table_off = 64 + len(body); body += bytes(24 * len(pics))
entries = []
for jpg, w, h, side in pics:
    off = 64 + len(body); body += jpg
    so = sl = sw = sh = 0
    if side:
        so = 64 + len(body); body += side[0]; sl, sw, sh = len(side[0]), side[1], side[2]
    entries.append(struct.pack('<IIHHIIHH', off, len(jpg), w, h, so, sl, sw, sh))
body[pic_table_off - 64:pic_table_off - 64 + 24 * len(pics)] = b''.join(entries)
crc = zlib.crc32(bytes(body))
head = struct.pack('<4sHHIIIIIHHIIH22s', b'TBK2', 2, 3, meta_off, len(mb), text_off, len(text),
                   cover_off, 120, 180, crc, pic_table_off, len(pics), bytes(22))
assert len(head) == 64
os.makedirs(os.path.dirname(OUT), exist_ok=True)
open(OUT, 'wb').write(head + bytes(body))
print(f'{OUT}: {64 + len(body)} bytes, {len(text)} bytes of text, {len(chapters)} chapters, crc {crc:08x}')
