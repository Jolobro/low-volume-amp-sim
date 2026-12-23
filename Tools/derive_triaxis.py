#!/usr/bin/env python3
"""Builds the voice and speakers of a Mesa/Boogie TriAxis and Strategy 500 without any recording of them.

usage: derive_triaxis.py "DELUXE REVERB.ffp" Amps/triaxis.json

Like derive_mesa.py: it starts from a recording of a Deluxe Reverb, which holds the mic and the
room, takes that amp's circuit off and puts the rack's on, solved from drawings:

    Preamp     Mesa's TriAxis drawing, Rhythm Green: the guitar goes straight to V2A, so the Lead 1
               stage is out. Dynamic Voice at 0, where the manual says it's flat
    Output     the Strategy 400's drawing, because none of the 500 was found. Both have six output
               tubes a side and, going by the manual, the same kind of controls
    Speaker    Celestion G12M-70, from Celestion's 1994 catalogue, instead of the Deluxe's Jensen C12K

Assumed, because the drawing doesn't say: the light-controlled resistors behave like Fender's pots
(Treble and Bass 250k, Middle 10k, Gain 1M), Presence like a 250k one and Master like 100k; V2A's
cathode resistor is 1k5 and V3A's plate resistor 100k; and in this mode the Treble Shift, Bright and
LDR34 switches are open. Every knob is at noon.
Not included: the Strategy's Deep, Half Drive and Presence, and what a closed cabinet does.

With no arguments it prints the tone stack's and Presence's responses, which "AmpTool tone" checks
Source/ToneStack.cpp against.
"""
import json
import math
import os
import sys

from derive_channel import FREQS, bell_db, fit_bells, loudness, voice_db
from derive_mesa import DELUXE_FEEDBACK, K, M, N, OPEN_GAIN, P, RA, U, deluxe_db, fit_voice, output_db, stage, transfer
from derive_twin import CLOSE_ENOUGH, HERE, db, load_speakers, par, smooth, taper
from ffp_to_json import convert

# Name in the menu, and the curve it uses. Their order is fixed once released.
SPEAKERS = [("G12M-70", "G12M-70"), ("G12T-75", "G12T-75"), ("Vintage 30", "Vintage 30")]

# ---- Preamp ------------------------------------------------------------------------

V2A = par(RA, 150 * K)  # the tone stack's source: its cathode is fully bypassed in this mode
GAIN_POT = 1 * M


def stack_parts(treble, middle, bass):
    """From V2A's plate to the treble wiper. The Twin's network, so its tapers too."""
    t, m, b = taper(treble, 0.3), taper(middle, 0.3), taper(bass, 0.1)
    return [("in", "p", "r", V2A), ("p", "t", "c", 250 * P), ("t", "w", "r", 250 * K * (1 - t)), ("w", "b", "r", 250 * K * t),
            ("p", "m", "r", 100 * K), ("m", "b", "c", 0.1 * U), ("m", "d", "c", 47 * N),
            ("b", "d", "r", 250 * K * b), ("d", 0, "r", 10 * K * m)]


def stack_db(f, treble=0.5, middle=0.5, bass=0.5):
    """As the plugin has it: what follows is a plain resistor."""
    return db(transfer(f, stack_parts(treble, middle, bass) + [("w", 0, "r", GAIN_POT)], "w"))


# Presence: 1 nF and the control, from between 47k and 150k to ground. MASTER is at noon.
MASTER = 50 * K
PRESENCE_SOURCE = par(47 * K + par(RA, 100 * K), 150 * K + 47 * K + MASTER)
PRESENCE_POT = 250 * K


def presence_db(f, presence):
    s = 2j * math.pi * f
    r = PRESENCE_POT * taper(presence, 0.3)  # with a 10% taper the lower half would do nothing, but the manual says it dampens the highs
    return db((1 + s * r * 1 * N) / (1 + s * (r + PRESENCE_SOURCE) * 1 * N))


def stages(f):
    third_load = par(100 * K, 47 * K + 150 * K + 47 * K + MASTER)
    _, grid = stage(par(100 * K, 3.3 * M), 0)
    lower = GAIN_POT * taper(0.5, 0.1)
    tone = transfer(f, stack_parts(0.5, 0.5, 0.5) + [("w", "g", "r", GAIN_POT - lower), ("w", "g", "c", 120 * P),
                                                    ("g", 0, "r", lower), ("g", 0, "c", grid)], "g")
    _, grid = stage(third_load, 0)
    second = transfer(f, [("in", "p", "r", par(RA, 100 * K)), ("p", "c", "c", 47 * N), ("c", "g", "r", 3.3 * M), ("c", "g", "c", 20 * P),
                          ("g", 0, "r", 680 * K), ("g", 0, "c", grid)], "g")
    coupling = transfer(f, [("in", "p", "r", par(RA, 100 * K)), ("p", "o", "c", 47 * N), ("o", 0, "r", 47 * K + 150 * K + 47 * K + MASTER)], "o")
    return {"tone": db(tone), "stage 2": db(second), "presence": db(coupling) + presence_db(f, 0.5)}


# ---- Output stage ------------------------------------------------------------------

