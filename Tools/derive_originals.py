#!/usr/bin/env python3
"""Builds the made-up amps, all but the Skywave Receiver.

usage: derive_originals.py            prints what "AmpTool tone" checks Source/ToneStack.cpp against
       derive_originals.py --write [AMP ...]  also writes Amps/*.json for them, without their other speakers. Then, with their names
                                      after each, run derive_drive.py, derive_all_speakers.py and derive_all_speakers.py --level

Nothing here was measured or copied: every number is a choice. Each amp was given one idea that no other amp here has.

    Hadal Lantern   Dark and clean, as if heard through a lot of water. A slow, wide chorus and a five second hall. Turned
                    up, the bass gives way first and the top stays clear
    Caldera Forge   Heavy and tight. Two formulas in a row with the bass kept out of the first, the second off centre, and
                    a voice with its middle pushed forward. Dry
    Vacancy Motel   On the edge of breaking up, scooped and bright, in a long spring. Its tremolo flickers: on at once, off
                    slowly, like a neon tube with a bad starter. The tone knobs come before the distortion, so they feed it

For a kind of music:

    Substation 8    Modern metal, for low tunings. More gain than the Caldera, but with the bass cut harder ahead of it, so low notes
                    stay clearer. The middle is scooped, and a gate that makes the stops silent
    Roller Rink     Funk and disco. Clean and bright, through a compressor that lets the pick through and a filter that quacks
    Hen House       Country. Twang, a compressor and a slapback echo

And for none:

    Whispering Parlour  It talks. Three resonances like a mouth's, whose vowel follows how hard it's played, and a whisper behind
    Derelict Satellite  Multiplied by a drifting tone, over a bad connection
    Insert Coin     Few levels and few samples, and a square wave an octave below that follows the guitar

(The other made-up amp, the Skywave Receiver, copies a web page's: see derive_skywave.py.)
"""
import json
import os
import sys

from derive_channel import loudness, voice_db
from derive_skywave import KNOB_DB, LOUDNESS, bell, peak_db

HERE = os.path.dirname(os.path.abspath(__file__))


def cuts(low, low_slope, high, high_slope):
    return [{"type": "lowCut", "freq": low, "q": 1.0, "slope": low_slope}, {"type": "highCut", "freq": high, "q": 1.0, "slope": high_slope}]


def flicker(deepest):
    """Full at the moment it's on, and darker the further the knob is up: "deepest" dB at 10, rising faster towards the end."""
    return [[0.0, round(10 ** (deepest * (k / 10) ** 1.35 / 20) - 1, 4)] for k in range(11)]


