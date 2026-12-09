"""Halves a sprite with the most common colour of each 2 x 2 block, then doubles it back, so every
creature has the same pixel size (Ber's idea after the sprite review). Run from the folder of .bin files;
it writes original (_o) and resized (_r) idle pictures of every picture in docs/sprite-review.md's redo list."""
import os, sys, re, json, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from tpk_read import load
from PIL import Image
S = sys.argv[1] if len(sys.argv) > 1 else 'resize-preview/'   # where the pictures go
def chunky(im, k=2):
    """Halve with the most common colour of each k x k block (see-through if most of it is), then grow back."""
    w, h = im.size
    px = im.load()
    small = Image.new('RGBA', (w // k, h // k), (0, 0, 0, 0))
    sp = small.load()
    for y in range(h // k):
        for x in range(w // k):
            cells = [px[x * k + i, y * k + j] for j in range(k) for i in range(k)]
            solid = [c for c in cells if c[3]]
            if len(solid) * 2 < len(cells): continue
            cnt = collections.Counter(solid)
            best = max(cnt.values())
            # a tie goes to the colour nearest the block's average
            m = [sum(c[i] for c in solid) / len(solid) for i in range(3)]
            sp[x, y] = min((c for c in cnt if cnt[c] == best), key=lambda c: sum((c[i] - m[i]) ** 2 for i in range(3)))
    return small.resize((w, h), Image.NEAREST)
if __name__ == '__main__':
    txt = open('C:/VS-Code/Tama/docs/sprite-review.md', encoding='utf-8').read()
    sec = txt.split('## Redo')[1].split('## Remove')[0]
    names = re.findall(r'"([^"]*)"', open('C:/VS-Code/Tama/firmware/tama/species.h', encoding='utf-8').read())
    items = []
    for m in re.finditer(r'(\d+) ([BLA ]+?)(?= ·|\n|$)', sec):
        d = int(m.group(1))
        for s in m.group(2).split():
            st = 'BLA'.index(s); f = 'cjp'[st] + '%03d' % d
            im = load(f + '.bin')[0][0][0]
            im.save(S + 'rzpage/img/%s_o.png' % f)
            chunky(im).save(S + 'rzpage/img/%s_r.png' % f)
            items.append(dict(f=f, dex=d, stage=st, name=names[d] if d < len(names) else str(d)))
    for f in ['c146', 'c001', 'p150', 'p319']:
        im = Image.open(S + 'pilot/new_%s_0.png' % f).convert('RGBA')
        chunky(im).save(S + 'rzpage/img/%s_n.png' % f)
    json.dump(items, open(S + 'rzpage/items.json', 'w'))
    print(len(items), 'pictures; names check:', items[0])
