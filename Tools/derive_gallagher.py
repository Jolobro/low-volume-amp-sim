#!/usr/bin/env python3
"""Builds the voices of seven amps Noel Gallagher has used, without any recording of one.

usage: derive_gallagher.py "DELUXE REVERB.ffp" [AMP ...]      writes Amps/AMP.json's voices (all seven by default)

Like derive_bluesbreaker.py: it starts from a recording of a Deluxe Reverb, which holds the mic and the room,
takes that amp's circuit and speaker off and puts the other's on, solved from its drawing:

    hiwatt       Hiwatt's own drawing (July 1979, "DR504 ... all combos") and Mark Huss's redrawing, which has the
                 feedback resistor that the scan cuts off. Brilliant and Normal inputs.
    sv20         Marshall's 1959SLP, 59X-60-02 issue 7. No drawing of the Studio Vintage itself was used; Marshall
                 says it's based on the 1959. Inputs I (High Treble) and II (Normal).
    jcm900       Marshall's 4100/4500, JMP52-02 issue 10 and 4100-60-02 issue 11. Channel A only.
    valvestate   Marshall's 8080/8100, PC0689 issue 5 (preamp) and issue 1 (power amp). Normal channel, on Clean.
    ac50         Jennings OS/072, "AC50/4 Mk III" (1965). Brilliant and Normal inputs, Brilliant switch off.
    or120        Orange's "Graphic MkII" drawing with the parts list, which owners date to after 1974.
    bluesjunior  Fender's 0057275000 rev. D (Blues Junior III), Fat off. C9 (1.5 nF, which darkens it) is left out, as on
                 the board that this revision added in 2010, taken to be the III's.

All are at drtube.com, hiwatt.org, voxac50.org.uk, orangefieldguide.com and thetubestore.com.

Assumed: every knob at noon (the FAC on 2), the unused channel's volume at 0, reverb off, nothing in the loops or
echo sockets. Log pots are 10% at noon. The output stages' gains are estimates from the tubes' bias and the rated
power, but for the Blues Junior, whose drawing gives test voltages: check() compares the solution with those.

With no arguments it prints that check and the responses that "AmpTool tone" checks Source/ToneStack.cpp against.
Run derive_all_speakers.py afterwards for the other speakers.
"""
import json
import math
import os
import sys

from derive_channel import FREQS, fit_bells, loudness, voice_db
from derive_mesa import CGP, DELUXE_FEEDBACK, INVERTER, K, M, MU, N, OPEN_GAIN, P, RA, U, deluxe_db, fit_voice, output_db, transfer
from derive_twin import HERE, coil, db, drive_db, par, smooth, taper
from ffp_to_json import convert

FOLLOWER = 614.0  # output impedance of a 12AX7 cathode follower
SETTINGS = ((0.5, 0.5, 0.5, 0.5), (1, 0.5, 0, 0), (0, 1, 1, 1), (0.8, 0, 0.3, 0.7))  # what "AmpTool tone" checks


def jw(f):
    return 2j * math.pi * f


def rc(f, r, c):
    """A resistor and a capacitor side by side."""
    return 1 / (1 / r + jw(f) * c)


def tube(f, plate, cathode=0.0, bypass=0.0, load=None, mu=MU, ra=RA):
    """(gain into its own output impedance, that impedance, input capacitance)."""
    zk = rc(f, cathode, bypass) if cathode else 0.0
    ra = ra + (mu + 1) * zk
    whole = par(plate, load) if load else plate
    return mu * plate / (ra + plate), par(ra, plate), CGP * (1 + abs(mu * whole / (ra + whole))) + 7 * P


def pot(x):
    return min(max(x, 1e-4), 1 - 1e-4)


def tmb_parts(treble, middle, bass, source, c_treble, slope, c_bass, c_mid, r_treble, r_bass, r_mid):
    """The Marshall version of the Fender stack, from 'in' to the treble wiper 'w': a capacitor to Middle's wiper."""
    t, m, b = pot(treble), min(max(middle, 1e-3), 1 - 1e-4), taper(bass, 0.1)
    return [("in", "a", "r", source), ("a", "t", "c", c_treble), ("t", "w", "r", r_treble * (1 - t)), ("w", "b", "r", r_treble * t),
            ("a", "m", "r", slope), ("m", "b", "c", c_bass), ("m", "d", "c", c_mid),
            ("b", "d", "r", r_bass * b + r_mid * (1 - m)), ("d", 0, "r", r_mid * m)]


