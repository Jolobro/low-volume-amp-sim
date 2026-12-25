#!/usr/bin/env python3
"""Builds the Twin Reverb's voice and speakers without any recording of a Twin.

usage: derive_twin.py "DELUXE REVERB.ffp" Amps/twin.json

The Deluxe Reverb and the Twin Reverb are both Fender's AB763 circuit. On the Vibrato channel
the first stage, reverb mixer and phase inverter input use the same parts, so a recording of a
Deluxe Reverb already holds most of a Twin (and your mic and room). What differs is worked out
from the two drawings and added to it:

    Middle     a 10k pot in the Twin, a fixed 6.8k in the Deluxe
    Bright     the Deluxe has 47 pF across its volume pot all the time; the Twin's is on a switch
    Output     the Twin has more feedback, so its speakers' impedance changes the sound less

The Deluxe is a '65 Reissue, whose stock speaker is the Jensen C12K. That's also the '65 Twin
Reissue's, so it is the first speaker and needs no change. The others are stored as the published
difference from it, levelled to the same loudness (like derive_speaker.py). Part values match
Source/ToneStack.cpp; "AmpTool tone" checks it against this file's stack.

The voice itself is left open on top: everything that rolls off the treble is replaced by one high
cut, the closest match to it. That's the High Cut knob's default, so the amp loads with the roll-off
but turning the knob up really does open it.

With no arguments it prints the stack's response at a few settings, for that check.
"""
import json
import math
import os
import sys

from derive_channel import FREQS, bell_db, fit_bells, loudness, voice_db
from ffp_to_json import convert

HERE = os.path.dirname(os.path.abspath(__file__))
VOICE_BELLS = 3
SPEAKER_BELLS, CLOSE_ENOUGH = range(8, 13), 1.2  # the fewest that come within this many dB

# Name in the menu, and the curve it uses. Their order is fixed once released.
SPEAKERS = [("Jensen C12K", "Jensen C12K"), ("Jensen C12N", "Jensen C12N"), ("Celestion V-Type", "V-Type"), ("Jensen N12K", "Jensen N12K"),
            ("Vintage 30", "Vintage 30")]

# Output impedance as a multiple of the speakers' nominal impedance, estimated from the drawings.
# Deluxe: two 6V6GTs into 6.6k, with 820 and 47 ohms of feedback (about 7 dB). Twin: four 6L6GCs
# into 2k, with 820 and 100 ohms (about 11 dB).
DELUXE_SOURCE, TWIN_SOURCE = 0.8, 0.4


def db(x):
    return 20 * math.log10(abs(x))


def par(*z):
    return 1 / sum(1 / x for x in z)


def taper(rotation, middle):
    """A log pot that reaches 'middle' of its resistance at half rotation."""
    k = ((1 - middle) / middle) ** 2
    return min(max((k ** rotation - 1) / (k - 1), 1e-4), 1 - 1e-4)


# ---- Electronics -------------------------------------------------------------------

def stack_db(f, treble=0.5, middle=0.5, bass=0.5, fixed_middle=None):
    """Nodal solution of the AB763 tone stack, in volts across the volume pot."""
    s = 2j * math.pi * f
    source, slope, load = 38.3e3, 100e3, 1e6  # 7025 (62k) in parallel with its 100k plate resistor
    c_treble, c_bass, c_mid = 250e-12, 0.1e-6, 0.047e-6
    t, b, m = taper(treble, 0.3), taper(bass, 0.1), taper(middle, 0.3)
    top, bottom = 250e3 * (1 - t), 250e3 * t
    # Unknowns: P plate, W wiper, B top of bass pot, M after the slope resistor, D top of middle pot.
    g = [[0j] * 6 for _ in range(5)]

    def link(i, j, y):
        g[i][i] += y
        if j is not None:
            g[j][j] += y
            g[i][j] -= y
            g[j][i] -= y

    p, w, bb, mm, d = range(5)
    g[p][p] += 1 / source
    g[p][5] = 1 / source
    link(p, w, 1 / (1 / (s * c_treble) + top))
    link(w, bb, 1 / bottom)
    link(w, None, 1 / load)
    link(p, mm, 1 / slope)
    link(mm, bb, s * c_bass)
    link(mm, d, s * c_mid)
    link(bb, d, 1 / (250e3 * b))
    link(d, None, 1 / (fixed_middle or 10e3 * m))
    for i in range(5):
        pivot = max(range(i, 5), key=lambda r: abs(g[r][i]))
        g[i], g[pivot] = g[pivot], g[i]
        for r in range(5):
            if r != i:
                k = g[r][i] / g[i][i]
                g[r] = [x - k * y for x, y in zip(g[r], g[i])]
    return db(g[w][5] / g[w][w])


