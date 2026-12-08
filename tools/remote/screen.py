#!/usr/bin/env python3
"""Take a screenshot of the Tama board's screen over USB, optionally after pressing
some controls first. For checking the device when nobody is in front of it.

  python3 tools/remote/screen.py --port COM3                      # just the screen
  python3 tools/remote/screen.py --port COM3 cw cw click          # turn twice, click, then shoot
  python3 tools/remote/screen.py --port COM3 --out a.png "pet new" wait:2

Each extra word (in quotes if it has spaces) is a serial command, sent in order with a short
pause after it; "wait:N" pauses N seconds. Commands: cw ccw click a b zin zout, "pet day N",
"mood happy", ... (type help on the serial monitor for the list). Needs pyserial.
"""
import argparse
import struct
import sys
import time
import zlib


def write_png(path, w, h, rgb565, scale):
    rows = []
    for y in range(h):
        row = bytearray([0])  # filter: none
        line = bytearray()
        for x in range(w):
            (p,) = struct.unpack_from("<H", rgb565, (y * w + x) * 2)
            r, g, b = (p >> 11) & 31, (p >> 5) & 63, p & 31
            line += bytes(((r << 3) | (r >> 2), (g << 2) | (g >> 4), (b << 3) | (b >> 2))) * scale
        row += line
        rows.extend([bytes(row)] * scale)
    W, H = w * scale, h * scale

    def chunk(kind, data):
        c = kind + data
        return struct.pack(">I", len(data)) + c + struct.pack(">I", zlib.crc32(c) & 0xFFFFFFFF)

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", struct.pack(">IIBBBBB", W, H, 8, 2, 0, 0, 0)))
        f.write(chunk(b"IDAT", zlib.compress(b"".join(rows), 9)))
        f.write(chunk(b"IEND", b""))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", required=True, help="serial port, e.g. COM3")
    ap.add_argument("--out", default="screen.png", help="PNG to write (default screen.png)")
    ap.add_argument("--scale", type=int, default=2, help="enlarge the picture (default 2)")
    ap.add_argument("--pause", type=float, default=0.6, help="seconds after each command")
    ap.add_argument("commands", nargs="*")
    a = ap.parse_args()

    import serial
    s = serial.Serial(a.port, 115200, timeout=5)
    time.sleep(0.8)
    s.reset_input_buffer()
    for c in a.commands:
        if c.startswith("wait:"):
            time.sleep(float(c[5:]))
            continue
        s.write((c + "\n").encode())
        time.sleep(a.pause)
    for l in s.read_all().decode(errors="replace").splitlines():
        if l.strip():
            print(l.rstrip())

    s.write(b"SHOT\n")
    t0 = time.time()
    while True:  # skip log lines until the header
        if time.time() - t0 > 10:
            sys.exit("the board didn't answer SHOT (is the new firmware flashed? is another program using the port?)")
        l = s.readline().decode(errors="replace").strip()
        if l.startswith("SHOT "):
            w, h = map(int, l.split()[1:3])
            break
    need = w * h * 2
    data = bytearray()
    while len(data) < need:
        part = s.read(need - len(data))
        if not part:
            sys.exit(f"screenshot cut off at {len(data)} of {need} bytes")
        data += part
    s.close()
    write_png(a.out, w, h, data, max(1, a.scale))
    print(f"saved {a.out} ({w}x{h}, x{a.scale})")


if __name__ == "__main__":
    main()
