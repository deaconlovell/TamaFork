#!/usr/bin/env python3
"""The zoom's whooshes (decision 110): soft noise through a sweeping filter, swelling and fading.

The sound chip's noise is all-or-nothing, which sounds crunchy; this is smooth noise instead, made
once here and played as a recording. Zooming in sweeps up, zooming out sweeps down.

From MSYS2 UCRT64:
    python3 tools/sound/make_whoosh.py            the chosen style into tools/sound/sfx/, then run make_sfx.py
    python3 tools/sound/make_whoosh.py --all DIR  every style into DIR, to listen to
"""
import os, sys
import numpy as np
import soundfile as sf

RATE = 44100
HERE = os.path.dirname(os.path.abspath(__file__))
CHOSEN = 'breeze'

# name: (ms, low Hz, high Hz, filter Q, where the swell peaks 0..1, a soft tone's level (0 = none))
STYLES = {
    'air':    (300, 300, 1800, 0.8, 0.62, 0.0),
    'deep':   (360, 140, 900, 1.0, 0.58, 0.0),
    'breeze': (320, 450, 2600, 0.6, 0.62, 0.12),
}


def whoosh(style, up, seed=7):
    ms, lo, hi, q, peak, tone = STYLES[style]
    n = int(RATE * ms / 1000)
    t = np.arange(n) / n
    rng = np.random.default_rng(seed)
    noise = rng.standard_normal(n)
    # the filter's centre slides between lo and hi (evenly to the ear: on a log scale)
    p = t if up else 1 - t
    fc = lo * (hi / lo) ** p
    # a state-variable band-pass, sweeping
    out = np.zeros(n)
    low = band = 0.0
    damp = 1.0 / q
    for i in range(n):
        f = 2 * np.sin(np.pi * fc[i] / RATE)
        high = noise[i] - low - damp * band
        band += f * high
        low += f * band
        out[i] = band
    # takes the edge off the hiss: a gentle low-pass at about 4 kHz
    a = np.exp(-2 * np.pi * 4000 / RATE)
    y = 0.0
    for i in range(n):
        y = (1 - a) * out[i] + a * y
        out[i] = y
    # the swell: rises to its peak, then dies away (a zoom in arrives late; a zoom out leaves early)
    pk = peak if up else 1 - peak
    env = np.where(t < pk, np.sin(np.pi / 2 * t / pk) ** 2, np.cos(np.pi / 2 * (t - pk) / (1 - pk)) ** 2)
    out *= env
    out /= np.abs(out).max()
    if tone:   # an octave's glide under it, a sine (no square-wave edge)
        f0 = 220 * 2 ** p
        out += tone * np.sin(2 * np.pi * np.cumsum(f0) / RATE) * env
    return out / np.abs(out).max() * 0.9


def asHeard(x):   # as loud as make_sfx.py makes it, at Settings > Sounds 5
    rms, pk = np.sqrt((x ** 2).mean()) * 32767, np.abs(x).max() * 32767
    return x * 32767 * min(4000 / rms, 18000 / pk) * 0.5


def main():
    if len(sys.argv) >= 3 and sys.argv[1] == '--all':
        d = sys.argv[2]
        os.makedirs(d, exist_ok=True)
        for s in STYLES:
            for up in (True, False):
                y = asHeard(whoosh(s, up))
                sf.write(os.path.join(d, f'zoom-{"in" if up else "out"}-{s}.wav'), np.round(y).astype(np.int16), RATE, subtype='PCM_16')
        print(f'{len(STYLES) * 2} whooshes -> {d}')
        return
    for up in (True, False):
        path = os.path.join(HERE, 'sfx', f'zoom {"in" if up else "out"}.wav')
        sf.write(path, whoosh(CHOSEN, up), RATE, subtype='PCM_16')
    print(f'"{CHOSEN}" -> tools/sound/sfx/zoom in.wav, zoom out.wav (now run make_sfx.py)')


main()
