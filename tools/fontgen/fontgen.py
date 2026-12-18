#!/usr/bin/env python3
"""Reader fonts for the Tama's e-reader (docs/ereader.md §5): TTF/OTF in, .tfn bitmap fonts out.

  fontgen.py --out DIR                          the two bundled faces (Literata, Atkinson Hyperlegible),
                                                every style, the preset sizes
  fontgen.py --out DIR --sizes 10-40            ...or any sizes (a list and/or ranges: 14,16,20-24)
  fontgen.py --out DIR --face atkinson          ...or one face
  fontgen.py --out DIR --custom NAME --regular A.ttf [--italic B.ttf] [--bold C.ttf] [--bolditalic D.ttf]
                                                a font of Ber's own, into DIR/custom/NAME/; a missing style
                                                is made from Regular (slanted and/or thickened)
  fontgen.py ... --preview sheet.png            also draw a sample sheet of what was made

Files are named <face>-<style>-<size>.tfn (style r, i, b, bi) and go on the card under /books/fonts/
(tools/sd/sd_upload.py --books DIR). Needs Pillow with FreeType (and libraqm for kerning).

.tfn version 1 (little-endian):
  0  "TFN1"   4  u8 version=1, u8 size (px per em), u8 style (0 r, 1 i, 2 b, 3 bi), u8 flags (1 = made from Regular)
  8  i16 ascent, i16 descent (both positive, px), u16 line height (px), u16 glyph count
  16 u16 kern count, u16 reserved, u32 glyphs offset, u32 kerns offset, u32 bitmaps offset (32 bytes in all)
  then glyphs, 12 bytes each, sorted by code point:
     u16 code point, u16 advance (1/16 px), u8 w, u8 h, i8 left (px from the pen), i8 top (px from the
     baseline, up is negative), u32 bitmap offset (from the bitmaps offset)
  kerns, 6 bytes each, sorted by (left, right): u16 left, u16 right, i16 adjust (1/16 px)
  bitmaps: 4 bits a pixel (0 = paper, 15 = ink), two pixels a byte, high nibble first, each row whole bytes.
"""
import argparse, os, struct, sys
from PIL import Image, ImageChops, ImageDraw, ImageFont, features

HERE = os.path.dirname(os.path.abspath(__file__))
PRESET_SIZES = [14, 16, 18, 21, 24]
STYLES = ['r', 'i', 'b', 'bi']

# The device's characters (docs/ereader.md §5): the server folds every book to these.
CHARSET = (list(range(0x20, 0x7F)) + list(range(0xA0, 0x180)) + list(range(0x2010, 0x2028))
           + list(range(0x2030, 0x203B)) + [0x20AC, 0x2122])
# Kerning is looked up for pairs of these (the common ones; others just don't kern).
KERNSET = [c for c in range(0x21, 0x7F)] + [0x2018, 0x2019, 0x201C, 0x201D, 0x2026, 0x2013, 0x2014]

# A character a font lacks is drawn as the first of these it has (else it's left out and shows as ?).
STANDIN = {0x2010: '-', 0x2011: '-', 0x2012: '\u2013-', 0x2015: '\u2014', 0x2016: '|', 0x2017: '_', 0x201B: '\u2018\'',
           0x201F: '\u201c"', 0x2023: '\u2022', 0x2024: '.', 0x2027: '\u00b7', 0x2032: '\'', 0x2033: '"',
           0x2034: '"', 0x2035: '`', 0x2036: '"', 0x2037: '"', 0x2038: '^', 0x2031: '\u2030', 0x017F: 's',
           0x0138: 'k', 0x0149: 'n', 0x0140: '\u00b7', 0x2025: ':', 0x2039: '<', 0x203A: '>', 0x2026: '.',
           0x013F: 'L', 0x014A: 'N', 0x014B: 'n', 0x0166: 'T', 0x0167: 't', 0x0132: 'I', 0x0133: 'i'}

