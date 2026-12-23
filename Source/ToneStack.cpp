#include "ToneStack.h"

namespace lvas
{
namespace
{
// Both amps' stacks are the same network with different parts: treble cap into
// the treble pot, slope resistor, and two capacitors into the bass pot and its
// path to ground. Units: megohms and microfarads, so that resistance x
// capacitance comes out in seconds.
struct StackParts
{
    double trebleCap, slopeResistor, trebleReturnCap, bassCap;
    double treblePot;
    double sourceImpedance, load;
    double plateImpedance = 0.0; // a source weak enough for the treble cap to load it too
    double bassShunt = 0.0;      // conductance from the top of the bass pot to ground
};

// Vox: JMI drawing OS/010 ("Optional Brilliance Unit", 1961), the Top Boost
// circuit. Driven by a cathode follower, into the mixing resistors.
constexpr StackParts voxParts { 50.0e-6, 0.1, 0.022, 0.022, 1.0, 0.000614, 0.544 };
constexpr double voxBassPot = 1.0, voxBassResistor = 0.010;

// Fender: the standard Treble/Mid/Bass network (250 pF, 100k, 0.1 uF, 0.047 uF,
// 250k/250k/10k). The Deluxe 85's own schematic wasn't available, so for that
// amp this is an approximation.
constexpr StackParts fenderParts { 250.0e-6, 0.1, 0.1, 0.047, 0.25, 0.001, 1.0 };
constexpr double fenderBassPot = 0.25, fenderMidPot = 0.010;

// Twin Reverb: the same network, from Fender's AB763 drawing for the "Twin
// Reverb-Amp" (Vibrato channel). Driven straight from a 7025's plate (62k in
// parallel with its 100k resistor), into the 1M volume pot.
constexpr StackParts twinParts { 250.0e-6, 0.1, 0.1, 0.047, 0.25, 0.0, 1.0, 0.0383 };
constexpr double twinBassPot = 0.25, twinMiddlePot = 0.010;
constexpr double twinTaper = 0.3; // Treble and Middle: Fender's "30A" pots

// Deluxe Reverb: AB763 too, the Twin's network with a fixed 6.8k where its Middle pot is.
constexpr double deluxeMiddleResistor = 0.0068;

// The Twin's Bright switch: 120 pF across the upper part of the volume pot.
constexpr double brightCap = 120.0e-6, volumePot = 1.0;
constexpr double stackImpedance = 0.070; // the tone stack's own, at the knobs' middle

// Mesa Trem-O-Verb: Mesa's own drawing (RR-1E), Orange channel set to Clean. The
// same network as the Fenders', driven by a cathode follower. Mid is wired the
// Marshall way: a capacitor to its wiper. The drawing doesn't give the pots' tapers,
// so Treble and Mid are taken to be linear and Bass log. The load is the Master (at
// 3), with the 82k that Clean adds across it, and the reverb mixer.
constexpr StackParts mesaParts { 500.0e-6, 0.047, 0.02, 0.02, 0.25, 0.0, 0.1085, 0.001 };
constexpr double mesaBassPot = 1.0, mesaMidPot = 0.025;
constexpr double mesaLoadResistor = 0.032, mesaLoadCap = 0.003; // in series, across the stack's output

// Its Presence: 25k and 0.1 uF in series, across the resistor that the speaker's
// voltage is fed back to. Less feedback up there means more treble.
constexpr double presencePot = 0.025, presenceCap = 0.1, feedbackResistor = 0.0235, feedbackShunt = 0.0047;
constexpr double mesaOpenGain = 27.6; // inverter to speaker without feedback: estimated in Tools/derive_mesa.py

// Hot Rod DeVille: Fender's drawing 0079604000 ("Hot Rod Deluxe/DeVille III"), Normal
// channel. The Twin's network with a bigger slope resistor and Mid wired as on the Mesa,
// and a fixed 220k from the top of the bass pot to ground. Treble and Middle are
// linear pots, Bass a "15A". The load is what hangs on the next tube's grid.
constexpr StackParts hotRodParts { 250.0e-6, 0.13, 0.1, 0.022, 0.25, 0.0, 1.1, 0.0383, 1.0 / 0.22 };
constexpr double hotRodBassPot = 0.25, hotRodMiddlePot = 0.025, hotRodBassTaper = 0.15;

// Its Presence is the Mesa's circuit with 47k and a "30C" pot. The gain is worked out in
// Tools/derive_deville.py from the test voltages on the drawing.
constexpr double hotRodFeedbackResistor = 0.047, hotRodPresenceTaper = 0.3, hotRodOpenGain = 6.31;

// Its Bright switch: 0.068 uF across the 1k5 at a 12AX7's cathode (gain 100, 62k plate
// resistance), whose plate works into 60.0k.
constexpr double hotRodBrightCap = 0.068, hotRodCathode = 0.0015, hotRodBrightLoad = 0.0600;

// TriAxis: Mesa's drawing, Rhythm Green mode. The Twin's network, driven by a 12AX7 with a
// 150k plate resistor, into the 1M Gain control. Light-controlled resistors do the pots' job, and
// the drawing gives neither their values nor their tapers, so the Twin's are used.
constexpr StackParts triaxisParts { 250.0e-6, 0.1, 0.1, 0.047, 0.25, 0.0, 1.0, 0.062 * 0.150 / 0.212 };

// Its Presence is in the preamp: the control and 1 nF in series to ground, from a point with
// this impedance. The control's own value is an estimate (see Tools/derive_triaxis.py).
constexpr double triaxisPresencePot = 0.25, triaxisPresenceCap = 0.001, triaxisPresenceSource = 0.063389;

// Roland Jazz Chorus: the JC-120UT service notes (2000), channel 2. No drawing of the JC-40
// was found. The same network again, driven from a FET's 15k drain resistor, with 1k between
// Bass and Middle. Treble and Middle are linear pots, Bass a "15A".
constexpr StackParts jazzParts { 150.0e-6, 0.1, 0.082, 0.047, 0.25, 0.0, 0.714, 0.015 };
constexpr double jazzBassPot = 0.25, jazzBassResistor = 0.001, jazzMiddlePot = 0.010, jazzBassTaper = 0.15;

// Its Bright switch: 220 pF across the upper part of the volume pot, fed through 68k. The
// volume setting is the one that explains the difference between the Bright and Normal
// recordings (Tools/derive_jc40.py): very low, so the effect is strong.
constexpr double jazzBrightCap = 220.0e-6, jazzBrightSource = 0.068, jazzVolume = 0.065;

// Marshall 1962 "Bluesbreaker": Marshall's drawing of the reissue (issue 4, 1993). The same
// network, driven by a cathode follower, with Middle wired as on the Mesa. Treble and Middle are
// linear pots ("B"), Bass log ("A"). The load is the phase inverter.
constexpr StackParts marshallParts { 220.0e-6, 0.056, 0.022, 0.022, 0.22, 0.0, 1.9, 0.000614 };
constexpr double marshallBassPot = 1.0, marshallMiddlePot = 0.022;

// Its Presence is the whole lower leg of the feedback divider, with 0.1 uF from its wiper to
// ground. The gain is worked out in Tools/derive_bluesbreaker.py.
constexpr double marshallPresencePot = 0.0047, marshallFeedbackResistor = 0.027, marshallOpenGain = 18.0;

// Gallien-Krueger 800RB: active filters in series, from GK's published ranges and frequencies, because
// no legible drawing was found. How they were turned into these is in Tools/derive_gk.py.
constexpr double gkBassHz = 147.0, gkTrebleHz = 2176.0, gkBassDb = 12.0, gkTrebleDb = 16.0; // the middle of each shelf's slope, and where it levels off
constexpr double gkLowMidHz = 250.0, gkHighMidHz = 1000.0, gkMidQ = 0.7, gkMidBoostDb = 6.0, gkMidCutDb = 10.0;
constexpr double gkHiBoostZeroHz = 1723.0, gkHiBoostPoleHz = 5450.0;
constexpr double gkContourHz = 500.0, gkContourDb = -13.0, gkContourQ = 0.405, gkContourGainDb = 3.0;

double radians (double hz) noexcept { return juce::MathConstants<double>::twoPi * hz; }

AnalogSection peak (double hz, double gainDb, double q, double levelDb = 0.0) noexcept
{
    const double a = std::pow (10.0, gainDb / 40.0), w = radians (hz), level = std::pow (10.0, levelDb / 20.0);
    return { level, level * w * a / q, level * w * w, 1.0, w / (a * q), w * w, hz };
}

// Vox Cut: a pot and capacitor in series between the phase inverter's two
// outputs. They carry opposite signals, so each side sees half the pot and
// twice the capacitor to ground.
constexpr double cutPot = 0.250, cutCap = 0.0047;
constexpr double inverterSource = 0.0383; // 12AX7 (62k) in parallel with its 100k plate resistor
constexpr double gridLeak = 0.220;
constexpr double cutSource = inverterSource * gridLeak / (inverterSource + gridLeak);

// A log ("audio") pot: 10% of its resistance at half rotation, unless told
// otherwise. The ends are held a hair (100 ohms in 1M) away from zero, like a
// real track.
double logTaper (double rotation, double middle = 0.1) noexcept
{
    const double k = juce::square ((1.0 - middle) / middle);
    const double x = (std::pow (k, juce::jlimit (0.0, 1.0, rotation)) - 1.0) / (k - 1.0);
    return juce::jlimit (1.0e-4, 1.0 - 1.0e-4, x);
}

// Polynomials in s, low order first. The network has three capacitors, so
// nothing above s^3 survives.
using Poly = std::array<double, 4>;

Poly operator* (const Poly& a, const Poly& b) noexcept
{
    Poly r {};
    for (size_t i = 0; i < 4; ++i)
        for (size_t j = 0; i + j < 4; ++j)
            r[i + j] += a[i] * b[j];
    return r;
}

Poly operator- (const Poly& a, const Poly& b) noexcept
{
    return { a[0] - b[0], a[1] - b[1], a[2] - b[2], a[3] - b[3] };
}

Poly operator+ (const Poly& a, const Poly& b) noexcept
{
    return { a[0] + b[0], a[1] + b[1], a[2] + b[2], a[3] + b[3] };
}

Poly det3 (const Poly& a, const Poly& b, const Poly& c,
           const Poly& d, const Poly& e, const Poly& f,
           const Poly& g, const Poly& h, const Poly& i) noexcept
{
    return a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g);
}

// Roots of d0 + d1 s + d2 s^2 + d3 s^3, which are real and negative for a
// network of resistors and capacitors. Returned as positive values, ascending.
std::array<double, 3> polesOf (const std::array<double, 4>& d) noexcept
{
    // In u = -1/s: u^3 d0 - u^2 d1 + u d2 - d3 = 0 (time constants).
    const double b = -d[1] / d[0], c = d[2] / d[0], e = -d[3] / d[0];
    const double shift = -b / 3.0;
    const double p = c - b * b / 3.0;
    const double q = 2.0 * b * b * b / 27.0 - b * c / 3.0 + e;
    const double m = 2.0 * std::sqrt (std::max (0.0, -p / 3.0));
    const double arg = m > 0.0 ? juce::jlimit (-1.0, 1.0, 3.0 * q / (p * m)) : 1.0;
    const double theta = std::acos (arg) / 3.0;

    // The longest time constant is well conditioned; the other two follow from
    // the remaining quadratic, taking its smaller root from the product.
    const double u0 = shift + m * std::cos (theta);
    const double sum = -b - u0, product = -e / u0;
    const double u1 = 0.5 * (sum + std::sqrt (std::max (0.0, sum * sum - 4.0 * product)));
    const double u2 = product / u1;
    return { 1.0 / u0, 1.0 / u1, 1.0 / u2 };
}

// Roots of a fourth-order polynomial like those above, found one at a time from the
// smallest: Newton's method from 0 only ever approaches it from below.
std::array<double, 4> polesOf (std::array<double, 5> d) noexcept
{
    std::array<double, 4> out {};
    for (size_t found = 0, degree = 4; found < 4; ++found, --degree)
    {
        double u = 0.0;
        for (int i = 0; i < 60; ++i)
        {
            double value = d[degree], slope = 0.0; // at s = -u
            for (size_t k = degree; k-- > 0;)
            {
                slope = value - u * slope;
                value = d[k] - u * value;
            }
            const double change = value / slope;
            u += change;
            if (std::abs (change) <= 1.0e-13 * u)
                break;
        }
        out[found] = u;
        // Divide by (u + s), from the bottom: the smallest root is the most accurate that way.
        for (size_t k = 0; k < degree; ++k)
            d[k] = (d[k] - (k > 0 ? d[k - 1] : 0.0)) / u;
    }
    return out;
}

// t: treble wiper position. gBD: conductance across the bass pot's active part.
// gD: conductance from its far side to ground.
ToneCircuit solveStack (const StackParts& c, double t, double gBD, double gD) noexcept
{
    // Nodes: T treble cap / pot top, W treble wiper (output), B treble pot
    // bottom / bass pot top, M after the slope resistor, D bass wiper.
    const double gTW = 1.0 / (c.treblePot * (1.0 - t)), gWB = 1.0 / (c.treblePot * t);
    const double gIn = 1.0 / (c.slopeResistor + c.sourceImpedance);
    const double gW = gTW + gWB + 1.0 / c.load;

    // T = (s C1 + gTW W) / (s C1 + gTW) is eliminated first, which leaves:
    //   W: (gW (s C1 + gTW) - gTW^2) W - gWB (s C1 + gTW) B = gTW s C1
    const Poly wW { gW * gTW - gTW * gTW, gW * c.trebleCap, 0, 0 };
    const Poly wB { -gWB * gTW, -gWB * c.trebleCap, 0, 0 };
    const Poly wIn { 0, gTW * c.trebleCap, 0, 0 };

    const Poly bB { gWB + gBD + c.bassShunt, c.trebleReturnCap, 0, 0 };
    const Poly bM { 0, -c.trebleReturnCap, 0, 0 };
    const Poly bD { -gBD, 0, 0, 0 };
    const Poly mM { gIn, c.trebleReturnCap + c.bassCap, 0, 0 };
    const Poly mD { 0, -c.bassCap, 0, 0 };
    const Poly dD { gBD + gD, c.bassCap, 0, 0 };
    const Poly zero {}, in { gIn, 0, 0, 0 }, bW { -gWB, 0, 0, 0 };

    // Cramer's rule over (W, B, M, D).
    const Poly lower = det3 (bB, bM, bD, bM, mM, mD, bD, mD, dD);
    const Poly lowerW = det3 (bW, bM, bD, zero, mM, mD, zero, mD, dD);
    const Poly lowerIn = det3 (zero, bM, bD, in, mM, mD, zero, mD, dD);

    Poly den = wW * lower - wB * lowerW;
    const Poly num = wIn * lower - wB * lowerIn;

    if (c.plateImpedance > 0.0)
    {
        // The current drawn from the source lowers its voltage: multiplied through
        // by den, H = num / (den + impedance x current).
        const Poly numM = wW * det3 (bB, zero, bD, bM, in, mD, bD, zero, dD) - wB * det3 (bW, zero, bD, zero, in, mD, zero, zero, dD)
                        + wIn * det3 (bW, bB, bD, zero, bM, mD, zero, bD, dD);
        const Poly intoSlope = in * (den - numM);

        // Through the treble cap: s C1 gTW (1 - W) / (s C1 + gTW), which divides exactly.
        const Poly rest = den - num;
        const double r0 = rest[0], r1 = rest[1] - r0 * c.trebleCap / gTW, r2 = rest[2] - r1 * c.trebleCap / gTW;
        const Poly intoCap { 0, c.trebleCap * r0, c.trebleCap * r1, c.trebleCap * r2 };
        den = den + Poly { c.plateImpedance, 0, 0, 0 } * (intoSlope + intoCap);
    }

    ToneCircuit out {};
    out.n = { num[1], num[2], num[3] }; // num[0] is 0: the capacitors block DC
    out.d = { den[0], den[1], den[2], den[3], 0.0 };
    const auto p = polesOf (den);
    out.poles = { p[0], p[1], p[2], 0.0 };
    return out;
}

// The same with a resistor and capacitor in series across the output as well. The
// denominator is linear in the load's conductance, so two solutions give it for any.
ToneCircuit solveStackWithLoad (StackParts c, double t, double gBD, double gD, double r, double cap) noexcept
{
    auto out = solveStack (c, t, gBD, gD);
    c.load = 1.0 / (1.0 / c.load + 1.0);
    const auto loaded = solveStack (c, t, gBD, gD);
    const auto d = out.d;
    for (size_t i = 0; i < 5; ++i)
        out.d[i] = d[i] + (i > 0 ? r * cap * d[i - 1] + cap * (loaded.d[i - 1] - d[i - 1]) : 0.0);
    out.loadZero = r * cap;
    out.poles = polesOf (out.d);
    return out;
}

// Presence: 'r' and presenceCap in series across feedbackShunt, in an output stage
// whose gain without feedback is openGain.
void setPresence (ToneCircuit& c, double r, double resistor, double openGain) noexcept
{
    const double both = resistor * (r + feedbackShunt) + feedbackShunt * r;
    c.cutZero = presenceCap * both / (resistor + feedbackShunt);
    c.cutPole = presenceCap * (both + openGain * feedbackShunt * r) / (resistor + feedbackShunt + openGain * feedbackShunt);
}

// The Marshall's Presence, 0 to 1: the part of the pot above the wiper, then the part below it with the capacitor across it.
void setMarshallPresence (ToneCircuit& c, double presence) noexcept
{
    const double lower = marshallPresencePot * presence, upper = marshallPresencePot - lower, tau = lower * presenceCap;
    c.cutZero = tau * (upper + marshallFeedbackResistor) / (marshallPresencePot + marshallFeedbackResistor);
    c.cutPole = tau * (upper * (1.0 + marshallOpenGain) + marshallFeedbackResistor) / (marshallPresencePot * (1.0 + marshallOpenGain) + marshallFeedbackResistor);
}

// The GK's knobs, in panel order. Each one's dB follow its rotation.
ToneCircuit solveKrueger (const ToneKnobs& knobs) noexcept
{
    auto turn = [&knobs] (size_t i) { return 2.0 * juce::jlimit (0.0, 1.0, knobs[i]) - 1.0; }; // -1 to 1
    auto mid = [&turn] (size_t i) { return turn (i) * (turn (i) > 0.0 ? gkMidBoostDb : gkMidCutDb); };
    // Square roots of the shelves' gains: each has its zero and pole this far either side of its middle.
    const double t = std::pow (10.0, turn (0) * gkTrebleDb / 40.0), b = std::pow (10.0, turn (3) * gkBassDb / 40.0);

    // Treble (1 + s t / w) / (1 + s / (w t)) times Bass (s + v b) / (s + v / b), as one section.
    const double w = radians (gkTrebleHz), v = radians (gkBassHz);
    const AnalogSection shelves { t / w, 1.0 + v * b * t / w, v * b, 1.0 / (w * t), 1.0 + v / (b * w * t), v / b, 1000.0 };

    ToneCircuit out {};
    out.isActive = true;
    out.active = { shelves, peak (gkHighMidHz, mid (1), gkMidQ), peak (gkLowMidHz, mid (2), gkMidQ) };
    return out;
}
} // namespace

