#!/usr/bin/env python3
"""Copy a few songs onto Tama's SD card over USB, to try the music player without a card reader.

The first big load goes on with a card reader (spec 20.4); this is for testing. It sends a local
copy of the music server's folder (same layout as the card's /music): manifest.json,
playlists.json, tracks.tsv, playlists/*.m3u, and whatever tracks/ and art/ files are in it.

    python tools/sd/music_upload.py --port COM3 --src tools/emu/tama/sdcard/music
"""
import argparse, os, sys, time


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", required=True)
    ap.add_argument("--src", required=True, help="a folder laid out like the card's /music")
    a = ap.parse_args()
    files = []
    for root, _dirs, names in os.walk(a.src):
        for n in names:
            if n.endswith(".part") or n in ("index.html", "status.json", "problems.json"):
                continue
            full = os.path.join(root, n)
            rel = os.path.relpath(full, a.src).replace(os.sep, "/")
            files.append((rel, full))
    files.sort(key=lambda f: (f[0] == "manifest.json", f[0]))   # the manifest last, as the nightly sync does

    import serial  # pyserial
    s = serial.Serial(a.port, 115200, timeout=10)
    time.sleep(1.0)
    s.reset_input_buffer()

    def expect(*ok):  # skip the app's own log lines, wait for a protocol answer
        t0 = time.time()
        while time.time() - t0 < 20:
            l = s.readline().decode(errors="replace").strip()
            if l in ok or l == "ERR":
                return l
        raise SystemExit("the board stopped answering")

    total = sum(os.path.getsize(f) for _, f in files)
    sent, t0 = 0, time.time()
    for i, (rel, full) in enumerate(files, 1):
        blob = open(full, "rb").read()
        if not blob:
            continue
        for _ in range(3):
            s.write(f"PUT /music/{rel} {len(blob)}\n".encode())
            if expect("OK") != "OK":
                continue
            ok = True
            for k in range(0, len(blob), 4096):
                s.write(blob[k:k + 4096])
                if expect("#") != "#":
                    ok = False
                    break
            if ok and expect("DONE") == "DONE":
                break
            print(f"  retrying {rel}")
        else:
            raise SystemExit(f"{rel}: failed 3 times")
        sent += len(blob)
        if i % 20 == 0 or i == len(files) or len(blob) > 1e6:
            print(f"  {i}/{len(files)}  {sent / 1e6:.1f}/{total / 1e6:.1f} MB  {sent / max(time.time() - t0, .1) / 1e3:.0f} KB/s", flush=True)
    print("done")


if __name__ == "__main__":
    sys.exit(main())