FACES = {
    # face: style -> (file, variable-font weight or None)
    'literata': {'r': ('literata/Literata[opsz,wght].ttf', 400), 'i': ('literata/Literata-Italic[opsz,wght].ttf', 400),
                 'b': ('literata/Literata[opsz,wght].ttf', 700), 'bi': ('literata/Literata-Italic[opsz,wght].ttf', 700)},
    'atkinson': {'r': ('atkinson/AtkinsonHyperlegible-Regular.ttf', None), 'i': ('atkinson/AtkinsonHyperlegible-Italic.ttf', None),
                 'b': ('atkinson/AtkinsonHyperlegible-Bold.ttf', None), 'bi': ('atkinson/AtkinsonHyperlegible-BoldItalic.ttf', None)},
}


def parse_sizes(s):
    out = set()
    for part in s.split(','):
        if '-' in part:
            a, b = part.split('-'); out.update(range(int(a), int(b) + 1))
        elif part:
            out.add(int(part))
    bad = [x for x in out if not 8 <= x <= 60]
    if bad: sys.exit(f'sizes must be 8-60 px: {bad}')
    return sorted(out)


def open_font(path, size, weight):
    f = ImageFont.truetype(path, size)
    if weight is not None:
        try:
            axes = f.get_variation_axes()
            vals = []
            for a in axes:
                name = a.get('name', b'')
                name = name.decode() if isinstance(name, bytes) else str(name)
                if name.lower().startswith('weight'): vals.append(weight)
                elif name.lower().startswith('optical'):   # optical size in points: screen px * 0.75
                    vals.append(max(a['minimum'], min(a['maximum'], round(size * 0.75))))
                else: vals.append(a.get('default', a['minimum']))
            f.set_variation_by_axes(vals)
        except Exception as e:
            print(f'  (no variation axes in {os.path.basename(path)}: {e})')
    return f


class Maker:
    """Draws one glyph, optionally slanted (fake italic) and/or thickened (fake bold)."""
    def __init__(self, font, slant=False, thick=False):
        self.f, self.slant, self.thick = font, slant, thick
        self.notdef = self._raw(chr(0x10FFFD))[0]

    def _raw(self, ch):
        l, t, r, b = self.f.getbbox(ch, anchor='ls')
        if r <= l or b <= t: return None, (0, 0)
        pad = 2
        im = Image.new('L', (r - l + 2 * pad, b - t + 2 * pad), 0)
        ImageDraw.Draw(im).text((pad - l, pad - t), ch, font=self.f, fill=255, anchor='ls')
        x0, y0 = l - pad, t - pad   # where the image's top-left sits, relative to the pen and baseline
        if self.thick:   # the glyph and itself one pixel right, whichever is darker
            shifted = Image.new('L', (im.width + 1, im.height), 0); shifted.paste(im, (1, 0))
            wide = Image.new('L', shifted.size, 0); wide.paste(im, (0, 0))
            im = ImageChops.lighter(wide, shifted)
        if self.slant:   # lean right 0.2 px per pixel above the baseline (and left below it)
            k, base = 0.2, -y0
            w, h = im.size
            left, right = int(k * (h - base)) + 1, int(k * base) + 1
            im = im.transform((w + left + right, h), Image.AFFINE, (1, k, -left - k * base, 0, 1, 0),
                              resample=Image.BILINEAR)
            x0 -= left
        return im, (x0, y0)

    def glyph(self, ch):
        im, (x0, y0) = self._raw(ch)
        adv = self.f.getlength(ch) + (1 if self.thick else 0)
        if im is None: return adv, None
        box = im.getbbox()
        if box is None: return adv, None
        im = im.crop(box)
        return adv, (im, x0 + box[0], y0 + box[1])

    def missing(self, ch):
        if ch == ' ' or ord(ch) in (0xA0,): return False
        a = self._raw(ch)[0]
        return a is not None and self.notdef is not None and a.tobytes() == self.notdef.tobytes()


def pack4(im):
    w, h = im.size
    px = im.tobytes()
    rows = []
    for y in range(h):
        row = bytearray()
        for x in range(0, w, 2):
            a = (px[y * w + x] + 8) * 15 // 255
            b = (px[y * w + x + 1] + 8) * 15 // 255 if x + 1 < w else 0
            row.append((min(a, 15) << 4) | min(b, 15))
        rows.append(bytes(row))
    return b''.join(rows)