def bright_db(f, farads, volume=0.5):
    """A capacitor from the top of the volume pot to its wiper. 70k is the tone stack's own impedance."""
    s = 2j * math.pi * f
    lower = 1e6 * taper(volume, 0.1)
    upper, source = 1e6 - lower, 70e3
    return db((1 + s * upper * farads) / (1 + s * farads * upper * (source + lower) / (1e6 + source)))


# ---- Speakers ----------------------------------------------------------------------

def coil(f, p):
    """Impedance of an 8 ohm speaker: coil resistance, cone resonance, and a lossy inductance. Two more
    numbers are the ohms and farads of any horns beside it."""
    re, res, fs, qms, k, n, *horns = p
    z = re + res / (1 + 1j * qms * (f / fs - fs / f)) + k * (1j * f / 1000) ** n
    return par(z, horns[0] + 1 / (2j * math.pi * f * horns[1])) if horns else z


def fit_coil(freqs, ohms, start):
    """Coordinate search on log error: six well-separated parameters, so nothing cleverer is needed."""
    def cost(p):
        return sum(math.log(abs(coil(f, p)) / z) ** 2 for f, z in zip(freqs, ohms) if 40 <= f <= 12000)
    p, step = list(start), [0.2] * 6
    best = cost(p)
    for _ in range(400):
        for i in range(6):
            for sign in (1, -1):
                q = p[:]
                q[i] *= math.exp(sign * step[i])
                c = cost(q)
                if c < best:
                    p, best = q, c
                    break
            else:
                step[i] *= 0.7
    return p, math.sqrt(best / len(freqs))


def drive_db(f, p, source):
    """How the amp's output impedance (x 8 ohms) changes the voltage across the speaker."""
    z = coil(f, p)
    return db(z / (z + 8 * source)) - db(8 / (8 + 8 * source))


def resonance_db(f, fs, q):
    """A cone in a large baffle: a second-order high-pass."""
    x = f / fs
    return db(x * x / (1 - x * x + 1j * x / q))