# ---- Hiwatt Custom 50 ----------------------------------------------------------------

HIWATT_SOURCE = par(100 * K, RA + 101 * K, RA + 101 * K)  # two triodes on one 100k, each with 1k at its cathode
HIWATT_LOAD = 242 * K  # 22k and the 220k Master


def hiwatt_parts(treble, middle, bass, source=HIWATT_SOURCE):
    t, m, b = pot(treble), pot(middle), taper(bass, 0.1)
    return [("in", "a", "r", source), ("a", "x", "r", 100 * K), ("x", 0, "c", 47 * N), ("x", "j", "c", 47 * N),
            ("a", "y", "c", 1 * N), ("y", "z", "r", 220 * K), ("y", "t", "c", 220 * P),
            ("t", "w", "r", 220 * K * (1 - t)), ("w", "z", "r", 220 * K * t), ("z", "m", "r", 22 * K),
            ("m", "j", "r", 100 * K * m), ("m", "j", "c", 1 * N), ("j", 0, "r", 470 * K * b)]


def hiwatt_tone(f, treble, middle, bass):
    return transfer(f, hiwatt_parts(treble, middle, bass) + [("w", 0, "r", HIWATT_LOAD)], "w")


def hiwatt_cut(f, presence):
    """One end of Presence: 1 nF from V3's plate, through the pot's track and 100 ohms to ground."""
    r, source = 100 * K * presence + 100, par(100 * K, RA + 101 * 1.5 * K)
    return (1 + jw(f) * r * N) / (1 + jw(f) * (r + source) * N)


# ECC81 inverter (gain 60, 15k; 82k and 91k plates into 100k leaks), about 22 to each grid. EL34s biased at -36 V. 50 W into 16 ohms is 40 V.
HIWATT_OPEN = 25.0


def hiwatt_feedback(f, presence, snubber=True):
    lower = par(2.2 * K, 100 * K * (1 - presence) + 100 + 1 / (jw(f) * 0.1 * U))
    if snubber:
        lower = par(lower, 470 + 1 / (jw(f) * 10 * N))
    return lower / (lower + 10 * K)


def hiwatt_preamp(f, channel):
    _, source, _ = tube(f, 220 * K)
    lower = 470 * K * taper(0.5, 0.1)
    cathode = 47 * N if channel == 0 else 0.0
    zk = rc(f, 1 * K, cathode)
    own = RA + 101 * zk
    network = par(100 * K, RA + 101 * K, own)  # its impedance, shared with the other channel's triode
    grid = CGP * (1 + abs(MU * 100 * K / (100 * K + own))) + 7 * P
    first = transfer(f, [("in", "p", "r", source), ("p", "t", "c", (1 if channel == 0 else 22) * N), ("t", "g", "r", 470 * K - lower),
                         ("g", 0, "r", lower), ("g", 0, "c", grid)], "g")
    master = 220 * K * taper(0.5, 0.1)
    _, _, next_grid = tube(f, 100 * K, 1.5 * K)
    tone = transfer(f, hiwatt_parts(0.5, 0.5, 0.5, network) + [("w", "v", "r", 242 * K - master), ("v", 0, "r", master), ("v", 0, "c", next_grid)], "v")
    return db(first) + db(tone * network / own) + db(hiwatt_cut(f, 0.5))


# ---- Marshall 1959, for the Studio Vintage ---------------------------------------------

def sv20_parts(treble, middle, bass):
    return tmb_parts(treble, middle, bass, FOLLOWER, 470 * P, 33 * K, 22 * N, 22 * N, 220 * K, 1 * M, 22 * K) + [("w", 0, "c", 220 * P)]


def sv20_tone(f, treble, middle, bass):
    return transfer(f, sv20_parts(treble, middle, bass) + [("w", 0, "r", INVERTER)], "w")


# The Bluesbreaker's inverter, about 26 to each grid. EL34s near -38 V. 100 W into 8 ohms is 40 V.
SV20_OPEN = 27.0


