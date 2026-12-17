#!/usr/bin/env python3
"""Derives another input channel's voice from measured presets.

usage: derive_channel.py AMP.json BASE_VOICE NEW_VOICE FROM.ffp TO.ffp [FROM2.ffp TO2.ffp ...]

Each FROM/TO pair is two Pro-Q presets recorded the same way through two channels
of the amp. The smoothed difference (averaged over the pairs) is what the channel
changes, without the fine detail of either match. It's fitted with a few bells and
added to BASE_VOICE's bands, so NEW_VOICE is BASE_VOICE as that channel would play
it. The new voice is levelled to the same loudness as the base. Run
"AmpTool reduce" afterwards to bring it down to 12 bands.
"""
import json
import math
import os
import sys

from ffp_to_json import convert

NUM_BELLS = 5
LOW_HZ, HIGH_HZ, SMOOTHING_OCT = 45.0, 11000.0, 0.25
FREQS = [40.0 * 2 ** (i / 12) for i in range(104)]  # 40 Hz to 15 kHz


def bell_db(f, freq, q, gain, slope=12):
    n = slope / 12
    x = abs(q / math.sqrt(2) * (f / freq - freq / f)) ** (2 * n)
    a = 10 ** (gain / 20)
    return 10 * math.log10((x + a) / (x + 1 / a))


def voice_db(voice, f):
    """Cuts are treated as Butterworth, which is close enough to compare channels."""
    db = voice["outputGainDb"]
    for b in voice["bands"]:
        if b["type"] == "bell":
            db += bell_db(f, b["freq"], b["q"], b["gain"], b.get("slope", 12))
        else:
            r = b["freq"] / f if b["type"] == "lowCut" else f / b["freq"]
            db -= 10 * math.log10(1 + r ** (b["slope"] / 3))
    return db


def smoothed_difference(pairs):
    out = []
    for f0 in FREQS:
        total = weight = 0.0
        for i in range(200):
            f = LOW_HZ * (HIGH_HZ / LOW_HZ) ** (i / 199)
            w = math.exp(-0.5 * (math.log2(f / f0) / SMOOTHING_OCT) ** 2) + 1e-30 / (1 + math.log2(f / f0) ** 2)
            total += w * sum(voice_db(b, f) - voice_db(a, f) for a, b in pairs) / len(pairs)
            weight += w
        out.append(total / weight)
    return out


def solve(a, b):
    n = len(b)
    m = [row[:] + [v] for row, v in zip(a, b)]
    for i in range(n):
        p = max(range(i, n), key=lambda r: abs(m[r][i]))
        m[i], m[p] = m[p], m[i]
        for r in range(n):
            if r != i:
                k = m[r][i] / m[i][i]
                m[r] = [x - k * y for x, y in zip(m[r], m[i])]
    return [m[i][n] / m[i][i] for i in range(n)]


def fit_bells(target, count):
    """Levenberg-Marquardt over (log2 freq, log2 q, gain) of each bell and an offset."""
    def residuals(p):
        return [p[-1] + sum(bell_db(f, 2 ** p[i], 2 ** p[i + 1], p[i + 2]) for i in range(0, len(p) - 1, 3)) - t
                + 0.0 for f, t in zip(FREQS, target)] + [0.15 * (p[i + 1] + 1) for i in range(0, len(p) - 1, 3)]

    p = []
    for i in range(count):
        f = 55.0 * (12000.0 / 55.0) ** (i / (count - 1))
        p += [math.log2(f), -1.0, 0.5 * target[min(range(len(FREQS)), key=lambda k: abs(math.log(FREQS[k] / f)))]]
    p.append(0.0)
    r = residuals(p)
    cost, damping = sum(x * x for x in r), 1e-2
    for _ in range(300):
        cols = []
        for k in range(len(p)):
            q = p[:]
            q[k] += 1e-5
            cols.append([(a - b) / 1e-5 for a, b in zip(residuals(q), r)])
        jtj = [[sum(x * y for x, y in zip(c, d)) for d in cols] for c in cols]
        for k in range(len(p)):
            jtj[k][k] *= 1 + damping
            jtj[k][k] += 1e-9
        step = solve(jtj, [-sum(x * y for x, y in zip(c, r)) for c in cols])
        q = [a + b for a, b in zip(p, step)]
        for k in range(0, len(q) - 1, 3):
            q[k] = min(max(q[k], math.log2(40)), math.log2(16000))
            q[k + 1] = min(max(q[k + 1], -3.3), 2)
        rq = residuals(q)
        cq = sum(x * x for x in rq)
        if cq < cost:
            p, r, cost, damping = q, rq, cq, damping * 0.4
        else:
            damping *= 4
    error = r[:len(FREQS)]
    print(f"difference fitted with {count} bells: rms {math.sqrt(sum(x * x for x in error) / len(error)):.2f} dB, "
          f"max {max(map(abs, error)):.2f} dB")
    bells = [{"type": "bell", "freq": round(2 ** p[i], 4), "q": round(2 ** p[i + 1], 5), "gain": round(p[i + 2], 5), "slope": 12}
             for i in range(0, len(p) - 1, 3)]
    return bells, p[-1]


def loudness(voice):
    """Level of a clean guitar through the voice: pink from 80 Hz, falling faster above 2 kHz, K-weighted."""
    power = 0.0
    for f in FREQS:
        source = -10 * math.log10(1 + (f / 2000) ** 4) - 10 * math.log10(1 + (80 / f) ** 8)
        k = 4.0 / (1 + (1500 / f) ** 2) - 10 * math.log10(1 + (38 / f) ** 4)
        power += 10 ** ((source + k + voice_db(voice, f)) / 10)
    return 10 * math.log10(power)


def main():
    if len(sys.argv) < 6 or len(sys.argv) % 2:
        sys.exit(__doc__)
    amp_path, base_key, new_key, *presets = sys.argv[1:]
    amp = json.load(open(amp_path, encoding="utf-8"))
    base = amp["voices"][base_key]
    pairs = [(convert(a), convert(b)) for a, b in zip(presets[::2], presets[1::2])]
    target = smoothed_difference(pairs)
    bells, offset = fit_bells(target, NUM_BELLS)

    voice = {"source": f"{base['source']} + ({' and '.join(os.path.basename(b)[:-4] + ' minus ' + os.path.basename(a)[:-4] for a, b in zip(presets[::2], presets[1::2]))})",
             "outputGainDb": base["outputGainDb"] + offset,
             "bands": base["bands"] + bells}
    change = loudness(base) - loudness(voice)
    print(f"levelled by {change:+.2f} dB to match the loudness of {base_key}")
    voice["outputGainDb"] = round(voice["outputGainDb"] + change, 2)
    amp["voices"][new_key] = voice
    with open(amp_path, "w", encoding="utf-8") as f:
        json.dump(amp, f, indent=2)
        f.write("\n")
    for f, t in list(zip(FREQS, target))[::8]:
        print(f"  {f:7.0f} Hz  {t:+6.2f} dB")


if __name__ == "__main__":
    main()