std::array<const char*, numToneKnobs> toneKnobNames (ToneCircuitType type) noexcept
{
    if (type == ToneCircuitType::fenderTmb)
        return { "Treble", "Mid", "Bass", nullptr };
    if (type == ToneCircuitType::fenderDeluxe)
        return { "Treble", "Bass", nullptr, nullptr };
    if (type == ToneCircuitType::fenderTwin || type == ToneCircuitType::jazzChorus)
        return { "Treble", "Middle", "Bass", nullptr };
    if (type == ToneCircuitType::mesaClean)
        return { "Treble", "Mid", "Bass", "Presence" };
    if (type == ToneCircuitType::hotRod || type == ToneCircuitType::triaxis || type == ToneCircuitType::bluesbreaker)
        return { "Treble", "Middle", "Bass", "Presence" };
    if (type == ToneCircuitType::krueger)
        return { "Treble", "Hi-Mid", "Lo-Mid", "Bass" };
    return { "Treble", "Bass", "Cut", nullptr };
}

size_t toneKnobCount (ToneCircuitType type) noexcept
{
    const auto names = toneKnobNames (type);
    return (size_t) std::count_if (names.begin(), names.end(), [] (const char* n) { return n != nullptr; });
}

bool hasBrightSwitch (ToneCircuitType type) noexcept
{
    return type == ToneCircuitType::fenderTwin || type == ToneCircuitType::hotRod || type == ToneCircuitType::jazzChorus || type == ToneCircuitType::krueger;
}