def sv20_feedback(f, presence):
    p = min(max(presence, 0.0), 1.0)
    lower = 4.7 * K * (1 - p) + 1 / (1 / (4.7 * K * p + 1e-3) + jw(f) * 0.1 * U)
    return lower / (lower + 47 * K)


def sv20_preamp(f, channel):
    first, source, _ = tube(f, 100 * K, 820, 680 * N if channel == 0 else 330 * U)
    second, _, grid = tube(f, 100 * K, 820, 680 * N)
    lower = 1 * M * taper(0.5, 0.1)
    if channel == 0:
        parts = [("in", "p", "r", source), ("p", "n", "c", 2.67 * N), ("n", "w", "r", 1 * M - lower), ("n", "w", "c", 5.7 * N), ("w", 0, "r", lower),
                 ("w", "g", "r", 470 * K), ("w", "g", "c", 590 * P), ("g", 0, "r", 470 * K)]
    else:
        parts = [("in", "p", "r", source), ("p", "n", "c", 22 * N), ("n", "w", "r", 1 * M - lower), ("w", 0, "r", lower),
                 ("w", "g", "r", 470 * K), ("g", 0, "r", 470 * K), ("g", 0, "c", 590 * P)]
    tone = transfer(f, sv20_parts(0.5, 0.5, 0.5) + [("w", "i", "c", 22 * N), ("i", 0, "r", INVERTER)], "i")
    return db(first * second) + db(transfer(f, parts + [("g", 0, "c", grid)], "g")) + db(tone)


# ---- Marshall JCM900 -------------------------------------------------------------------

JCM900_SOURCE = 100.0  # the follower's, reduced by the 220k of feedback round that stage


def jcm900_tone(f, treble, middle, bass):
    return transfer(f, tmb_parts(treble, middle, bass, JCM900_SOURCE, 470 * P, 33 * K, 22 * N, 22 * N, 220 * K, 1 * M, 22 * K)
                    + [("w", 0, "r", 940 * K)], "w")


JCM900_PLATE = par(100 * K, 300 * K)


def jcm900_presence(f, presence):
    """In the preamp: 470 ohms, the 10k control and 0.22 uF, across the 2k2 at V2a's cathode."""
    zk = par(2.2 * K, 470 + 10 * K * (1 - presence) + 1 / (jw(f) * 0.22 * U))
    return 1 / (RA + JCM900_PLATE + 101 * zk)


# 5881s at -50 V, about 24 from the inverter to each grid, 100 W into the 4 ohm tap (28 V), where the feedback comes from.
JCM900_OPEN = 13.5


def jcm900_feedback(f):
    return 4.7 * K / (4.7 * K + 47 * K + rc(f, 56 * K, 10 * N))


def jcm900_preamp(f, channel):
    first = 1 + rc(f, 100 * K, 22 * P) / (15 * K + 1 / (jw(f) * 0.1 * U))
    volume = 12 * K + rc(f, 110 * K, 1 * N)  # Preamp Volume at noon: this side of the wiper, then the other
    into = par(22 * K, volume)
    coupling = into / (into + 1 / (jw(f) * 47 * N))
    miller = 1 / (1 + jw(f) * par(2.2 * M, 220 * K, 470 * K) * 67 * P)  # into the last triode
    return (db(first * coupling * rc(f, 110 * K, 47 * P) / volume) + db(jcm900_tone(f, 0.5, 0.5, 0.5))
            + db(jcm900_presence(f, 0.5)) + db(miller))


# ---- Marshall Valvestate 8080 ------------------------------------------------------------

def valvestate_tone(f, treble, middle, bass):
    return transfer(f, tmb_parts(treble, middle, bass, 220, 4.7 * N, 3.3 * K, 220 * N, 220 * N, 22 * K, 100 * K, 4.7 * K)
                    + [("m", 0, "c", 22 * N), ("w", 0, "r", 47 * K)], "w")


# The power amp senses the speaker's current across 0.33 ohm as well as its voltage (33k against 320 ohms), which makes
# it 34 ohms at the output: it was designed to react to the speaker like a tube amp.
VALVESTATE_SOURCE = 0.33 * (33000 / 33320) / (320 / 33320) / 8


