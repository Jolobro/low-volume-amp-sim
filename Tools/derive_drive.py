#!/usr/bin/env python3
"""Writes how each amp distorts: the "drive" part of Amps/*.json.

usage: derive_drive.py [AMP ...]           writes it, then levels it with AmpTool (all the amps by default)

Every amp distorts differently because the stages that run out of room, and what comes before and after them, differ. So
each amp is listed here as the stages its signal goes through, with the parts from its drawing. Source/DriveCurves.cpp
turns each stage into the curve it bends the signal by, from the tube's published equations, and Source/Drive.cpp runs
them in order. Nothing is fitted by ear or to a recording.

The Drive knob is the amp's own Volume (or Gain). Where there's a Master too, it goes up with it, over the range given.

Units: volts, kilohms, nanofarads (picofarads where it says so). The stages:

    triode       a preamp tube. supply, plate and cathode resistor; bypassed: whether a capacitor holds the cathode still;
                 load: what else hangs on the plate; source: what feeds the grid; follower: the cathode resistor of a
                 follower wired straight to the plate, whose grid conducts and rounds off the peaks; couplingNf and leak:
                 the capacitor that grid current charges on loud notes, which shifts the bias for a while
    diodes       clipping diodes or LEDs across an op-amp's feedback resistor; volts: one's drop at 5 mA
    jfet         a transistor on so low a supply that it runs out at once
    rails        an op-amp or transistor power amp: straight, then flat
    pushPull     a tube power amp: its inverter (the stage that splits the signal in two), its tubes, and how much of the
                 output is fed back. "loaded" is what its supply and bias move to when it's played hard
    singleEnded  one power tube on its own
    tanh         the plain mathematical curve, for the made-up amps. bias: how far to one side it rests, so that one half of the
                 wave clips first
    gain, shelf  what's lost, and what capacitors do to the tone, between the stages. Shelves are undone at the end,
                 because the voice curves already have them
    volume       the knob. brightPf: a capacitor across it, whose effect fades as it's turned up, as on the real one
    tone         where the amp's tone controls are

What came from where (checked 2026-12-24):
    AC30         Jennings OS/065 and OS/010, which give the voltages: 290 V and 170 V at the first tube, 180 V at Top
                 Boost's, 230 V and 56.5 V at the inverter, and 10 V at the EL84s' cathodes, 12.5 V at full power
    AC50, AC100  Jennings OS/072 and OS/036, with voltages
    Twin         Fender's AB763, with voltages. The Deluxe Reverb's stages are the same but for the supply and output, which
                 are typical figures for that amp
    Gretsch      Valco's drawing, which has no voltages: the supply is an estimate from its 5Y3 and 6V6
    JCM900       Marshall JMP52-02 issue 10. The clipping is by four LEDs, two in series each way, not by a tube
    JCM800       Marshall's sheets of 1981 and 1988, with voltages: 210 V and 1.75 V at the first tube, 250 V and 2.6 V at the second,
                 165 V and 1 V at the third, 220 V, 210 V and 37.5 V at the inverter, and -42 V at the EL34s
    Valvestate   Marshall PC0689. The Crunch switch: two LEDs across IC2, and more gain before it. No tube is in this channel
    Others       the parts are those in the derive_*.py script that made the voice. Their supplies, bias and transformer
                 loads are typical figures for the type of amp, not read from a drawing. The EL34s' bias is what gives a
                 sensible resting current with this model of the tube, a few volts more than the drawings'
    JC-40        Not known. The JC-120's distortion is a FET on about 7 V (music-electronics-forum.com, topic 50919). Its
                 gain and parts are estimates
    Deluxe 85    Not known: no drawing was found. An op-amp with silicon diodes, as in other small Fenders of the time
    Skywave      A made-up amp whose formula is known: see derive_skywave.py
    The other made-up amps  See derive_originals.py
    GK 800RB     Only its +/-15 V op-amp supply and 36 V rms output are known, from its service manual. Gains are estimates
"""
import json
import math
import os
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(HERE, "..", "build", "AmpTool_artefacts", "Release", "AmpTool")
FLOOR = 40.0  # Hz. A capacitor's bass cut is undone at the end, which has to stop somewhere


