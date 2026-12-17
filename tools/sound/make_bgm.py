#!/usr/bin/env python3
"""Background music (decision 113): tools/sound/bgm.json's loops -> /bgm/<key>.bgm for the card.

Each loop is downloaded from OpenGameArt (all CC0) into a cache folder, then mixed to mono, resampled
to 22,050 Hz, trimmed of the encoder's silence at each end (so it loops without a gap), and set to
about the same loudness as the others. The file: "TBGM", then the rate, the loop start and the
length in samples (uint32 each), then 16-bit samples. Previews (.ogg, as heard) go to --preview.

From MSYS2 UCRT64 (needs python-soundfile and python-numpy):
    python3 tools/sound/make_bgm.py --cache DIR --out DIR [--preview DIR] [key ...]
Then copy the .bgm files to the card's /bgm/ (tools/sd/sd_upload.py --bgm DIR) and the emulator's sdcard/bgm/.
"""
import argparse, json, os, struct, sys, urllib.parse, urllib.request
import numpy as np
import soundfile as sf

HERE = os.path.dirname(os.path.abspath(__file__))
RATE = 22050
TARGET_RMS = 3000      # the firmware plays it at up to about a third of this at Music 10
MAX_PEAK = 24000
SILENT = 10 ** (-55 / 20)
MAX_TRIM = 0.06        # seconds: an MP3 encoder's padding (other formats are left whole)


def lowpass(x, rate, cut):
    taps = 127
    n = np.arange(taps) - (taps - 1) / 2
    h = np.sinc(2 * cut / rate * n) * np.hamming(taps)
    return np.convolve(x, h / h.sum(), mode='same')


def convert(path, trim):
    d, r = sf.read(path, dtype='float64', always_2d=True)
    m = d.mean(axis=1)
    if r != RATE:
        m = lowpass(m, r, 10000)
        t = np.arange(int(len(m) * RATE / r)) * (r / RATE)
        m = np.interp(t, np.arange(len(m)), m)
    a = np.abs(m)
    loud = np.nonzero(a > SILENT * max(a.max(), 1e-9))[0]
    lead = min(loud[0], int(RATE * MAX_TRIM)) if trim else 0
    tail = min(len(m) - 1 - loud[-1], int(RATE * MAX_TRIM)) if trim else 0
    m = m[lead:len(m) - tail]
    rms = np.sqrt((m ** 2).mean()) * 32767
    g = min(TARGET_RMS / rms, MAX_PEAK / (np.abs(m).max() * 32767))
    return np.clip(np.round(m * 32767 * g), -32768, 32767).astype(np.int16), lead, tail


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--cache', required=True, help='where the downloads go (kept, so a rerun fetches nothing)')
    ap.add_argument('--out', required=True)
    ap.add_argument('--preview', help='also .ogg previews here, at the level heard at Music 5')
    ap.add_argument('--list', help='another list in bgm.json\'s form (options to try), in place of bgm.json')
    ap.add_argument('keys', nargs='*')
    a = ap.parse_args()
    loops = {k: v for k, v in json.load(open(a.list or os.path.join(HERE, 'bgm.json'), encoding='utf-8')).items() if not k.startswith('_')}
    os.makedirs(a.cache, exist_ok=True)
    os.makedirs(a.out, exist_ok=True)
    if a.preview:
        os.makedirs(a.preview, exist_ok=True)
    total = 0
    for key in a.keys or loops:
        v = loops[key]
        ext = v['file'].rsplit('.', 1)[-1].lower()
        src = os.path.join(a.cache, f'{key}.{ext}')
        if not os.path.exists(src):
            urllib.request.urlretrieve('https://opengameart.org/sites/default/files/' + urllib.parse.quote(urllib.parse.unquote(v['file'])), src)
        s, lead, tail = convert(src, ext == 'mp3')
        with open(os.path.join(a.out, key + '.bgm'), 'wb') as f:
            f.write(b'TBGM' + struct.pack('<III', RATE, 0, len(s)))
            f.write(s.tobytes())
        total += 16 + len(s) * 2
        if a.preview:
            x = s.astype(np.float64) * 0.15 / 32768
            with sf.SoundFile(os.path.join(a.preview, key + '.ogg'), 'w', RATE, 1, format='OGG', subtype='VORBIS') as o:
                for i in range(0, len(x), 4096):   # (libsndfile's Vorbis writer fails on one big write)
                    o.write(x[i:i + 4096])
        print(flush=True, end='')
        print(f'{key:12s} {len(s) / RATE:6.1f} s  {len(s) * 2 / 1e6:5.2f} MB  trimmed {lead * 1000 // RATE} + {tail * 1000 // RATE} ms  ({v["title"]}, {v["by"]})')
    print(f'{total / 1e6:.1f} MB -> {a.out}')


main()
