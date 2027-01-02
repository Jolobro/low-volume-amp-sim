#!/usr/bin/env python3
"""Gives every amp the speakers of every other one.

usage: derive_all_speakers.py [AMP ...]       adds whichever of SPEAKERS each amp in Amps/ lacks (or just those amps)
       derive_all_speakers.py --level AMP ...  then evens out how loud AMP's speakers are by "AmpTool speakers", which
                                              measures plucked notes. Only for amps that haven't been released
       derive_all_speakers.py --level-one SPEAKER AMP ...   the same for just that speaker, when it's the new one
       derive_all_speakers.py --roland DIR    works out the JC-40's speaker first, from the "My Amplifiers"
                                              presets in DIR, into roland_estimate_curve.json

Speakers already listed keep their place and their sound, because saved projects refer to them by position.
To redo one, take it out of the amp's file (only before a release) and run this again. Each is stored as the
change from the speaker the amp's voice was recorded or built with, levelled to the same loudness.

The Fane F70 is traced from the graph on Fane's product page. It's a current model that stands for the purple-backed Fanes
in 1970s Hiwatts, which have no published curve. Four curves aren't published ones for the speaker in question:

    Fender Special Design    the Deluxe 85's own. Its blue label doesn't name the maker. Eminence's Legend
                             1258 stands in for it. Seen through the Deluxe Reverb's SM57 preset, the
                             amp's recording is within 2 dB rms of that curve from 100 Hz to 3.5 kHz.
    Roland Heavy-Duty        estimated. The JC-40's presets (Center and Side averaged), less its circuit, less
                             the mic and room. Those come from the Deluxe Reverb's SM57 preset, less that
                             amp's circuit and its C12K. The SM57 is likely, not certain. It fits the presets
                             better than the RE20, Beta 58A or AT4033 do.
    Ampeg SVT 8x10           Eminence's Legend B810, their replacement for sealed 8x10 cabinets, stands in for the
                             Eminences that Ampeg used. Only the speaker: the cabinet's bass is in the GK's Low Cut.
    Alnico Blue + horns      Celestion's Blue plus an estimate of the AC100 cabinet's two horns (derive_ac100.py).

Differences involving any of them are smoothed to 0.3 octave, so only their broad shape is used.
"""
import json
import math
import os
import re
import subprocess
import sys
from multiprocessing import Pool

import derive_ac100
import derive_bluesbreaker
import derive_deleo
import derive_deville
import derive_gallagher
import derive_jcm800
import derive_originals
import derive_skywave
import derive_triaxis
from derive_channel import FREQS, bell_db, fit_bells, loudness, voice_db
from derive_jc40 import stack_db as jazz_db
from derive_mesa import DELUXE_FEEDBACK, MESA_GAIN, OPEN_GAIN, deluxe_db, output_db, presence_feedback
from derive_twin import DELUXE_SOURCE, HERE, TWIN_SOURCE, drive_db, fit_coil, load_speakers, smooth
from ffp_to_json import convert

# Name in the menu, the amp it belongs to, and its curve. New ones are added in this order.
SPEAKERS = [("Greenbacks", "AC30, Bluesbreaker", "G12M Greenback"), ("Alnico Blue", "AC30, AC50", "Celestion Blue"),
            ("Jensen C12K", "Twin, Deluxe", "Jensen C12K"), ("Jensen C12N", "Twin", "Jensen C12N"),
            ("Jensen N12K", "Twin", "Jensen N12K"), ("Celestion V-Type", "Twin, SV20", "V-Type"),
            ("Celestion A-Type", "DeVille, Blues Jr", "A-Type"), ("Vintage 30", "Trem-O-Verb", "Vintage 30"),
            ("G12M-70", "TriAxis", "G12M-70"), ("G12T-75", "TriAxis, JCM800/900", "G12T-75"),
            ("Fender Special Design", "Deluxe 85", "Legend 1258"), ("Roland Heavy-Duty", "JC-40", "Roland estimate"),
            ("Ampeg SVT 8x10", "GK 800RB", "Legend B810"), ("Fane F70", "Hiwatt", "Fane F70"),
            ("Jensen C8R", "Gretsch 6150", "Jensen C8R"),
            ("Alnico Blue + horns", "AC100", "Blue + Midax")]
