"""Paints the see-through gaps inside a creature (its ears, muzzle ...) white, in every frame of a file.
Some pack pictures have white parts that were cut out with the background. A gap counts when the outline closes
round it; gaps open to the outside are left. sd_upload.py applies it to FILL's pictures (Ber's picks)."""
import struct
FILL = ["c211"]   # the Puma baby

def apply(b):
    n, npal = b[4], struct.unpack_from("<H", b, 5)[0]
    pal = list(struct.unpack_from("<%dH" % npal, b, 7))
    if 0xFFFF in pal:
        white = pal.index(0xFFFF)
    elif npal < 255:
        white = npal; pal.append(0xFFFF)
    else:   # full: its palest colour
        white = max(range(255), key=lambda i: min(pal[i] >> 11, (pal[i] >> 6) & 31, pal[i] & 31))
    out = bytearray(b[:5]) + struct.pack("<H", len(pal)) + struct.pack("<%dH" % len(pal), *pal)
    p = 7 + npal * 2
    for _ in range(n):
        a, w, h, fr = b[p:p + 4]
        out += b[p:p + 4 + fr * 2]; p += 4 + fr * 2
        for _ in range(fr):
            px = bytearray(b[p:p + w * h]); p += w * h
            seen = bytearray(w * h)
            st = [i for i in range(w * h) if i % w in (0, w - 1) or i // w in (0, h - 1)]
            while st:
                i = st.pop()
                if seen[i] or px[i] != 255: continue
                seen[i] = 1; x, y = i % w, i // w
                if x: st.append(i - 1)
                if x < w - 1: st.append(i + 1)
                if y: st.append(i - w)
                if y < h - 1: st.append(i + w)
            for i in range(w * h):
                if px[i] == 255 and not seen[i]: px[i] = white
            out += px
    return bytes(out)
