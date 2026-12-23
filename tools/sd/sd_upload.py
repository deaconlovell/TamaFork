#!/usr/bin/env python3
"""Put the pet sprites on Tama's SD card, or into a folder for the emulator.

The sprites come from upstream's packs in web/: the HD paintings (web/hd/*.pak.gz)
first, then the drawn pixel art (web/sprites-*.pak) for any species or stage the
HD set lacks. Real animals (dex 1-325) and fantasy legends (326-385) are taken; memes are not.

    python tools/sd/sd_upload.py --out tools/emu/tama/sdcard     # for the emulator
    python tools/sd/sd_upload.py --port COM3                      # over USB to the board
    python tools/sd/sd_upload.py --port COM3 --bgm DIR            # the background music (make_bgm.py's .bgm files)
    python tools/sd/sd_upload.py --port COM3 --fonts DIR          # the e-reader's fonts (tools/fontgen's output)
    python tools/sd/sd_upload.py --port COM3 --emoji DIR          # emoji.bin (tools/fonts/make_emoji.py) to /fonts
    python tools/sd/sd_upload.py --port COM3 --dict DIR           # the dictionary, en.tdx (the nightly sync does this later)
    python tools/sd/sd_upload.py --port COM3 --catalog DIR        # catalog.tsv, catalog.json and thumbs/*.565 (the same)

Over USB it first asks the board what is already on the card and skips files that
are there at the right size, so an interrupted run picks up where it stopped.
Pictures with redrawn key poses in tools/art/sprite-redraw are rebuilt from them (redraw_build.py),
then pictures listed in chunky.txt are resized on the way (chunky_apply.py). A resized file
is the same size as before, so send changed ones again with --force, e.g. --force c001 j037.
"""
import argparse, glob, gzip, os, re, struct, sys, time

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
MAX_DEX = 385
NAME_RE = re.compile(r"^animals/([cjp])(s?)(\d{3})\.bin$")


def read_pak(path):
    data = open(path, "rb").read()
    if path.endswith(".gz"):
        data = gzip.decompress(data)
    if data[:4] != b"TPAK":
        raise SystemExit(f"{path}: not a TPAK file")
    (count,) = struct.unpack_from("<H", data, 4)
    p, entries = 6, []
    for _ in range(count):
        n = data[p]; p += 1
        name = data[p:p + n].decode(); p += n
        (size,) = struct.unpack_from("<I", data, p); p += 4
        entries.append((name, size))
    for name, size in entries:
        yield name, data[p:p + size]
        p += size


SWAP = [("animals/j055.bin", "animals/p055.bin"), ("animals/c195.bin", "animals/j195.bin")]


def wanted(name):
    m = NAME_RE.match(name)
    return bool(m) and not m.group(2) and 1 <= int(m.group(3)) <= MAX_DEX  # no shiny files


def collect():
    files = {}
    for pak in sorted(glob.glob(os.path.join(ROOT, "web", "hd", "*.pak.gz"))):
        for name, blob in read_pak(pak):
            if wanted(name):
                files[name] = blob
    hd = len(files)
    for pak in sorted(glob.glob(os.path.join(ROOT, "web", "sprites-*.pak"))):
        for name, blob in read_pak(pak):
            if wanted(name) and name not in files:
                files[name] = blob
    # creature 55's adult and little guy, and 195's baby and little guy, were the wrong way round (sprite reviews)
    for a, b in SWAP:
        if a in files and b in files:
            files[a], files[b] = files[b], files[a]
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import chunky_apply, fill_holes, redraw_build
    # pictures redrawn with PixelLab (4 key poses each, kept out of git) are rebuilt from their keys
    keydir = os.path.join(ROOT, "tools", "art", "sprite-redraw")
    from concurrent.futures import ProcessPoolExecutor
    base = {name: name[len("animals/"):-len(".bin")] for name in sorted(files)}
    redrawn = [n for n in base if os.path.exists(os.path.join(keydir, "new_%s_0.png" % base[n]))]
    chunky = sorted(chunky_apply.picked() & files.keys())
    with ProcessPoolExecutor(6) as pool:   # one at a time this took over a minute
        files.update(zip(redrawn, pool.map(redraw_build.build, [files[n] for n in redrawn],
                                           [keydir] * len(redrawn), [base[n] for n in redrawn])))
        files.update(zip(chunky, pool.map(chunky_apply.apply, [files[n] for n in chunky])))
    for f in fill_holes.FILL:
        if f"animals/{f}.bin" in files:
            files[f"animals/{f}.bin"] = fill_holes.apply(files[f"animals/{f}.bin"])
    print(f"{len(redrawn)} redrawn (tools/art/sprite-redraw)")
    print(f"{len(chunky)} resized (chunky.txt)")
    print(f"{len(files)} files ({hd} HD, {len(files) - hd} pixel art), "
          f"{sum(map(len, files.values())) / 1e6:.0f} MB")
    return files


def to_folder(files, out):
    os.makedirs(os.path.join(out, "animals"), exist_ok=True)
    for name, blob in files.items():
        with open(os.path.join(out, name), "wb") as f:
            f.write(blob)
    print(f"written to {out}/animals")