def valvestate_preamp(f, channel):
    leg = par(22 * K + 1 / (jw(f) * 47 * N), 470 * K + 1 / (jw(f) * 47 * N))
    first = 1 + rc(f, 100 * K, 47 * P) / leg
    gain = rc(f, 110 * K, 100 * P) / (10 * K + 1 / (jw(f) * 47 * N) + rc(f, 110 * K, 1 * N))
    out = 47 * K / (47 * K + 1 / (jw(f) * 220 * N))
    return db(first * gain * out) + db(valvestate_tone(f, 0.5, 0.5, 0.5))


# ---- Vox AC50 --------------------------------------------------------------------------------

AC50_LOAD = 470 * K + par(1 * M, 670 * K)  # the mixing resistor, then the inverter's grid and the other channel


def ac50_parts(treble, bass):
    t, b = pot(treble), taper(bass, 0.1)
    return [("in", "a", "r", FOLLOWER), ("a", "t", "c", 47 * P), ("t", "w", "r", 1 * M * (1 - t)), ("w", "b", "r", 1 * M * t),
            ("a", "m", "r", 100 * K), ("m", "b", "c", 22 * N), ("m", "d", "c", 22 * N),
            ("b", "d", "r", 1 * M * b), ("d", 0, "r", 1 * M * (1 - b)), ("d", 0, "r", 10 * K)]


def ac50_tone(f, treble, bass, *_):
    return transfer(f, ac50_parts(treble, bass) + [("w", 0, "r", AC50_LOAD)], "w")


# No feedback: only the EL34s' own resistance (15k each, against 3.5k plate to plate) and 470 ohms across the output.
AC50_SOURCE = par(30 / 3.5, 470 / 16)


def ac50_preamp(f, channel):
    _, source, _ = tube(f, 100 * K if channel == 0 else 47 * K, mu=18, ra=9 * K)  # half an ECC82
    _, _, grid = tube(f, 100 * K)
    lower = 470 * K * taper(0.5, 0.1)
    first = transfer(f, [("in", "p", "r", source), ("p", "n", "c", 500 * P if channel == 0 else 22 * N), ("n", "g", "r", 470 * K - lower),
                         ("g", 0, "r", lower), ("g", 0, "c", grid)], "g")
    tone = transfer(f, ac50_parts(0.5, 0.5) + [("w", "i", "r", 470 * K), ("i", 0, "r", 1 * M), ("i", 0, "r", 670 * K), ("i", 0, "c", grid)], "i")
    return db(first) + db(tone)


# ---- Orange OR120 --------------------------------------------------------------------------

ORANGE_SOURCE = par(RA, 220 * K)


def orange_parts(treble, bass, load):
    """Baxandall's passive tone control. Both pots are log, so its parts are ten to one either side of the wiper."""
    t, b = taper(treble, 0.1), taper(bass, 0.1)
    return [("in", "p", "r", ORANGE_SOURCE), ("p", "u", "r", 100 * K), ("u", "v", "r", 1 * M * (1 - b)), ("u", "v", "c", 2.2 * N),
            ("v", "l", "r", 1 * M * b), ("v", "l", "c", 10 * N), ("l", 0, "r", 22 * K), ("v", "w", "r", 100 * K),
            ("p", "h", "c", 330 * P), ("h", "w", "r", 1 * M * (1 - t)), ("w", "k", "r", 1 * M * t), ("k", 0, "c", 2.2 * N)] + load


def fac_farads(fac):
    """The six-way switch: 0.068 uF, then 330 pF to 4.7 nF added in series one by one. The plugin's knob goes smoothly
    between the positions, which are at 0, 2, 4, 6, 8 and 10."""
    steps, total = [], 1 / (68 * N)
    for c in (0, 4.7 * N, 4.7 * N, 2.2 * N, 1 * N, 330 * P):
        total += 1 / c if c else 0
        steps.append(1 / total)
    x = min(max(fac, 0.0), 1.0) * 5
    i = min(int(x), 4)
    return steps[i] * (steps[i + 1] / steps[i]) ** (x - i)


# 100k in series, then 220k beside the echo return's 100k, whose empty socket is taken to be shorted.
FAC_RESISTANCE = ORANGE_SOURCE + 100 * K + par(220 * K, 100 * K)

# From V2A's plate to the 16 ohm tap: EL34s at -37 V, driven one to one, and 120 W is 62 V peak.
ORANGE_POWER = 1.68


