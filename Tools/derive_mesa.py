#!/usr/bin/env python3
"""Builds the Mesa/Boogie Trem-O-Verb's Clean voice without any recording of one.

usage: derive_mesa.py "DELUXE REVERB.ffp" Amps/tremoverb.json

Like derive_twin.py, it starts from a recording of a Deluxe Reverb, which holds the mic and the
room, and adds what's different about the other amp. The two circuits share less than the Twin and
the Deluxe do, so here each is solved from its drawing, stage by stage from the first plate to the
phase inverter, and the Deluxe's response is taken off before the Mesa's goes on:

    Preamp     Fender's AB763 Vibrato channel, against Mesa's RR-1E drawing. The Orange channel set
               to Clean closes LDRs 2, 7, 9, 10, 12, 18, 19 and 22 to 25, and opens 3, 4 and 13 (from
               the table on the drawing), so the first, second and fourth stages have no bypass capacitor.
    Output     how hard each amp's feedback holds the speaker, and the Mesa's Presence control
    Speaker    Celestion Vintage 30 instead of the '65 Reissue's Jensen C12K

Assumed: the Deluxe's knobs at noon, its volume at 5; on the Mesa Gain, Treble, Mid, Bass and
Presence at 5, Master at 3 and Reverb off; linear Treble and Mid pots, a log Bass pot (the drawing
doesn't say); no effects loop; normal (not cloned) channels.

With no arguments it prints the tone stack's and Presence's responses, which "AmpTool tone" checks
Source/ToneStack.cpp against.
"""
import json
import math
import os
import sys

from derive_channel import FREQS, fit_bells, loudness, voice_db
from derive_twin import HERE, coil, db, load_speakers, par, smooth, stack_db, bright_db, taper
from ffp_to_json import convert

BELLS = 10
U, N, P, K, M = 1e-6, 1e-9, 1e-12, 1e3, 1e6

# 12AX7: gain, plate resistance, and the capacitance that its gain multiplies (grid to plate).
MU, RA, CGP = 100, 62 * K, 1.6 * P


def stage(load, cathode=0.0, plate=100 * K):
    """(output impedance, input capacitance) of a triode. 'load' is everything on its plate."""
    ra = RA + (MU + 1) * cathode
    return par(ra, plate), CGP * (1 + MU * load / (load + ra)) + 7 * P  # 7 pF: grid to cathode, and wiring


def transfer(f, parts, out, followers=()):
    """Voltage at node 'out' with 1 V at node 'in'. parts: (node, node, 'r' or 'c', value); 0 is ground.
    followers: (node, node it follows, gain)."""
    nodes = sorted({n for a, b, *_ in parts for n in (a, b)} - {0, "in"})
    at = {n: i for i, n in enumerate(nodes)}
    g = [[0j] * (len(nodes) + 1) for _ in nodes]
    for a, b, kind, value in parts:
        y = 1 / value if kind == "r" else 2j * math.pi * f * value
        for i, j in ((a, b), (b, a)):
            if i in at:
                g[at[i]][at[i]] += y
                if j == "in":
                    g[at[i]][-1] += y
                elif j in at:
                    g[at[i]][at[j]] -= y
    for a, b, gain in followers:
        g[at[a]] = [0j] * (len(nodes) + 1)
        g[at[a]][at[a]], g[at[a]][at[b]] = 1, -gain
    for i in range(len(nodes)):
        p = max(range(i, len(nodes)), key=lambda r: abs(g[r][i]))
        g[i], g[p] = g[p], g[i]
        for r in range(len(nodes)):
            if r != i and g[r][i]:
                k = g[r][i] / g[i][i]
                g[r] = [x - k * y for x, y in zip(g[r], g[i])]
    return g[at[out]][-1] / g[at[out]][at[out]]


# ---- Preamps -----------------------------------------------------------------------

INVERTER = 1.9 * M  # a 1M grid leak, returned to the tail, which follows about half the signal


