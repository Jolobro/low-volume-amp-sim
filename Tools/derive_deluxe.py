#!/usr/bin/env python3
"""Builds the Deluxe Reverb's voice and speakers.

usage: derive_deluxe.py "DELUXE REVERB.ffp" Amps/deluxereverb.json

The voice is the recorded curve itself, only levelled to the AC30. The speaker it was recorded with
is taken to be the '65 Reissue's stock Jensen C12K. The other speakers are the published difference
from it, as for the Twin (derive_twin.py), but with the Deluxe's own output stage: it has less
feedback, so each speaker's impedance changes the sound more.

It starts the voices afresh, so afterwards rebuild the Normal channel with derive_channel.py:

    derive_channel.py Amps/deluxereverb.json refined normal, then the "Vibrato" and "Normal" presets
    of each microphone (RE20, SM57, Beta 58A), in pairs

With no arguments it prints the tone stack's response at a few settings, which "AmpTool tone" checks.
"""
import json
import os
import sys

from derive_channel import loudness, mark_roll_off
from derive_twin import DELUXE_SOURCE, HERE, load_speakers, speaker_options, stack_db
from ffp_to_json import convert

MIDDLE = 6.8e3  # a fixed resistor where the Twin has its Middle pot
CLOSE_ENOUGH = 1.3  # dB: the C12N's best fit is 1.25 dB off at worst, 0.3 dB rms


def main():
    if len(sys.argv) == 1:
        for treble, bass in ((0.5, 0.5), (1, 0), (0, 1), (0.8, 0.3)):
            print((treble, bass), " ".join(f"{f}:{stack_db(f, treble, bass=bass, fixed_middle=MIDDLE):.2f}" for f in (80, 400, 2000, 8000)))
        return
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    preset, amp_path = sys.argv[1:]
    with open(amp_path, encoding="utf-8") as f:
        amp = json.load(f)
    voice = convert(preset)
    mark_roll_off(voice)
    # As loud as the AC30, so switching amps doesn't jump.
    with open(os.path.join(HERE, "..", "Amps", "ac30.json"), encoding="utf-8") as f:
        ac30 = json.load(f)["voices"]["refined"]
    voice["outputGainDb"] = round(voice["outputGainDb"] + loudness(ac30) - loudness(voice), 2)
    amp.pop("voices", None)
    amp["speakers"] = speaker_options(load_speakers(), voice, DELUXE_SOURCE, "derive_deluxe.py", CLOSE_ENOUGH)
    amp["voices"] = {"refined": voice}
    with open(amp_path, "w", encoding="utf-8") as f:
        json.dump(amp, f, indent=2)
        f.write("\n")


if __name__ == "__main__":
    main()