def triode(supply, plate, cathode, tube="12AX7", **more):
    return {"type": "triode", "tube": tube, "supply": supply, "plate": plate, "cathode": cathode, **more}


def bare(*args, **more):
    """A triode without a cathode capacitor: less gain, and cleaner."""
    return triode(*args, bypassed=False, **more)


def gain(amount):
    return {"type": "gain", "amount": round(amount, 5)}


def shelf(zero, pole):
    return {"type": "shelf", "zeroHz": round(zero, 1), "poleHz": round(pole, 1)}


def low_cut(hz):
    """A coupling capacitor: level above hz."""
    return [gain(FLOOR / hz), shelf(FLOOR, hz)]


def volume(pot=1000, source=0, taper=0.1, **more):
    return {"type": "volume", "pot": pot, "source": source, "taper": taper, **more}


def rails(amount, top, sharpness=12):
    return {"type": "rails", "gain": amount, "top": top, "sharpness": sharpness}


def long_tail(tube, plate, load, milliamps, idle):
    """Two triodes that share a current. idle: volts from cathode to plate."""
    return {"type": "longTail", "tube": tube, "plate": plate, "load": load, "milliamps": milliamps, "idle": idle}


def push_pull(tube, pairs, supply, bias, load, speaker, feedback, inverter, loaded, source=50, attack=30, release=120):
    """supply and loaded: (plate volts, screen volts)."""
    return {"type": "pushPull", "tube": tube, "pairs": pairs, "supply": supply[0], "screen": supply[1], "bias": bias, "load": load,
            "speaker": speaker, "feedback": feedback, "source": source, "inverter": inverter,
            "loaded": {"supply": loaded[0], "screen": loaded[1], "bias": loaded[2]}, "attackMs": attack, "releaseMs": release}


TONE = {"type": "tone"}

# ---- The amps -----------------------------------------------------------------------------------
# (note, {inputs: steps}, power amp). None is every input.

AMPS = {}

AMPS["ac30"] = (
    "Starts early and gradually: no feedback, and cathode-biased EL84s that sag. On Brilliance the Top Boost tube and its follower "
    "join in, and the 500 pF ahead of them keeps the bass out of it. Normal and Vib-Trem have one tube, then the power amp.",
    {("Brilliance",): [triode(290, 220, 3.0, load=500, source=34), *low_cut(573), volume(500, 55, brightPf=100),
                       triode(290, 100, 1.5, source=60, follower=56, couplingNf=0.5, leak=500), TONE, gain(0.45)],
     ("Normal", "Vib-Trem"): [triode(290, 220, 3.0, load=360, source=34), volume(500, 55), gain(0.45), {**TONE, "changeOnly": True}]},
    push_pull("EL84", 2, (320, 315), 10, 4, 16, 0, long_tail("12AX7", 100, 180, 1.17, 174), (298, 292, 12.5), attack=40, release=180))


def ab763(supply, bright):
    """The Vibrato channel after its tone controls."""
    more = {"brightPf": bright} if bright else {}
    return [triode(supply, 100, 1.5, source=34), TONE, volume(1000, 70, **more), triode(supply, 100, 1.64, source=60, couplingNf=47, leak=1000),
            gain(0.0433), triode(supply, 100, 1.64, load=36, source=100), gain(0.49), *low_cut(84)]


AMPS["twin"] = (
    "Clean until late, then all at once: four 6L6s, 85 W and strong feedback. The power amp and its inverter do most of it.",
    {None: ab763(410, 0)},
    push_pull("6L6GC", 2, (460, 458), 52, 2, 4, 0.1087, long_tail("12AT7", 91, 220, 4.36, 145), (420, 385, 53), attack=15, release=80))