# The made-up amps' are made up too, so each is only on its own amp: see made_up_curve().
OWN_ONLY = [("Receiver Speaker", "Skywave", "Skywave EQ"), *((*a["speaker"], f"{a['speaker'][1]} EQ") for a in derive_originals.AMPS.values())]
MADE_UP = {key for _, _, key in OWN_ONLY}
STAND_INS = {"Legend 1258", "Roland estimate", "Legend B810", "Blue + Midax"} | MADE_UP

# What each amp's output stage makes of a speaker's impedance. Left out, as before, for the AC30 and the Deluxe 85,
# for the JC-40, whose power amp's drawing wasn't found, for the GK 800RB, whose transistors don't react to it, and for the made-up amps, which have none.
OUTPUTS = {"bluesbreaker": lambda f, c: output_db(f, c, derive_bluesbreaker.OPEN, derive_bluesbreaker.feedback(f, 0.5)),
           "deluxereverb": lambda f, c: drive_db(f, c, DELUXE_SOURCE),
           "twin": lambda f, c: drive_db(f, c, TWIN_SOURCE),
           "deville": lambda f, c: output_db(f, c, derive_deville.GAIN, derive_deville.feedback(f, 0.5)),
           "triaxis": lambda f, c: output_db(f, c, derive_triaxis.GAIN, derive_triaxis.FEEDBACK),
           "tremoverb": lambda f, c: output_db(f, c, MESA_GAIN, presence_feedback(f, 0.5))}
OUTPUTS.update({amp: output for amp, (_, _, _, _, output) in {**derive_gallagher.AMPS, **derive_deleo.AMPS, **derive_ac100.AMPS, **derive_jcm800.AMPS}.items()})
AMPS = ["ac30", "deluxe85", "deluxereverb", "deville", "jc40", "tremoverb", "triaxis", "twin", "gk800rb", "bluesbreaker", *derive_gallagher.AMPS, *derive_deleo.AMPS, *derive_ac100.AMPS, *derive_jcm800.AMPS, "skywave", *derive_originals.AMPS]
CLOSE_ENOUGH, LOOSEST, LARGEST_BELL = 1.3, 2.0, 12.0  # dB. Large bells that cancel each other are inexact near the top at 44.1 kHz
# (bells, gain weight) for pairs whose first good fit is over AmpTool's 0.5 dB at 16 kHz and 44.1 kHz.
PICKED = {("jc40", "Jensen C12K"): [(11, 0.3)], ("jc40", "Jensen N12K"): [(11, 0.15)], ("jc40", "Celestion A-Type"): [(8, 0.05)],
          ("jc40", "G12M-70"): [(9, 0.15)], ("jc40", "Fender Special Design"): [(10, 0.15)], ("jc40", "Ampeg SVT 8x10"): [(14, 0.5)], ("deluxe85", "Jensen C12K"): [(11, 0.05)], ("bluesjunior", "Jensen C12N"): [(15, 0.1)],
          ("ac50", "Jensen N12K"): [(12, 0.3)], ("ac50", "Ampeg SVT 8x10"): [(14, 0.7)], ("deluxe85", "Fane F70"): [(10, 0.3)],
          ("jcm900", "Jensen C12K"): [(8, 0.3)], ("jcm900", "Jensen N12K"): [(9, 0.15)], ("jcm900", "Fender Special Design"): [(12, 0.15)],
          ("jcm900", "Ampeg SVT 8x10"): [(11, 0.15)], ("sv20", "Jensen N12K"): [(12, 0.3)], ("sv20", "Ampeg SVT 8x10"): [(14, 0.7)],
          ("valvestate", "Jensen N12K"): [(14, 0.5)], ("valvestate", "Ampeg SVT 8x10"): [(12, 0.15)],
          ("deville", "Jensen C8R"): [(16, 0.3)], ("gretsch6150", "Vintage 30"): [(15, 0.3)],
          ("gretsch6150", "Celestion V-Type"): [(15, 0.3), (13, 0.3), (12, 0.3)], ("gretsch6150", "Ampeg SVT 8x10"): [(9, 0.15), (10, 0.3)],
          ("ac100", "Jensen C12K"): [(14, 0.6)], ("ac100", "Jensen N12K"): [(12, 0.6)], ("ac100", "Celestion V-Type"): [(8, 0.15)],
          ("ac100", "Celestion A-Type"): [(11, 0.15)], ("ac100", "Vintage 30"): [(10, 0.3)], ("ac100", "Ampeg SVT 8x10"): [(12, 0.15)],
          ("jcm800", "Alnico Blue"): [(9, 0.3)], ("jcm800", "Jensen C12K"): [(13, 0.3)], ("jcm800", "Jensen N12K"): [(15, 0.1)],
          ("jcm800", "Celestion A-Type"): [(14, 0.4)], ("jcm800", "G12M-70"): [(13, 0.15)], ("jcm800", "Roland Heavy-Duty"): [(12, 0.05)],
          ("jcm800", "Ampeg SVT 8x10"): [(12, 0.05)], ("jcm800", "Jensen C8R"): [(13, 0.3)],
          ("valvestate", "Alnico Blue + horns"): [(12, 0.05)],
          ("skywave", "Jensen N12K"): [(11, 0.15)], ("skywave", "Ampeg SVT 8x10"): [(10, 0.3)],
          ("vacancy", "Ampeg SVT 8x10"): [(9, 0.3)], ("substation", "Ampeg SVT 8x10"): [(13, 0.5)]}
