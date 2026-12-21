"""Draws pictures big with a pixel grid and coordinates, for hand edits: zoom.py OUT.png file.png ..."""
import sys
from PIL import Image, ImageDraw
Z = 12
ims = [Image.open(f).convert('RGBA') for f in sys.argv[2:]]
W = sum(im.width * Z + 40 for im in ims); H = max(im.height for im in ims) * Z + 30
out = Image.new('RGB', (W, H), (120, 190, 255)); d = ImageDraw.Draw(out); x0 = 20
for im in ims:
    for y in range(im.height):
        for x in range(im.width):
            p = im.getpixel((x, y))
            c = p[:3] if p[3] >= 128 else ((200, 225, 255) if (x + y) % 2 else (180, 210, 250))
            d.rectangle([x0 + x * Z, 20 + y * Z, x0 + x * Z + Z - 1, 20 + y * Z + Z - 1], fill=c)
    for x in range(0, im.width, 4): d.text((x0 + x * Z + 2, 4), str(x), fill=(0, 0, 0))
    for y in range(0, im.height, 4): d.text((x0 - 18, 20 + y * Z), str(y), fill=(0, 0, 0))
    x0 += im.width * Z + 40
out.save(sys.argv[1])