AMPS["deluxereverb"] = (
    "The Twin's stages into two 6V6s: it runs out at about 22 W, with less feedback to hide it and a tube rectifier that sags.",
    {("Vibrato",): ab763(280, 47),
     ("Normal",): [triode(280, 100, 1.5, source=34), TONE, volume(1000, 70), triode(280, 100, 1.64, load=300, source=60, couplingNf=47, leak=1000),
                   gain(0.49), *low_cut(84)]},
    push_pull("6V6", 1, (415, 410), 35, 6.6, 8, 0.0542, long_tail("12AT7", 91, 220, 3.3, 140), (375, 365, 37), attack=40, release=180))

AMPS["tremoverb"] = (
    "The Clean mode's Gain turned up, with the Master rising from 3 to 8. Four stages without cathode capacitors, so it only leans into it.",
    {None: [bare(380, 220, 1.8, source=34), gain(0.0925), shelf(603, 5200), volume(250, 500, brightPf=1680), bare(380, 100, 1.8, source=100),
            gain(0.68), bare(380, 100, 39, load=230, source=200), bare(380, 220, 1.8, source=130, follower=100), TONE,
            volume(taper=0.5, **{"from": 3, "to": 8}), gain(0.0167), triode(380, 120, 1.5, load=1000, source=56)]},
    push_pull("6L6GC", 2, (450, 445), 50, 1.9, 8, 0.167, long_tail("12AX7", 91, 220, 2.4, 230), (415, 405, 53), attack=30, release=140))

AMPS["deville"] = (
    "The Normal channel's Volume, which has little range on this amp: the second tube and two 6L6s, with light feedback.",
    {None: [triode(300, 100, 1.5, load=300, source=34), gain(0.13), volume(taper=0.32), triode(300, 100, 1.5, source=30, couplingNf=22, leak=500), TONE,
            bare(300, 100, 1.5, load=150, source=100), gain(0.263)]},
    push_pull("6L6GC", 1, (485, 480), 52, 4.2, 4, 0.0909, long_tail("12AX7", 91, 220, 2.0, 220), (445, 425, 53), attack=20, release=100))

AMPS["triaxis"] = (
    "Rhythm Green's Gain turned up, with the Master behind it: three preamp tubes. The Strategy 500 has so much power that it only just joins in.",
    {None: [triode(360, 150, 1.5, source=34), TONE, volume(1000, 70, brightPf=120), triode(360, 100, 1.5, source=60, couplingNf=47, leak=1000), gain(0.171),
            triode(360, 100, 1.5, load=240, source=200, couplingNf=47, leak=680), volume(taper=0.5, **{"from": 4, "to": 8}), gain(0.12)]},
    push_pull("6L6GC", 3, (500, 495), 54, 1.4, 8, 0.044, long_tail("12AX7", 90, 100, 3.0, 220), (480, 472, 55), attack=10, release=60))

AMPS["bluesbreaker"] = (
    "The first crunch: a tube, a second one with a follower that squashes the peaks, then two 5881s and a tube rectifier.",
    {("I",): [triode(290, 100, 1.5, load=500, source=34), volume(1000, 38, brightPf=100), gain(0.354), shelf(1540, 4350),
              bare(300, 100, 0.82, source=166, follower=100, couplingNf=22, leak=1000), TONE],
     ("II",): [triode(290, 150, 1.5, load=500, source=34), volume(1000, 44, brightPf=100), gain(0.645), shelf(12000, 4350),
               bare(300, 100, 0.82, source=166, follower=100, couplingNf=22, leak=1000), TONE]},
    push_pull("5881", 1, (420, 415), 45, 8, 16, 0.148, long_tail("12AX7", 91, 220, 2.1, 190), (385, 378, 48), attack=40, release=160))

AMPS["hiwatt"] = (
    "Tight and late: every preamp stage loses gain to a bare cathode, and strong feedback holds two EL34s straight until they stop. The Master goes from 4 to 10.",
    {("Brilliant",): [bare(320, 220, 1.0, load=470, source=34), shelf(3390, 4600), *low_cut(283), volume(470, 93), bare(320, 200, 1.0, load=90, source=90), TONE,
                      volume(**{"from": 4}), bare(320, 100, 1.5, source=60)],
     ("Normal",): [bare(320, 220, 1.0, load=470, source=34), volume(470, 93), bare(320, 200, 1.0, load=90, source=90), TONE,
                   volume(**{"from": 4}), bare(320, 100, 1.5, source=60)]},
    push_pull("EL34", 1, (450, 445), 39, 3.4, 16, 0.18, long_tail("12AT7", 86, 100, 5.0, 200), (420, 345, 39), attack=12, release=70))