def orange_output(f, drive, speaker=None):
    """V2A to the speaker. HF Drive is a 1k pot across the 1k5 at V2A's cathode, with 0.47 uF from its wiper to ground.
    The feedback comes back to the same cathode through 15k. 1 nF across the 390k plate resistor rolls the treble off."""
    d = min(max(drive, 0.0), 1.0)
    zk = par(15 * K, 1.5 * K, 1 * K * (1 - d) + 1 / (1 / (1 * K * d + 1e-3) + jw(f) * 0.47 * U))
    zl, power = rc(f, 390 * K, 1 * N), ORANGE_POWER * (coil(f, speaker) / 8 if speaker else 1)
    return MU * zl * power / (RA + 101 * zk + zl * (1 + MU * zk * power / (15 * K)))


def orange_tone(f, treble, bass, drive, fac):
    """All four, as the plugin has them, relative to HF Drive's and the FAC's own gain."""
    tone = transfer(f, orange_parts(treble, bass, [("w", 0, "r", 1 * M)]), "w")
    x = jw(f) * fac_farads(fac) * FAC_RESISTANCE
    return tone * orange_output(f, drive) * x / (1 + x)


def orange_preamp(f, channel):
    _, _, grid = tube(f, 220 * K, load=320 * K)
    lower = 1 * M * taper(0.5, 0.1)
    volume = [("w", "g", "r", 1 * M - lower), ("w", "g", "c", 330 * P), ("g", 0, "r", lower), ("g", 0, "c", grid)]
    x = jw(f) * fac_farads(FAC_REFERENCE) * FAC_RESISTANCE
    return db(transfer(f, orange_parts(0.5, 0.5, volume), "g")) + db(x / (1 + x))


FAC_REFERENCE = 0.2  # its second position


# ---- Fender Blues Junior ---------------------------------------------------------------------

JUNIOR_SOURCE = par(100 * K, RA + 101 * 1.5 * K)


def junior_tone(f, treble, middle, bass):
    return transfer(f, tmb_parts(treble, middle, bass, JUNIOR_SOURCE, 250 * P, 100 * K, 22 * N, 22 * N, 250 * K, 250 * K, 25 * K)
                    + [("w", 0, "r", 22 * M)], "w")


def junior_feedback(f):
    lower = par(4.7 * K, 7.5 * K + 1 / (jw(f) * 0.1 * U))
    return lower / (lower + 75 * K)


# From the test voltages: 114 mV in, 1.84 V at the speaker, with that feedback, at 1 kHz.
JUNIOR_OPEN = 1 / (0.114 / 1.84 - abs(junior_feedback(1000)))


def junior_volume(f):
    lower = 1 * M * taper(0.5, 0.1)
    _, _, grid = tube(f, 100 * K, 1.5 * K)
    return transfer(f, [("in", "p", "r", par(RA, 100 * K)), ("p", "n", "c", 2.2 * N), ("n", "w", "r", 1 * M - lower), ("n", "w", "c", 100 * P),
                        ("w", 0, "r", par(lower, 130 * K)), ("w", "g", "r", 10 * K), ("g", 0, "c", grid)], "w")


def junior_master(f):
    return transfer(f, [("in", "p", "r", JUNIOR_SOURCE), ("p", "n", "c", 2.2 * N), ("n", "s", "c", 470 * P), ("s", 0, "r", 1.1 * M), ("n", "m", "r", 430 * K),
                        ("m", 0, "r", 100 * K), ("m", "v", "r", 25 * K), ("v", 0, "r", 25 * K), ("v", "t", "r", 220 * K), ("t", "g", "c", 10 * N), ("g", 0, "r", INVERTER), ("g", 0, "c", 57 * P)], "t")


def junior_preamp(f, channel):
    return db(junior_volume(f)) + db(junior_tone(f, 0.5, 0.5, 0.5)) + db(junior_master(f))


# ---- The seven ---------------------------------------------------------------------------------

def orange_out(f, speaker):
    return db(orange_output(f, 0.5, speaker))