AMPS = {
    "hadal": {
        "name": "Hadal Lantern", "order": 22, "speaker": ("Pressure Hull", "Hadal"),
        "cuts": cuts(58, 12, 5200, 24), "fixed": [(240, 0.9, 1.5)],
        "knobs": [("Glint", 2600, 0.7, 2.0), ("Pressure", 520, 0.7, -4.0), ("Abyss", 110, 0.8, 4.0)],  # as in Source/ToneStack.cpp
        "startsAt": {"drive": 0.5, "reverb": 3.5, "chorus": True},
        "artifacts": (3.0, 3.5, 2.5, 6.0, "a slow amp that swells after each note"),
        "chorus": {"source": "Chosen: slower, wider and later than the JC-40's.", "fixedHz": 0.6, "shortestMs": 3.9, "longestMs": 7.3, "vibratoCents": 35, "vibratoSweepMs": 3.4,
                   "outputGainDb": 0.0, "bands": [{"type": "highCut", "freq": 6000, "q": 1.0, "slope": 12}]},
        "reverb": {"source": "Chosen: the JC-40's kind of hall, but longer and darker.", "type": "hall", "seconds": 5.0, "topHz": 4200, "bassHz": 140, "fullDb": 2, "stereo": True}},
    "caldera": {
        "name": "Caldera Forge", "order": 23, "speaker": ("Anvil Speaker", "Caldera"),
        "cuts": cuts(92, 24, 5000, 30), "fixed": [(300, 1.1, -3.5)],
        "knobs": [("Flare", 3000, 0.9, 4.0), ("Core", 750, 0.7, 3.5), ("Magma", 105, 1.0, 3.5)],
        "startsAt": {"drive": 6.0},
        "artifacts": (1.5, 0.5, 1.0, 2.0, "stiff, so that it stays tight")},
    "vacancy": {
        "name": "Vacancy Motel", "order": 24, "speaker": ("Drive-In Speaker", "Vacancy"),
        "cuts": cuts(76, 12, 6400, 24), "fixed": [],
        "knobs": [("Neon", 3600, 0.8, 4.5), ("Dust", 600, 0.7, -5.0), ("Highway", 140, 0.8, 2.5)],
        "startsAt": {"drive": 2.5, "reverb": 3.5, "tremolo": 4.0},
        "artifacts": (4.5, 2.0, 3.0, 5.5, "a small, tired tube amp"),
        "reverb": {"source": "Chosen: three springs of unlike lengths, as long as the Deluxe Reverb's.", "type": "spring", "topHz": 4200, "bassHz": 280, "fullDb": 3, "delaysMs": [31, 36, 41], "seconds": 3.4},
        "tremolo": {"source": "Chosen: a neon tube with a bad starter.", "knob": "Flicker", "speedHz": 3.6, "hardness": 2.5, "onMs": 45, "offMs": 6, "curve": flicker(20)}},

    "substation": {
        "name": "Substation 8", "order": 25, "speaker": ("Transformer Cab", "Substation"),
        "cuts": cuts(72, 24, 5600, 36), "fixed": [(230, 1.0, -2.0), (1500, 1.0, 2.0)],
        "knobs": [("Arc", 3400, 0.8, 4.5), ("Load", 620, 0.7, -5.5), ("Ground", 95, 1.0, 4.0)],
        "startsAt": {"drive": 7.0},
        "artifacts": (0.8, 0.2, 0.6, 1.2, "as stiff as they come"),
        "specials": [("gate", "Gate", 5)]},
    "rollerrink": {
        "name": "Roller Rink", "order": 26, "speaker": ("Rink PA", "Roller Rink"),
        "cuts": cuts(95, 12, 8200, 18), "fixed": [(300, 1.0, -1.5)],
        "knobs": [("Glitter", 4200, 0.7, 4.0), ("Groove", 850, 0.8, -2.5), ("Bump", 125, 0.9, 2.0)],
        "startsAt": {"drive": 0.5},
        "artifacts": (1.0, 0.5, 0.8, 1.5, "quick to recover"),
        "specials": [("wah", "Quack", 2.5), ("squeeze", "Squeeze", 5)]},
    "henhouse": {
        "name": "Hen House", "order": 27, "speaker": ("Feed Bucket", "Hen House"),
        "cuts": cuts(88, 12, 7200, 24), "fixed": [(1300, 1.2, 1.5)],
        "knobs": [("Cluck", 2900, 0.8, 5.0), ("Yolk", 520, 0.7, -3.0), ("Straw", 120, 0.9, 1.0)],
        "startsAt": {"drive": 1.5, "reverb": 3.5},
        "artifacts": (2.5, 1.0, 1.8, 2.8, "a loud, clean tube amp"),
        "reverb": {"source": "Chosen: a tape machine's slapback, the sound of Sun's records of the 1950s.", "type": "echo", "knob": "Slapback", "startMs": 118, "seconds": 0.5,
                   "topHz": 3800, "bassHz": 180, "fullDb": 0},
        "specials": [("squeeze", "Squeeze", 4)]},
    "seance": {
        # Its id is from its first name, Séance Parlour. Saved projects find its settings by that.
        "name": "Whispering Parlour", "order": 28, "speaker": ("Curio Cabinet", "Parlour"),
        "cuts": cuts(80, 12, 4800, 18), "fixed": [],
        "knobs": [("Candle", 2700, 0.8, 1.5), ("Medium", 700, 0.7, 2.5), ("Grave", 130, 0.9, 3.0)],
        "startsAt": {"drive": 3.0, "reverb": 4.0},
        "artifacts": (4.0, 4.0, 2.0, 6.0, "it breathes in before it speaks"),
        "reverb": {"source": "Chosen: a hall, darker than any room that size.", "type": "hall", "seconds": 3.6, "topHz": 3200, "bassHz": 180, "fullDb": 2, "stereo": True},
        "specials": [("whisper", "Whisper", 2), ("voices", "Voices", 6.5)]},
    "satellite": {
        "name": "Derelict Satellite", "order": 29, "speaker": ("Hull Plate", "Satellite"),
        "cuts": cuts(115, 18, 5400, 24), "fixed": [(1700, 2.5, 3.0)],
        "knobs": [("Beacon", 2600, 0.8, 3.5), ("Drift", 900, 0.7, 2.0), ("Gravity", 110, 0.9, 1.0)],
        "startsAt": {"drive": 2.5, "reverb": 3.0},
        "artifacts": (2.0, 3.0, 2.0, 3.0, "slow to let go"),
        "reverb": {"source": "Chosen: a hall, with nothing in it.", "type": "hall", "seconds": 3.0, "topHz": 6000, "bassHz": 250, "fullDb": 2, "stereo": True},
        "specials": [("ring", "Orbit", 4), ("dropouts", "Signal Loss", 3)]},
    "insertcoin": {
        "name": "Insert Coin", "order": 30, "speaker": ("Arcade Cabinet", "Insert Coin"),
        "cuts": cuts(75, 12, 9000, 12), "fixed": [],
        "knobs": [("Pixel", 3200, 0.8, 2.5), ("Combo", 800, 0.7, 3.0), ("Boss", 110, 0.9, 2.5)],
        "startsAt": {"drive": 5.0},
        "artifacts": (0.5, 0.1, 0.5, 0.8, "a chip doesn't sag"),
        "specials": [("sub", "Player 2", 3), ("crush", "8-Bit", 6)]},
}