def load_speakers():
    """Response at FREQS and fitted impedance of each."""
    jensen = json.load(open(os.path.join(HERE, "jensen_curves.json"), encoding="utf-8"))
    celestion = json.load(open(os.path.join(HERE, "celestion_curves.json"), encoding="utf-8"))
    grid = [20 * 1000 ** (i / 120) for i in range(121)]

    def at(values, f):
        x = 40 * math.log10(f / 20)
        i = min(int(x), 119)
        return values[i] + (values[i + 1] - values[i]) * (x - i)

    out = {}
    for name in ("Jensen C12N", "Jensen C12K", "Jensen N12K", "Jensen C8R"):
        coil_fit, error = fit_coil(grid, jensen[name]["ohms"], [6.3, 40, 113, 7, 6, 0.65])
        print(f"{name} impedance fit: Re {coil_fit[0]:.2f}, peak +{coil_fit[1]:.0f} ohms at {coil_fit[2]:.0f} Hz, "
              f"Q {coil_fit[3]:.1f}, rms error {100 * error:.1f}%")
        # Their test baffle shows up in every curve: take its dip at 400 Hz out, and below 200 Hz, where
        # it's too small to hold the bass, use the cone's own resonance.
        re, res, fs, qms = coil_fit[:4]
        qts = qms * re / (re + res)

        def response(f):
            f_safe = max(f, 200.0)
            return at(jensen[name]["spl"], f_safe) - at(jensen["baffle"], f_safe) + resonance_db(min(f, 200.0), fs, qts) - resonance_db(200.0, fs, qts)

        out[name] = ([response(f) for f in FREQS], coil_fit)
    # Celestion publishes the 75 Hz resonance but no impedance curve, so the rest is the C12N's.
    typical = out["Jensen C12N"][1][:]
    typical[2] = 75.0
    out["V-Type"] = (celestion["V-Type"], typical)
    v30 = typical[:]
    v30[0] = 7.3  # its published coil resistance
    out["Vintage 30"] = (celestion["Vintage 30"], v30)
    a_type = typical[:]
    a_type[0] = 6.2  # likewise
    out["A-Type"] = (celestion["A-Type"], a_type)
    return out


# ---- Putting it together -----------------------------------------------------------

def smooth(curve, low=45.0, high=16000.0):
    """As in derive_speaker.py: light through the midrange, heavier above 5 kHz. From 8 to 11 kHz it
    fades out: up there these speakers are 25 dB down and their curves are mostly ripple."""
    curve = [v * min(max(math.log2(11000 / f) / math.log2(11 / 8), 0.0), 1.0) for f, v in zip(FREQS, curve)]
    out = []
    for f0 in FREQS:
        width = 0.1 + 0.15 * min(max(math.log2(f0 / 4000), 0.0), 1.0)
        total = weight = 0.0
        for f, v in zip(FREQS, curve):
            if low <= f <= high:
                w = math.exp(-0.5 * (math.log2(f / f0) / width) ** 2) + 1e-30
                total += w * v
                weight += w
        out.append(total / weight)
    return out


def open_up(base, changes, rolloff):
    """base's bands plus 'changes', with base's treble roll-off and 'rolloff' turned into one high cut."""
    wanted = [voice_db(base, f) + c + r for f, c, r in zip(FREQS, changes, rolloff)]
    bells, _ = fit_bells(changes, VOICE_BELLS)
    bands = [b for b in base["bands"] if b["type"] != "highCut" and not (b["freq"] > 5000 and b.get("gain", 0) < 0)] + bells
    used = [i for i, f in enumerate(FREQS) if 300 < f < 13000]
    best = None
    for slope in (6, 12, 18, 24):
        for step in range(121):
            cut = {"type": "highCut", "freq": round(2500 * 2 ** (step / 48), 4), "q": 1.0, "slope": slope}
            error = [voice_db({"outputGainDb": 0, "bands": bands + [cut]}, FREQS[i]) - wanted[i] for i in used]
            mean = sum(error) / len(error)
            rms = math.sqrt(sum((e - mean) ** 2 for e in error) / len(error))
            if best is None or rms < best[0]:
                best = rms, max(abs(e - mean) for e in error), cut
    rms, worst, cut = best
    print(f"high cut {cut['freq']:.0f} Hz, {cut['slope']} dB/oct replaces the roll-off: rms {rms:.2f} dB, max {worst:.2f} dB")
    return [b for b in bands if b["type"] == "lowCut"] + [cut] + [b for b in bands if b["type"] == "bell"]


