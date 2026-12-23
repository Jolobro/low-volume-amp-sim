#!/usr/bin/env python3
"""Builds the Marshall 1962 "Bluesbreaker" combo's two voices without any recording of one.

usage: derive_bluesbreaker.py "DELUXE REVERB.ffp" Amps/bluesbreaker.json

Like derive_deville.py: it starts from a recording of a Deluxe Reverb, which holds the mic and the
room, takes that amp's circuit off and puts the Marshall's on, both solved from their drawings:

    Preamp     Marshall's drawing of the 1962 Reissue, issue 4 (29/10/93), at drtube.com. Channel I has
               220 pF across its mixing resistor, which makes it the bright one. For Channel II the same
               capacitor leads to the other volume control and takes treble away.
    Output     how hard each amp's feedback holds the speaker, and the Marshall's Presence control
    Speaker    Celestion G12M Greenback (Marshall's product page: G12M-25) instead of the Deluxe
               Reverb's Jensen C12K

Assumed: every knob at noon, the other channel's volume at 0, the tremolo off. The drawing marks the pots A
(log, taken as 10% at noon) or B (linear); Presence has no letter and is taken as linear. The output
stage's gain is an estimate (see OPEN).

It writes the voices and lists the amp's own speaker. Run derive_all_speakers.py afterwards for the rest.
With no arguments it prints the tone stack's and Presence's responses, which "AmpTool tone" checks
Source/ToneStack.cpp against.
"""
import json
import math
import os
import sys

from derive_channel import FREQS, fit_bells, loudness, voice_db
from derive_mesa import DELUXE_FEEDBACK, INVERTER, K, M, N, OPEN_GAIN, P, RA, U, deluxe_db, fit_voice, output_db, stage, transfer
from derive_twin import HERE, db, load_speakers, par, smooth, taper
from ffp_to_json import convert

# ---- Preamp ------------------------------------------------------------------------

FOLLOWER = 614.0  # output impedance of the 12AX7 cathode follower that drives the stack, as for the Vox


def stack_parts(treble, middle, bass):
    """From the cathode follower to the treble wiper. Treble is B220k, Middle B22k (fed at its wiper), Bass A1M."""
    t, m, b = min(max(treble, 1e-4), 1 - 1e-4), min(max(middle, 1e-3), 1 - 1e-4), taper(bass, 0.1)
    return [("in", "a", "r", FOLLOWER), ("a", "t", "c", 220 * P), ("t", "w", "r", 220 * K * (1 - t)), ("w", "b", "r", 220 * K * t),
            ("a", "m", "r", 56 * K), ("m", "b", "c", 22 * N), ("m", "d", "c", 22 * N),
            ("b", "d", "r", 1 * M * b + 22 * K * (1 - m)), ("d", 0, "r", 22 * K * m)]


def stack_db(f, treble=0.5, middle=0.5, bass=0.5):
    """As the plugin has it: the inverter is a plain resistor, without the 22 nF in series."""
    return db(transfer(f, stack_parts(treble, middle, bass) + [("w", 0, "r", INVERTER)], "w"))


def mixer(f, channel, volume=0.5):
    """First stage to the second's grid. Both first stages have their cathodes bypassed (330 uF)."""
    plate = {1: 100 * K, 2: 150 * K}[channel]
    lower = 1 * M * taper(volume, 0.1)
    _, grid = stage(100 * K, 1 * K)
    v = {1: ("w", 0), 2: (0, "w")}[channel]  # the wipers of Volume I and II: the unused one is at ground
    parts = [("in", "p", "r", par(RA, plate)), ("p", "n", "c", 22 * N), ("n", "w", "r", 1 * M - lower), ("n", "w", "c", 100 * P), ("w", 0, "r", lower),
             (v[0], "g", "r", 470 * K), (v[0], "g", "c", 220 * P), (v[1], "g", "r", 470 * K),
             (v[1], "t", "r", 100 * K), ("t", "g", "r", 470 * K), ("t", "i", "c", 0.22 * U), ("i", 0, "r", 320 * K),  # the tremolo's Intensity
             ("g", 0, "c", grid)]
    return db(transfer(f, parts, "g"))


def tone_db(f):
    return db(transfer(f, stack_parts(0.5, 0.5, 0.5) + [("w", "g", "c", 22 * N), ("g", 0, "r", INVERTER)], "g"))


# ---- Output stage ------------------------------------------------------------------

PRESENCE, FEEDBACK_RESISTOR = 4.7 * K, 27 * K

# Volts at the 16 ohm tap, where the feedback comes from, per volt at the inverter, without feedback. The
# inverter's gain is about 26 to each grid (gain 100, 62k, 100k in parallel with 220k, halved). 5881s
# biased near -45 V need that much at the grid for full power, 1.7 V at the inverter. 30 W into 16 ohms
# is 31 V. The DeVille's, from the test voltages on Fender's drawing, comes to 13 at the same impedance.
OPEN = 18.0


