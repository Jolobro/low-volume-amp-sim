#!/usr/bin/env python3
"""Builds the Skywave Receiver: the small amp, speaker and room of the Skywave pedal's web page and its demo video.

usage: derive_skywave.py            prints how close the voice is, and what "AmpTool tone" checks Source/ToneStack.cpp against
       derive_skywave.py --write    also writes Amps/skywave.json, without its other speakers. Then run derive_drive.py,
                                    derive_all_speakers.py and derive_all_speakers.py --level, each with "skywave"

It isn't a model of a real amp, and nothing was recorded. It's a few lines of code, so it can be copied exactly:

    tube     tanh(1.5 x) / 1.5, where x is the signal in full scale. The Drive knob is that 1.5: see derive_drive.py
    EQ       the filters in RECIPE below, as a web browser makes them at 44.1 kHz. The bells are the tone knobs at noon
    room     noise that dies away, 0.3 as loud as its recipe says. It's made in Source/Reverb.cpp

The browser's filters are squeezed together near the top of the range and the plugin's aren't. So its two high cuts were
fitted, as they really came out, by one high cut and two bells. Those belong to the roll-off, so High Cut takes them away too.
"""
import cmath
import json
import math
import os
import sys

from derive_channel import FREQS, loudness, voice_db

RATE = 44100
RECIPE = [("highpass", 82, 1.0, 0), ("peaking", 125, 0.9, 2.5), ("peaking", 430, 0.8, -3.0), ("peaking", 2300, 0.8, 4.5),
          ("lowpass", 4700, 1.122, 0), ("lowpass", 5600, 1.0, 0)]
KNOBS = [("Bite", 2300, 0.8, 4.5), ("Mud", 430, 0.8, -3.0), ("Warmth", 125, 0.9, 2.5)]  # as in Source/ToneStack.cpp
KNOB_DB = 9.0  # what a knob adds to its bell from noon to 10
LOUDNESS = 16.29  # where the other amps' main voices are
START = {"drive": 1.5, "reverb": 1.5}  # as in the video


def bell(freq, q, gain, **more):
    """The usual peaking filter, written as one of Pro-Q's: its Q is the square root of 2 times as large."""
    return {"type": "bell", "freq": freq, "q": round(q * math.sqrt(2), 5), "gain": gain, "slope": 12, **more}


BANDS = [{"type": "lowCut", "freq": 82, "q": 1.41421, "slope": 12}, {"type": "highCut", "freq": 4861, "q": 1.0, "slope": 30},
         *(bell(f, q, g) for _, f, q, g in reversed(KNOBS)), bell(3216, 0.87, 1.28, rollOff=True), bell(7277, 0.96, 6.2, rollOff=True)]


def browser_db(f):
    """The recipe's filters, at RATE."""
    z, total = cmath.exp(-2j * math.pi * f / RATE), 0.0
    for kind, freq, q, gain in RECIPE:
        w = 2 * math.pi * freq / RATE
        c, alpha, a = math.cos(w), math.sin(w) / (2 * q), 10 ** (gain / 40)
        if kind == "peaking":
            top, bottom = (1 + alpha * a, -2 * c, 1 - alpha * a), (1 + alpha / a, -2 * c, 1 - alpha / a)
        else:
            k = (1 - c) / 2 if kind == "lowpass" else (1 + c) / 2
            top, bottom = (k, 2 * k if kind == "lowpass" else -2 * k, k), (1 + alpha, -2 * c, 1 - alpha)
        total += 20 * math.log10(abs((top[0] + z * (top[1] + z * top[2])) / (bottom[0] + z * (bottom[1] + z * bottom[2]))))
    return total


def peak_db(f, freq, q, gain):
    a, s = 10 ** (gain / 40), 1j * f / freq
    return 20 * math.log10(abs((s * s + s * a / q + 1) / (s * s + s / (a * q) + 1)))


def curve_db(f):
    """The plugin's voice, without its level. voice_db() takes every cut to be a plain Butterworth, and the low one isn't."""
    s, r = 1j * f / 82, 82 / f
    return voice_db({"outputGainDb": 0.0, "bands": BANDS}, f) + 10 * math.log10(1 + r ** 4) + 20 * math.log10(abs(s * s / (s * s + s + 1)))


def amp():
    voice = {"source": "The Skywave pedal's web page (Tools/derive_skywave.py)", "outputGainDb": 0.0, "bands": BANDS}
    voice["outputGainDb"] = round(LOUDNESS - loudness(voice), 2)
    return {
        "id": "skywave", "name": "Skywave Receiver", "group": "Originals", "order": 21, "look": "skywavePanel", "cones": 1,
        "tone": {"circuit": "skywave", "reference": {"bite": 5.0, "mud": 5.0, "warmth": 5.0},
                 "note": "Each knob is one of the voice's bells. Noon is the video's setting."},
        "startsAt": {**START, "note": "Where these knobs are when the amp is first chosen, 0-10. This is how the video sounds. Every other amp starts at 0."},
        "artifacts": {"sagDb": 4.0, "bloomDb": 1.5, "lowGiveDb": 3.0, "softenDb": 5.0,
                      "note": "dB with the knob at 10. The video's amp has none of this: these are what a small tube amp might do."},
        "drive": {},
        "reverb": {"source": "The room of the Skywave pedal's web page, made from the same random numbers. See Source/Reverb.cpp.",
                   "type": "room", "startMs": 16, "seconds": 1.6, "fullDb": 2.2, "stereo": True},
        "speakers": [{"name": "Receiver Speaker", "from": "Skywave"}],
        "voices": {"refined": voice}}


def main():
    level = curve_db(1000) - browser_db(1000)
    print("The plugin's curve less the web page's:")
    for low, high in ((40, 9000), (9000, 12500)):
        worst = max((abs(curve_db(f) - browser_db(f) - level), f) for f in FREQS if low <= f <= high)
        print(f"  {low} Hz to {high / 1000:g} kHz: within {worst[0]:.2f} dB, at {worst[1]:.0f} Hz")
    settings = ((1, 0.5, 0), (0, 1, 1), (0.8, 0, 0.3))
    rows = [[sum(peak_db(f, freq, q, noon + KNOB_DB * (2 * k - 1)) - peak_db(f, freq, q, noon) for k, (_, freq, q, noon) in zip(knobs, KNOBS))
             for f in (80, 400, 2000, 8000)] for knobs in settings]
    print("    { ToneCircuitType::skywave, { { " + ", ".join("{ " + ", ".join(f"{v:.2f}" for v in row) + " }" for row in rows) + " } } },")
    if "--write" in sys.argv:
        with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Amps", "skywave.json"), "w", encoding="utf-8") as f:
            json.dump(amp(), f, indent=2)
            f.write("\n")


if __name__ == "__main__":
    main()