const char* brightSwitchName (ToneCircuitType type) noexcept { return type == ToneCircuitType::krueger ? "Hi Boost" : "Bright"; }

bool hasContourSwitch (ToneCircuitType type) noexcept { return type == ToneCircuitType::krueger; }

AnalogSection contourSection (ToneCircuitType) noexcept { return peak (gkContourHz, gkContourDb, gkContourQ, gkContourGainDb); }

AnalogSection brightSection (ToneCircuitType type) noexcept
{
    if (type == ToneCircuitType::krueger)
        return { 0.0, 1.0 / radians (gkHiBoostZeroHz), 1.0, 0.0, 1.0 / radians (gkHiBoostPoleHz), 1.0, 5000.0 };

    if (type == ToneCircuitType::hotRod)
    {
        const double zero = hotRodCathode * hotRodBrightCap, series = 0.062 + hotRodBrightLoad;
        return { 0.0, zero, 1.0, 0.0, zero * series / (series + 101.0 * hotRodCathode), 1.0, 3000.0 };
    }

    const bool jazz = type == ToneCircuitType::jazzChorus;
    const double lower = volumePot * (jazz ? jazzVolume : logTaper (0.5)), upper = volumePot - lower;
    const double source = jazz ? jazzBrightSource : stackImpedance;
    const double zero = upper * (jazz ? jazzBrightCap : brightCap);
    const double pole = zero * (source + lower) / (source + volumePot);
    return { 0.0, zero, 1.0, 0.0, pole, 1.0, 5000.0 };
}

