#!/usr/bin/env python3
"""Builds the Fender Hot Rod DeVille 212's clean voice and speakers without any recording of one.

usage: derive_deville.py "DELUXE REVERB.ffp" Amps/deville.json

Like derive_mesa.py: it starts from a recording of a Deluxe Reverb, which holds the mic and the
room, takes that amp's circuit off and puts the DeVille's on, both solved from their drawings:

    Preamp     Fender's 0079604000 rev. B, "Hot Rod Deluxe/DeVille III", Normal channel: both relays
               at rest, so the 250 pF that darkens the Drive channel is out, and so is the third stage
    Output     how hard each amp's feedback holds the speaker, and the DeVille's Presence control
    Speaker    Celestion A-Type (the 212 IV's, from Fender's product page) instead of the Deluxe
               Reverb's Jensen C12K

Assumed: every knob of both amps at noon, the DeVille's Reverb off, nothing in the effects loop. The
IV's "modified preamp" drawing wasn't found, so the III's circuit is used with the IV's speakers.

The drawing gives signal voltages with every knob at noon. The open-loop gain of the output stage comes
from them, and the tone stack's level is checked against them.

With no arguments it prints that check, and the tone stack's, Presence's and Bright's responses,
which "AmpTool tone" checks Source/ToneStack.cpp against.
"""
import json
import math
import os
import sys

from derive_channel import FREQS, bell_db, fit_bells, loudness, voice_db
from derive_mesa import (DELUXE_FEEDBACK, INVERTER, K, M, MU, N, OPEN_GAIN, P, RA, U, deluxe_db, fit_voice, output_db, stage, transfer)
from derive_twin import CLOSE_ENOUGH, HERE, SPEAKER_BELLS, db, load_speakers, par, smooth, taper
from ffp_to_json import convert

# Name in the menu, and the curve it uses. Their order is fixed once released.
SPEAKERS = [("Celestion A-Type", "A-Type"), ("Celestion V-Type", "V-Type"), ("Vintage 30", "Vintage 30")]

# ---- Preamp ------------------------------------------------------------------------

PLATE = par(RA, 100 * K)  # of a stage with its cathode fully bypassed
STACK_LOAD = 1.1 * M      # R8 and R27, through C3


def stack_parts(treble, middle, bass, source="p"):
    """From the second stage's plate to the treble wiper. Treble and Middle are linear ("B"), Bass is 15A."""
    t, m, b = (min(max(x, 1e-4), 1 - 1e-4) for x in (treble, middle, taper(bass, 0.15)))
    m = max(m, 1e-3)
    return [(source, "t", "c", 250 * P), ("t", "w", "r", 250 * K * (1 - t)), ("w", "b", "r", 250 * K * t),
            (source, "m", "r", 130 * K), ("m", "b", "c", 0.1 * U), ("m", "d", "c", 22 * N),
            ("b", "d", "r", 250 * K * b + 25 * K * (1 - m)), ("d", 0, "r", 25 * K * m), ("b", 0, "r", 220 * K)]


def stack_db(f, treble=0.5, middle=0.5, bass=0.5):
    """As the plugin has it: what follows is a plain resistor."""
    return db(transfer(f, [("in", "p", "r", PLATE)] + stack_parts(treble, middle, bass) + [("w", 0, "r", STACK_LOAD)], "w"))


# The third stage's plate works into its own 100k, R42, and R18 with what follows.
THIRD_LOAD = par(100 * K, 1 * M, 130 * K + par(49.7 * K, 220 * K + 470 * K))