def deluxe_db(f):
    total = stack_db(f, fixed_middle=6.8 * K) + bright_db(f, 47 * P)
    # Second stage, into the reverb mixer.
    source, grid = stage(100 * K)
    total += db(transfer(f, [("in", "p", "r", source), ("p", "c", "c", 20 * N), ("c", "g", "r", 3.3 * M), ("c", "g", "c", 10 * P),
                             ("g", 0, "r", 220 * K), ("g", 0, "r", 470 * K), ("g", 0, "c", grid)], "g"))
    lower = 1 * M * taper(0.5, 0.1)
    total += db(1 / (1 + 2j * math.pi * f * grid * par(lower, 1 * M - lower + 70 * K)))
    # Third stage, across the tremolo's Intensity pot into the inverter.
    total += db(transfer(f, [("in", "p", "r", source), ("p", "c", "c", 0.1 * U), ("c", 0, "r", 50 * K),
                             ("c", "g", "c", 1 * N), ("g", 0, "r", INVERTER)], "g"))
    return total


def mesa_stack_parts(treble, middle, bass):
    """Orange channel, from the cathode follower to the treble wiper, with its fixed treble roll-off."""
    t, m, b = min(max(treble, 1e-4), 1 - 1e-4), min(max(middle, 1e-3), 1 - 1e-4), taper(bass, 0.1)
    return [("in", "a", "r", 1 * K), ("a", "t", "c", 500 * P), ("t", "w", "r", 250 * K * (1 - t)), ("w", "b", "r", 250 * K * t),
            ("a", "m", "r", 47 * K), ("m", "b", "c", 20 * N), ("m", "d", "c", 20 * N),
            ("b", "d", "r", 1 * M * b + 25 * K * (1 - m)), ("d", 0, "r", 25 * K * m),
            ("w", "x", "r", 32 * K), ("x", 0, "c", 3 * N)]


MASTER = 1 * M * taper(0.3, 0.1)
MIXER = par(100 * K, 220 * K, 320 * K)  # with the two Reverb pots, turned down
STACK_LOAD = par(82 * K, 1 * M - MASTER) + par(MASTER, 1.22 * M, 3.3 * M)


def mesa_stack_db(f, treble=0.5, middle=0.5, bass=0.5):
    """As the plugin has it: what follows is a plain resistor."""
    return db(transfer(f, mesa_stack_parts(treble, middle, bass) + [("w", 0, "r", STACK_LOAD)], "w"))


def mesa_stages(f, gain=0.5):
    k18 = 1.8 * K
    # V1a, the Clean pad (120 pF and 2M2), and the Gain pot with its bright capacitors.
    source, _ = stage(0, k18, 220 * K)
    _, grid = stage(par(100 * K, 1.47 * M), k18)
    lower = 250 * K * taper(gain, 0.1)
    first = transfer(f, [("in", "p", "r", source), ("p", "n", "c", 20 * N), ("n", 0, "r", 2.2 * M), ("n", "t", "c", 120 * P), ("n", "t", "r", 2.2 * M),
                         ("t", "w", "r", 250 * K - lower), ("t", "w", "c", 1.68 * N), ("w", 0, "r", lower),
                         ("w", "g", "r", 470 * K), ("g", 0, "c", 20 * P + grid)], "g")
    # V2a.
    source, _ = stage(0, k18)
    _, grid = stage(100 * K, 39 * K)
    second = transfer(f, [("in", "p", "r", source), ("p", "n", "c", 20 * N), ("n", "g", "r", 470 * K), ("g", 0, "r", 1 * M), ("g", 0, "c", grid)], "g")
    # V2b, with 1 nF across its plate resistor.
    source, _ = stage(0, 39 * K)
    _, grid = stage(220 * K, k18)
    third = transfer(f, [("in", "p", "r", source), ("p", 0, "c", 1 * N), ("p", "n", "c", 20 * N), ("n", 0, "r", 330 * K), ("n", "g", "r", 220 * K),
                         ("g", 0, "c", grid)], "g")
    # V3 and the tone stack, then the Master and the reverb mixer, into V5b.
    _, grid = stage(par(120 * K, 1 * M), 0, 120 * K)
    tone = transfer(f, mesa_stack_parts(0.5, 0.5, 0.5) + [
        ("w", "v", "r", 82 * K), ("w", "v", "r", 1 * M - MASTER), ("v", 0, "r", MASTER),
        ("v", "r", "r", 1 * M), ("v", "q", "r", 470 * K), ("q", "r", "c", 250 * P), ("r", 0, "r", 220 * K),
        ("v", "g", "r", 3.3 * M), ("v", "g", "c", 20 * P), ("g", 0, "r", MIXER), ("g", 0, "c", grid)], "g")
    return {"gain": db(first), "stage 2": db(second), "stage 3": db(third), "tone": db(tone)}