ToneCircuit solveToneCircuit (ToneCircuitType type, const ToneKnobs& k) noexcept
{
    if (type == ToneCircuitType::krueger)
        return solveKrueger (k);

    if (type == ToneCircuitType::fenderDeluxe)
        return solveStack (twinParts, logTaper (k[0], twinTaper), 1.0 / (twinBassPot * logTaper (k[1])), 1.0 / deluxeMiddleResistor);

    if (type == ToneCircuitType::fenderTwin)
        return solveStack (twinParts, logTaper (k[0], twinTaper), 1.0 / (twinBassPot * logTaper (k[2])),
                           1.0 / (twinMiddlePot * logTaper (k[1], twinTaper)));

    if (type == ToneCircuitType::jazzChorus)
        return solveStack (jazzParts, juce::jlimit (1.0e-4, 1.0 - 1.0e-4, k[0]), 1.0 / (jazzBassPot * logTaper (k[2], jazzBassTaper) + jazzBassResistor),
                           1.0 / (jazzMiddlePot * juce::jlimit (1.0e-3, 1.0, k[1])));

    if (type == ToneCircuitType::mesaClean)
    {
        const double mid = juce::jlimit (1.0e-3, 1.0 - 1.0e-4, k[1]);
        auto c = solveStackWithLoad (mesaParts, juce::jlimit (1.0e-4, 1.0 - 1.0e-4, k[0]), 1.0 / (mesaBassPot * logTaper (k[2]) + mesaMidPot * (1.0 - mid)),
                                     1.0 / (mesaMidPot * mid), mesaLoadResistor, mesaLoadCap);
        setPresence (c, presencePot * (1.0 - juce::jlimit (0.0, 1.0, k[3])), feedbackResistor, mesaOpenGain);
        return c;
    }

    if (type == ToneCircuitType::hotRod)
    {
        const double mid = juce::jlimit (1.0e-3, 1.0 - 1.0e-4, k[1]);
        auto c = solveStack (hotRodParts, juce::jlimit (1.0e-4, 1.0 - 1.0e-4, k[0]),
                             1.0 / (hotRodBassPot * logTaper (k[2], hotRodBassTaper) + hotRodMiddlePot * (1.0 - mid)), 1.0 / (hotRodMiddlePot * mid));
        setPresence (c, presencePot * logTaper (1.0 - k[3], hotRodPresenceTaper), hotRodFeedbackResistor, hotRodOpenGain);
        return c;
    }

    if (type == ToneCircuitType::bluesbreaker)
    {
        const double mid = juce::jlimit (1.0e-3, 1.0 - 1.0e-4, k[1]);
        auto c = solveStack (marshallParts, juce::jlimit (1.0e-4, 1.0 - 1.0e-4, k[0]), 1.0 / (marshallBassPot * logTaper (k[2]) + marshallMiddlePot * (1.0 - mid)),
                             1.0 / (marshallMiddlePot * mid));
        setMarshallPresence (c, juce::jlimit (0.0, 1.0, k[3]));
        return c;
    }

    if (type == ToneCircuitType::triaxis)
    {
        auto c = solveStack (triaxisParts, logTaper (k[0], twinTaper), 1.0 / (twinBassPot * logTaper (k[2])),
                             1.0 / (twinMiddlePot * logTaper (k[1], twinTaper)));
        const double r = triaxisPresencePot * logTaper (k[3], twinTaper);
        c.cutZero = r * triaxisPresenceCap;
        c.cutPole = (r + triaxisPresenceSource) * triaxisPresenceCap;
        return c;
    }

    const double t = logTaper (k[0]);

    if (type == ToneCircuitType::fenderTmb)
    {
        // Bass is a variable resistor in series with Mid, which goes to ground.
        const double mid = juce::jlimit (1.0e-3, 1.0, k[1]); // linear taper
        return solveStack (fenderParts, t, 1.0 / (fenderBassPot * logTaper (k[2])), 1.0 / (fenderMidPot * mid));
    }

    // The Vox grounds the bass pot's far end, with a fixed resistor from its wiper.
    const double b = logTaper (k[1]);
    auto c = solveStack (voxParts, t, 1.0 / (voxBassPot * b), 1.0 / (voxBassPot * (1.0 - b)) + 1.0 / voxBassResistor);
    const double r = cutPot * logTaper (1.0 - k[2]);
    c.cutZero = r * cutCap;
    c.cutPole = (r + 2.0 * cutSource) * cutCap;
    return c;
}

