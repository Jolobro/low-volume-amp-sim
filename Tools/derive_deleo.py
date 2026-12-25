#!/usr/bin/env python3
"""Builds the voices of two amps Dean DeLeo has used, without any recording of one.

usage: derive_deleo.py "DELUXE REVERB.ffp" [AMP ...]      writes Amps/AMP.json's voices (both by default)

Made like derive_gallagher.py's: a recording of a Deluxe Reverb, less that amp's circuit and speaker, plus the other's.

    tgp3         An APPROXIMATION of a Demeter TGP-3 (clean channel) into a VHT Classic and a closed 4x12. Neither drawing has
                 been published. From people who have opened one or its amp version, the TGA-3 (ampgarage.com/forum, topic
                 21819): the clean channel is a tweaked tweed Bassman, with 0.12 uF after the first stage, a treble
                 capacitor of 220 to 270 pF and a 33k slope resistor. The rest of the tone network is the Bassman 5F6-A's.
                 The output stage is the Marshall 1959's, another with EL34s, standing in for the VHT. The VHT's
                 Depth control is left out. The cabinet is derive_cabinet.py's.
    gretsch6150  Valco's drawing "Model 6150" (el34world.com). One 8-inch speaker, for which Jensen's C8R stands in: the
                 drawing only says "550-10". The label on the capacitor across Volume is smudged and read as .001.

Assumed: the Demeter's knobs at noon. The Gretsch's Volume at 7, not noon: its capacitor makes it very bright and
thin lower down. Nothing is included for the Gretsch's small output transformer, which must lose some bass.

With no arguments it prints the responses that "AmpTool tone" checks Source/ToneStack.cpp against.
Run derive_all_speakers.py, then derive_cabinet.py, afterwards.
"""
import sys

import derive_cabinet
from derive_gallagher import FOLLOWER, SETTINGS, SV20_OPEN, build, sv20_feedback, tmb_parts, tube
from derive_mesa import INVERTER, K, M, N, P, RA, output_db, transfer
from derive_twin import db, drive_db, par, taper


# ---- Demeter TGP-3 and VHT Classic -----------------------------------------------------

def demeter_tone(f, treble, middle, bass):
    return transfer(f, tmb_parts(treble, middle, bass, FOLLOWER, 250 * P, 33 * K, 20 * N, 20 * N, 250 * K, 1 * M, 25 * K) + [("w", 0, "r", 1 * M)], "w")


def demeter_preamp(f, channel):
    """The stages before the tone controls are taken to be flat: their coupling is large, and no values are known."""
    return db(demeter_tone(f, 0.5, 0.5, 0.5))


def open_output(f, speaker):
    return output_db(f, speaker, SV20_OPEN, sv20_feedback(f, 0.5))


def demeter_output(f, speaker):
    return open_output(f, speaker) + derive_cabinet.closed_db(f, speaker, open_output)


# ---- Gretsch 6150 ------------------------------------------------------------------------

VOLUME = 0.7


def valco_parts(volume):
    lower = 500 * K * taper(volume, 0.1)
    return [("in", "p", "r", par(RA, 100 * K)), ("p", "n", "c", 10 * N), ("n", "w", "r", 500 * K - lower), ("n", "w", "c", 1 * N), ("w", 0, "r", lower)]


def valco_volume(f, volume, *_):
    return transfer(f, valco_parts(volume), "w")


def valco_preamp(f, channel):
    _, source, grid = tube(f, 270 * K, 3.9 * K, load=470 * K)
    first = transfer(f, valco_parts(VOLUME) + [("w", 0, "c", grid)], "w")
    second = transfer(f, [("in", "p", "r", source), ("p", "g", "c", 5 * N), ("g", 0, "r", 470 * K), ("g", 0, "c", 25 * P)], "g")
    return db(first) + db(second)


# One 6V6 without feedback: about 50k, more with its bare cathode resistor, against a load of about 5k.
VALCO_SOURCE = 12.0

# As in derive_gallagher.py.
AMPS = {
    "tgp3": ("an approximation of a Demeter TGP-3 (clean channel), VHT Classic and closed 4x12", ("Clean",), "Vintage 30", demeter_preamp, demeter_output),
    "gretsch6150": ("Gretsch's 6150", ("Input",), "Jensen C8R", valco_preamp, lambda f, c: drive_db(f, c, VALCO_SOURCE)),
}


def main():
    if len(sys.argv) > 1:
        return build(sys.argv[1], sys.argv[2:] or AMPS, AMPS, "derive_deleo.py")
    hz = (80, 400, 2000, 8000)
    print("Each circuit at SETTINGS, relative to the first of them (for solvedCircuits in Tests/AmpTool.cpp):")
    for name, respond in {"demeter": lambda f, t, m, b, p: demeter_tone(f, t, m, b) / (1 + SV20_OPEN * sv20_feedback(f, p)), "valco": valco_volume}.items():
        rows = [[db(respond(f, *k)) - db(respond(f, *SETTINGS[0])) for f in hz] for k in SETTINGS[1:]]
        print(f"    {{ ToneCircuitType::{name}, {{ {{ " + ", ".join("{ " + ", ".join(f"{v:.2f}" for v in row) + " }" for row in rows) + " } } },")


if __name__ == "__main__":
    main()