ROLAND = os.path.join(HERE, "roland_estimate_curve.json")


def blur(curve, octaves):
    out = []
    for f0 in FREQS:
        weights = [math.exp(-0.5 * (math.log2(f / f0) / octaves) ** 2) for f in FREQS]
        out.append(sum(w * v for w, v in zip(weights, curve)) / sum(weights))
    return out


def load(name):
    with open(os.path.join(HERE, name), encoding="utf-8") as f:
        return json.load(f)


def made_up_curve(curve_db, others):
    """A made-up amp's EQ as a speaker. Its steep ends are the Low Cut and High Cut knobs, which stay where they are
    whatever the speaker, so there it goes over to an average guitar speaker."""
    average = [sum(c[i] for c in others) / len(others) for i in range(len(FREQS))]
    difference = [curve_db(f) - a for f, a in zip(FREQS, average)]
    mids = [d for f, d in zip(FREQS, difference) if 200 < f < 1000]
    level, out = sum(mids) / len(mids), []
    for f, a, d in zip(FREQS, average, difference):
        low = min(max(math.log2(f / 80) / math.log2(125 / 80), 0.0), 1.0)
        high = min(max(math.log2(7000 / f) / math.log2(7000 / 4000), 0.0), 1.0)
        out.append(a + (d - level) * low * high)
    return out


def all_curves():
    curves = derive_triaxis.speakers_1994(load_speakers())
    typical = curves["V-Type"][1]  # for those without a published impedance
    celestion = load("celestion_curves.json")
    for name in ("G12M Greenback", "Celestion Blue"):
        curves[name] = celestion[name], typical
    curves["Legend 1258"] = load("eminence_curves.json")["Legend 1258"], typical
    eminence = load("eminence_curves.json")
    curves["Legend B810"] = eminence["Legend B810"], fit_coil([20 * 1000 ** (i / 120) for i in range(1, 120)], eminence["Legend B810 ohms"], [6.9, 100, 52, 14, 6, 0.65])[0]
    fane = load("fane_curves.json")
    curves["Fane F70"] = fane["Fane F70"], fit_coil([20 * 1000 ** (i / 120) for i in range(1, 120)], fane["Fane F70 ohms"], [7, 280, 71, 14, 6, 0.65])[0]
    curves["Blue + Midax"] = derive_ac100.with_horns(celestion["Celestion Blue"]), [*typical, *derive_ac100.HORN_LOAD]
    if os.path.exists(ROLAND):
        curves["Roland estimate"] = load("roland_estimate_curve.json")["Roland estimate"], typical
    real = [curves[key][0] for _, _, key in SPEAKERS if key not in STAND_INS]
    curves["Skywave EQ"] = made_up_curve(derive_skywave.curve_db, real), typical  # nothing reacts to its impedance
    for name, a in derive_originals.AMPS.items():
        curves[f"{a['speaker'][1]} EQ"] = made_up_curve(lambda f: derive_originals.curve_db(name, f), real), typical
    return curves