# File name: (what it is, channels' voices, speaker's curve, preamp, output stage with a speaker, where the bells fade out)
AMPS = {
    "hiwatt": ("Hiwatt's Custom 50", ("Brilliant", "Normal"), "Fane F70", hiwatt_preamp,
               lambda f, c: output_db(f, c, HIWATT_OPEN, hiwatt_feedback(f, 0.5))),
    "sv20": ("Marshall's 1959", ("I", "II"), "V-Type", sv20_preamp, lambda f, c: output_db(f, c, SV20_OPEN, sv20_feedback(f, 0.5))),
    "jcm900": ("Marshall's JCM900 4100", ("Channel A",), "G12T-75", jcm900_preamp, lambda f, c: output_db(f, c, JCM900_OPEN, jcm900_feedback(f))),
    "valvestate": ("Marshall's Valvestate 8080", ("Clean",), "G12T-75", valvestate_preamp, lambda f, c: drive_db(f, c, VALVESTATE_SOURCE)),
    "ac50": ("Vox's AC50 Mk III", ("Brilliant", "Normal"), "Celestion Blue", ac50_preamp, lambda f, c: drive_db(f, c, AC50_SOURCE)),
    "or120": ("Orange's OR120", ("Input",), "G12M Greenback", orange_preamp, orange_out),
    "bluesjunior": ("Fender's Blues Junior III", ("Input",), "A-Type", junior_preamp, lambda f, c: output_db(f, c, JUNIOR_OPEN, junior_feedback(f))),
}
FADE = (8000, 12000)
EXTRA = {"ac50": 1.0}  # dB more for the second channel, which AmpTool's plucked notes find too quiet


def check():
    print("Blues Junior against its drawing's test voltages at 1 kHz (20% is 1.6 dB):")
    first, source, _ = tube(1000, 100 * K, 1.5 * K, 47 * U)
    for what, solved, measured in (("Volume, V1B's plate to its wiper", junior_volume(1000) / transfer(1000, [
            ("in", "p", "r", par(RA, 100 * K)), ("p", "n", "c", 2.2 * N), ("n", 0, "r", 1 * M)], "p"), 42 / 512),
            ("tone stack, plate to wiper", junior_tone(1000, 0.5, 0.5, 0.5) / transfer(1000, tmb_parts(
                0.5, 0.5, 0.5, JUNIOR_SOURCE, 250 * P, 100 * K, 22 * N, 22 * N, 250 * K, 250 * K, 25 * K) + [("w", 0, "r", 22 * M)], "a"), 162 / 800),
            ("Master, plate to inverter", junior_master(1000), 114 / 4240)):
        print(f"  {what}: {db(solved):.1f} dB, measured {db(measured):.1f}")
    print(f"  output stage's gain without feedback {JUNIOR_OPEN:.1f}, so {db(1 + JUNIOR_OPEN * abs(junior_feedback(1000))):.1f} dB of feedback")
    for name, open_gain, fraction in (("Hiwatt", HIWATT_OPEN, hiwatt_feedback(1, 0)), ("1959", SV20_OPEN, sv20_feedback(1, 0)), ("JCM900", JCM900_OPEN, jcm900_feedback(1))):
        print(f"{name}: {db(1 + open_gain * fraction):.1f} dB of feedback in the bass")
    print(f"output impedance, x the speaker's: Valvestate {VALVESTATE_SOURCE:.1f}, AC50 {AC50_SOURCE:.1f}\n")

    hz = (80, 400, 2000, 8000)
    full = {"hiwatt": lambda f, t, m, b, p: hiwatt_tone(f, t, m, b) * hiwatt_cut(f, p) / (1 + HIWATT_OPEN * hiwatt_feedback(f, p, False)),
            "superLead": lambda f, t, m, b, p: sv20_tone(f, t, m, b) / (1 + SV20_OPEN * sv20_feedback(f, p)),
            "jcm900": lambda f, t, m, b, p: jcm900_tone(f, t, m, b) * jcm900_presence(f, p),
            "valvestate": lambda f, t, m, b, p: valvestate_tone(f, t, m, b), "ac50": ac50_tone, "orange": orange_tone,
            "bluesJunior": lambda f, t, m, b, p: junior_tone(f, t, m, b)}
    print("Each circuit at SETTINGS, relative to the first of them (for solvedCircuits in Tests/AmpTool.cpp):")
    for name, respond in full.items():
        rows = [[db(respond(f, *k)) - db(respond(f, *SETTINGS[0])) for f in hz] for k in SETTINGS[1:]]
        print(f"    {{ ToneCircuitType::{name}, {{ {{ " + ", ".join("{ " + ", ".join(f"{v:.2f}" for v in row) + " }" for row in rows) + " } } },")


