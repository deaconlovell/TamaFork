# Mood-picker layout mockups for review (not firmware). Run from the repo root.
import math
from PIL import Image, ImageDraw, ImageFont, ImageFilter, ImageEnhance
R = 'tools/art/mood-styles/'
W, H = 240, 320
LABELS = ["Happy","Sad","Angry","Anxious","Calm","Excited","Tired","Bored","Grateful","Stressed","Loved","Meh"]
FACES = [Image.open(R+'raw/f%d.png'%i).convert('RGBA') for i in range(12)]
SYMS = [Image.open(R+'raw/f%d.png'%i).convert('RGBA') for i in range(12,24)]
BIG = ImageFont.truetype('tools/fonts/src/m6x11.ttf', 32)
MID = ImageFont.truetype('tools/fonts/src/m6x11.ttf', 16)
SM = ImageFont.truetype('tools/fonts/src/PixelOperator8-Bold.ttf', 8)
PLUM = (40,20,36); GOLD=(255,214,64); WHITE=(255,255,255); PINK=(255,120,170)
home = Image.open('tools/emu/tama/shots/10-home-adult.png').convert('RGBA')

def base(dim=0.55, zoom=True):
    im = home.copy()
    if zoom:  # the zoomed-in level: twice as close on the pet
        im = im.crop((60, 150, 180, 310)).resize((240, 320), Image.NEAREST)
    im = ImageEnhance.Brightness(im).enhance(dim)
    hud = home.crop((0, 0, 240, 20)); im.paste(hud, (0, 0))
    return im

def d(im):
    g = ImageDraw.Draw(im); g.fontmode = '1'; return g

def text(g, xy, s, f, c=WHITE, anchor='mm', out=PLUM):
    x, y = xy
    for dx in (-1,0,1):
        for dy in (-1,0,1):
            if dx or dy: g.text((x+dx, y+dy), s, font=f, fill=out, anchor=anchor)
    g.text(xy, s, font=f, fill=c, anchor=anchor)

def icon(im, ic, cx, cy, scale=1, alpha=1.0):
    i = ic.resize((32*scale, 32*scale), Image.NEAREST) if scale != 1 else ic
    if alpha < 1:
        a = i.getchannel('A').point(lambda v: int(v*alpha)); i = i.copy(); i.putalpha(a)
    im.alpha_composite(i, (int(cx - i.width/2), int(cy - i.height/2)))

def keys(g, s):
    g.rectangle((0, 300, 240, 320), fill=(26,22,48)); text(g, (120, 310), s, MID, WHITE, out=(26,22,48))

SEL = 0
TITLE = "How are you feeling?"

def A_dial(icons=FACES):  # a clock of faces; rotating walks round it
    im = base(); g = d(im)
    text(g, (120, 34), TITLE, MID)
    cx, cy, r = 120, 168, 92
    for k in range(12):
        a = -math.pi/2 + k * 2*math.pi/12
        x, y = cx + r*math.cos(a), cy + r*math.sin(a)
        if k == SEL:
            g.ellipse((x-21, y-21, x+21, y+21), fill=GOLD, outline=PLUM, width=2)
        icon(im, icons[k], x, y, 1, 1.0 if k == SEL else 0.8)
    g.ellipse((cx-44, cy-44, cx+44, cy+44), fill=(255,246,226), outline=PLUM, width=3)
    icon(im, icons[SEL], cx, cy-8, 2)
    text(g, (cx, cy+34), LABELS[SEL], MID, GOLD)
    keys(g, "turn: pick   click: log   A: back"); return im

def B_grid(icons=FACES):  # 3 x 4 candy tiles
    im = base(); g = d(im)
    text(g, (120, 34), TITLE, MID)
    for k in range(12):
        c, rw = k % 3, k // 3
        x, y = 12 + c*74, 50 + rw*62
        sel = k == SEL
        fill = (255,236,246) if not sel else (255,250,214)
        g.rounded_rectangle((x, y, x+68, y+58), 8, fill=fill, outline=GOLD if sel else PLUM, width=3 if sel else 2)
        icon(im, icons[k], x+34, y+22)
        g.text((x+34, y+48), LABELS[k], font=MID, fill=PLUM if not sel else (200,60,110), anchor='mm')
    keys(g, "turn: pick   click: log   A: back"); return im

def C_carousel(icons=FACES):  # one big face, neighbours shrinking away
    im = base(); g = d(im)
    text(g, (120, 40), TITLE, MID)
    cy = 150
    for off, sc, al in ((-2, 1, .45), (2, 1, .45), (-1, 1, .8), (1, 1, .8)):
        k = (SEL + off) % 12
        icon(im, icons[k], 120 + off*52, cy, sc, al)
    g.ellipse((120-46, cy-46, 120+46, cy+46), fill=(255,246,226), outline=GOLD, width=4)
    icon(im, icons[SEL], 120, cy, 2)
    text(g, (120, cy+66), LABELS[SEL], BIG, GOLD)
    for i in range(12):  # page dots
        x = 120 - 11*6 + i*12
        g.ellipse((x-3, 252, x+3, 258), fill=GOLD if i == SEL else (120,100,120))
    text(g, (120-80, cy), "<", BIG); text(g, (120+80, cy), ">", BIG)
    keys(g, "turn: pick   click: log   A: back"); return im