plexi_second = [gain(0.66), shelf(285, 430), triode(280, 100, 0.82, source=235, follower=100, couplingNf=22, leak=1000)]
AMPS["sv20"] = (
    "The classic one: two tubes with small cathode capacitors, so the mids and treble clip first, a follower that squashes the peaks, then EL34s that run out at 20 W.",
    {("I",): [gain(0.66), shelf(285, 430), triode(280, 100, 0.82, load=500, source=34), volume(1000, 38, brightPf=5700), gain(0.5), shelf(574, 1148), *plexi_second, TONE],
     ("II",): [triode(280, 100, 0.82, load=500, source=34), volume(1000, 38), gain(0.5), shelf(12000, 1148), *plexi_second, TONE]},
    push_pull("EL34", 1, (330, 325), 27, 6.5, 16, 0.0909, long_tail("12AX7", 91, 220, 1.6, 150), (308, 300, 28), attack=25, release=120))

AMPS["jcm900"] = (
    "Channel A's own gain control: LEDs across an op-amp do the clipping, then two tubes, with the Master from 3 to 8 into four 5881s. Hard and even.",
    {None: [*low_cut(106), rails(7.67, 13), *low_cut(180), volume(220, 12, 0.049, brightPf=525), shelf(90000, 15400), {"type": "diodes", "input": 12, "feedback": 220, "volts": 1.7, "series": 2},
            gain(3.0), TONE, gain(0.5), bare(300, 100, 2.2, load=300, source=50), gain(0.064), bare(300, 100, 1.2, load=140, source=140),
            volume(**{"from": 3, "to": 8}), rails(4.5, 13)]},
    push_pull("5881", 2, (470, 465), 50, 1.9, 4, 0.0436, long_tail("12AX7", 91, 220, 2.3, 230), (425, 395, 51), attack=15, release=80))

# The 470k ahead of Preamp Volume has a capacitor of its own, which works together with the 1 nF across the pot. The two are
# fitted here by 500 pF and a shelf, within 0.5 dB rms from 80 Hz to 8 kHz and from noon up.
AMPS["jcm800"] = (
    "Three tubes in a row, the second on a bare 10k that leaves it nearly cut off, so it clips one side of the wave long before the other. Then a "
    "follower that squashes the peaks, with the Master from 3 to 8 into four EL34s. The bass is kept out all the way, which is why it stays tight.",
    {None: [gain(0.363), shelf(86.7, 238.6), triode(280, 100, 2.7, load=1470, source=68), gain(0.68), shelf(572, 715), volume(1000, 38, brightPf=500),
            bare(280, 100, 10, load=940, source=90, couplingNf=22, leak=1470), gain(0.5), shelf(720, 1440),
            bare(290, 100, 0.82, source=235, follower=100, couplingNf=22, leak=940), TONE, volume(**{"from": 3, "to": 8})]},
    push_pull("EL34", 2, (468, 465), 42, 1.7, 4, 0.0449, long_tail("12AX7", 91, 220, 2.54, 177), (425, 350, 42), attack=15, release=80))

AMPS["valvestate"] = (
    "The Normal channel's Crunch switch: two LEDs across an op-amp, with the bass cut ahead of them. No tube in this channel.",
    {None: [*low_cut(500), rails(26.8, 13), volume(taper=0.05), shelf(58000, 7200), {"type": "diodes", "input": 10, "feedback": 220, "volts": 1.7}, TONE]},
    rails(60, 36))

