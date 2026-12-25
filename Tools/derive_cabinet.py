#!/usr/bin/env python3
"""Works out what a closed 4x12 does to an amp built as an open-backed combo, or the other way round.

usage: derive_cabinet.py [AMP ...]       writes "cabinet" into Amps/AMP.json (all of BUILT by default)

This is a calculation, not a measurement of a Marshall 1960A. Only the bass is modelled:

    The air   in a closed box adds to the cone's own springiness, so its resonance moves up and gets sharper. An open back
              leaves both nearly alone.
    The amp   sees the speaker's impedance peak move with it. With little feedback, the voltage follows that peak.

The box: a 1960A is 760 x 830 x 360 mm outside (a shop's figures). Less 18 mm walls, the baffle's recess and the slant,
that's taken to be 150 litres, a quarter of it for each speaker. The cone: 30 g and 0.0491 m2, with the springiness that gives
the speaker's resonance. For the C12K that comes to 22 litres of equivalent air, where Jensen says 19.6.

Left out, because no data was found: the closed back's effect on the mids, the four speakers' sum at a distance (the voices are
close-miked), the slanted baffle, the panels' own vibration, and what an open back cancels in the bass further away.

It's worked out for the amp's first speaker and used with all of them.
"""
import json
import math
import os
import sys

from derive_channel import FREQS, bell_db, fit_bells, loudness
from derive_twin import HERE, drive_db, resonance_db

LITRES = 150 / 4
CONE_KG, CONE_M2 = 0.030, 0.0491
RHO_C2 = 1.42e5  # of air, in Pa

# The 12-inch guitar amps, and which cabinet their voices were made with. The Deluxe Reverb that most of them
# start from is an open-backed combo.
BUILT = {amp: "open" for amp in ("ac30", "deluxe85", "deluxereverb", "deville", "tremoverb", "triaxis", "twin", "bluesbreaker",
                                 "hiwatt", "sv20", "jcm900", "valvestate", "ac50", "or120", "bluesjunior")}
BUILT["tgp3"] = BUILT["ac100"] = BUILT["jcm800"] = "closed"


def equivalent_litres(fs):
    return 1000 * RHO_C2 * CONE_M2 ** 2 / ((2 * math.pi * fs) ** 2 * CONE_KG)


def closed(coil):
    """The speaker's impedance (see coil() in derive_twin.py) in the box. The coil's damping counts for less, so the peak is lower."""
    re, res, fs, qms, *rest = coil
    up = math.sqrt(1 + equivalent_litres(fs) / LITRES)
    return [re, res / up, fs * up, qms, *rest]


def cone_db(f, coil):
    re, res, fs, qms, *_ = coil
    return resonance_db(f, fs, qms * re / (re + res))


def closed_db(f, coil, output=None):
    """What closing the back adds. output(f, coil) is the amp's, in dB."""
    boxed = closed(coil)
    # Below the guitar's lowest note there's only rumble.
    change = cone_db(max(f, 60.0), boxed) - cone_db(max(f, 60.0), coil)
    return change + (output(f, boxed) - output(f, coil) if output else 0.0)


def main():
    from derive_all_speakers import OUTPUTS, SPEAKERS, all_curves  # which imports this file, by way of derive_deleo
    from derive_ac100 import open_output as ac100_open
    from derive_deleo import open_output
    from derive_jcm800 import open_output as jcm800_open
    from derive_gallagher import AC50_SOURCE
    # The AC30 has no feedback, like the AC50. The Deluxe 85 is solid state, so its voltage doesn't follow the speaker.
    outputs = {**OUTPUTS, "ac30": lambda f, c: drive_db(f, c, AC50_SOURCE), "tgp3": open_output, "ac100": ac100_open, "jcm800": jcm800_open}
    curves = all_curves()
    print(f"C12K: {equivalent_litres(115):.1f} litres (Jensen: 19.6). A 75 Hz speaker: {equivalent_litres(75):.0f} litres, "
          f"and {closed([7, 40, 75, 7, 6, 0.65])[2]:.0f} Hz in the box")
    for amp_id in sys.argv[1:] or BUILT:
        path = os.path.join(HERE, "..", "Amps", f"{amp_id}.json")
        with open(path, encoding="utf-8") as f:
            amp = json.load(f)
        key = next(c for n, _, c in SPEAKERS if n == amp["speakers"][0]["name"])
        coil = curves[key][1]
        sign = 1 if BUILT[amp_id] == "open" else -1
        change = [sign * closed_db(f, coil, outputs.get(amp_id)) for f in FREQS]
        for count in range(3, 9):
            bells, offset = fit_bells(change, count, gain_weight=0.05)
            worst = max(abs(offset + sum(bell_db(f, b["freq"], b["q"], b["gain"]) for b in bells) - c) for f, c in zip(FREQS, change))
            if worst < 0.5:
                break
        voices = list(amp["voices"].values())
        level = 0.0
        for voice in voices:
            changed = {"outputGainDb": voice["outputGainDb"] + offset, "bands": voice["bands"] + bells}
            level += sum(loudness(voice, tilt) - loudness(changed, tilt) for tilt in (0.0, -6.0)) / 2 / len(voices)
        voices = amp.pop("voices")
        amp["cabinet"] = {"builtWith": BUILT[amp_id],
                          "source": f"{'A closed 4x12 minus an open back' if sign > 0 else 'An open back minus a closed 4x12'}, calculated (Tools/derive_cabinet.py)",
                          "outputGainDb": round(offset + level, 2), "bands": bells}
        amp["voices"] = voices
        with open(path, "w", encoding="utf-8") as f:
            json.dump(amp, f, indent=2)
            f.write("\n")
        print(f"{amp_id:13} {len(bells)} bells, max error {worst:.2f} dB, " + "  ".join(f"{FREQS[i]:.0f}: {change[i] + level:+.1f}" for i in range(0, 60, 5)))


if __name__ == "__main__":
    main()
