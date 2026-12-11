"""Makes the music player's test card: tests/sd/music, laid out as the music server publishes it
(spec 20.4), with three short tones as the songs. Needs lame (MSYS2: pacman -S mingw-w64-ucrt-x86_64-lame).

    python tools/emu/tama/tests/make_music.py
"""
import json, math, os, struct, subprocess, sys, wave, zlib

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "sd", "music")
SONGS = [  # id, title, artist, album, Hz, seconds
    ("0aToneA0000000000000aa", "Low Tone", "Test Band", "alb1", 330, 3),
    ("1bToneB0000000000000bb", "Middle Tone", "Beyoncé", "alb1", 440, 2),
    ("2cToneC0000000000000cc", "High Tone “Live”", "Test Band", "alb2", 660, 2),
]
MISSING = ("3dNotYet000000000000dd", "Not Downloaded Yet", "Nobody", "alb2", 0, 200)


def tone(path, hz, secs):
    wav = path + ".wav"
    with wave.open(wav, "wb") as w:
        w.setnchannels(2); w.setsampwidth(2); w.setframerate(44100)
        frames = bytearray()
        for i in range(44100 * secs):
            v = int(12000 * math.sin(2 * math.pi * hz * i / 44100))
            frames += struct.pack("<hh", v, v)
        w.writeframes(bytes(frames))
    subprocess.run(["lame", "--quiet", "-b", "128", "--cbr", "--tt", "tone", wav, path], check=True)
    os.remove(wav)


def main():
    os.makedirs(os.path.join(OUT, "playlists"), exist_ok=True)
    os.makedirs(os.path.join(OUT, "art"), exist_ok=True)
    rows = []
    for sid, title, artist, album, hz, secs in SONGS:
        d = os.path.join(OUT, "tracks", sid[:2].lower())
        os.makedirs(d, exist_ok=True)
        p = os.path.join(d, sid + ".mp3")
        tone(p, hz, secs)
        data = open(p, "rb").read()
        rows.append([sid, f"tracks/{sid[:2].lower()}/{sid}.mp3", str(len(data)), "%08x" % zlib.crc32(data), str(secs), "0.00", album, title, artist, "Tones"])
    rows.sort()
    with open(os.path.join(OUT, "tracks.tsv"), "w", encoding="utf-8", newline="\n") as f:
        f.write("#id\tpath\tsize\tcrc32\tduration\tgain_db\talbum_id\ttitle\tartist\talbum\n")
        for r in rows:
            f.write("\t".join(r) + "\n")
    # album 1's art: a pink-to-gold square; album 2 has none
    px = bytearray()
    for y in range(120):
        for x in range(120):
            r, g, b = 250, 120 + x, 170 - y
            px += struct.pack("<H", ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3))
    open(os.path.join(OUT, "art", "alb1.565"), "wb").write(bytes(px))

    def m3u(name, songs):
        out = ["#EXTM3U", f"#PLAYLIST:{name}"]
        for sid, title, artist, *_rest in songs:
            secs = _rest[-1]
            out += [f"#EXTINF:{secs},{artist} - {title}", f"../tracks/{sid[:2].lower()}/{sid}.mp3"]
        return "\n".join(out) + "\n"

    lists = [("Zebra Songs", "zebra-songs", SONGS[::-1]), ("tree sap ", "tree-sap", SONGS + [MISSING]),
             ("Café Mix", "cafe-mix", [MISSING, SONGS[1]]), ("Empty", "empty", [])]
    meta = []
    for name, slug, songs in lists:
        open(os.path.join(OUT, "playlists", slug + ".m3u"), "w", encoding="utf-8", newline="\n").write(m3u(name, songs))
        meta.append({"name": name, "slug": slug, "count": len(songs), "snapshot": "x"})
    open(os.path.join(OUT, "playlists.json"), "w", encoding="utf-8", newline="\n").write(json.dumps(meta, ensure_ascii=False, indent=1) + "\n")
    man = {"schema": 1, "version": 7, "tracks": {"count": len(SONGS), "file": "tracks.tsv"},
           "playlists": {"count": len(lists), "file": "playlists.json"}, "art": {"size": 120, "format": "rgb565le", "dir": "art"}}
    open(os.path.join(OUT, "manifest.json"), "w", encoding="utf-8", newline="\n").write(json.dumps(man, indent=1) + "\n")
    print("made", OUT)


if __name__ == "__main__":
    sys.exit(main())