AMPS["ac50"] = (
    "Stiffer than the AC30, but with no feedback either: Top Boost's tube and follower, then two EL34s. Brilliant keeps the bass out of it.",
    {("Brilliant",): [triode(300, 100, 1.5, "12AU7", load=470, source=34), *low_cut(670), volume(470, 9),
                      triode(390, 100, 1.5, source=60, follower=56, couplingNf=0.5, leak=470), TONE, gain(0.46)],
     ("Normal",): [triode(300, 47, 4.7, "12AU7", load=470, source=34), volume(470, 9),
                   triode(390, 100, 1.5, source=60, follower=56, couplingNf=22, leak=470), TONE, gain(0.46)]},
    push_pull("EL34", 1, (460, 450), 40, 3.5, 16, 0, {"type": "paraphase", **{k: v for k, v in triode(370, 100, 1.64, load=150, source=200).items() if k != "type"}},
              (425, 345, 40), attack=20, release=110))

# The 8.0 undoes a constant that Source/ToneStack.cpp leaves in this circuit: HF Drive's own loss, which the power amp has here.
AMPS["or120"] = (
    "Thick and mid-heavy: two tubes on large plate resistors, then four EL34s driven one to one by a stage that runs out too.",
    {None: [triode(320, 220, 1.5, source=34), TONE, gain(8.0), volume(1000, 100, brightPf=330), triode(320, 220, 2.2, load=320, source=90, couplingNf=22, leak=1000), gain(0.32)]},
    push_pull("EL34", 2, (470, 460), 41, 1.7, 16, 0.0378, {"type": "cathodyne", "top": 90, **{k: v for k, v in bare(400, 390, 0.6, load=1000, source=70).items() if k != "type"}},
              (430, 360, 41), attack=15, release=80))

AMPS["bluesjunior"] = (
    "Volume up with the Master from 4 to 10: three tubes, then two EL84s that run out at 15 W.",
    {None: [triode(300, 100, 1.5, load=150, source=34), *low_cut(70), gain(0.75), volume(1000, 38, 0.075, brightPf=100), bare(300, 100, 1.5, source=60, couplingNf=2.2, leak=130), TONE,
            bare(300, 100, 1.5, load=600, source=100), gain(0.072), volume(taper=0.5, **{"from": 4})]},
    push_pull("EL84", 1, (320, 310), 11, 8, 8, 0.059, long_tail("12AX7", 91, 220, 1.6, 180), (298, 285, 12.5), attack=30, release=130))

AMPS["tgp3"] = (
    "An approximation, like the rest of this amp: the tweed Bassman's stages, with its level into the VHT's two EL34s going up from 4 to 8.",
    {None: [triode(300, 100, 1.5, load=500, source=34), volume(1000, 38), triode(300, 100, 0.82, source=100, follower=100, couplingNf=120, leak=1000), TONE,
            volume(taper=0.5, **{"from": 4, "to": 8}), gain(0.1), triode(320, 100, 1.5, load=500, source=60), gain(0.12)]},
    push_pull("EL34", 1, (470, 462), 41, 3.4, 8, 0.0909, long_tail("12AX7", 91, 220, 2.0, 220), (440, 350, 41), attack=12, release=70))

AMPS["gretsch6150"] = (
    "One power tube on its own, so the two halves of the wave clip differently: more even harmonics than any other amp here. No feedback, and a 5Y3 that sags. "
    "At 10 it's the real amp at whatever its own Volume says.",
    {None: [triode(230, 100, 0, bias=0.9, load=500, source=47), TONE, volume(500, 40), bare(230, 270, 3.9, load=470, source=100, couplingNf=10, leak=500)]},
    {"type": "singleEnded", "tube": "6V6", "supply": 310, "screen": 295, "cathode": 0.33, "load": 5, "speaker": 4, "source": 200,
     "loaded": {"supply": 275, "screen": 255}, "attackMs": 45, "releaseMs": 200})

AMPS["ac100"] = (
    "Like the AC50 but with twice the power and a cooler first tube, so it holds on longer. No feedback. 47k at each EL34's grid softens the end of it.",
    {None: [triode(270, 100, 1.5, "12AU7", load=500, source=34), volume(500, 8), triode(310, 100, 1.5, source=60, follower=56, couplingNf=47, leak=500), TONE]},
    push_pull("EL34", 2, (470, 450), 38, 1.75, 8, 0, {"type": "paraphase", **{k: v for k, v in triode(430, 47, 3.0, "12AU7", load=250, source=200).items() if k != "type"}},
              (425, 345, 38), source=35, attack=15, release=90))

