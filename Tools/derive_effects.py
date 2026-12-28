#!/usr/bin/env python3
"""Works out the reverbs and tremolos that the real amps have.

usage: derive_effects.py [--write]      prints the figures; with --write it puts them into Amps/*.json

REVERB. None has been recorded. Which spring tank each amp has is from a parts seller's list (evatco.com.au), by part number:

    4AB3C1B, 4EB3C1B    long, 2 springs, long decay      Deluxe Reverb and Twin; DeVille
    9AB2A1B             long, 3 springs, medium decay    Trem-O-Verb
    8EB2C1B, 8DB2C1D    short, 3 springs, medium decay   Deluxe 85 and Blues Junior; JCM900 and Valvestate

    Delays     33 and 41 ms through the long tank's two springs, 33, 37 and 41 through its three: the maker's figures, as
               shops quote them. The short tank's weren't found, so 29, 33 and 37 ms are a guess.
    Decay      The maker's ranges are 2.75 to 4 s (long) and 1.75 to 3 s (medium). These are from the middle of them.
    Top        A spring passes next to nothing above about 4 kHz (Universal Audio's measurement of one).
    Bass       The AB763 drives its tank through 500 pF into 1M and takes it back through 3 nF into the 100k Reverb pot. Both
               keep the lows out, below about 320 Hz. The other amps are taken to do the same.
    Loudness   How loud it is with Reverb at 10 is a judgement. The knob is linear, as Fender's is.

The JC-40's reverb is digital, and Roland says nothing about it. Its figures are a plain medium hall's.

TREMOLO. Each is one part whose resistance the oscillator changes, somewhere in the amp. With u for how far it's turned on, the
level is (1 + a u) / (1 + b u) of what it is with it off, whatever the circuit, so a and b at each knob setting say it all.

    Fender     AB763: a photoresistor beside a neon lamp, from the wiper of the 50k Intensity pot to ground, after the reverb's
               mixed in. LIT and the lamp's and photoresistor's speeds are typical figures, not Fender's.
    Mesa       The Trem-O-Verb's circuit wasn't found, so Fender's stands in for it.
    Marshall   1962 reissue, issue 4: a J174 transistor from the wiper of the 220k Intensity pot, on Channel II's way to the
               second tube. It's all but a switch, so the volume steps up and down.
"""
import cmath
import json
import math
import os
import sys

from derive_mesa import K, M, N, P, RA, U, stage, transfer
from derive_twin import HERE, db, par, taper

LONG2 = {"delaysMs": [33, 41], "seconds": 3.3}
LONG3 = {"delaysMs": [33, 37, 41], "seconds": 2.4}
SHORT3 = {"delaysMs": [29, 33, 37], "seconds": 2.4}
SPRING = {"type": "spring", "topHz": 4000, "bassHz": 320, "fullDb": 3}
SPRINGS = {"deluxereverb": ("4AB3C1B", LONG2), "twin": ("4AB3C1B", LONG2), "deville": ("4EB3C1B", LONG2), "tremoverb": ("9AB2A1B", LONG3),
           "deluxe85": ("8EB2C1B", SHORT3), "bluesjunior": ("8EB2C1B", SHORT3), "jcm900": ("8DB2C1D", SHORT3), "valvestate": ("8DB2C1D", SHORT3)}
HALL = {"type": "hall", "seconds": 2.2, "topHz": 7000, "bassHz": 120, "fullDb": 0, "stereo": True}

KNOBS = [i / 10 for i in range(11)]
LIT, SWITCHED_ON = 10 * K, 2 * K


def fender(knob, ohms):
    """The third stage's plate to the inverter's mixing resistor. Intensity is a reverse-log pot: most happens near 0."""
    above = 50 * K * taper(1 - knob, 0.1)
    source, _ = stage(100 * K)
    return transfer(500, [("in", "p", "r", source), ("p", "t", "c", 0.1 * U), ("t", "w", "r", max(above, 1)), ("w", 0, "r", max(50 * K - above, 1)),
                          ("t", 0, "r", 220 * K), ("w", 0, "r", ohms)], "t")


def marshall(knob, ohms, channel=2):
    """derive_bluesbreaker.py's mixer(), both volumes at 5 or at 0 if it's the other channel's."""
    lower = 1 * M * taper(0.5, 0.1)
    v = {1: ("w", 0), 2: (0, "w")}[channel]
    return transfer(500, [("in", "p", "r", par(RA, 100 * K if channel == 1 else 150 * K)), ("p", "n", "c", 22 * N), ("n", "w", "r", 1 * M - lower), ("w", 0, "r", lower),
                          (v[0], "g", "r", 470 * K), (v[1], "g", "r", 470 * K), (v[1], "t", "r", 100 * K), ("t", "g", "r", 470 * K), ("t", "i", "c", 0.22 * U),
                          ("i", "x", "r", max(220 * K * (1 - knob), 1)), ("x", 0, "r", 220 * K * knob + 100 * K), ("x", 0, "r", ohms)], "g")