def make_tfn(path, size, weight, style_code, slant=False, thick=False):
    font = open_font(path, size, weight)
    mk = Maker(font, slant, thick)
    ascent, descent = font.getmetrics()
    glyphs, bitmaps, missing = [], bytearray(), []
    for cp in CHARSET:
        ch = chr(cp)
        if mk.missing(ch):
            ch = next((c for c in STANDIN.get(cp, '') if not mk.missing(c)), None)
            if ch is None: missing.append(cp); continue
        adv, g = mk.glyph(ch)
        a16 = max(0, min(65535, round(adv * 16)))
        if g is None:
            glyphs.append((cp, a16, 0, 0, 0, 0, 0)); continue
        im, x, y = g
        w, h = im.size
        if w > 255 or h > 255 or not -128 <= x <= 127 or not -128 <= y <= 127:
            sys.exit(f'glyph U+{cp:04X} too big at {size}px')
        glyphs.append((cp, a16, w, h, x, y, len(bitmaps)))
        bitmaps += pack4(im)
    have = {g[0] for g in glyphs}
    kerns = []
    if features.check('raqm') and not slant and not thick:
        ks = [c for c in KERNSET if c in have]
        single = {c: font.getlength(chr(c)) for c in ks}
        for a in ks:
            for b in ks:
                adj = font.getlength(chr(a) + chr(b)) - single[a] - single[b]
                a16 = round(adj * 16)
                if abs(a16) >= 4: kerns.append((a, b, max(-32768, min(32767, a16))))
    line = ascent + descent
    head = 32
    goff = head
    koff = goff + 12 * len(glyphs)
    boff = koff + 6 * len(kerns)
    total = boff + len(bitmaps)
    out = bytearray(b'TFN1')
    out += struct.pack('<BBBBhhHHHHIII', 1, size, style_code, 1 if (slant or thick) else 0,
                       ascent, descent, line, len(glyphs), len(kerns), 0, goff, koff, boff)
    assert len(out) == head, len(out)
    for cp, a16, w, h, x, y, off in glyphs:
        out += struct.pack('<HHBBbbI', cp, a16, w, h, x, y, off)
    for a, b, k in kerns:
        out += struct.pack('<HHh', a, b, k)
    out += bitmaps
    return bytes(out), missing


def read_tfn(data):
    (ver, size, style, flags, asc, desc, line, ng, nk, _, goff, koff, boff) = struct.unpack_from('<BBBBhhHHHHIII', data, 4)
    glyphs = {}
    for i in range(ng):
        cp, a16, w, h, x, y, off = struct.unpack_from('<HHBBbbI', data, goff + 12 * i)
        glyphs[cp] = (a16, w, h, x, y, boff + off)
    kerns = {}
    for i in range(nk):
        a, b, k = struct.unpack_from('<HHh', data, koff + 6 * i)
        kerns[(a, b)] = k
    return dict(size=size, asc=asc, desc=desc, line=line, glyphs=glyphs, kerns=kerns, data=data)