def feedback(f, presence):
    """Fraction of the 16 ohm tap's voltage fed back. Presence is the whole lower leg, with 0.1 uF from its wiper to ground."""
    p = min(max(presence, 0.0), 1.0)
    lower = PRESENCE * (1 - p) + 1 / (1 / (PRESENCE * p + 1e-3) + 2j * math.pi * f * 0.1 * U)
    return lower / (lower + FEEDBACK_RESISTOR)


def presence_db(f, presence):
    """As the plugin has it: a resistor for a load."""
    return db(1 / (1 + OPEN * feedback(f, presence)))


# ---- Putting it together -----------------------------------------------------------

def check():
    print(f"output stage: {db(1 + OPEN * feedback(1, 0)):.1f} dB of feedback below Presence's range")
    for k in ((0.5, 0.5, 0.5), (1, 0.5, 0), (0, 1, 1), (0.8, 0, 0.3)):
        print(k, " ".join(f"{f}:{stack_db(f, *k):.2f}" for f in (80, 400, 2000, 8000)))
    for k in (0, 0.5, 1):
        print("presence", k, " ".join(f"{f}:{presence_db(f, k) - presence_db(0.01, k):.2f}" for f in (80, 400, 2000, 8000)))


def main():
    if len(sys.argv) == 1:
        return check()
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    preset, amp_path = sys.argv[1:]
    base = convert(preset)
    curves = load_speakers()
    c12k, c12k_coil = curves["Jensen C12K"]
    with open(os.path.join(HERE, "celestion_curves.json"), encoding="utf-8") as f:
        greenback = json.load(f)["G12M Greenback"]
    greenback_coil = curves["V-Type"][1]  # no published impedance, so the typical one, as in derive_all_speakers.py

    rows = {"- Deluxe": [-deluxe_db(f) for f in FREQS],
            "volume I": [mixer(f, 1) for f in FREQS],
            "tone": [tone_db(f) for f in FREQS],
            "output": [output_db(f, greenback_coil, OPEN, feedback(f, 0.5)) - output_db(f, c12k_coil, OPEN_GAIN, DELUXE_FEEDBACK) for f in FREQS],
            "speaker": smooth([b - a for a, b in zip(c12k, greenback)])}
    k = min(range(len(FREQS)), key=lambda i: abs(FREQS[i] - 500))
    total = [voice_db(base, f) + sum(r[i] for r in rows.values()) for i, f in enumerate(FREQS)]
    total = [t - total[k] for t in total]
    other = [mixer(f, 2) - mixer(f, 1) for f in FREQS]
    print("\n  dB re 500 Hz:  Deluxe " + " ".join(f"{n:>8}" for n in rows) + "        I       II")
    for i in range(0, len(FREQS), 6):
        print(f"  {FREQS[i]:7.0f} Hz  " + " ".join(f"{v:+8.1f}" for v in [voice_db(base, FREQS[i]) - voice_db(base, FREQS[k])]
                                                  + [r[i] - r[k] for r in rows.values()] + [total[i], total[i] + other[i] - other[k]]))

    ac30 = json.load(open(os.path.join(HERE, "..", "Amps", "ac30.json"), encoding="utf-8"))["voices"]["refined"]

    def levelled(voice):  # as loud as the AC30, so switching amps doesn't jump
        voice["outputGainDb"] = round(voice["outputGainDb"] + loudness(ac30) - loudness(voice), 2)
        return voice

    fitted = fit_voice(total, next(b for b in base["bands"] if b["type"] == "lowCut"),
                       (8000, 12000), 11)  # later than the Mesa's: this amp stays bright to 7 kHz
    source = f"{base['source']} + the differences between Marshall's 1962 Reissue (Channel {{}}) with Celestion G12M Greenbacks and Fender's AB763 Deluxe Reverb (Tools/derive_bluesbreaker.py)"
    voice = levelled({"source": source.format("I"), "outputGainDb": fitted["outputGainDb"], "bands": fitted["bands"],
                      "note": "Not a recording of a Bluesbreaker: a recording of a Deluxe Reverb, changed by the circuit and speaker differences. The treble roll-off is all in the high cut, so the High Cut knob can open it."})

    # Channel II is Channel I plus what the circuit changes, so both share one pair of cuts.
    print("\nChannel II:")
    bells, offset = fit_bells(other, 4, gain_weight=0.05)
    normal = {"source": source.format("II"), "outputGainDb": voice["outputGainDb"] + offset, "bands": voice["bands"] + bells}
    # Their balance is so different that how loud one seems depends on the guitar, so: the average of a bright and a dark one.
    normal["outputGainDb"] = round(normal["outputGainDb"] + sum(loudness(voice, tilt) - loudness(normal, tilt) for tilt in (0.0, -6.0)) / 2, 2)

    amp = json.load(open(amp_path, encoding="utf-8"))
    amp.pop("voices", None)
    amp["speakers"] = [{"name": "Greenbacks", "from": "AC30, Bluesbreaker"}]
    amp["voices"] = {"refined": voice, "normal": normal}
    with open(amp_path, "w", encoding="utf-8") as f:
        json.dump(amp, f, indent=2)
        f.write("\n")


if __name__ == "__main__":
    main()