def curve(circuit, on):
    """a and b for each knob setting, from the level with the part on and nearly off."""
    table = []
    for knob in KNOBS:
        off = abs(circuit(knob, 1e12))
        r1, r2, u2 = abs(circuit(knob, on)) / off, abs(circuit(knob, on * 50)) / off, 1 / 50
        # r (1 + b u) = 1 + a u at u = 1 and at u2
        b = ((r2 - 1) / u2 - (r1 - 1)) / (r1 - r2) if abs(r1 - r2) > 1e-9 else 0.0
        table.append([max(0.0, round(r1 * (1 + b) - 1, 4)), max(0.0, round(b, 4))])
    table[0] = [0.0, 0.0]  # off, where the Marshall's would still do 0.7 dB: it has a footswitch for that
    return table


def speed(first_cap, caps, rungs, source):
    """Hz where three capacitors and resistors turn the plate's signal upside down, which is where the oscillator runs."""
    def turn(f):
        a, b, c = rungs
        return transfer(f, [("in", "p", "r", source), ("p", "a", "c", first_cap), ("a", 0, "r", a), ("a", "b", "c", caps[0]), ("b", 0, "r", b),
                            ("b", "c", "c", caps[1]), ("c", 0, "r", c)], "c")
    low, high = 0.2, 100.0
    for _ in range(60):  # its angle goes from 270 degrees at the bottom towards 0
        middle = math.sqrt(low * high)
        if cmath.phase(turn(middle)) % (2 * math.pi) > math.pi:
            low = middle
        else:
            high = middle
    return low


def figures():
    reverbs, tremolos = {}, {}
    for amp, (part, tank) in SPRINGS.items():
        reverbs[amp] = {"source": f"Accutronics {part}, not measured. See Tools/derive_effects.py.", **SPRING, **tank}
    reverbs["deluxereverb"]["channels"] = ["Vibrato"]
    reverbs["jc40"] = {"source": "Not measured. See Tools/derive_effects.py.", **HALL}
    opto = {"speedHz": 5.0, "hardness": 1.2, "onMs": 5, "offMs": 30, "curve": curve(fender, LIT)}
    tremolos["deluxereverb"] = {"source": "Fender's AB763 drawing. See Tools/derive_effects.py.", "knob": "Intensity", **opto, "channels": ["Vibrato"]}
    tremolos["twin"] = {"source": "Fender's AB763 drawing. See Tools/derive_effects.py.", "knob": "Intensity", **opto}
    tremolos["tremoverb"] = {"source": "The Twin's stands in for it. See Tools/derive_effects.py.", "knob": "Depth", **opto}
    tremolos["bluesbreaker"] = {"source": "Marshall's 1962 reissue drawing. See Tools/derive_effects.py.", "knob": "Intensity", "speedHz": 5.0, "hardness": 6,
                                "onMs": 4, "offMs": 4, "curve": curve(marshall, SWITCHED_ON), "channels": ["II"]}
    return reverbs, tremolos


def main():
    if sys.argv[1:] not in ([], ["--write"]):
        sys.exit(__doc__)
    reverbs, tremolos = figures()
    plate = par(RA, 220 * K)
    print("Fender's oscillator: %.1f to %.1f Hz" % tuple(speed(20 * N, (10 * N, 10 * N), (100 * K + r, 1 * M, 1 * M), plate) for r in (3 * M, 0)))
    print("Marshall's: %.1f to %.1f Hz" % tuple(speed(32 * N, (22 * N, 22 * N), (68 * K + r, 503 * K, 1.47 * M), par(RA, 150 * K)) for r in (1 * M, 0)))
    for name, circuit, on in (("Fender", fender, LIT), ("Marshall II", marshall, SWITCHED_ON), ("Marshall I", lambda k, o: marshall(k, o, 1), SWITCHED_ON)):
        print(f"{name:12} deepest at each setting, dB:", " ".join(f"{db((1 + a) / (1 + b)):.1f}" for a, b in curve(circuit, on)))
    if len(sys.argv) == 1:
        return
    for amp in sorted({*reverbs, *tremolos}):
        path = os.path.join(HERE, "..", "Amps", f"{amp}.json")
        with open(path, encoding="utf-8") as f:
            old = json.load(f)
        new = {}
        for key, value in old.items():
            if key not in ("reverb", "tremolo"):
                new[key] = value
            if key == "drive":
                new.update({k: v[amp] for k, v in (("reverb", reverbs), ("tremolo", tremolos)) if amp in v})
        with open(path, "w", encoding="utf-8") as f:
            json.dump(new, f, indent=2)
            f.write("\n")


if __name__ == "__main__":
    main()
