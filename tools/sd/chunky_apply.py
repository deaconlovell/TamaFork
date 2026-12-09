"""The chunky resize (see chunky_preview.py), applied to every frame of a creature file.
Each 2 x 2 block becomes its most common colour (see-through if mostly empty; a tie goes to the colour
nearest the block's average), so the creature's pixels match everyone else's. The palette is untouched.
Mood icons (shapes wholly above the creature) are left exactly as they were.
sd_upload.py applies it to the pictures listed in chunky.txt (the ones Ber picked on the resize page)."""
import os, struct, collections
def rgb(c): return ((c >> 11) * 255 // 31, ((c >> 5) & 63) * 255 // 63, (c & 31) * 255 // 31)
def chunk(idx, w, h, pal, k=2):
    out = bytearray([255]) * (w * h)
    for by in range(0, h - h % k, k):
        for bx in range(0, w - w % k, k):
            cells = [idx[(by + j) * w + bx + i] for j in range(k) for i in range(k)]
            solid = [c for c in cells if c != 255]
            if len(solid) * 2 < len(cells): continue
            # count by colour, not index: a palette can hold the same colour twice
            cnt = collections.Counter(pal[c] for c in solid); best = max(cnt.values())
            m = [sum(pal[c][i] for c in solid) / len(solid) for i in range(3)]
            col = min((c for c in cnt if cnt[c] == best), key=lambda c: sum((c[i] - m[i]) ** 2 for i in range(3)))
            v = next(c for c in solid if pal[c] == col)
            for j in range(k):
                for i in range(k): out[(by + j) * w + bx + i] = v
    return out
def icon_pixels(idx, w, h):
    """Positions of the pixels in shapes wholly above the creature (the biggest shape): the mood icons."""
    seen = bytearray(w * h); blobs = []
    for start in range(w * h):
        if idx[start] == 255 or seen[start]: continue
        seen[start] = 1; stack = [start]; b = []
        while stack:
            p = stack.pop(); b.append(p); x, y = p % w, p // w
            for dy in (-1, 0, 1):
                for dx in (-1, 0, 1):
                    nx, ny = x + dx, y + dy
                    if 0 <= nx < w and 0 <= ny < h:
                        q = ny * w + nx
                        if idx[q] != 255 and not seen[q]: seen[q] = 1; stack.append(q)
        blobs.append(b)
    if not blobs: return []
    top = min(p // w for p in max(blobs, key=len))
    return [p for b in blobs if max(q // w for q in b) < top - 1 for p in b]
def chunk_frame(idx, w, h, pal):
    icons = icon_pixels(idx, w, h)
    body = bytearray(idx)
    for p in icons: body[p] = 255
    out = chunk(body, w, h, pal)
    for p in icons: out[p] = idx[p]
    return out
def apply(blob):
    """Returns the resized copy of one TPK2 file's bytes (same size, same palette)."""
    b = bytearray(blob); assert b[:4] == b'TPK2'
    n = b[4]; pc = struct.unpack('<H', b[5:7])[0]
    pal = [rgb(struct.unpack('<H', b[7 + i * 2:9 + i * 2])[0]) for i in range(pc)]
    o = 7 + pc * 2
    for _ in range(n):
        w, h, fr = b[o + 1], b[o + 2], b[o + 3]; o += 4 + fr * 2
        for _ in range(fr):
            b[o:o + w * h] = chunk_frame(b[o:o + w * h], w, h, pal); o += w * h
    assert o == len(b)
    return bytes(b)
def picked():
    """The file names (like animals/c001.bin) listed in chunky.txt."""
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'chunky.txt')
    out = set()
    for line in open(path, encoding='utf-8'):
        line = line.split('#')[0].strip()
        if line: out.add('animals/%s.bin' % line.split()[0])
    return out
