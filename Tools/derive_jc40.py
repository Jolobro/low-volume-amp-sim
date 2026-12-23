#!/usr/bin/env python3
"""Works out the JC-40's tone controls and Bright switch.

usage: derive_jc40.py [PRESET_DIR]

The voice itself is a recording (Normal Center | Roland JC-40.ffp, through ffp_to_json.py and
"AmpTool reduce"). This covers what moves:

    Tone       the passive network in Roland's JC-120UT service notes (2000), channel 2, the one
               with the effects. No JC-40 drawing was found; Roland says the JC-40 is based on the JC-120.
    Bright     a capacitor from the top of the volume pot to its wiper, 220 pF in that amp's older
               version. The lower the volume, the stronger it is.

With no arguments it prints both at a few settings, for "AmpTool tone" to check against. With the
folder that holds the "Bright ..." and "Normal ..." presets it finds the volume setting that explains
their difference. Part values match Source/ToneStack.cpp.
"""
import math
import os
import sys

from derive_channel import voice_db
from derive_twin import db, taper
from ffp_to_json import convert

BRIGHT_CAP, VOLUME_POT, SOURCE = 220e-12, 1e6, 68e3
VOLUME = 0.065  # found with PRESET_DIR; the pot is linear


def stack_db(f, treble=0.5, middle=0.5, bass=0.5):
    """Nodal solution, in volts at the treble wiper."""
    s = 2j * math.pi * f
    g = [[0j] * 6 for _ in range(5)]

    def link(i, j, y):
        g[i][i] += y
        if j is not None:
            g[j][j] += y
            g[i][j] -= y
            g[j][i] -= y

    # Unknowns: P drain, W wiper, B top of bass pot, M after the slope resistor, D top of middle pot.
    p, w, b, m, d = range(5)
    t, mid = min(max(treble, 1e-4), 1 - 1e-4), min(max(middle, 1e-3), 1)
    g[p][p] += 1 / 15e3  # the FET's drain resistor
    g[p][5] = 1 / 15e3
    link(p, w, 1 / (1 / (s * 150e-12) + 250e3 * (1 - t)))
    link(w, b, 1 / (250e3 * t))
    link(w, None, 1 / 714e3)  # the next stage's bias resistors
    link(p, m, 1 / 100e3)
    link(m, b, s * 0.082e-6)
    link(m, d, s * 0.047e-6)
    link(b, d, 1 / (250e3 * taper(bass, 0.15) + 1e3))
    link(d, None, 1 / (10e3 * mid))
    for i in range(5):
        pivot = max(range(i, 5), key=lambda r: abs(g[r][i]))
        g[i], g[pivot] = g[pivot], g[i]
        for r in range(5):
            if r != i:
                k = g[r][i] / g[i][i]
                g[r] = [x - k * y for x, y in zip(g[r], g[i])]
    return db(g[w][5] / g[w][w])


def bright_db(f, volume=VOLUME):
    s = 2j * math.pi * f
    lower = VOLUME_POT * volume
    zero = (VOLUME_POT - lower) * BRIGHT_CAP
    return db((1 + s * zero) / (1 + s * zero * (SOURCE + lower) / (SOURCE + VOLUME_POT)))


def smoothed(voice, f):
    total = weight = 0.0
    for i in range(-12, 13):
        octaves = 0.03 * i
        w = math.exp(-0.5 * (octaves / 0.15) ** 2)
        total += w * voice_db(voice, f * 2 ** octaves)
        weight += w
    return total / weight


def fit_volume(folder):
    freqs = [100 * 2 ** (i / 6) for i in range(40)]  # 100 Hz to 9 kHz
    for place in ("Center", "Side"):
        a, b = (convert(os.path.join(folder, f"{kind} {place} | Roland JC-40.ffp")) for kind in ("Normal", "Bright"))
        target = [smoothed(b, f) - smoothed(a, f) for f in freqs]

        def error(volume):
            e = [bright_db(f, volume) - t for f, t in zip(freqs, target)]
            offset = sum(e) / len(e)  # the presets' levels aren't matched to each other
            return math.sqrt(sum((x - offset) ** 2 for x in e) / len(e)), offset
        volume = min((v / 1000 for v in range(10, 600, 5)), key=lambda v: error(v)[0])
        print(f"{place}: volume at {10 * volume:.2f} of 10, rms {error(volume)[0]:.2f} dB, level offset {error(volume)[1]:+.2f} dB")


def main():
    if len(sys.argv) > 1:
        return fit_volume(sys.argv[1])
    hz = (80, 400, 2000, 8000)
    print("treble middle bass at", hz)
    for k in ((0.5, 0.5, 0.5), (1, 0.5, 0), (0, 1, 1), (0.8, 0, 0.3)):
        print(k, " ".join(f"{stack_db(f, *k):.2f}" for f in hz))
    print("bright", " ".join(f"{bright_db(f):.2f}" for f in hz))


if __name__ == "__main__":
    main()
