# Builds firmware/tama/library_data.h from tools/art/library/den.png: the Library as one painted
# room (PixelLab, the "retro music den" Ber picked; its signs repainted without lettering).
# 240 x 276 (room rows 0..275), 256 colours: an RGB565 palette and a byte a pixel, plus a bit a
# pixel marking what glows (the neon signs, the jukebox, the ceiling lamp), which stays bright at night.
# Run: python3 -I tools/art/library/make_library.py   (also writes glow.png beside it to check the mask)
import os, colorsys
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, '..', '..', '..', 'firmware', 'tama', 'library_data.h')
im = Image.open(os.path.join(HERE, 'den.png')).convert('RGB')
assert im.size == (240, 276), im.size
W, H = im.size
# where the lights are: (x0, y0, x1, y1) and how bright a pixel must be there to glow
GLOW_BOXES = [(14, 0, 56, 50, 150),     # the ceiling lamp's bulb and its cone of light
              (20, 98, 62, 144, 170),   # the neon note (the cassette poster above it is only paper)
              (171, 115, 232, 218, 170)]  # the jukebox
NOT_GLOW = [(164, 110, 179, 133), (164, 200, 175, 218)]   # books beside its arch, a floor tile by its foot
px = im.load()
glow = Image.new('L', (W, H), 0)
gp = glow.load()
for x0, y0, x1, y1, th in GLOW_BOXES:
    for y in range(y0, y1):
        for x in range(x0, x1):
            r, g, b = px[x, y]
            h, l, s = colorsys.rgb_to_hls(r / 255, g / 255, b / 255)
            if any(a <= x < c and b_ <= y < d for a, b_, c, d in NOT_GLOW): continue
            if max(r, g, b) >= th and (s > 0.45 or l > 0.8):
                gp[x, y] = 255
Image.merge('RGB', (glow, glow, glow)).save(os.path.join(HERE, 'glow.png'))
q = im.quantize(256, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
pal = q.getpalette()[:768]
pal565 = []
for i in range(256):
    r, g, b = pal[3 * i:3 * i + 3] if 3 * i + 2 < len(pal) else (0, 0, 0)
    pal565.append(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3))
data = q.tobytes()
bits = bytearray((W * H + 7) // 8)
for i in range(W * H):
    if gp[i % W, i // W]: bits[i >> 3] |= 1 << (i & 7)
with open(OUT, 'w', newline='\n') as f:
    f.write('// The Library: one painted room (PixelLab), made by tools/art/library/make_library.py.\n')
    f.write('// 240 x 276, an RGB565 palette and a byte a pixel; LIB_GLOW has a bit a pixel for what glows.\n')
    f.write('#pragma once\n#include <stdint.h>\n#define LIB_W %d\n#define LIB_H %d\n' % (W, H))
    f.write('static const uint16_t LIB_PAL[256] = {%s};\n' % ','.join('0x%04X' % c for c in pal565))
    f.write('static const uint8_t LIB_PX[%d] = {\n' % len(data))
    for i in range(0, len(data), 40): f.write(','.join(str(v) for v in data[i:i + 40]) + ',\n')
    f.write('};\nstatic const uint8_t LIB_GLOW[%d] = {\n' % len(bits))
    for i in range(0, len(bits), 40): f.write(','.join(str(v) for v in bits[i:i + 40]) + ',\n')
    f.write('};\n')
print('wrote', OUT, sum(bin(b).count('1') for b in bits), 'glowing pixels')
