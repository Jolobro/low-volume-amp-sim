#!/usr/bin/env python3
"""Builds the voice of a Gallien-Krueger 800RB into an Ampeg SVT 8x10 without any recording of them.

usage: derive_gk.py "DELUXE REVERB.ffp" Amps/gk800rb.json

Colin Greenwood's amp on OK Computer, according to Mixdown's and Reverb's gear rundowns. A bass amp needs
more changed than the guitar amps did, so only the mic and the room come from the Deluxe Reverb recording:

    Head       flat. GK's manual says to start with the tone controls "flat (at 5)" and the voicing
               filters out. A transistor output stage doesn't react to the speaker, so it adds nothing
    Speaker    Eminence's Legend B810, sold as the replacement for sealed 8x10 cabinets. Eminence made the
               SVT-810E's speakers too, but no curve of those was found
    Bass       from Ampeg's figures for the SVT-810E: -3 dB at 58 Hz and -10 dB at 40 Hz, which is what
               an 18 dB/oct cut at 58 Hz does. It's the Low Cut knob's default
    Mic, room  the recording, less the Deluxe's circuit and its Jensen C12K. Only from 300 Hz up, and only its
               broad shape: below that it's the room and an open-backed cabinet

The tone controls follow GK's published figures, not a drawing: none was legible. The figures were quoted for
the 400RB "and 800" by a user of the MOD Audio forum:

    Bass +/-10 dB at 60 Hz, shelving      Lo-Mid +6/-10 dB at 250 Hz
    Treble +/-14 dB at 7 kHz, shelving    Hi-Mid +6/-10 dB at 1 kHz
    Contour +2 dB at 50 Hz, -10 dB at 500 Hz, +3 dB at 7 kHz
    Presence +9 dB at 10 kHz (taken for the 800RB's Hi Boost, which Brainworx's manual puts above 1 kHz)

Assumed: the shelves are first-order and level off 2 dB (Hi Boost 1 dB) beyond those figures; the mids' width,
which GK only calls "Q optimized"; and that each knob's dB follow its rotation evenly.
With no arguments it prints these, for "AmpTool tone" to check against. Values match Source/ToneStack.cpp.
"""
import json
import math
import os
import sys

from derive_channel import FREQS, loudness, voice_db
from derive_mesa import DELUXE_FEEDBACK, OPEN_GAIN, deluxe_db, fit_voice, output_db
from derive_twin import HERE, db, load_speakers
from ffp_to_json import convert

BASS_HZ, TREBLE_HZ, BASS_DB, TREBLE_DB = 147.0, 2176.0, 12.0, 16.0  # middle of each shelf's slope, and where it levels off
LOW_MID_HZ, HIGH_MID_HZ, MID_Q = 250.0, 1000.0, 0.7
HI_BOOST_ZERO, HI_BOOST_POLE = 1723.0, 5450.0
CONTOUR_HZ, CONTOUR_DB, CONTOUR_Q, CONTOUR_GAIN = 500.0, -13.0, 0.405, 3.0

LOW_CUT = {"type": "lowCut", "freq": 58.0, "q": 1.0, "slope": 18}


def bell(f, hz, gain, q):
    a, x = 10 ** (gain / 40), 1j * f / hz
    return db((x * x + x * a / q + 1) / (x * x + x / (a * q) + 1))


def tone_db(f, treble=0.5, high_mid=0.5, low_mid=0.5, bass=0.5):
    def mid(k):
        return (2 * k - 1) * (6 if k > 0.5 else 10)
    t, b = (10 ** ((2 * k - 1) * top / 40) for k, top in ((treble, TREBLE_DB), (bass, BASS_DB)))  # square roots of the gains
    return (db((1 + 1j * f / TREBLE_HZ * t) / (1 + 1j * f / TREBLE_HZ / t)) + db((1j * f + BASS_HZ * b) / (1j * f + BASS_HZ / b))
            + bell(f, HIGH_MID_HZ, mid(high_mid), MID_Q) + bell(f, LOW_MID_HZ, mid(low_mid), MID_Q))


def hi_boost_db(f):
    return db((1 + 1j * f / HI_BOOST_ZERO) / (1 + 1j * f / HI_BOOST_POLE))


def contour_db(f):
    return CONTOUR_GAIN + bell(f, CONTOUR_HZ, CONTOUR_DB, CONTOUR_Q)


