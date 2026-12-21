"""Round 6: a side-view flower crown, built from PixelLab's front-view one (raw_r6/flower_crown_b.png):
its arc of flowers sits on a thin vine ring seen edge-on. Writes raw_r6/flower_crown_hand.png."""
import os
from PIL import Image
here = os.path.dirname(os.path.abspath(__file__))
K = (0, 0, 0, 255)
src = Image.open(os.path.join(here, 'raw_r6', 'flower_crown_b.png')).convert('RGBA')
im = Image.new('RGBA', (32, 32))
G, GD, GL = (110, 180, 60, 255), (70, 130, 50, 255), (160, 210, 90, 255)
# the ring, seen from the side at eye level: a thin flat ellipse
cx, cy, rx, ry = 15.5, 19, 14, 3
for y in range(32):
    for x in range(32):
        d = ((x + .5 - cx) / rx) ** 2 + ((y + .5 - cy) / ry) ** 2
        if 0.45 <= d <= 1.0:
            im.putpixel((x, y), GL if y < cy - 1 else (G if y < cy + 1 else GD))
# the flowers: the top of the front-view crown (rows 1-13), set on the ring's top edge
top = src.crop((0, 1, 32, 13))
for y in range(top.height):
    for x in range(top.width):
        p = top.getpixel((x, y))
        if p[3] and p != K and not (p[1] > p[0] + 20 and p[1] > p[2] + 20 and y > 8):   # keep flowers, drop the ring's sides
            im.putpixel((x, y + 6), p)
# outline everything
s = im.copy()
for y in range(32):
    for x in range(32):
        if s.getpixel((x, y))[3]: continue
        if any(0 <= x + dx < 32 and 0 <= y + dy < 32 and s.getpixel((x + dx, y + dy))[3] for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))):
            im.putpixel((x, y), K)
im.save(os.path.join(here, 'raw_r6', 'flower_crown_hand.png'))
print('drawn')
