#!/usr/bin/env python3
"""Builds the voice of a Marshall JCM800 2203 on its closed 4x12, without any recording of one.

usage: derive_jcm800.py "DELUXE REVERB.ffp"      writes Amps/jcm800.json's voice

Made like derive_gallagher.py's: a recording of a Deluxe Reverb, less that amp's circuit and speaker, plus the other's.

    The head     the 100 W Master Volume, 2203. Marshall's "2203 STD" preamp (issue 4) and output stage (issue 6), both 1988,
                 and the JCM800 Lead Series sheets of April 1981, which have the same parts and give the voltages. High input:
                 the Low one skips the first tube. All are at drtube.com/marshall-jcm800, with Marshall's data sheet.
    The cabinet  a 1960A with four Celestion G12T-75s, which that page lists for the JCM800 series. The box is
                 derive_cabinet.py's, which was worked out from a 1960A.

Marshall's data sheet (November 1981) gives what each control does, and check() compares the solution with it. It's also where
the output stage's gain comes from: Presence's range depends on how much feedback there is.

Assumed: every knob at noon, the Master too. Log pots are 10% there.

With no arguments it prints that check and the responses that "AmpTool tone" checks Source/ToneStack.cpp against. Run
derive_all_speakers.py, derive_cabinet.py and derive_drive.py afterwards.
"""
import sys

import derive_cabinet
from derive_gallagher import FOLLOWER, SETTINGS, build, jw, tmb_parts, tube
from derive_mesa import INVERTER, K, M, N, P, U, output_db, transfer
from derive_twin import db, par, taper

MASTER = 1 * M


def jcm800_parts(treble, middle, bass):
    """The 1959's network, without the capacitor across its output."""
    return tmb_parts(treble, middle, bass, FOLLOWER, 470 * P, 33 * K, 22 * N, 22 * N, 220 * K, 1 * M, 22 * K)


def jcm800_tone(f, treble, middle, bass):
    return transfer(f, jcm800_parts(treble, middle, bass) + [("w", 0, "r", MASTER)], "w")


def feedback(f, presence):
    """100k from the 4 ohm tap into 4k7, which Presence shunts: a 22k linear pot and 0.1 uF."""
    lower = par(4.7 * K, 22 * K * (1 - min(max(presence, 0.0), 1.0)) + 1 / (jw(f) * 0.1 * U))
    return lower / (lower + 100 * K)


# From the inverter's grid to the 4 ohm tap, without feedback. This gives Presence the 6 dB at 3 kHz on the data sheet. The tubes'
# bias (-42 V) and rated power alone would give 17 to 19, but a tube's gain is higher for small signals than at full power.
JCM800_OPEN = 28.0


def jcm800_preamp(f, channel):
    middle = 1 * M * taper(0.5, 0.1)  # of a log pot at noon
    # V1a, with 100 pF from its plate to its cathode. Then 470k with 470 pF across it, and Preamp Volume with 1 nF.
    first, source, _ = tube(f, 100 * K, 2.7 * K, 0.68 * U)
    second, second_source, grid = tube(f, 100 * K, 10 * K, load=940 * K)
    volume = transfer(f, [("in", "p", "r", source), ("p", 0, "c", 100 * P), ("p", "n", "c", 22 * N), ("n", "t", "r", 470 * K), ("n", "t", "c", 470 * P),
                          ("t", "w", "r", 1 * M - middle), ("t", "w", "c", 1 * N), ("w", 0, "r", middle), ("w", 0, "c", grid)], "w")
    # V1b, on a bare 10k, then half of it lost across two 470k, less in the treble.
    _, _, grid = tube(f, 100 * K, 820)
    divider = transfer(f, [("in", "p", "r", second_source), ("p", "n", "c", 22 * N), ("n", "g", "r", 470 * K), ("n", "g", "c", 470 * P),
                           ("g", 0, "r", 470 * K), ("g", 0, "c", grid)], "g")
    # V2 and the tone controls, then the Master into the inverter.
    tone = transfer(f, jcm800_parts(0.5, 0.5, 0.5) + [("w", "v", "r", MASTER - middle), ("v", 0, "r", middle), ("v", "i", "c", 22 * N),
                                                    ("i", 0, "r", INVERTER), ("i", 0, "c", 57 * P)], "i")
    return db(first * second) + db(volume) + db(divider) + db(tone)


def open_output(f, speaker):
    return output_db(f, speaker, JCM800_OPEN, feedback(f, 0.5))


def jcm800_output(f, speaker):
    return open_output(f, speaker) + derive_cabinet.closed_db(f, speaker, open_output)


# As in derive_gallagher.py.
AMPS = {"jcm800": ("Marshall's JCM800 2203 and its closed 4x12", ("High",), "G12T-75", jcm800_preamp, jcm800_output)}


def full(f, treble, middle, bass, presence):
    return jcm800_tone(f, treble, middle, bass) / (1 + JCM800_OPEN * feedback(f, presence))


def check():
    def reach(f, knob, *others):
        ends = [db(full(f, *(list(o[:knob]) + [end] + list(o[knob:])))) for o in others for end in (0, 1)]
        return " or ".join(f"{b - a:.1f}" for a, b in zip(ends[::2], ends[1::2]))
    down, up = (0, 0, 0), (1, 1, 1)
    print("What each control does, with the others all down or all up (the data sheet doesn't say how they were set):")
    for name, hz, knob, sheet in (("Treble", 10000, 0, 35), ("Middle", 600, 1, 9.5), ("Bass", 50, 2, 15), ("Presence", 3000, 3, 6)):
        print(f"  {name} at {hz} Hz: {reach(hz, knob, down, up)} dB. Marshall: {sheet}")
    print(f"{db(1 + JCM800_OPEN * abs(feedback(1, 0))):.1f} dB of feedback in the bass\n")


def main():
    if len(sys.argv) > 1:
        return build(sys.argv[1], AMPS, AMPS, "derive_jcm800.py", 12)  # 11 miss the speaker's dip at 1.3 kHz
    check()
    hz = (80, 400, 2000, 8000)
    rows = [[db(full(f, *k)) - db(full(f, *SETTINGS[0])) for f in hz] for k in SETTINGS[1:]]
    print("    { ToneCircuitType::jcm800, { { " + ", ".join("{ " + ", ".join(f"{v:.2f}" for v in row) + " }" for row in rows) + " } } },")


if __name__ == "__main__":
    main()