def stages(f):
    # V1-A, with the Drive channel's pot still hanging on its plate, then Volume, loaded by R44.
    _, grid = stage(par(100 * K, 130 * K), 0)
    lower = 250 * K * taper(0.5, 0.15)
    first = transfer(f, [("in", "p", "r", PLATE), ("p", "x", "c", 1.5 * N), ("x", 0, "r", 490 * K), ("p", "n", "c", 22 * N),
                         ("n", "w", "r", 270 * K + 250 * K - lower), ("w", 0, "r", lower), ("w", 0, "r", 56 * K),
                         ("w", "g", "r", 10 * K), ("g", 0, "c", grid)], "g")
    _, grid = stage(THIRD_LOAD, 1.5 * K)
    tone = transfer(f, [("in", "p", "r", PLATE)] + stack_parts(0.5, 0.5, 0.5)
                    + [("w", "g", "r", 100 * K), ("g", "y", "c", 250 * P), ("y", 0, "r", 1 * M), ("g", 0, "c", grid)], "g")
    # V2-A to the inverter, past the preamp out, the reverb's driver and its pot, turned down.
    source, _ = stage(0, 1.5 * K)
    third = transfer(f, [("in", "p", "r", source), ("p", "n", "c", 47 * N), ("n", 0, "r", 1 * M), ("n", "o", "r", 130 * K), ("o", 0, "r", 49.7 * K),
                         ("o", "v", "c", 470 * P), ("v", 0, "r", 1 * M), ("o", "q", "r", 220 * K), ("q", 0, "r", 470 * K), ("q", 0, "c", 47 * P),
                         ("q", "g", "c", 22 * N), ("g", 0, "r", INVERTER)], "g")
    return {"volume": db(first), "tone": db(tone), "stage 3": db(third)}


def bright_db(f):
    """The Bright switch grounds 0.068 uF at the third stage's cathode, across its 1k5."""
    rc, series, cathode = 1.5 * K * 0.068 * U, RA + THIRD_LOAD, (MU + 1) * 1.5 * K
    s = 2j * math.pi * f
    return db((1 + s * rc) / (1 + s * rc * series / (series + cathode)))


# ---- Output stage ------------------------------------------------------------------

def feedback(f, presence):
    """Fraction of the 4 ohm tap's voltage, which is the two speakers', fed back. Presence is a 30C pot."""
    lower = par(4.7 * K, 25 * K * taper(1 - presence, 0.3) + 1 / (2j * math.pi * f * 0.1 * U))
    return lower / (lower + 47 * K)


# With every knob at noon the drawing has 1.20 V at TP23 and 5.53 V at the 4 ohm tap (1 kHz).
CLOSED_GAIN = 5.53 / 1.20


def open_gain():
    """The gain that gives CLOSED_GAIN once the feedback is on."""
    low, high = 1.0, 100.0
    for _ in range(60):
        middle = (low + high) / 2
        low, high = (middle, high) if abs(middle / (1 + middle * feedback(1000, 0.5))) < CLOSED_GAIN else (low, middle)
    return low


GAIN = open_gain()


def presence_db(f, presence):
    """As the plugin has it: a resistor for a load."""
    return db(1 / (1 + GAIN * feedback(f, presence)))


# ---- Putting it together -----------------------------------------------------------

def check():
    print(f"output stage: {GAIN:.2f} without feedback, {db(1 + GAIN * feedback(1, 0)):.1f} dB of it below Presence's range")
    measured = db(73 / 455)
    solved = db(transfer(1000, stack_parts(0.5, 0.5, 0.5, "in") + [("w", "g", "r", 100 * K), ("g", 0, "c", 250 * P)], "g"))
    print(f"tone stack at 1 kHz, knobs at noon, Drive: {solved:.1f} dB, drawing {measured:.1f} dB (TP5 to TP7)")
    for k in ((0.5, 0.5, 0.5), (1, 0.5, 0), (0, 1, 1), (0.8, 0, 0.3)):
        print(k, " ".join(f"{f}:{stack_db(f, *k):.2f}" for f in (80, 400, 2000, 8000)))
    for k in (0, 0.5, 1):
        print("presence", k, " ".join(f"{f}:{presence_db(f, k) - presence_db(0.01, k):.2f}" for f in (80, 400, 2000, 8000)))
    print("bright", " ".join(f"{f}:{bright_db(f):.2f}" for f in (80, 400, 2000, 8000)))