double toneStackMagnitudeDb (const ToneCircuit& c, double hz)
{
    if (c.isActive)
    {
        double db = 0.0;
        for (const auto& section : c.active)
            db += 10.0 * std::log10 (std::norm (analogResponse (section, hz)));
        return db;
    }

    const std::complex<double> s (0.0, juce::MathConstants<double>::twoPi * hz);
    const auto n = s * (c.n[0] + s * (c.n[1] + s * c.n[2])) * (1.0 + s * c.loadZero);
    const auto d = c.d[0] + s * (c.d[1] + s * (c.d[2] + s * (c.d[3] + s * c.d[4])));
    return 10.0 * std::log10 (std::norm (n / d));
}

double toneCircuitMagnitudeDb (const ToneCircuit& c, double hz)
{
    const std::complex<double> s (0.0, juce::MathConstants<double>::twoPi * hz);
    return toneStackMagnitudeDb (c, hz) + 10.0 * std::log10 (std::norm ((1.0 + s * c.cutZero) / (1.0 + s * c.cutPole)));
}

std::array<AnalogSection, maxToneSections> toneSections (const ToneCircuit& c, const ToneCircuit& ref) noexcept
{
    if (c.isActive)
        return c.active;

    if (c.hasFourthPole())
    {
        const double p1 = c.poles[0], p2 = c.poles[1], p3 = c.poles[2], p4 = c.poles[3], top = c.d[4];
        return { {
            { c.n[2] / top, c.n[1] / top, c.n[0] / top, 1.0, p3 + p4, p3 * p4, 1000.0 },
            { 0.0, 1.0, ref.poles[0], 0.0, 1.0, p1, 1000.0 },
            // The other pole with the load's zero, and Presence.
            { c.loadZero * c.cutZero, c.loadZero + c.cutZero, 1.0, c.cutPole, 1.0 + p2 * c.cutPole, p2, 1000.0 },
        } };
    }

    const double p1 = c.poles[0], p2 = c.poles[1], p3 = c.poles[2];
    constexpr double centre = 1000.0; // only used by the matcher's fallback
    return { {
        // Zeros of the tone stack over its two upper poles.
        { c.n[2] / c.d[3], c.n[1] / c.d[3], c.n[0] / c.d[3], 1.0, p2 + p3, p2 * p3, centre },
        // (s + reference p1) / (s + p1), and Cut.
        { c.cutZero, 1.0 + ref.poles[0] * c.cutZero, ref.poles[0], c.cutPole, 1.0 + p1 * c.cutPole, p1, centre },
        { 0.0, 0.0, 1.0, 0.0, 0.0, 1.0, centre }, // not used
    } };
}