def build(preset, chosen, amps, script="derive_gallagher.py", bell_count=11):
    """Writes the voices of the chosen ones of 'amps', a table like AMPS. derive_deleo.py uses it too."""
    from derive_all_speakers import SPEAKERS, all_curves  # which imports this file
    base = convert(preset)
    curves = all_curves()
    c12k, c12k_coil = curves["Jensen C12K"]
    ac30 = json.load(open(os.path.join(HERE, "..", "Amps", "ac30.json"), encoding="utf-8"))["voices"]["refined"]
    k = min(range(len(FREQS)), key=lambda i: abs(FREQS[i] - 500))
    for amp_id in chosen:
        what, channels, key, preamp, output = amps[amp_id]
        curve, speaker = curves[key]
        name, origin = next((n, o) for n, o, c in SPEAKERS if c == key)
        print(f"\n==== {amp_id}")
        rows = {"- Deluxe": [-deluxe_db(f) for f in FREQS], "preamp": [preamp(f, 0) for f in FREQS],
                "output": [output(f, speaker) - output_db(f, c12k_coil, OPEN_GAIN, DELUXE_FEEDBACK) for f in FREQS],
                "speaker": smooth([b - a for a, b in zip(c12k, curve)])}
        total = [voice_db(base, f) + sum(r[i] for r in rows.values()) for i, f in enumerate(FREQS)]
        total = [t - total[k] for t in total]
        other = [preamp(f, 1) - preamp(f, 0) for f in FREQS] if len(channels) > 1 else [0.0] * len(FREQS)
        print("  dB re 500 Hz:  Deluxe " + " ".join(f"{n:>8}" for n in rows) + " " + " ".join(f"{c:>9}" for c in channels))
        for i in range(0, len(FREQS), 6):
            values = [voice_db(base, FREQS[i]) - voice_db(base, FREQS[k])] + [r[i] - r[k] for r in rows.values()] + [total[i]]
            values += [total[i] + other[i] - other[k]] if len(channels) > 1 else []
            print(f"  {FREQS[i]:7.0f} Hz  " + " ".join(f"{v:+8.1f}" for v in values))

        fitted = fit_voice(total, next(b for b in base["bands"] if b["type"] == "lowCut"), FADE, bell_count)
        source = f"{base['source']} + the differences between {what} ({{}}) with {name} speakers and Fender's AB763 Deluxe Reverb (Tools/{script})"
        voice = {"source": source.format(channels[0]), "outputGainDb": fitted["outputGainDb"], "bands": fitted["bands"],
                 "note": "Not a recording of this amp: a recording of a Deluxe Reverb, changed by the circuit and speaker differences. The treble roll-off is all in the high cut, so the High Cut knob can open it."}
        voice["outputGainDb"] = round(voice["outputGainDb"] + loudness(ac30) - loudness(voice), 2)  # as loud as the AC30
        voices = {"refined": voice}
        if len(channels) > 1:  # the main one plus what the circuit changes, so both share one pair of cuts
            bells, offset = fit_bells(other, 4, gain_weight=0.05)
            second = {"source": source.format(channels[1]), "outputGainDb": voice["outputGainDb"] + offset, "bands": voice["bands"] + bells}
            second["outputGainDb"] = round(second["outputGainDb"] + sum(loudness(voice, tilt) - loudness(second, tilt) for tilt in (0.0, -6.0)) / 2 + EXTRA.get(amp_id, 0.0), 2)
            voices["normal"] = second

        path = os.path.join(HERE, "..", "Amps", f"{amp_id}.json")
        with open(path, encoding="utf-8") as f:
            amp = json.load(f)
        amp.pop("voices", None)
        amp.pop("cabinet", None)  # derive_cabinet.py makes it again
        amp["speakers"] = [{"name": name, "from": origin}]
        amp["voices"] = voices
        with open(path, "w", encoding="utf-8") as f:
            json.dump(amp, f, indent=2)
            f.write("\n")


def main():
    if len(sys.argv) == 1:
        return check()
    build(sys.argv[1], sys.argv[2:] or AMPS, AMPS)


if __name__ == "__main__":
    main()