def estimate_roland(folder):
    curves = all_curves()

    def preset(path):
        voice = convert(os.path.join(folder, path))
        return blur([voice_db(voice, f) for f in FREQS], 0.17)

    c12k, coil = curves["Jensen C12K"]
    deluxe = preset("Fender Deluxe Reverb/Vibrato SM57 | Fender Deluxe Reverb.ffp")
    mic_and_room = [v - deluxe_db(f) - output_db(f, coil, OPEN_GAIN, DELUXE_FEEDBACK) - c for v, f, c in zip(deluxe, FREQS, c12k)]
    center, side = (preset(f"Roland JC-40/Normal {p} | Roland JC-40.ffp") for p in ("Center", "Side"))
    speaker = [(a + b) / 2 - jazz_db(f) - m for a, b, f, m in zip(center, side, FREQS, mic_and_room)]

    # Only its broad difference from an average guitar speaker is trusted, and only from 100 Hz to 6 kHz:
    # below and above, the recording says more about the room and where the mic was.
    others = [curves[key][0] for _, _, key in SPEAKERS if key not in STAND_INS]
    average = [sum(c[i] for c in others) / len(others) for i in range(len(FREQS))]
    difference = blur([a - b for a, b in zip(speaker, average)], 0.3)
    mids = [d for f, d in zip(FREQS, difference) if 200 < f < 1000]
    level = sum(mids) / len(mids)
    result = []
    for f, a, d in zip(FREQS, average, difference):
        low = min(max(math.log2(f / 60) / math.log2(100 / 60), 0.0), 1.0)
        high = min(max(math.log2(10000 / f) / math.log2(10 / 6), 0.0), 1.0)
        result.append(round(a + (d - level) * low * high, 2))
    with open(ROLAND, "w", encoding="utf-8") as f:
        json.dump({"note": "An estimate, not a measurement, of the Roland JC-40's 10-inch speaker, from the user's presets by "
                           "derive_all_speakers.py --roland. On the same scale and frequencies as celestion_curves.json.",
                   "Roland estimate": result}, f)
        f.write("\n")
    print("Roland less an average guitar speaker: " + "  ".join(f"{FREQS[i]:.0f}: {result[i] - average[i]:+.1f}" for i in range(8, 100, 6)))


def job(args):
    amp_id, voices, own, (name, origin, key), curves = args
    (before, before_coil), (after, after_coil) = curves[own[2]], curves[key]
    change = smooth([b - a for a, b in zip(before, after)])
    if amp_id in OUTPUTS:
        change = [c + OUTPUTS[amp_id](f, after_coil) - OUTPUTS[amp_id](f, before_coil) for f, c in zip(FREQS, change)]
    if {own[2], key} & STAND_INS:
        change = blur(change, 0.3)
    for extra in (0.0, 0.12):  # octaves of smoothing, only for a pair whose steep slopes can't be fitted as they are
        if extra:
            change = blur(change, extra)
        best = None
        choices = [(n, w) for w in (0.05, 0.15) for n in range(7, 15)]
        for count, weight in PICKED.get((amp_id, name), choices):  # the heavier one when bells fight each other
            bells, offset = fit_bells(change, count, gain_weight=weight)
            worst = max(abs(offset + sum(bell_db(f, b["freq"], b["q"], b["gain"]) for b in bells) - c) for f, c in zip(FREQS, change))
            if max(abs(b["gain"]) for b in bells) < LARGEST_BELL and (best is None or worst < best[0]):
                best = worst, bells, offset
                if worst < CLOSE_ENOUGH:
                    break
        if best is not None and best[0] <= LOOSEST:
            break
    if best is None or best[0] > LOOSEST:
        return amp_id, name, None, f"couldn't fit closely enough ({best and best[0]})"
    worst, bells, offset = best
    # The average of a bright and a dark guitar. On the Marshall the speakers differ most where it's brightest, and
    # this mix comes closest to how loud AmpTool's plucked notes are.
    level, bright = 0.0, 0.7 if amp_id == "bluesbreaker" else 0.5
    for voice in voices:
        changed = {"outputGainDb": voice["outputGainDb"] + offset, "bands": voice["bands"] + bells}
        level += sum(w * (loudness(voice, tilt) - loudness(changed, tilt)) for tilt, w in ((0.0, bright), (-6.0, 1 - bright))) / len(voices)
    kind = "an estimate from the JC-40's presets" if "Roland estimate" in (own[2], key) else "published responses"
    if "Legend 1258" in (own[2], key):
        kind += ", with Eminence's Legend 1258 standing in for Fender's"
    if "Legend B810" in (own[2], key):
        kind += ", with Eminence's Legend B810 standing in for Ampeg's"
    if "Blue + Midax" in (own[2], key):
        kind += ", with the AC100's horns estimated"
    if own[2] in MADE_UP:
        kind += " and that amp's own made-up EQ"
    speaker = {"name": name, "from": origin, "source": f"{name} minus {own[0]}, from {kind} (Tools/derive_all_speakers.py)",
               "outputGainDb": round(offset + level, 2), "bands": bells}
    return amp_id, name, speaker, f"{len(bells)} bells, max error {worst:.2f} dB, " + "  ".join(f"{FREQS[i]:.0f}: {change[i] + level:+.1f}" for i in range(12, 100, 12))