def voice(name):
    a = AMPS[name]
    bands = [*a["cuts"], *(bell(f, q, g) for _, f, q, g in reversed(a["knobs"])), *(bell(*b) for b in a["fixed"])]
    out = {"source": "Made up (Tools/derive_originals.py)", "outputGainDb": 0.0, "bands": bands}
    out["outputGainDb"] = round(LOUDNESS - loudness(out), 2)
    return out


def curve_db(name, f):
    return voice_db({**voice(name), "outputGainDb": 0.0}, f)


def amp(name):
    a = AMPS[name]
    sag, bloom, give, soften, why = a["artifacts"]
    return {
        "id": name, "name": a["name"], "group": "Originals", "order": a["order"], "look": f"{name}Panel", "cones": 1,
        "tone": {"circuit": name, "reference": {k.lower(): 5.0 for k, *_ in a["knobs"]}, "note": "Each knob is one of the voice's bells."},
        "startsAt": {**a["startsAt"], "note": "Where these are when the amp is first chosen, 0-10. The real amps all start at 0."},
        "artifacts": {"sagDb": sag, "bloomDb": bloom, "lowGiveDb": give, "softenDb": soften, "note": f"dB with the knob at 10. Chosen: {why}."},
        "drive": {},
        **{effect: a[effect] for effect in ("chorus", "tremolo", "reverb") if effect in a},
        **({"specials": [{"type": t, "knob": k, "start": s} for t, k, s in a["specials"]]} if "specials" in a else {}),
        "speakers": [{"name": a["speaker"][0], "from": a["speaker"][1]}],
        "voices": {"refined": voice(name)}}


def main():
    settings = ((1, 0.5, 0), (0, 1, 1), (0.8, 0, 0.3))
    for name, a in AMPS.items():
        rows = [[sum(peak_db(f, freq, q, noon + KNOB_DB * (2 * k - 1)) - peak_db(f, freq, q, noon) for k, (_, freq, q, noon) in zip(knobs, a["knobs"]))
                 for f in (80, 400, 2000, 8000)] for knobs in settings]
        print(f"             Solved {{ ToneCircuitType::{name}, {{ {{ " + ", ".join("{ " + ", ".join(f"{v:.2f}" for v in row) + " }" for row in rows) + " } } },")
        if "--write" in sys.argv and (name in sys.argv or sys.argv[-1] == "--write"):
            with open(os.path.join(HERE, "..", "Amps", f"{name}.json"), "w", encoding="utf-8") as f:
                json.dump(amp(name), f, indent=2, ensure_ascii=False)
                f.write("\n")


if __name__ == "__main__":
    main()