// ---- SmoothBiquad ----------------------------------------------------------------

SmoothBiquad::Coeffs SmoothBiquad::convert (const Biquad& b) noexcept
{
    // Rewrite in (z - 1) / (z + 1), then read off the state-variable form.
    const double d0 = 1.0 + b.a1 + b.a2, d1 = 2.0 * (1.0 - b.a2), d2 = 1.0 - b.a1 + b.a2;
    const double n0 = b.b0 + b.b1 + b.b2, n1 = 2.0 * (b.b0 - b.b2), n2 = b.b0 - b.b1 + b.b2;
    Coeffs r;
    r.g = std::sqrt (d0 / d2);
    r.k = d1 / (d2 * r.g);
    r.m0 = n2 / d2;
    r.m1 = n1 / (d2 * r.g) - r.m0 * r.k;
    r.m2 = n0 / d0 - r.m0;
    return r;
}

void SmoothBiquad::update() noexcept
{
    a1 = 1.0 / (1.0 + c.g * (c.g + c.k));
    a2 = c.g * a1;
    a3 = c.g * a2;
}

void SmoothBiquad::set (const Biquad& b) noexcept
{
    c = target = convert (b);
    s1 = s2 = 0.0;
    rampRemaining = 0;
    update();
}

void SmoothBiquad::rampTo (const Biquad& b, int numSamples) noexcept
{
    target = convert (b);
    rampRemaining = juce::jmax (1, numSamples);
    const double n = rampRemaining;
    step = { (target.g - c.g) / n, (target.k - c.k) / n, (target.m0 - c.m0) / n, (target.m1 - c.m1) / n, (target.m2 - c.m2) / n };
}

