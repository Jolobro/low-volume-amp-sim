#!/usr/bin/env python3
"""Builds the AC100's voice from the recordings of the AC30 as well, for its second input, and compares the results.

usage: compare_ac100.py FOLDER      writes "ac100 from ac30 brilliance.json" and "... normal.json" there. The plugin doesn't use them.
       compare_ac100.py --add       puts the Brilliance one in Amps/ac100.json as its "AC30" input. Run it after derive_ac100.py,
                                    and before derive_all_speakers.py --level and derive_cabinet.py.

derive_ac100.py starts from a Deluxe Reverb. This starts from the AC30's two voices instead, less that channel's circuit and
Greenbacks, plus the same AC100 head and cabinet. The AC30's circuit is JMI's, as in Source/ToneStack.cpp:

    Brilliance   500 pF into the volume control, with 220 pF across it, then Top Boost (OS/010) with both knobs at 5
    Normal       47 nF into the volume control and nothing else
    both         Cut at 1.5, four EL84s without feedback, an open back

The two channels should give the same AC100. How far they don't is a measure of the errors in this way of doing it.
"""
import json
import math
import os
import sys

from derive_ac100 import AMPS, ac100_output, ac100_preamp
from derive_all_speakers import all_curves
from derive_channel import FREQS, fit_bells, loudness, voice_db
from derive_gallagher import FOLLOWER, jw, tube
from derive_mesa import K, M, N, P, U, RA, fit_voice, transfer
from derive_twin import HERE, db, drive_db, par, smooth, taper

AC30_LOAD = 544 * K
AC30_SOURCE = 38 / 4  # EL84s: 38k each, two a side, against 4k plate to plate


def ac30_preamp(f, bright):
    first, source, _ = tube(f, 100 * K, 1.5 * K, 25 * U)
    lower = 500 * K * taper(0.5, 0.1)
    _, _, grid = tube(f, 100 * K, 1.5 * K, 25 * U)
    volume = [("in", "p", "r", source), ("p", "n", "c", 500 * P if bright else 47 * N), ("n", "g", "r", 500 * K - lower), ("g", 0, "r", lower), ("g", 0, "c", grid)]
    if not bright:
        return db(first) + db(transfer(f, volume, "g"))
    t = b = taper(0.5, 0.1)
    stack = [("in", "a", "r", FOLLOWER), ("a", "t", "c", 50 * P), ("t", "w", "r", 1 * M * (1 - t)), ("w", "b", "r", 1 * M * t),
             ("a", "m", "r", 100 * K), ("m", "b", "c", 22 * N), ("m", "d", "c", 22 * N),
             ("b", "d", "r", 1 * M * b), ("d", 0, "r", 1 * M * (1 - b)), ("d", 0, "r", 10 * K), ("w", 0, "r", AC30_LOAD)]
    return db(first) + db(transfer(f, volume + [("n", "g", "c", 220 * P)], "g")) + db(transfer(f, stack, "w"))


def cut_db(f, cut=0.15):
    r, source = 250 * K * taper(1 - cut, 0.1), par(par(RA, 100 * K), 220 * K)
    return db((1 + jw(f) * r * 4.7 * N) / (1 + jw(f) * (r + 2 * source) * 4.7 * N))