def main():
    if len(sys.argv) == 1:
        return check()
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    preset, amp_path = sys.argv[1:]
    base = convert(preset)
    curves = load_speakers()
    c12k, c12k_coil = curves["Jensen C12K"]
    first, first_coil = curves[SPEAKERS[0][1]]

    def output(coil_fit):
        return [output_db(f, coil_fit, GAIN, feedback(f, 0.5)) for f in FREQS]

    solved = [stages(f) for f in FREQS]
    rows = {"- Deluxe": [-deluxe_db(f) for f in FREQS]}
    for name in solved[0]:
        rows[name] = [s[name] for s in solved]
    first_output = output(first_coil)
    rows["output"] = [a - output_db(f, c12k_coil, OPEN_GAIN, DELUXE_FEEDBACK) for f, a in zip(FREQS, first_output)]
    rows["speaker"] = smooth([b - a for a, b in zip(c12k, first)])
    k = min(range(len(FREQS)), key=lambda i: abs(FREQS[i] - 500))
    total = [voice_db(base, f) + sum(r[i] for r in rows.values()) for i, f in enumerate(FREQS)]
    total = [t - total[k] for t in total]
    print("\n  dB re 500 Hz:  Deluxe " + " ".join(f"{n:>8}" for n in rows) + "  DeVille")
    for i in range(0, len(FREQS), 6):
        print(f"  {FREQS[i]:7.0f} Hz  " + " ".join(f"{v:+8.1f}" for v in [voice_db(base, FREQS[i]) - voice_db(base, FREQS[k])]
                                                  + [r[i] - r[k] for r in rows.values()] + [total[i]]))

    fitted = fit_voice(total, next(b for b in base["bands"] if b["type"] == "lowCut"),
                       (6500, 9000), 12)  # later and finer than the Mesa's: the A-Type drops steeply at 5 kHz
    voice = {"source": f"{base['source']} + the differences between Fender's Hot Rod DeVille 212 (Normal channel) with Celestion A-Types and its AB763 Deluxe Reverb (Tools/derive_deville.py)",
             "outputGainDb": fitted["outputGainDb"], "bands": fitted["bands"],
             "note": "Not a recording of a Hot Rod DeVille: a recording of a Deluxe Reverb, changed by the circuit and speaker differences. The treble roll-off is all in the high cut, so the High Cut knob can open it."}
    # As loud as the AC30, so switching amps doesn't jump.
    ac30 = json.load(open(os.path.join(HERE, "..", "Amps", "ac30.json"), encoding="utf-8"))["voices"]["refined"]
    voice["outputGainDb"] = round(voice["outputGainDb"] + loudness(ac30) - loudness(voice), 2)

    # The other speakers, as in derive_twin.py.
    speakers = [{"name": SPEAKERS[0][0]}]
    for name, key in SPEAKERS[1:]:
        curve, coil_fit = curves[key]
        change = [c + a - b for c, a, b in zip(smooth([b - a for a, b in zip(first, curve)]), output(coil_fit), first_output)]
        print(f"\n{name}:")
        for count in SPEAKER_BELLS:
            bells, offset = fit_bells(change, count, gain_weight=0.05)
            if all(abs(offset + sum(bell_db(f, b["freq"], b["q"], b["gain"]) for b in bells) - c) < CLOSE_ENOUGH for f, c in zip(FREQS, change)):
                break
        else:
            sys.exit(f"couldn't fit {name} closely enough")
        changed = {"outputGainDb": voice["outputGainDb"] + offset, "bands": voice["bands"] + bells}
        level = sum(loudness(voice, tilt) - loudness(changed, tilt) for tilt in (0.0, -6.0)) / 2
        print(f"  published curves make it {-level:+.2f} dB louder; levelled to match")
        speakers.append({"name": name, "source": f"{name} minus {SPEAKERS[0][0]}, from Celestion's published responses and coil resistances (Tools/derive_deville.py)",
                         "outputGainDb": round(offset + level, 2), "bands": bells})
        print("  " + "  ".join(f"{FREQS[i]:.0f}: {change[i] + level:+.1f}" for i in range(12, 100, 8)))

    amp = json.load(open(amp_path, encoding="utf-8"))
    amp.pop("voices", None)
    amp["speakers"] = speakers
    amp["voices"] = {"refined": voice}
    with open(amp_path, "w", encoding="utf-8") as f:
        json.dump(amp, f, indent=2)
        f.write("\n")


if __name__ == "__main__":
    main()
