# Mock-ups of Running Man on each panorama: the panorama's ground row sits on the game's (y 250),
# the sky above is its top row carried up, the track below repeats its last rows.
import sys
from PIL import Image
GROUND = 250
def mock(pan, groundRow, obs, out, shift=0):
    p = Image.open(pan).convert('RGB')
    W, H = p.size
    m = Image.new('RGB', (240, 320))
    top = GROUND - groundRow
    for x in range(240):
        sx = (x + shift) % W
        c = p.getpixel((sx, 0))
        for y in range(320):
            py = y - top
            if py < 0: m.putpixel((x, y), c)
            elif py < H: m.putpixel((x, y), p.getpixel((sx, py)))
            else: m.putpixel((x, y), p.getpixel((sx, H - 20 + (py - H) % 20)))
    for i, (n, x) in enumerate(obs):
        o = Image.open('ob_%d.png' % n).convert('RGBA')
        bb = o.getbbox(); o = o.crop(bb)
        s = 30 / o.height
        o = o.resize((max(1, int(o.width * s)), 30), Image.NEAREST)
        m.paste(o, (x, GROUND - 30 + 2), o)
    fox = Image.open('C:/VS-Code/Tama/tools/emu/tama/shots/25j-dino.png').convert('RGB').crop((30, 150, 75, 195))
    fa = Image.new('RGBA', fox.size)
    bg = fox.getpixel((0, 0))
    for y in range(fox.height):
        for x in range(fox.width):
            c = fox.getpixel((x, y))
            fa.putpixel((x, y), (0, 0, 0, 0) if sum(abs(a - b) for a, b in zip(c, bg)) < 30 else c + (255,))
    m.paste(fa, (38, GROUND - 44), fa)
    m.save(out)
for k, g in ((2, 178), (3, 178)):
    mock('pan_%d.png' % k, g, [(0, 120), (6, 196)], 'mock_%d.png' % k)