def check():
    print("against GK's figures:")
    for name, value, wanted in (("Bass 10, 60 Hz", tone_db(60, bass=1), 10), ("Treble 10, 7 kHz", tone_db(7000, treble=1), 14),
                                ("Lo-Mid 10, 250 Hz", tone_db(250, low_mid=1), 6), ("Lo-Mid 0", tone_db(250, low_mid=0), -10),
                                ("Hi-Mid 10, 1 kHz", tone_db(1000, high_mid=1), 6), ("Hi-Mid 0", tone_db(1000, high_mid=0), -10),
                                ("Hi Boost, 10 kHz", hi_boost_db(10000), 9), ("Contour, 50 Hz", contour_db(50), 2),
                                ("Contour, 500 Hz", contour_db(500), -10), ("Contour, 7 kHz", contour_db(7000), 3)):
        print(f"  {name:18} {value:+6.2f} dB  (published {wanted:+d})")
    hz = (80, 400, 2000, 8000)
    print("treble hi-mid lo-mid bass at", hz)
    for k in ((0.5, 0.5, 0.5, 0.5), (1, 0.5, 0, 1), (0, 1, 1, 0), (0.8, 0, 0.3, 0.6)):
        print(k, " ".join(f"{tone_db(f, *k):.2f}" for f in hz))
    print("hi boost", " ".join(f"{hi_boost_db(f):.2f}" for f in hz))
    print("contour", " ".join(f"{contour_db(f):.2f}" for f in hz))


def blur(curve, octaves):
    out = []
    for f0 in FREQS:
        weights = [math.exp(-0.5 * (math.log2(f / f0) / octaves) ** 2) for f in FREQS]
        out.append(sum(w * v for w, v in zip(weights, curve)) / sum(weights))
    return out


def main():
    if len(sys.argv) == 1:
        return check()
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    preset, amp_path = sys.argv[1:]
    base = convert(preset)
    c12k, coil = load_speakers()["Jensen C12K"]
    b810 = json.load(open(os.path.join(HERE, "eminence_curves.json"), encoding="utf-8"))["Legend B810"]

    # From 200 Hz down the cabinet's bass is in LOW_CUT, so the speaker's own curve stops there.
    flat = next(i for i, f in enumerate(FREQS) if f > 200)
    speaker = blur([v - b810[flat] for v in b810], 0.12)
    speaker = [speaker[max(i, flat)] for i in range(len(FREQS))]

    mic = blur([voice_db(base, f) - deluxe_db(f) - output_db(f, coil, OPEN_GAIN, DELUXE_FEEDBACK) - c for f, c in zip(FREQS, c12k)], 0.3)
    start = next(i for i, f in enumerate(FREQS) if f > 300)
    mic = [mic[max(i, start)] - mic[start] for i in range(len(FREQS))]

    total = [s + m + voice_db({"outputGainDb": 0, "bands": [LOW_CUT]}, f) for f, s, m in zip(FREQS, speaker, mic)]
    print("\n               speaker  mic+room    voice")
    for i in range(0, len(FREQS), 5):
        print(f"  {FREQS[i]:7.0f} Hz  {speaker[i]:+8.1f}  {mic[i]:+8.1f} {total[i]:+8.1f}")

    fitted = fit_voice(total, LOW_CUT, (6500, 9000), 12)
    voice = {"source": f"The mic and room of {base['source']}, with Eminence's Legend B810 and Ampeg's figures for the SVT-810E in place of the amp (Tools/derive_gk.py)",
             "outputGainDb": fitted["outputGainDb"], "bands": fitted["bands"],
             "note": "Not a recording of an 800RB or an SVT-810E. The treble roll-off is all in the high cut, so the High Cut knob can open it."}
    # As loud as the AC30, so switching amps doesn't jump.
    ac30 = json.load(open(os.path.join(HERE, "..", "Amps", "ac30.json"), encoding="utf-8"))["voices"]["refined"]
    voice["outputGainDb"] = round(voice["outputGainDb"] + loudness(ac30) - loudness(voice), 2)

    amp = json.load(open(amp_path, encoding="utf-8"))
    amp["voices"] = {"refined": voice}
    with open(amp_path, "w", encoding="utf-8") as f:
        json.dump(amp, f, indent=2)
        f.write("\n")


if __name__ == "__main__":
    main()