void SmoothBiquad::stepRamp() noexcept
{
    if (--rampRemaining == 0)
        c = target;
    else
    {
        c.g += step.g; c.k += step.k; c.m0 += step.m0; c.m1 += step.m1; c.m2 += step.m2;
    }
    update();
}

// ---- SwitchStage -----------------------------------------------------------------

void SwitchStage::prepare (double fs, int numChannels, const AnalogSection& section, bool on)
{
    filter = matchSection (section, fs);
    state.assign ((size_t) numChannels, {});
    mix.reset (fs, 0.03);
    jumpTo (on);
}

void SwitchStage::jumpTo (bool on) noexcept
{
    for (auto& s : state)
        s = {};
    mix.setCurrentAndTargetValue (on ? 1.0 : 0.0);
}

void SwitchStage::process (float* const* channels, int numChannels, int numSamples, bool on) noexcept
{
    const bool idle = ! mix.isSmoothing() && juce::exactlyEqual (mix.getCurrentValue(), 0.0);
    if (idle && ! on)
        return;
    if (idle)
        jumpTo (false); // start clean
    mix.setTargetValue (on ? 1.0 : 0.0);

    numChannels = juce::jmin (numChannels, (int) state.size());
    for (int i = 0; i < numSamples; ++i)
    {
        const double t = mix.getNextValue(), amount = t * t * (3.0 - 2.0 * t); // no corners to hear as ticks
        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto& s = state[(size_t) ch];
            const double x = channels[ch][i];
            const double y = filter.b0 * x + s[0];
            s[0] = filter.b1 * x - filter.a1 * y + s[1];
            s[1] = filter.b2 * x - filter.a2 * y;
            channels[ch][i] = (float) (x + amount * (y - x));
        }
    }
}