# Two differential pairs: 12AX7s into 22k and 68k, then into 82-100k and 100k. The output tubes and transformer are
# scaled from derive_twin.py's estimate. Roughly 500 in all, with 330 ohms and 100k of feedback: about 9 dB.
FIRST_PAIR = 100 * par(22 * K, 68 * K) / (par(22 * K, 68 * K) + RA)
SECOND_PAIR = 100 * par(90 * K, 100 * K) / (par(90 * K, 100 * K) + RA)
GAIN = FIRST_PAIR * SECOND_PAIR * 0.55
FEEDBACK = 330 / (100 * K + 330)


# ---- Putting it together -----------------------------------------------------------

def speakers_1994(curves):
    """Adds the catalogue's. It gives their resonances but no scale for the impedance, so the rest is the C12N's."""
    catalogue = json.load(open(os.path.join(HERE, "celestion_1994_curves.json"), encoding="utf-8"))
    for name, resonance, resistance in (("G12M-70", 88.0, None), ("G12T-75", 82.0, 6.77)):
        coil_fit = curves["Jensen C12N"][1][:]
        coil_fit[2] = resonance
        if resistance:
            coil_fit[0] = resistance  # on Celestion's product page
        curves[name] = (catalogue[name], coil_fit)
    return curves


def main():
    if len(sys.argv) == 1:
        print(f"output stage: {GAIN:.0f} without feedback, {db(1 + GAIN * FEEDBACK):.1f} dB of it; Presence's source {PRESENCE_SOURCE / K:.2f}k")
        for k in ((0.5, 0.5, 0.5), (1, 0.5, 0), (0, 1, 1), (0.8, 0, 0.3)):
            print(k, " ".join(f"{f}:{stack_db(f, *k):.2f}" for f in (80, 400, 2000, 8000)))
        for k in (0, 0.5, 1):
            print("presence", k, " ".join(f"{f}:{presence_db(f, k):.2f}" for f in (80, 400, 2000, 8000)))
        return
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    preset, amp_path = sys.argv[1:]
    base = convert(preset)
    curves = speakers_1994(load_speakers())
    c12k, c12k_coil = curves["Jensen C12K"]
    first, first_coil = curves[SPEAKERS[0][1]]

    def output(coil_fit):
        return [output_db(f, coil_fit, GAIN, FEEDBACK) for f in FREQS]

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
    print("\n  dB re 500 Hz:  Deluxe " + " ".join(f"{n:>8}" for n in rows) + "  TriAxis")
    for i in range(0, len(FREQS), 6):
        print(f"  {FREQS[i]:7.0f} Hz  " + " ".join(f"{v:+8.1f}" for v in [voice_db(base, FREQS[i]) - voice_db(base, FREQS[k])]
                                                  + [r[i] - r[k] for r in rows.values()] + [total[i]]))

    fitted = fit_voice(total, next(b for b in base["bands"] if b["type"] == "lowCut"), bell_count=12)
    voice = {"source": f"{base['source']} + the differences between Mesa's TriAxis (Rhythm Green) and Strategy with Celestion G12M-70s and Fender's AB763 Deluxe Reverb (Tools/derive_triaxis.py)",
             "outputGainDb": fitted["outputGainDb"], "bands": fitted["bands"],
             "note": "Not a recording of a TriAxis: a recording of a Deluxe Reverb, changed by the circuit and speaker differences. The treble roll-off is all in the high cut, so the High Cut knob can open it."}
    # As loud as the AC30, so switching amps doesn't jump.
    ac30 = json.load(open(os.path.join(HERE, "..", "Amps", "ac30.json"), encoding="utf-8"))["voices"]["refined"]
    voice["outputGainDb"] = round(voice["outputGainDb"] + loudness(ac30) - loudness(voice), 2)

    # The other speakers, as in derive_deville.py.
    speakers = [{"name": SPEAKERS[0][0]}]
    for name, key in SPEAKERS[1:]:
        curve, coil_fit = curves[key]
        change = [c + a - b for c, a, b in zip(smooth([b - a for a, b in zip(first, curve)]), output(coil_fit), first_output)]
        print(f"\n{name}:")
        for count in range(8, 14):
            bells, offset = fit_bells(change, count, gain_weight=0.05)
            # Large bells that cancel each other leave an error near the top at 44.1 kHz.
            if all(abs(b["gain"]) < 12 for b in bells) and all(abs(offset + sum(bell_db(f, b["freq"], b["q"], b["gain"]) for b in bells) - c) < CLOSE_ENOUGH for f, c in zip(FREQS, change)):
                break
        else:
            sys.exit(f"couldn't fit {name} closely enough")
        changed = {"outputGainDb": voice["outputGainDb"] + offset, "bands": voice["bands"] + bells}
        level = sum(loudness(voice, tilt) - loudness(changed, tilt) for tilt in (0.0, -6.0)) / 2
        print(f"  published curves make it {-level:+.2f} dB louder; levelled to match")
        speakers.append({"name": name, "source": f"{name} minus {SPEAKERS[0][0]}, from Celestion's published responses (Tools/derive_triaxis.py)",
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