def share_cuts(voice, main):
    """The same curve with the main voice's cuts, since an amp's inputs share the Low Cut and High Cut knobs."""
    cuts = [b for b in main["bands"] if b["type"] != "bell"]
    rest = [voice_db(voice, f) - voice_db({"outputGainDb": 0, "bands": cuts}, f) for f in FREQS]
    low, high = (min(range(len(FREQS)), key=lambda i: abs(FREQS[i] - hz)) for hz in (50, 10000))
    rest = [rest[min(max(i, low), high)] for i in range(len(FREQS))]  # level beyond the guitar's range
    best = None
    for count in range(9, 16):
        bells, offset = fit_bells(rest, count, gain_weight=0.05)
        worst = max(abs(voice_db({"outputGainDb": offset, "bands": bells}, f) - r) for f, r in zip(FREQS, rest))
        if best is None or worst < best[0]:
            best = worst, bells, offset
        if worst < 0.3:
            break
    worst, bells, offset = best
    print(f"with the main voice's cuts: {len(bells)} bells, max error {worst:.2f} dB from 50 Hz to 10 kHz")
    shared = {"source": voice["source"], "outputGainDb": offset, "bands": cuts + bells,
              "note": "Not a recording of this amp: a recording of an AC30, changed by the circuit and speaker differences."}
    level = sum(loudness(main, tilt) - loudness(shared, tilt) for tilt in (0.0, -6.0)) / 2
    shared["outputGainDb"] = round(offset + level, 2)
    return shared


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    curves = all_curves()
    greenback, green_coil = curves["G12M Greenback"]
    horns, horn_coil = curves["Blue + Midax"]
    amps = os.path.join(HERE, "..", "Amps")
    ac30, ac100 = (json.load(open(os.path.join(amps, f"{a}.json"), encoding="utf-8")) for a in ("ac30", "ac100"))
    speaker = smooth([b - a for a, b in zip(greenback, horns)])
    found = {"deluxe": ac100["voices"]["refined"]}
    targets = {}
    for name, key in (("brilliance", "refined"), ("normal", "normal")):
        total = [voice_db(ac30["voices"][key], f) - ac30_preamp(f, key == "refined") - cut_db(f) - drive_db(f, green_coil, AC30_SOURCE)
                 + ac100_preamp(f, 0) + ac100_output(f, horn_coil) + s for f, s in zip(FREQS, speaker)]
        k = min(range(len(FREQS)), key=lambda i: abs(FREQS[i] - 500))
        targets[name] = total = [t - total[k] for t in total]
        voice = fit_voice(total, next(b for b in ac30["voices"][key]["bands"] if b["type"] == "lowCut"), (8000, 12000), 11)
        voice["source"] = f"{ac30['voices'][key]['source']} + the differences between {AMPS['ac100'][0]} and the AC30 (Tools/compare_ac100.py)"
        voice["outputGainDb"] = round(voice["outputGainDb"] + loudness(found["deluxe"]) - loudness(voice), 2)
        found[name] = voice
        if sys.argv[1] == "--add":
            continue
        amp = {**ac100, "name": f"Vox AC100 (from AC30 {name})", "speakers": ac100["speakers"][:1], "voices": {"refined": voice}}
        amp.pop("cabinet")
        amp.pop("channels", None)
        path = os.path.join(sys.argv[1], f"ac100 from ac30 {name}.json")
        with open(path, "w", encoding="utf-8") as f:
            json.dump(amp, f, indent=2)

    if sys.argv[1] == "--add":
        voices = {"refined": found["deluxe"], "ac30": share_cuts(found["brilliance"], found["deluxe"])}
        ac100.pop("voices")
        built = {}
        for key, value in ac100.items():
            if key == "speakers":  # listed before them, as in the AC30's file
                built["channels"] = [{"name": "Deluxe", "voice": "refined"}, {"name": "AC30", "voice": "ac30"}]
            if key != "channels":
                built[key] = value
        with open(os.path.join(amps, "ac100.json"), "w", encoding="utf-8") as f:
            json.dump({**built, "voices": voices}, f, indent=2)
            f.write("\n")

    curve = {n: [voice_db(v, f) for f in FREQS] for n, v in found.items()}
    measured = [voice_db(ac30["voices"]["normal"], f) - voice_db(ac30["voices"]["refined"], f) for f in FREQS]
    solved = [ac30_preamp(f, False) - ac30_preamp(f, True) for f in FREQS]
    mean = sum(s - m for s, m, f in zip(solved, measured, FREQS) if 100 < f < 6000) / sum(100 < f < 6000 for f in FREQS)
    print("\nVoices at equal loudness, dB (the last column checks the AC30's circuit: Normal less Brilliance, solved less measured)")
    print("               deluxe  brilliance   normal   | brill.-deluxe  normal-deluxe  normal-brill. | check")
    for i in range(4, len(FREQS), 4):
        d, b, n = (curve[x][i] for x in ("deluxe", "brilliance", "normal"))
        print(f"  {FREQS[i]:6.0f} Hz  {d:+8.1f}  {b:+8.1f}  {n:+8.1f}   |  {b - d:+8.1f}      {n - d:+8.1f}       {n - b:+8.1f}    | {solved[i] - measured[i] - mean:+.1f}")
    for a, b in (("brilliance", "deluxe"), ("normal", "deluxe"), ("normal", "brilliance")):
        e = [x - y for f, x, y in zip(FREQS, curve[a], curve[b]) if 100 < f < 6000]
        m = sum(e) / len(e)
        print(f"{a} less {b}, 100 Hz to 6 kHz: {math.sqrt(sum((v - m) ** 2 for v in e) / len(e)):.1f} dB rms after levelling")


if __name__ == "__main__":
    main()