def to_board(files, port, force=(), folder="animals"):
    import serial  # pyserial
    s = serial.Serial(port, 115200, timeout=10)
    time.sleep(1.0)
    s.reset_input_buffer()

    def line():
        t0 = time.time()
        while time.time() - t0 < 15:
            l = s.readline().decode(errors="replace").strip()
            if l:
                return l
        raise SystemExit("the board stopped answering")

    def expect(*ok):  # skip the app's own log lines, wait for a protocol answer
        while True:
            l = line()
            if l in ok or l == "ERR":
                return l

    s.write(b"LS\n" if folder == "animals" else f"LS /{folder}\n".encode())
    have = {}
    while True:
        l = line()
        if l == "DONE":
            break
        parts = l.split()
        if len(parts) == 2 and parts[1].isdigit():
            have[folder + "/" + parts[0].split("/")[-1]] = int(parts[1])
    force = {"animals/%s.bin" % f for f in force}
    todo = [(n, b) for n, b in sorted(files.items()) if have.get(n) != len(b) or n in force]
    total = sum(len(b) for _, b in todo)
    print(f"{len(files) - len(todo)} already on the card; sending {len(todo)} files, {total / 1e6:.0f} MB")

    sent, t0 = 0, time.time()
    for i, (name, blob) in enumerate(todo, 1):
        for attempt in range(3):
            s.write(f"PUT /{name} {len(blob)}\n".encode())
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
            print(f"  retrying {name}")
        else:
            raise SystemExit(f"{name}: failed 3 times")
        sent += len(blob)
        rate = sent / max(time.time() - t0, 0.1)
        left = (total - sent) / rate if rate else 0
        if i % 10 == 0 or i == len(todo):
            print(f"  {i}/{len(todo)}  {sent / 1e6:.0f}/{total / 1e6:.0f} MB  "
                  f"{rate / 1e3:.0f} KB/s  about {left / 60:.0f} min left", flush=True)
    print("all sprites are on the card" if folder == "animals" else f"all of /{folder} is on the card")


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    g = ap.add_mutually_exclusive_group(required=True)
    g.add_argument("--out", help="write into this folder (it gets an animals/ inside)")
    g.add_argument("--port", help="send to the board on this serial port, e.g. COM3")
    ap.add_argument("--bgm", metavar="DIR", help="send the background music's .bgm files from DIR to /bgm (with --port or --out)")
    ap.add_argument("--books", metavar="DIR", help="send .tbk books from DIR to /books/lib (testing; borrowing does this over Wi-Fi)")
    ap.add_argument("--dict", metavar="DIR", help="send the dictionary (en.tdx) from DIR to /books/dict (testing; the nightly sync does this)")
    ap.add_argument("--catalog", metavar="DIR", help="send the library's catalog.tsv, catalog.json and thumbs/ from DIR to /books (testing; the nightly sync does this)")
    ap.add_argument("--emoji", metavar="DIR", help="send emoji.bin (tools/fonts/make_emoji.py) from DIR to /fonts (with --port or --out)")
    ap.add_argument("--fonts", metavar="DIR", help="send tools/fontgen's .tfn files from DIR to /books/fonts (with --port or --out)")
    ap.add_argument("--force", nargs="*", default=[], metavar="FILE",
                    help="send these again even if the card has them, e.g. c001 j037 (with --port)")
    a = ap.parse_args()
    extra = []   # (card folder, local folder, file ending)
    if a.bgm: extra.append(("bgm", a.bgm, ".bgm"))
    if a.books: extra.append(("books/lib", a.books, ".tbk"))
    if a.dict: extra.append(("books/dict", a.dict, ".tdx"))
    if a.catalog:
        extra.append(("books/thumbs", os.path.join(a.catalog, "thumbs"), ".565"))
        extra.append(("books", a.catalog, (".tsv", ".json")))   # last: the catalog only once its covers are there
    if a.emoji: extra.append(("fonts", a.emoji, "emoji.bin"))
    if a.fonts:   # tools/fontgen's output, custom/<name>/ folders included
        for root, _, names in sorted(os.walk(a.fonts)):
            rel = os.path.relpath(root, a.fonts).replace(os.sep, "/")
            extra.append(("books/fonts" + ("" if rel == "." else "/" + rel), root, ".tfn"))
    if extra:
        for folder, src, end in extra:
            files = {folder + "/" + f: open(os.path.join(src, f), "rb").read() for f in sorted(os.listdir(src)) if f.endswith(end)}
            if not files: continue
            if a.out:
                os.makedirs(os.path.join(a.out, folder), exist_ok=True)
                for n, b in files.items():
                    open(os.path.join(a.out, n), "wb").write(b)
                print(f"{len(files)} files written to {a.out}/{folder}")
            else:
                to_board(files, a.port, a.force, folder=folder)
        sys.exit(0)
    files = collect()
    to_folder(files, a.out) if a.out else to_board(files, a.port, a.force)
