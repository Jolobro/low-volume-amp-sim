#!/usr/bin/env python3
"""Works out the JC-40's chorus and vibrato from the circuit they come from.

usage: derive_chorus.py [AMP.json]      writes "chorus" into AMP.json; without one it only prints the figures

Roland publishes no figures for the JC-40, and none has been measured. It's a digital amp made to sound like the JC-120,
whose effect Roland also sold as the Boss CE-1 pedal. The CE-1's factory drawing (ET-10D) is public, so this is that:

    Delay      A triangle from 1.43 to 4.39 ms: the CE-1's oscillator and the clock of its delay chip, simulated part by
               part in the Guitar Pedal Emulator project (Source/Pedals/BossCE1.h). The drawing itself gives 5 to 16 us
               for the clock, which is 1.3 to 4.1 ms.
    Fixed      0.77 Hz, or 1.3 s a cycle: what the JC-120's service notes are quoted as setting its chorus to. A repair
               thread (music-electronics-forum.com, 969356) has 0.8 Hz.
    Vibrato    From the same simulation: with Depth up it bends a note 53 to 61 cents either way at any speed it has,
               3.7 to 13.4 Hz. At its slowest that takes 2.55 ms of sweep, which is taken to be the most it does.
    Tone       What the late copy loses: the CE-1's filters either side of the delay chip, solved here. TONE was fitted to
               them, and this checks it.

The copy is levelled to be as loud as the direct sound. The rest is in the JC-40's own manual: the direct sound is on the
left and the effect on the right, and Speed and Depth do nothing on Fixed.
"""
import json
import sys

from derive_channel import FREQS, loudness, voice_db
from derive_mesa import K, N, P, transfer
from derive_twin import db

FIGURES = {"fixedHz": 0.77, "shortestMs": 1.43, "longestMs": 4.39, "vibratoCents": 57, "vibratoSweepMs": 2.55}
TONE = [{"type": "highCut", "freq": 8300, "q": 1.0, "slope": 30},
        {"type": "bell", "freq": 8210, "q": 1.525, "gain": -6.53, "slope": 12},
        {"type": "bell", "freq": 1808, "q": 0.7, "gain": 1.1, "slope": 12}]

# in, then each junction towards o, the transistor that follows it.
BEFORE = [("in", "a", "r", 22 * K), ("in", "a", "c", 6.8 * N), ("a", 0, "r", 10 * K), ("a", "b", "r", 10 * K), ("b", "o", "c", 4.7 * N),
          ("b", "c", "r", 10 * K), ("c", 0, "c", 1 * N)]
AFTER = [("in", "a", "r", 22 * K), ("a", 0, "c", 4.7 * N), ("a", "b", "r", 6.8 * K), ("b", "o", "c", 1 * N), ("b", "c", "r", 15 * K),
         ("c", "o", "c", 1 * N), ("c", "d", "r", 15 * K), ("d", 0, "c", 470 * P)]


def tone_db(f):
    def at(f):
        return db(transfer(f, BEFORE, "o", [("o", "c", 0.99)]) * transfer(f, AFTER, "o", [("o", "d", 0.99)]))
    return at(f) - at(300)


def main():
    if len(sys.argv) > 2:
        sys.exit(__doc__)
    def fitted_db(f):
        return voice_db({"outputGainDb": 0.0, "bands": TONE}, f)

    errors = [fitted_db(f) - tone_db(f) - fitted_db(300) for f in FREQS if 80 < f < 10000]
    print(f"tone within {max(map(abs, errors)):.2f} dB from 80 Hz to 10 kHz:", " ".join(f"{f} Hz {tone_db(f):+.1f}" for f in (1000, 2000, 4000, 6000, 8000, 10000)))
    if len(sys.argv) == 1:
        return
    path = sys.argv[1]
    with open(path, encoding="utf-8") as f:
        amp = json.load(f)
    voice = amp["voices"]["refined"]
    level = loudness(voice) - loudness({"outputGainDb": voice["outputGainDb"], "bands": voice["bands"] + TONE})
    chorus = {"source": "The Boss CE-1's circuit, which came from the JC-120. Not measured on a JC-40. See Tools/derive_chorus.py.", **FIGURES,
              "outputGainDb": round(level, 2), "bands": TONE}
    old, amp = amp, {}
    for key, value in old.items():
        if key != "chorus":
            amp[key] = value
        if key == "drive":
            amp["chorus"] = chorus
    with open(path, "w", encoding="utf-8") as f:
        json.dump(amp, f, indent=2)
        f.write("\n")


if __name__ == "__main__":
    main()