# ---- Output stages -----------------------------------------------------------------

# Volts at an 8 ohm speaker per volt between the inverter's grids, without feedback: the figure that
# gives both of derive_twin.py's estimates. Mesa's 12AX7 inverter has slightly more gain than the Twin's 12AT7.
OPEN_GAIN = 23.0
MESA_GAIN = OPEN_GAIN * 1.2
DELUXE_FEEDBACK = 47 / (820 + 47)


def presence_feedback(f, presence):
    """Fraction of the speaker's voltage fed back. Two 47k (LDR 24 adds the second) into 4k7, which Presence shunts."""
    s = 2j * math.pi * f
    shunt = 25 * K * (1 - min(max(presence, 0.0), 1.0)) + 1 / (s * 0.1 * U)
    lower = par(4.7 * K, shunt)
    return lower / (lower + 23.5 * K + 1 / (s * 0.1 * U))


def output_db(f, speaker, gain, feedback):
    """Pentodes are a current source, so without feedback the voltage follows the speaker's impedance."""
    open_loop = gain * coil(f, speaker) / 8
    return db(open_loop / (1 + open_loop * feedback))


def presence_db(f, presence):
    """As the plugin has it: an 8 ohm load, and no capacitor in series with the feedback."""
    s = 2j * math.pi * f
    lower = par(4.7 * K, 25 * K * (1 - presence) + 1 / (s * 0.1 * U))
    return db(1 / (1 + MESA_GAIN * lower / (lower + 23.5 * K)))


# ---- Putting it together -----------------------------------------------------------

def fit_voice(target, low_cut, fade_hz=(5000, 8000), bell_count=BELLS):
    """The Deluxe's own low cut, one high cut and bells. As on the Twin, the cut is the whole of the
    treble roll-off, so the High Cut knob can open the sound: it's the closest match from 4 kHz up."""
    shoulder = [t for f, t in zip(FREQS, target) if 3000 < f < 4500]
    level = sum(shoulder) / len(shoulder)
    best = None
    for slope in (12, 18, 24, 30, 36):
        for step in range(97):
            cut = {"type": "highCut", "freq": round(3000 * 2 ** (step / 64), 4), "q": 1.0, "slope": slope}
            error = [voice_db({"outputGainDb": level, "bands": [cut]}, f) - t for f, t in zip(FREQS, target) if 4000 < f < 10500]
            rms = math.sqrt(sum(e * e for e in error) / len(error))
            if best is None or rms < best[0]:
                best = rms, cut
    cuts = [low_cut, best[1]]
    print(f"\nhigh cut {cuts[1]['freq']:.0f} Hz, {cuts[1]['slope']} dB/oct: rms {best[0]:.2f} dB from 4 to 10.5 kHz")

    # What's left for the bells. It fades to the shoulder's level across fade_hz, so they don't roll off too,
    # and stays level below the guitar's lowest note, where there's only rumble to boost.
    lowest = next(i for i, f in enumerate(FREQS) if f > 75)
    target = [t - voice_db({"outputGainDb": 0, "bands": cuts}, f) for f, t in zip(FREQS, target)]
    target[:lowest] = [target[lowest]] * lowest
    rest = []
    for f, t in zip(FREQS, target):
        fade = min(max(math.log2(f / fade_hz[0]) / math.log2(fade_hz[1] / fade_hz[0]), 0.0), 1.0)
        rest.append(t * (1 - fade) + level * fade)
    bells, offset = fit_bells(rest, bell_count, gain_weight=0.05)
    voice = {"outputGainDb": offset, "bands": cuts + bells}
    error = [voice_db({"outputGainDb": offset, "bands": bells}, f) - t for f, t in zip(FREQS, target) if 75 < f < 9000]
    print(f"voice against the target, 75 Hz to 9 kHz: rms {math.sqrt(sum(e * e for e in error) / len(error)):.2f} dB, max {max(map(abs, error)):.2f} dB")
    print("  error: " + "  ".join(f"{FREQS[i]:.0f}: {voice_db({"outputGainDb": offset, "bands": bells}, FREQS[i]) - target[i]:+.1f}" for i in range(11, 95, 4)))
    return voice


