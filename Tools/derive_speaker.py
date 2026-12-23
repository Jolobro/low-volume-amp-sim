#!/usr/bin/env python3
"""Derives what swapping an amp's speakers does to its sound, from published curves.

usage: derive_speaker.py AMP.json SPEAKER_NAME FROM TO [OCTAVES]

FROM and TO are curves in celestion_curves.json or eminence_curves.json. The voices were recorded through
FROM, so only the smoothed difference between the two is used: it's fitted with a few
bells and stored as SPEAKER_NAME in the amp's "speakers", which the plugin adds to
whichever voice is playing. It's levelled so that the amp's main voice keeps the same
loudness. The first speaker listed must be the one the voices were recorded with.

OCTAVES smooths more. Use it when FROM only stands in for the recorded speaker, whose own
peaks and dips would be elsewhere, so that only the broad difference is kept.
"""
import json
import math
import os
import sys

from derive_channel import FREQS, HIGH_HZ, LOW_HZ, bell_db, fit_bells, loudness

NUM_BELLS = 9


def smoothing_oct(f):
    """Light through the midrange, where the peaks and dips are the cone's own (the AC30 recording
    has the published Greenback's 2.8 kHz dip). Heavy above 5 kHz, where they're mostly mic position."""
    return 0.1 + 0.15 * min(max(math.log2(f / 4000), 0.0), 1.0)


def smoothed(difference, least_oct):
    out = []
    for f0 in FREQS:
        total = weight = 0.0
        for f, d in zip(FREQS, difference):
            if LOW_HZ <= f <= HIGH_HZ:
                w = math.exp(-0.5 * (math.log2(f / f0) / max(smoothing_oct(f0), least_oct)) ** 2) + 1e-30
                total += w * d
                weight += w
        out.append(total / weight)
    return out


def main():
    if len(sys.argv) not in (5, 6):
        sys.exit(__doc__)
    amp_path, name, before, after = sys.argv[1:5]
    least_oct = float(sys.argv[5]) if len(sys.argv) == 6 else 0.0
    amp = json.load(open(amp_path, encoding="utf-8"))
    curves, makers = {}, {}
    for maker in ("Celestion", "Eminence"):
        path = os.path.join(os.path.dirname(os.path.abspath(__file__)), f"{maker.lower()}_curves.json")
        for key, curve in json.load(open(path, encoding="utf-8")).items():
            curves[key], makers[key] = curve, maker
    target = smoothed([b - a for a, b in zip(curves[before], curves[after])], least_oct)
    bells, offset = fit_bells(target, NUM_BELLS, gain_weight=0.05 if least_oct else 0.0)

    main_voice = amp["voices"][amp["channels"][0]["voice"] if "channels" in amp else "refined"]
    changed = {"outputGainDb": main_voice["outputGainDb"] + offset, "bands": main_voice["bands"] + bells}
    level = loudness(main_voice) - loudness(changed)
    print(f"published curves make it {-level:+.2f} dB louder; levelled to match")

    published = " and ".join(sorted({f"{makers[before]}'s", f"{makers[after]}'s"}))
    speaker = {"name": name, "source": f"{after} minus {before}, from {published} published frequency responses (Tools/derive_speaker.py)",
               "outputGainDb": round(offset + level, 2), "bands": bells}
    if "speakers" not in amp:  # listed before the voices, as in the other files
        voices = amp.pop("voices")
        amp.update(speakers=[{"name": "Original"}], voices=voices)
    speakers = amp["speakers"]
    speakers[:] = [s for s in speakers if s["name"] != name] + [speaker]
    with open(amp_path, "w", encoding="utf-8") as f:
        json.dump(amp, f, indent=2)
        f.write("\n")
    print("               wanted  fitted")
    for f, t in list(zip(FREQS, target))[::3]:
        fitted = speaker["outputGainDb"] + sum(bell_db(f, b["freq"], b["q"], b["gain"]) for b in bells)
        print(f"  {f:7.0f} Hz  {t + level:+6.2f}  {fitted:+6.2f} dB")


if __name__ == "__main__":
    main()
