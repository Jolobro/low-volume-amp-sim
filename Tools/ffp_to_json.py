#!/usr/bin/env python3
"""Convert FabFilter Pro-Q 4 presets (.ffp) into a voice for an amp JSON file.

Usage:
    ffp_to_json.py AMP_JSON VOICE_KEY PRESET.ffp

Adds or replaces voices[VOICE_KEY] in AMP_JSON (created if missing).

Notes on the .ffp format (Pro-Q 4, plain text):
  - Frequency is stored as log2(Hz).
  - Q is stored normalized 0..1 on a log scale from 0.025 to 40 (0.5 = Q 1).
  - Shape and Slope are menu indexes (see SHAPES and SLOPES below).
  - Output Level is stored normalized -1..1 for -36..+36 dB (-0.111 = -4 dB,
    confirmed against Pro-Q's own display).
  - Bells also store a Slope, which Pro-Q 4 uses to shape them (flat-topped
    above 12 dB/oct). The plugin models that (see proQBell in VoiceCurve.cpp)
    for multiples of 12 dB/oct. 18 and 30 are rounded up, with a warning.
Dynamic EQ settings are ignored on purpose (the plan uses static curves).
Disabled and unused bands are skipped.
"""
import json
import os
import re
import sys

SHAPES = {0: "bell", 1: "lowShelf", 2: "lowCut", 3: "highShelf", 4: "highCut",
          5: "notch", 6: "bandPass", 7: "tiltShelf", 8: "flatTilt"}
SUPPORTED = {"bell", "lowCut", "highCut"}
# Cut slope menu index -> dB/oct. Index n means 6n dB/oct: confirmed against
# impulse bounces through Pro-Q 4 (index 4 measured as 24 dB/oct, index 2 as
# 12 dB/oct). Indexes past 8 are not confirmed.
SLOPES = {1: 6, 2: 12, 3: 18, 4: 24, 5: 30, 6: 36, 7: 48, 8: 72, 9: 96}


def read_preset(path):
    params, bands = {}, {}
    for line in open(path, encoding="utf-8"):
        line = line.strip()
        m = re.match(r"Band (\d+) (.+?)=(.*)", line)
        if m:
            bands.setdefault(int(m[1]), {})[m[2]] = m[3]
        elif "=" in line:
            k, v = line.split("=", 1)
            params[k] = v
    return params, bands


def convert(path):
    params, raw = read_preset(path)
    if params.get("Signature") != "FQ4p":
        sys.exit(f"{path}: not a Pro-Q 4 preset")
    bands = []
    for idx, b in sorted(raw.items()):
        if b.get("Used") != "1" or b.get("Enabled") != "1":
            continue
        shape = SHAPES.get(int(b["Shape"]), "unknown")
        if shape == "lowShelf" and 2.0 ** float(b["Frequency"]) < 20.0:
            print(f"warning: band {idx} is a low shelf below 20 Hz, skipped")
            continue
        if shape not in SUPPORTED:
            sys.exit(f"{path}: band {idx} has unsupported shape '{shape}'")
        band = {"type": shape,
                "freq": round(2.0 ** float(b["Frequency"]), 4),
                "q": round(0.025 * 1600.0 ** float(b["Q"]), 5)}
        if shape == "bell":
            band["gain"] = round(float(b["Gain"]), 5)
        slope = int(b["Slope"])
        if slope not in SLOPES:
            sys.exit(f"{path}: band {idx} uses an unsupported slope index {slope}")
        band["slope"] = SLOPES[slope]
        if shape == "bell" and band["slope"] % 12:
            band["slope"] += 6
            print(f"warning: band {idx} is a {SLOPES[slope]} dB/oct bell, read as {band['slope']}")
        bands.append(band)
    return {"source": os.path.basename(path),
            "outputGainDb": round(float(params.get("Output Level", "0")) * 36.0, 4),
            "bands": bands}


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    amp_path, key, preset = sys.argv[1:]
    amp = {}
    if os.path.exists(amp_path):
        amp = json.load(open(amp_path, encoding="utf-8"))
    amp.setdefault("voices", {})[key] = convert(preset)
    with open(amp_path, "w", encoding="utf-8") as f:
        json.dump(amp, f, indent=2)
        f.write("\n")
    print(f"{key}: {len(amp['voices'][key]['bands'])} bands from {preset}")


if __name__ == "__main__":
    main()