def main():
    if len(sys.argv) == 1:
        for k in ((0.5, 0.5, 0.5), (1, 0.5, 0), (0, 1, 1), (0.8, 0, 0.3)):
            print(k, " ".join(f"{f}:{mesa_stack_db(f, *k):.2f}" for f in (80, 400, 2000, 8000)))
        for k in (0, 0.5, 1):
            print("presence", k, " ".join(f"{f}:{presence_db(f, k) - presence_db(1, k):.2f}" for f in (80, 400, 2000, 8000)))
        return
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    preset, amp_path = sys.argv[1:]
    base = convert(preset)
    curves = load_speakers()
    c12k, c12k_coil = curves["Jensen C12K"]
    v30, v30_coil = curves["Vintage 30"]

    stages = [mesa_stages(f) for f in FREQS]
    rows = {"- Deluxe": [-deluxe_db(f) for f in FREQS]}
    for name in stages[0]:
        rows[name] = [s[name] for s in stages]
    rows["output"] = [output_db(f, v30_coil, MESA_GAIN, presence_feedback(f, 0.5)) - output_db(f, c12k_coil, OPEN_GAIN, DELUXE_FEEDBACK) for f in FREQS]
    rows["speaker"] = smooth([b - a for a, b in zip(c12k, v30)])
    k = min(range(len(FREQS)), key=lambda i: abs(FREQS[i] - 500))
    total = [voice_db(base, f) + sum(r[i] for r in rows.values()) for i, f in enumerate(FREQS)]
    total = [t - total[k] for t in total]
    print("\n  dB re 500 Hz:  Deluxe " + " ".join(f"{n:>8}" for n in rows) + "     Mesa")
    for i in range(0, len(FREQS), 6):
        print(f"  {FREQS[i]:7.0f} Hz  " + " ".join(f"{v:+8.1f}" for v in [voice_db(base, FREQS[i]) - voice_db(base, FREQS[k])]
                                                  + [r[i] - r[k] for r in rows.values()] + [total[i]]))

    fitted = fit_voice(total, next(b for b in base["bands"] if b["type"] == "lowCut"))
    voice = {"source": f"{base['source']} + the differences between Mesa's Trem-O-Verb (Orange channel, Clean) with Vintage 30s and Fender's AB763 Deluxe Reverb (Tools/derive_mesa.py)",
             "outputGainDb": fitted["outputGainDb"], "bands": fitted["bands"],
             "note": "Not a recording of a Trem-O-Verb: a recording of a Deluxe Reverb, changed by the circuit and speaker differences. The treble roll-off is all in the high cut, so the High Cut knob can open it."}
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