def speaker_options(curves, voice, source, script, close_enough=CLOSE_ENOUGH):
    """SPEAKERS for an amp recorded with the first of them: the others as the change from it, levelled to match."""
    first, first_coil = curves[SPEAKERS[0][1]]
    speakers = [{"name": SPEAKERS[0][0]}]
    for name, key in SPEAKERS[1:]:
        curve, coil_fit = curves[key]
        change = smooth([b - a for a, b in zip(first, curve)])
        change = [c + drive_db(f, coil_fit, source) - drive_db(f, first_coil, source) for f, c in zip(FREQS, change)]
        print(f"\n{name}:")
        for count in SPEAKER_BELLS:
            bells, offset = fit_bells(change, count, gain_weight=0.05)
            if all(abs(offset + sum(bell_db(f, b["freq"], b["q"], b["gain"]) for b in bells) - c) < close_enough for f, c in zip(FREQS, change)):
                break
        else:
            sys.exit(f"couldn't fit {name} closely enough")
        # Speakers with a different balance suit different guitars, so: the average of a bright and a dark one.
        changed = {"outputGainDb": voice["outputGainDb"] + offset, "bands": voice["bands"] + bells}
        level = sum(loudness(voice, tilt) - loudness(changed, tilt) for tilt in (0.0, -6.0)) / 2
        print(f"  published curves make it {-level:+.2f} dB louder; levelled to match")
        speakers.append({"name": name, "source": f"{name} minus {SPEAKERS[0][0]}, from the makers' published responses and impedances (Tools/{script})",
                         "outputGainDb": round(offset + level, 2), "bands": bells})
        print("  " + "  ".join(f"{FREQS[i]:.0f}: {change[i] + level:+.1f}" for i in range(12, 100, 8)))
    return speakers


def main():
    if len(sys.argv) == 1:
        for k in ((0.5, 0.5, 0.5), (1, 0.5, 0), (0, 1, 1), (0.8, 0, 0.3)):
            print(k, " ".join(f"{f}:{stack_db(f, *k):.2f}" for f in (80, 400, 2000, 8000)))
        return
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    preset, amp_path = sys.argv[1:]
    amp = json.load(open(amp_path, encoding="utf-8"))
    base = convert(preset)
    curves = load_speakers()
    first, first_coil = curves[SPEAKERS[0][1]]

    parts = {"middle": [stack_db(f) - stack_db(f, fixed_middle=6.8e3) for f in FREQS],
             "bright": [-bright_db(f, 47e-12) for f in FREQS],
             "output": [drive_db(f, first_coil, TWIN_SOURCE) - drive_db(f, first_coil, DELUXE_SOURCE) for f in FREQS]}
    bands = open_up(base, [a + b for a, b in zip(parts["middle"], parts["output"])], parts["bright"])
    voice = {"source": f"{base['source']} + the differences between Fender's AB763 Twin Reverb and Deluxe Reverb circuits (Tools/derive_twin.py)",
             "outputGainDb": 0.0, "bands": bands,
             "note": "Not a recording of a Twin: a recording of a Deluxe Reverb, changed by the circuit differences. The treble roll-off is all in the high cut, so the High Cut knob can open it."}
    # As loud as the AC30, so switching amps doesn't jump.
    ac30 = json.load(open(os.path.join(HERE, "..", "Amps", "ac30.json"), encoding="utf-8"))["voices"]["refined"]
    voice["outputGainDb"] = round(loudness(ac30) - loudness(voice), 2)
    amp["voices"] = {"refined": voice}

    k = min(range(len(FREQS)), key=lambda i: abs(FREQS[i] - 500))
    print("\n  dB re 500 Hz:  Deluxe   middle   bright   output   = Twin")
    for i in range(0, len(FREQS), 6):
        row = [voice_db(base, FREQS[i]) - voice_db(base, FREQS[k])] + [c[i] - c[k] for c in parts.values()]
        print(f"  {FREQS[i]:7.0f} Hz  " + "  ".join(f"{v:+7.1f}" for v in row + [voice_db(voice, FREQS[i]) - voice_db(voice, FREQS[k])]))

    amp["speakers"] = speaker_options(curves, voice, TWIN_SOURCE, "derive_twin.py")
    with open(amp_path, "w", encoding="utf-8") as f:
        json.dump(amp, f, indent=2)
        f.write("\n")


if __name__ == "__main__":
    main()