def draw_text(im, f, x, y, text, color=(30, 26, 22)):
    """Draws text from a read .tfn onto an RGB image (the sample sheet), baseline at y."""
    pen = x * 16
    prev = None
    for ch in text:
        cp = ord(ch)
        g = f['glyphs'].get(cp) or f['glyphs'].get(0x3F)
        if prev is not None: pen += f['kerns'].get((prev, cp), 0)
        a16, w, h, gx, gy, off = g
        rw = (w + 1) // 2
        px0 = (pen + 8) // 16 + gx
        for yy in range(h):
            for xx in range(w):
                b = f['data'][off + yy * rw + xx // 2]
                v = (b >> 4) if xx % 2 == 0 else (b & 15)
                if v:
                    X, Y = px0 + xx, y + gy + yy
                    if 0 <= X < im.width and 0 <= Y < im.height:
                        bg = im.getpixel((X, Y))
                        im.putpixel((X, Y), tuple((c * v + o * (15 - v)) // 15 for c, o in zip(color, bg)))
        pen += a16
        prev = cp
    return pen // 16


SAMPLE = ['The quick brown fox jumps over the lazy dog.',
          '“Fancy that,” said Mrs. Dalloway — café, naïve, 1,984 songs…',
          'AVAWAT Ta To Yo “Hello,” ‘it’s’ fi fl ŁŠŽ œ ß € ™ ‰']


def preview(made, path):
    rows = []
    for name, size, files in made:
        fs = {s: read_tfn(open(p, 'rb').read()) for s, p in files.items()}
        h = sum(f['line'] for f in fs.values()) + fs['r']['line'] * 3 + 26
        rows.append((name, size, fs, h))
    W = 900
    im = Image.new('RGB', (W, sum(r[3] for r in rows) + 10), (250, 246, 236))
    d = ImageDraw.Draw(im)
    y = 6
    for name, size, fs, h in rows:
        d.text((8, y), f'{name} {size}px', fill=(150, 60, 40))
        y += 16
        for s in STYLES:
            if s not in fs: continue
            y += fs[s]['line']
            draw_text(im, fs[s], 8, y - fs[s]['desc'], SAMPLE[0] + '  ' + SAMPLE[1] if s == 'r' else SAMPLE[0])
        for t in SAMPLE[2:]:
            y += fs['r']['line']
            draw_text(im, fs['r'], 8, y - fs['r']['desc'], t)
        y += fs['r']['line'] * 2 - fs['r']['line'] + 10
    im.save(path)
    print(f'preview: {path}')


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--out', required=True, help='folder for the .tfn files (copy it to the card as /books/fonts)')
    ap.add_argument('--sizes', default=','.join(map(str, PRESET_SIZES)))
    ap.add_argument('--face', choices=sorted(FACES), action='append')
    ap.add_argument('--custom', metavar='NAME')
    for s, n in (('regular', 'r'), ('italic', 'i'), ('bold', 'b'), ('bolditalic', 'bi')):
        ap.add_argument('--' + s, metavar='FILE')
    ap.add_argument('--preview', metavar='PNG')
    a = ap.parse_args()
    sizes = parse_sizes(a.sizes)
    jobs = []   # (face name, out folder, {style: (file, weight, slant, thick)})
    if a.custom:
        name = ''.join(c for c in a.custom.lower() if c.isalnum() or c in '-_')[:20]
        if not name or not a.regular: sys.exit('--custom needs a NAME and --regular FILE')
        given = {'r': a.regular, 'i': a.italic, 'b': a.bold, 'bi': a.bolditalic}
        st = {}
        for s in STYLES:
            if given[s]: st[s] = (given[s], None, False, False)
            elif s == 'bi' and given['b']: st[s] = (given['b'], None, True, False)
            elif s == 'bi' and given['i']: st[s] = (given['i'], None, False, True)
            else: st[s] = (a.regular, None, 'i' in s, 'b' in s)
        jobs.append((name, os.path.join(a.out, 'custom', name), st))
        try:
            from PIL import ImageFont as _F
            n = _F.truetype(a.regular, 20).getname()
            print(f'{n[0]} {n[1]}: the font\'s licence is yours to check (fontgen just renders it)')
        except Exception: pass
    else:
        for face in (a.face or sorted(FACES)):
            jobs.append((face, a.out, {s: (os.path.join(HERE, 'fonts', p), w, False, False) for s, (p, w) in FACES[face].items()}))
    made = []
    for face, folder, st in jobs:
        os.makedirs(folder, exist_ok=True)
        for size in sizes:
            files, total = {}, 0
            for i, s in enumerate(STYLES):
                path, weight, slant, thick = st[s]
                data, missing = make_tfn(path, size, weight, i, slant, thick)
                out = os.path.join(folder, f'{face}-{s}-{size}.tfn')
                open(out, 'wb').write(data)
                files[s] = out; total += len(data)
                if missing and size == sizes[0]:
                    print(f'  {face}-{s}: no glyph for {len(missing)} characters (they show as ?): '
                          + ' '.join(f'U+{c:04X}' for c in missing[:12]) + (' ...' if len(missing) > 12 else ''))
            print(f'{face} {size}px: {total / 1024:.0f} KB for 4 styles')
            made.append((face, size, files))
    if a.preview: preview(made, a.preview)


if __name__ == '__main__':
    main()