def D_diary(icons=FACES):  # a page from a diary, lined, with a pen marker
    im = base(0.45); g = d(im)
    px, py, pw, ph = 16, 30, 208, 262
    g.rectangle((px+4, py+4, px+pw+4, py+ph+4), fill=(30,20,30))
    g.rectangle((px, py, px+pw, py+ph), fill=(255,250,236), outline=PLUM)
    g.line((px+26, py, px+26, py+ph), fill=(240,120,140))
    g.text((px+34, py+10), "Dear diary,", font=MID, fill=(60,60,140))
    g.text((px+34, py+28), "today I feel...", font=MID, fill=(60,60,140))
    top = SEL - 2
    for r in range(5):
        k = (top + r) % 12; y = py + 56 + r*40
        g.line((px+4, y+36, px+pw-4, y+36), fill=(190,214,240))
        if k == SEL: g.rectangle((px+30, y+2, px+pw-6, y+34), fill=(255,236,120))
        icon(im, icons[k], px+50, y+18)
        g.text((px+74, y+18), LABELS[k], font=MID, fill=(40,40,90) if k == SEL else (90,90,130), anchor='lm')
    keys(g, "turn: pick   click: write it"); return im

def E_thought(icons=FACES):  # the pet thinks it: a big cloud over its head
    im = base(0.85); g = d(im)
    cx, cy = 120, 96
    for (dx, dy, r) in ((0,0,46),(-40,8,32),(40,8,32),(-22,-24,30),(22,-24,30),(0,30,30)):
        g.ellipse((cx+dx-r-2, cy+dy-r-2, cx+dx+r+2, cy+dy+r+2), fill=PLUM)
    for (dx, dy, r) in ((0,0,46),(-40,8,32),(40,8,32),(-22,-24,30),(22,-24,30),(0,30,30)):
        g.ellipse((cx+dx-r, cy+dy-r, cx+dx+r, cy+dy+r), fill=WHITE)
    for k, (x, y, r) in enumerate(((150,160,5),(160,176,4),(166,190,3))):
        g.ellipse((x-r-1, y-r-1, x+r+1, y+r+1), fill=PLUM); g.ellipse((x-r, y-r, x+r, y+r), fill=WHITE)
    icon(im, icons[(SEL-1)%12], cx-44, cy+6, 1, .5); icon(im, icons[(SEL+1)%12], cx+44, cy+6, 1, .5)
    icon(im, icons[SEL], cx, cy+2, 2)
    text(g, (120, 34), "I feel...", MID)
    text(g, (120, 160), LABELS[SEL], BIG, GOLD)
    keys(g, "turn: pick   click: log   A: back"); return im

def F_wheel(icons=FACES):  # a candy colour wheel that spins; the pointer is at the top
    im = base(); g = d(im)
    text(g, (120, 34), TITLE, MID)
    cx, cy, R = 120, 176, 100
    cols = [(255,214,64),(140,190,255),(240,70,70),(190,150,240),(120,220,170),(255,150,60),
            (160,140,230),(170,170,180),(255,190,150),(250,120,100),(255,140,190),(230,210,180)]
    for k in range(12):
        a0 = -90 - 15 + (k - SEL) * 30
        g.pieslice((cx-R, cy-R, cx+R, cy+R), a0, a0+30, fill=cols[k], outline=PLUM, width=2)
    for k in range(12):
        a = math.radians(-90 + (k - SEL) * 30)
        icon(im, icons[k], cx + 70*math.cos(a), cy + 70*math.sin(a), 1)
    g.ellipse((cx-26, cy-26, cx+26, cy+26), fill=WHITE, outline=PLUM, width=3)
    g.text((cx, cy), LABELS[SEL], font=SM, fill=PLUM, anchor='mm')
    g.polygon(((cx-10, cy-R-14), (cx+10, cy-R-14), (cx, cy-R+4)), fill=GOLD, outline=PLUM)
    keys(g, "turn: spin   click: log   A: back"); return im

opts = [('A-dial', A_dial()), ('B-grid', B_grid()), ('C-carousel', C_carousel()), ('D-diary', D_diary()),
        ('E-thought', E_thought()), ('F-wheel', F_wheel()), ('G-carousel-symbols', C_carousel(SYMS)),
        ('H-grid-symbols', B_grid(SYMS))]
for n, im in opts: im.convert('RGB').resize((480, 640), Image.NEAREST).save(R + n + '.png')
s = Image.new('RGB', (W*8 + 70, H), (20, 20, 20))
for i, (n, im) in enumerate(opts): s.paste(im.convert('RGB'), (i*(W+10), 0))
s.save('C:/Users/Deacon/AppData/Local/Temp/claude/s/865326471450/scratchpad/moods.png')
# both icon sets on their own
sh = Image.new('RGBA', (12*40, 2*40 + 0), (60, 60, 70, 255))
for k in range(12): sh.alpha_composite(FACES[k], (k*40+4, 4)); sh.alpha_composite(SYMS[k], (k*40+4, 44))
sh.resize((sh.width*2, sh.height*2), Image.NEAREST).save(R + 'icon-sets.png')