// ---- ToneStage -------------------------------------------------------------------

void ToneStage::prepare (double fs, int numChannels, ToneCircuitType circuit, const ToneKnobs& ref, const ToneKnobs& initial)
{
    type = circuit;
    matcher.prepare (fs, 64);
    reference = solveToneCircuit (type, ref);
    numSections = reference.numSections();
    easing = 1.0 - std::exp (-updateInterval / (0.012 * fs));
    design (ref);
    for (size_t i = 0; i < numSections; ++i)
    {
        // The matched designs are minimum phase, so this inverse is stable.
        const auto& b = sections[i];
        inverse[i] = { 1.0 / b.b0, b.a1 / b.b0, b.a2 / b.b0, b.b1 / b.b0, b.b2 / b.b0 };
    }

    chains.assign ((size_t) numChannels, {});
    jumpTo (initial);
}

void ToneStage::jumpTo (const ToneKnobs& k) noexcept
{
    for (size_t i = 0; i < numToneKnobs; ++i)
        knobs[i].jump (k[i]);

    design (k);
    for (auto& c : chains)
        for (size_t i = 0; i < numSections; ++i)
        {
            c.moving[i].set (sections[i]);
            c.fixed[i].set (inverse[i]);
        }
}

void ToneStage::setTarget (const ToneKnobs& k) noexcept
{
    for (size_t i = 0; i < numToneKnobs; ++i)
        knobs[i].target = k[i];
}

void ToneStage::design (const ToneKnobs& k) noexcept
{
    const auto analog = toneSections (solveToneCircuit (type, k), reference);
    for (size_t i = 0; i < numSections; ++i)
        sections[i] = matcher.match (analog[i]);
}

void ToneStage::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    numChannels = juce::jmin (numChannels, (int) chains.size());

    for (int start = 0; start < numSamples; start += updateInterval)
    {
        const int n = juce::jmin (updateInterval, numSamples - start);

        if (knobs[0].isMoving() || knobs[1].isMoving() || knobs[2].isMoving() || knobs[3].isMoving())
        {
            design ({ knobs[0].advance (easing), knobs[1].advance (easing), knobs[2].advance (easing), knobs[3].advance (easing) });
            for (auto& chain : chains)
                for (size_t i = 0; i < numSections; ++i)
                    chain.moving[i].rampTo (sections[i], n);
        }

        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto* data = channels[ch] + start;
            auto& chain = chains[(size_t) ch];
            for (int i = 0; i < n; ++i)
            {
                double x = data[i];
                for (size_t s = 0; s < numSections; ++s) x = chain.fixed[s].processSample (x);
                for (size_t s = 0; s < numSections; ++s) x = chain.moving[s].processSample (x);
                data[i] = (float) x;
            }
        }
    }
}
} // namespace lvas
