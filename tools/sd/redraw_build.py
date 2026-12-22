"""Builds a whole creature file from 4 redrawn key poses (Ber's sprite redraws, PixelLab edit_image).
The keys are 112 x 112 pictures of: sitting (idle 0), a walking step (walk right 1), asleep (sleep 0) and
jumping for joy (happy 0), the bottom 112 rows of those frames. Every frame of every action takes
the key (or its mirror) whose shape is closest to the old frame, placed where the old frame's creature
stood; anything the old frame drew above the creature (a mood icon) is kept.
Usage: python redraw_build.py OLD.bin KEYDIR NAME OUT.bin   (keys: KEYDIR/new_NAME_0..3.png)"""
import os, sys, struct, math
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from tpk_read import load

def mask(im):
    return im.getchannel('A').point(lambda v: 255 if v >= 128 else 0)

def blobs(im):
    """The frame's separate solid patches (8-connected): a list of pixel lists."""
    w, h = im.size
    a = im.getchannel('A').load()
    seen = [[False] * w for _ in range(h)]
    out = []
    for y in range(h):
        for x in range(w):
            if seen[y][x] or a[x, y] < 128: continue
            stack, pts = [(x, y)], []
            seen[y][x] = True
            while stack:
                px, py = stack.pop(); pts.append((px, py))
                for dx in (-1, 0, 1):
                    for dy in (-1, 0, 1):
                        nx, ny = px + dx, py + dy
                        if 0 <= nx < w and 0 <= ny < h and not seen[ny][nx] and a[nx, ny] >= 128:
                            seen[ny][nx] = True; stack.append((nx, ny))
            out.append(pts)
    return out

def split(im):
    """The creature's box, and the pixels of anything wholly above it (a mood icon)."""
    bs = blobs(im)
    if not bs: return None, []
    big = max(bs, key=len)
    top = min(y for _, y in big)
    icon = [p for b in bs if max(y for _, y in b) < top - 1 for p in b]
    body = [p for b in bs if max(y for _, y in b) >= top - 1 for p in b]
    xs = [x for x, _ in body]; ys = [y for _, y in body]
    return (min(xs), min(ys), max(xs) + 1, max(ys) + 1), icon

def mean_rgb(im, box):
    px = [p for p in im.crop(box).getdata() if p[3] >= 128]
    return [sum(p[i] for p in px) / len(px) for i in range(3)] if px else [1, 1, 1]

def shape(im, box, n=24):
    return mask(im.crop(box)).resize((n, n), Image.NEAREST).tobytes()

def build(old, keydir, name, out_path=None):
    """old: the old file's path or bytes. Writes out_path if given; returns the new file's bytes."""
    acts = load(old)
    oldkeys = [acts[0][0][0], acts[2][0][1], acts[3][0][0], acts[17][0][0]]
    newkeys = [Image.open(os.path.join(keydir, 'new_%s_%d.png' % (name, i))).convert('RGBA') for i in range(4)]
    cands = []   # (old key shape, old key colour, new key picture, its box)
    for o, n in zip(oldkeys, newkeys):
        o = o.crop((0, o.height - 112, 112, o.height))
        for flip in (False, True):
            oo = o.transpose(Image.FLIP_LEFT_RIGHT) if flip else o
            nn = n.transpose(Image.FLIP_LEFT_RIGHT) if flip else n
            b, _ = split(oo)   # its body, without any icon (as frames are measured)
            cands.append((shape(oo, b), mean_rgb(oo, b), nn, split(nn)[0], (b[2] - b[0]) / (b[3] - b[1])))
    frames_out = {}
    for a, (frames, ms) in acts.items():
        outs = []
        for im in frames:
            box, icon = split(im)
            if box is None: outs.append(im); continue
            s = shape(im, box)
            asp = (box[2] - box[0]) / (box[3] - box[1])   # wide (lying) or tall (sitting) counts too
            best = min(cands, key=lambda c: sum(x != y for x, y in zip(s, c[0])) / len(s) + abs(math.log(asp / c[4])))
            _, kcol, nk, nb, _ = best
            piece = nk.crop(nb)
            # a frame drawn darker, paler or faded than its pose (asleep, hurt) gets the same shift
            fcol = mean_rgb(im, box)
            ratio = [f / k if k > 0 else 1 for f, k in zip(fcol, kcol)]
            if any(abs(r - 1) > 0.08 for r in ratio):
                def shift(f, k):   # darker: scale down; paler: blend toward white
                    if f <= k: return lambda v: int(v * f / k) if k else v
                    t = (f - k) / (255 - k) if k < 255 else 0
                    return lambda v: min(255, int(v + (255 - v) * t))
                piece = Image.merge('RGBA', [c.point(shift(f, k)) for c, f, k in zip(piece.split()[:3], fcol, kcol)] + [piece.getchannel('A')])
            out = Image.new('RGBA', im.size, (0, 0, 0, 0))
            # the new key, its feet where the old creature's were, centred the same
            x = (box[0] + box[2]) // 2 - piece.width // 2
            x = max(0, min(x, im.width - piece.width))   # a wide one stays inside the picture
            y = box[3] - piece.height
            out.paste(piece, (x, y), piece)
            src, dst = im.load(), out.load()
            for p in icon: dst[p] = src[p]   # the mood icon stays
            outs.append(out)
        frames_out[a] = (outs, ms)
    return write(frames_out, out_path)

def write(acts, path=None):
    def c565(p): return ((p[0] >> 3) << 11) | ((p[1] >> 2) << 5) | (p[2] >> 3)
    cols = {}
    for frames, _ in acts.values():
        for im in frames:
            for p in im.get_flattened_data():
                if p[3] >= 128: cols[c565(p)] = cols.get(c565(p), 0) + 1
    pal = sorted(cols, key=lambda c: -cols[c])
    if len(pal) > 255:   # too many: snap the rare colours to their nearest common one
        keep = pal[:255]
        rgb = lambda c: ((c >> 11) << 3, ((c >> 5) & 63) << 2, (c & 31) << 3)
        near = {c: min(keep, key=lambda k: sum((a - b) ** 2 for a, b in zip(rgb(c), rgb(k)))) for c in pal[255:]}
        pal = keep
    else:
        near = {}
    idx = {c: i for i, c in enumerate(pal)}
    out = bytearray(b'TPK2') + bytes([len(acts)]) + struct.pack('<H', len(pal))
    out += b''.join(struct.pack('<H', c) for c in pal)
    for a in acts:
        frames, ms = acts[a]
        w, h = frames[0].size
        out += bytes([a, w, h, len(frames)]) + struct.pack('<%dH' % len(ms), *ms)
        for im in frames:
            out += bytes(255 if p[3] < 128 else idx[near.get(c565(p), c565(p))] for p in im.get_flattened_data())
    if path: open(path, 'wb').write(bytes(out))
    return bytes(out)

if __name__ == '__main__':
    build(*sys.argv[1:5])
