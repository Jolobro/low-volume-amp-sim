#!/usr/bin/env python3
"""Builds the voice of a Vox AC100 on its 4x12 with horns, without any recording of one.

usage: derive_ac100.py "DELUXE REVERB.ffp"      writes Amps/ac100.json's voice

Made like derive_gallagher.py's: a recording of a Deluxe Reverb, less that amp's circuit and speaker, plus the other's.

    The head     Jennings OS/036, "AC 100/2 Amplifier" (June 1965, voxac100.org.uk/schematics.htm): four EL34s in fixed bias and
                 no feedback. One channel. Its two input jacks share a grid and differ only in level.
    The cabinet  the "Super De Luxe": four Celestion T1088s, for which Celestion's Blue stands in, and two Goodmans Midax
                 650 horns, each across one pair of speakers through 2 uF (voxac100.org.uk/AC100_cab_wiring.htm). It's 40 x 27.5
                 x 11.5 inches, which comes to the same 150 litres as derive_cabinet.py's closed 4x12. Its panelled back is
                 taken to be closed.

The horns are an ESTIMATE: no response curve or sensitivity of a Midax was found. Goodmans' leaflet gives 650-8000 Hz and 15 ohms,
and says a system sounds level with the horn turned down by 2 to 8 dB. So it's taken to be 5 dB louder than a cone for the
same power, less 2.7 dB for its higher impedance and about 2 dB because a Blue is more sensitive than a hi-fi woofer (a guess).
That makes it as loud as the cones' mids at the same voltage. The capacitor then takes away everything but the top: -3 dB at
5.3 kHz. The horn and the cones are added as powers, since their phases at the mic aren't known, and the mic is taken to hear
both, which one right up against a cone wouldn't.

Assumed: every knob at noon. With no arguments it prints the horns' effect and the responses that "AmpTool tone" checks
Source/ToneStack.cpp against. Run derive_all_speakers.py, then derive_cabinet.py, afterwards.
"""
import math
import sys

import derive_cabinet
from derive_channel import FREQS
from derive_gallagher import FOLLOWER, SETTINGS, build, jw, tube
from derive_mesa import K, M, N, P, U, transfer
from derive_twin import db, drive_db, par, taper

# ---- The horns ----------------------------------------------------------------------------

HORN_OHMS, HORN_FARADS, HORN_LOW, HORN_HIGH = 15.0, 2 * U, 650.0, 8000.0
HORN_LEVEL = 0.0  # dB, against the cones from 300 Hz to 1 kHz at the same voltage
HORN_LOAD = [HORN_OHMS / 2, HORN_FARADS * 2]  # both, across the 8 ohm cabinet: see coil() in derive_twin.py


def horn_db(f):
    """Second-order roll-offs at the ends of Goodmans' range, and the capacitor's."""
    s, t = 1j * f / HORN_LOW, 1j * f / HORN_HIGH
    band = (s * s / (1 + math.sqrt(2) * s + s * s)) / (1 + math.sqrt(2) * t + t * t)
    return HORN_LEVEL + db(band * HORN_OHMS / (HORN_OHMS + 1 / (jw(f) * HORN_FARADS)))


def with_horns(curve):
    mids = [c for f, c in zip(FREQS, curve) if 300 < f < 1000]
    level = sum(mids) / len(mids)
    return [10 * math.log10(10 ** (c / 10) + 10 ** ((level + horn_db(f)) / 10)) for f, c in zip(FREQS, curve)]


# ---- The head -------------------------------------------------------------------------------

def ac100_parts(treble, bass):
    """The AC30's Top Boost network."""
    t, b = taper(treble, 0.1), taper(bass, 0.1)
    return [("in", "a", "r", FOLLOWER), ("a", "t", "c", 50 * P), ("t", "w", "r", 1 * M * (1 - t)), ("w", "b", "r", 1 * M * t),
            ("a", "m", "r", 100 * K), ("m", "b", "c", 22 * N), ("m", "d", "c", 22 * N),
            ("b", "d", "r", 1 * M * b), ("d", 0, "r", 1 * M * (1 - b)), ("d", 0, "r", 10 * K)]


def ac100_tone(f, treble, bass, *_):
    return transfer(f, ac100_parts(treble, bass) + [("w", 0, "r", 1 * M)], "w")  # the inverter's grid leak


def ac100_preamp(f, channel):
    first, source, _ = tube(f, 100 * K, 1.5 * K, 25 * U, mu=18, ra=9 * K)  # half an ECC82
    second, _, grid = tube(f, 100 * K, 1.5 * K, 25 * U)
    lower = 500 * K * taper(0.5, 0.1)
    volume = transfer(f, [("in", "p", "r", source), ("p", "n", "c", 47 * N), ("n", "g", "r", 500 * K - lower), ("g", 0, "r", lower), ("g", 0, "c", grid)], "g")
    _, _, inverter = tube(f, 47 * K, mu=18, ra=9 * K)
    tone = transfer(f, ac100_parts(0.5, 0.5) + [("w", "i", "c", 47 * N), ("i", 0, "r", 1 * M), ("i", 0, "c", inverter)], "i")
    return db(first * second) + db(volume) + db(tone)


# No feedback: two EL34s a side, 7.5k together, against 1.75k plate to plate, and 470 ohms across the 15 ohm tap.
AC100_SOURCE = par(15 / 1.75, 470 / 15)


def open_output(f, speaker):
    return drive_db(f, speaker, AC100_SOURCE)


def ac100_output(f, speaker):
    return open_output(f, speaker) + derive_cabinet.closed_db(f, speaker, open_output)


# As in derive_gallagher.py.
AMPS = {"ac100": ("Vox's AC100/2 and its closed 4x12 with estimated Midax horns", ("Input",), "Blue + Midax", ac100_preamp, ac100_output)}


def main():
    if len(sys.argv) > 1:
        return build(sys.argv[1], AMPS, AMPS, "derive_ac100.py")
    from derive_all_speakers import all_curves  # which imports this file
    blue = all_curves()["Celestion Blue"][0]
    print("The horns add, at a constant voltage:  " + "  ".join(f"{f:.0f}: {b - a:+.1f}" for f, a, b in list(zip(FREQS, blue, with_horns(blue)))[60:100:3]))
    hz = (80, 400, 2000, 8000)
    rows = [[db(ac100_tone(f, *k)) - db(ac100_tone(f, *SETTINGS[0])) for f in hz] for k in SETTINGS[1:]]
    print("    { ToneCircuitType::ac100, { { " + ", ".join("{ " + ", ".join(f"{v:.2f}" for v in row) + " }" for row in rows) + " } } },")


if __name__ == "__main__":
    main()