AMPS["jc40"] = (
    "The JC-120's kind of Distortion: a transistor on about 7 V, which runs out at once and unevenly. Buzzy, as the real one is known for. An estimate.",
    {None: [rails(20, 10), TONE, volume(taper=0.15), shelf(80000, 12000), {"type": "jfet", "supply": 7, "drain": 10, "idle": 5, "idss": 4, "pinch": 0.5}]},
    rails(3, 18))

AMPS["deluxe85"] = (
    "An estimate, since no drawing was found: an op-amp with silicon diodes across it and the bass cut ahead of them, as in other small Fenders of the time.",
    {None: [*low_cut(330), rails(6, 13), volume(taper=0.1), shelf(80000, 10000), {"type": "diodes", "input": 10, "feedback": 330, "volts": 0.65, "slope": 0.047, "series": 2}, TONE]},
    rails(70, 34))

AMPS["gk800rb"] = (
    "For bass: op-amps that round off a little before their 15 V supply, then 300 W of transistors that stop dead. An estimate.",
    {None: [rails(8, 13, 5), volume(taper=0.15), shelf(80000, 15000), rails(25, 13, 4), TONE]},
    rails(6, 51, 10))

AMPS["skywave"] = (
    "tanh(Drive x) / Drive, where Drive is what the knob reads and x is the signal in full scale: 1.5 is the Skywave video's amp. It comes before the EQ, as there, "
    "so the tone knobs shape the distortion instead of feeding it. No power amp.",
    {None: [volume(taper=0.5), gain(10 / 1.2), {"type": "tanh"}, TONE]},  # 1.2 V is full scale: see driveFullScaleVolts in Source/Drive.h
    None)


FULL_SCALE = gain(1 / 1.2)  # from volts to the formula's own scale

AMPS["hadal"] = (
    "tanh, with the bass pushed up 6 dB on the way in and back down after: low notes give way first, while the top stays clear. No power amp.",
    {None: [volume(taper=0.25), shelf(560, 280), FULL_SCALE, gain(8), {"type": "tanh"}, TONE]},
    None)

AMPS["caldera"] = (
    "tanh twice. The bass is kept out of the first, which is why it stays tight, and the second rests off centre, so it clips unevenly as a hot tube does. "
    "The treble is softened between the two. No power amp.",
    {None: [*low_cut(260), volume(taper=0.1), FULL_SCALE, gain(110), {"type": "tanh"}, shelf(40000, 6500), *low_cut(90), gain(6), {"type": "tanh", "bias": 0.45}, TONE]},
    None)

AMPS["vacancy"] = (
    "tanh, resting well off centre: one half of the wave clips long before the other, for a tube's even harmonics. The tone knobs come first, so they "
    "choose what breaks up. No power amp.",
    {None: [TONE, volume(taper=0.25), FULL_SCALE, gain(11), {"type": "tanh", "bias": 0.6}]},
    None)


AMPS["substation"] = (
    "Three in a row: tanh, tanh, and then one that's straight until it stops dead. Most of the bass is kept out of the first and some of the second, and the treble "
    "is softened in between, so a low string stays a note. No power amp.",
    {None: [*low_cut(520), volume(taper=0.1), FULL_SCALE, gain(160), {"type": "tanh"}, shelf(40000, 7000), *low_cut(140), gain(7), {"type": "tanh", "bias": 0.2},
            shelf(40000, 8000), rails(3.5, 1.0, 6), TONE]},
    None)

AMPS["rollerrink"] = (
    "tanh, a little off centre, and not much of it: for a clean sound with an edge. No power amp.",
    {None: [volume(taper=0.25), FULL_SCALE, gain(6), {"type": "tanh", "bias": 0.15}, TONE]},
    None)

