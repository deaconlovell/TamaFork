# Builds firmware/tama/outdoor_data.h from tools/art/outdoor/{day,golden,night}.png: the street
# outside the front door (PixelLab), one picture for each light of the day (room.h's Light).
# Each is 240 x 276 (screen rows 20..295), 256 colours: an RGB565 palette and a byte a pixel.
import os
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, '..', '..', 'firmware', 'tama', 'outdoor_data.h')
NAMES = ['day', 'golden', 'night']
with open(OUT, 'w', newline='\n') as f:
    f.write('// The street outside the front door (PixelLab), made by tools/art/make_outdoor.py.\n')
    f.write('// One picture per light (day, golden, night): 240 x 276, an RGB565 palette, a byte a pixel.\n')
    f.write('#pragma once\n#include <stdint.h>\n#define OUTDOOR_W 240\n#define OUTDOOR_H 276\n')
    for n in NAMES:
        im = Image.open(os.path.join(HERE, 'outdoor', n + '.png')).convert('RGB')
        assert im.size == (240, 276), im.size
        q = im.quantize(256, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
        pal = q.getpalette()[:768]
        pal565 = []
        for i in range(256):
            r, g, b = pal[3 * i:3 * i + 3] if 3 * i + 2 < len(pal) else (0, 0, 0)
            pal565.append(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3))
        f.write('static const uint16_t OUTDOOR_PAL_%s[256] = {%s};\n' % (n.upper(), ','.join('0x%04X' % c for c in pal565)))
        data = q.tobytes()
        f.write('static const uint8_t OUTDOOR_%s[%d] = {\n' % (n.upper(), len(data)))
        for i in range(0, len(data), 40):
            f.write(','.join(str(v) for v in data[i:i + 40]) + ',\n')
        f.write('};\n')
print('wrote', OUT)