def level(amp_ids, only=None):
    tool = os.path.join(HERE, "..", "build", "AmpTool_artefacts", "Release", "AmpTool")
    for amp_id in amp_ids:
        path = os.path.join(HERE, "..", "Amps", f"{amp_id}.json")
        report = subprocess.run([tool, "speakers", path], capture_output=True, text=True).stdout
        with open(path, encoding="utf-8") as f:
            amp = json.load(f)
        for speaker in amp["speakers"][1:]:
            if only and speaker["name"] != only:
                continue
            label = re.escape(f"{speaker['name']} ({speaker['from']}) on ")
            off = [float(v) for v in re.findall(rf"^ *level +{label}.*?([-+][0-9.]+) dB loudness", report, re.M)]
            speaker["outputGainDb"] = round(speaker["outputGainDb"] - (min(off) + max(off)) / 2, 2)  # the middle of the channels
        with open(path, "w", encoding="utf-8") as f:
            json.dump(amp, f, indent=2)
            f.write("\n")


def main():
    if len(sys.argv) > 2 and sys.argv[1] == "--level":
        return level(sys.argv[2:])
    if len(sys.argv) > 3 and sys.argv[1] == "--level-one":
        return level(sys.argv[3:], sys.argv[2])
    if len(sys.argv) == 3 and sys.argv[1] == "--roland":
        estimate_roland(sys.argv[2])
    chosen = [] if "--roland" in sys.argv else sys.argv[1:]
    if not set(chosen) <= set(AMPS):
        sys.exit(__doc__)
    curves = all_curves()
    amps, jobs = {}, []
    for amp_id in chosen or AMPS:
        with open(os.path.join(HERE, "..", "Amps", f"{amp_id}.json"), encoding="utf-8") as f:
            amp = amps[amp_id] = json.load(f)
        if "speakers" not in amp:  # listed before the voices, as in the other files
            own = {"tremoverb": "Vintage 30", "jc40": "Roland Heavy-Duty"}[amp_id]
            voices = amp.pop("voices")
            amp["speakers"] = [{"name": n, "from": origin} for n, origin, _ in SPEAKERS if n == own]
            amp["voices"] = voices
        listed = [s["name"] for s in amp["speakers"]]
        own = next(s for s in SPEAKERS + OWN_ONLY if s[0] == listed[0])
        voice = amp["voices"][amp["channels"][0]["voice"] if "channels" in amp else "refined"]
        # These amps' two channels differ so much that a speaker is levelled for both. The others' were done on the main one.
        voices = list(amp["voices"].values()) if amp_id == "bluesbreaker" or amp_id in derive_gallagher.AMPS else [voice]
        jobs += [(amp_id, voices, own, s, curves) for s in SPEAKERS if s[0] not in listed]
    failed = set()
    with Pool(8) as pool:
        for amp_id, name, speaker, report in pool.imap(job, jobs, chunksize=1):  # in order
            print(f"{amp_id:13} {name:22} {report}", flush=True)
            if speaker is None:
                failed.add(amp_id)
            else:
                amps[amp_id]["speakers"].append(speaker)
    for amp_id, amp in amps.items():
        if amp_id in failed:
            continue  # all or nothing for each amp, so that the order stays right
        with open(os.path.join(HERE, "..", "Amps", f"{amp_id}.json"), "w", encoding="utf-8") as f:
            json.dump(amp, f, indent=2)
            f.write("\n")
    if failed:
        sys.exit(f"not written: {', '.join(sorted(failed))}")


if __name__ == "__main__":
    main()