AMPS["henhouse"] = (
    "tanh, off centre, with the bass cut ahead of it so that the twang breaks up before the low strings do. The tone knobs come first. No power amp.",
    {None: [TONE, *low_cut(170), volume(taper=0.25), FULL_SCALE, gain(13), {"type": "tanh", "bias": 0.35}]},
    None)

AMPS["seance"] = (
    "tanh, and the more the better: a mouth has to have harmonics to shape, as a voice does. No power amp.",
    {None: [*low_cut(140), volume(taper=0.25), FULL_SCALE, gain(26), {"type": "tanh", "bias": 0.5}, TONE]},
    None)

AMPS["satellite"] = (
    "A receiver that overloads all at once: straight, then flat. No power amp.",
    {None: [*low_cut(200), volume(taper=0.25), FULL_SCALE, rails(14, 1.0, 5), TONE]},
    None)

AMPS["insertcoin"] = (
    "Driven so hard that little is left but when the wave changes sides, which makes it a square, as the chips played. No power amp.",
    {None: [volume(taper=0.1), FULL_SCALE, gain(50), {"type": "tanh"}, gain(5), rails(1.0, 1.0, 10), TONE]},
    None)


def grid_capacitance(step):
    """A tube's grid is loaded by its own gain: 1.6 pF to a plate that swings 60 times as far (30 with a bare cathode), and 7 pF.
    With what feeds it, that rolls off the treble and rounds the corners that the stage before has made."""
    if step["type"] == "triode" and step.get("source", 0) >= 50:
        picofarads = 1.6 * (61 if step.get("bypassed", True) else 31) + 7
        pole = 1e6 / (2 * math.pi * step["source"] * picofarads) * 1000
        return [shelf(min(8 * pole, 90000), pole)]
    return []


def stages(name):
    note, chains, power = AMPS[name]
    listed = []
    for inputs, steps in chains.items():
        whole = [s for step in steps for s in (*grid_capacitance(step), step)]
        if power and power["type"] == "pushPull":
            whole.append(shelf(90000, 25000))  # the inverter's grid, behind about 110k
        listed.append(({"channels": list(inputs)} if inputs else {}) | {"steps": whole})
    return {"note": note + " See Tools/derive_drive.py.", "power": power, "chains": listed}


def write(path, amp):
    with open(path, "w", encoding="utf-8") as f:
        json.dump(amp, f, indent=2)
        f.write("\n")


def main():
    names = sys.argv[1:] or list(AMPS)
    for name in names:
        path = os.path.join(HERE, "..", "Amps", f"{name}.json")
        old = json.load(open(path, encoding="utf-8"))
        amp = {}
        for key, value in old.items():  # beside the Artifacts, whatever was there before
            if key != "drive":
                amp[key] = value
            if key == "artifacts":
                amp["drive"] = stages(name)
        write(path, amp)
    # AmpTool plays a guitar through each at every setting, from quiet to hot, and says how much louder it got.
    def level(name):
        return subprocess.run([TOOL, "drivelevel", os.path.join(HERE, "..", "Amps", f"{name}.json")], stdout=subprocess.PIPE, text=True)

    with ThreadPoolExecutor(max(1, (os.cpu_count() or 4) * 2 // 3)) as pool:
        jobs = list(zip(names, pool.map(level, names)))
    failed = []
    for name, job in jobs:
        report = job.stdout
        rows = {}
        for chain, row in re.findall(r"^ *chain (\d+) level: (.*)$", report, re.M):
            rows.setdefault(int(chain), []).append([float(v) + 0.0 for v in row.split()])  # -0.0 becomes 0.0
        path = os.path.join(HERE, "..", "Amps", f"{name}.json")
        amp = json.load(open(path, encoding="utf-8"))
        if job.returncode or len(rows) != len(amp["drive"]["chains"]):
            failed.append(name)
            print(report)
            continue
        for i, chain in enumerate(amp["drive"]["chains"]):
            chain["levelDb"] = rows[i]  # a row for each playing level: see DriveLevels in Source/Drive.h
        write(path, amp)
        print(name, "levelled")
    if failed:
        sys.exit("not levelled: " + ", ".join(failed))


if __name__ == "__main__":
    main()
