# Builds firmware/tama/book_art_data.h from tools/art/books/night.png: the "night library" (PixelLab, Ber's pick)
# behind the book screens (decision 135). 240 x 296 (the button bar covers the rest), 256 RGB565 colours, a byte a pixel.
# Run: python3 -I tools/art/books/make_books.py
import os
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, '..', '..', '..', 'firmware', 'tama', 'book_art_data.h')
im = Image.open(os.path.join(HERE, 'night.png')).convert('RGB').crop((0, 0, 240, 296))
q = im.quantize(256, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
pal = (q.getpalette() + [0] * 768)[:768]
pal565 = [((pal[3*i] >> 3) << 11) | ((pal[3*i+1] >> 2) << 5) | (pal[3*i+2] >> 3) for i in range(256)]
data = q.tobytes()
with open(OUT, 'w', newline='\n') as f:
    f.write('// The night library behind the book screens (PixelLab), made by tools/art/books/make_books.py.\n')
    f.write('#pragma once\n#include <stdint.h>\n#define BOOKBG_W 240\n#define BOOKBG_H 296\n')
    f.write('static const uint16_t BOOKBG_PAL[256] = {%s};\n' % ','.join('0x%04X' % c for c in pal565))
    f.write('static const uint8_t BOOKBG_PX[%d] = {\n' % len(data))
    for i in range(0, len(data), 40): f.write(','.join(map(str, data[i:i + 40])) + ',\n')
    f.write('};\n')
# the menus' 11 x 11 icons, drawn in icons.txt: 11 rows each, the leftmost pixel in bit 10
lines = open(os.path.join(HERE, 'icons.txt')).read().split()
assert len(lines) % 12 == 0
with open(OUT, 'a', newline='\n') as f:
    f.write('static const uint16_t BOOK_ICONS[%d][11] = {   // in BookIcon order\n' % (len(lines) // 12))
    for i in range(0, len(lines), 12):
        rows = lines[i + 1:i + 12]
        assert all(len(r) == 11 and set(r) <= set('.#') for r in rows), lines[i]
        f.write('    {%s},   // %s\n' % (', '.join('0x%03X' % int(r.replace('.', '0').replace('#', '1'), 2) for r in rows), lines[i].lower()))
    f.write('};\n')
