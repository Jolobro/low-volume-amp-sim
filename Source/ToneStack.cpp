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

// ---- Noel Gallagher's amps. Tools/derive_gallagher.py lists the drawings and works out the gains. ----

// Hiwatt Custom 50: Hiwatt's own drawing (1979). Two triodes drive a network of its own, solved in solveHiwatt.
// Treble and Middle are linear pots, Bass log. Presence turns down two things at once: how much
// treble V3 loses to ground, and how much the feedback takes away.
constexpr double hiwattSource = 0.0449275362, hiwattLoad = 0.242;
constexpr double hiwattPresencePot = 0.1, hiwattPresenceEnd = 0.0001, hiwattCutCap = 0.001, hiwattCutSource = 0.1 * 0.2135 / 0.3135;
constexpr double hiwattFeedbackResistor = 0.010, hiwattFeedbackShunt = 0.0022, hiwattOpenGain = 25.0;

// Marshall 1959 (59X-60-02 issue 7): the Bluesbreaker's network with other parts, and 220 pF from its output to
// ground. Its Presence is the Bluesbreaker's too, with a 47k feedback resistor.
constexpr StackParts superLeadParts { 470.0e-6, 0.033, 0.022, 0.022, 0.22, 0.0, 1.9, 0.000614 };
constexpr double superLeadLoadCap = 220.0e-6, superLeadFeedbackResistor = 0.047, superLeadOpenGain = 27.0;

// Marshall JCM900 (JMP52-02 issue 10): the 1959's network again. Its Presence is in the preamp: 470 ohms,
// a 10k pot and 0.22 uF across the 2k2 at a cathode.
constexpr StackParts jcm900Parts { 470.0e-6, 0.033, 0.022, 0.022, 0.22, 0.0, 0.94, 0.0001 };
constexpr double jcm900Cathode = 0.0022, jcm900PresencePot = 0.010, jcm900PresenceResistor = 0.00047, jcm900PresenceCap = 0.22, jcm900Plate = 0.075;

// Marshall JCM800 2203 ("2203 STD", 1988): the 1959's network once more, into the 1M Master. Its Presence is the Mesa's circuit
// with a 22k pot and a 100k feedback resistor. The gain is worked out in Tools/derive_jcm800.py from Marshall's data sheet.
constexpr StackParts jcm800Parts { 470.0e-6, 0.033, 0.022, 0.022, 0.22, 0.0, 1.0, 0.000614 };
constexpr double jcm800PresencePot = 0.022, jcm800FeedbackResistor = 0.1, jcm800OpenGain = 28.0;

// Vox AC50 (OS/072): the AC30's Top Boost network. Treble is a linear pot here, and there is no Cut.
constexpr StackParts ac50Parts { 47.0e-6, 0.1, 0.022, 0.022, 1.0, 0.000614, 0.47 + 0.67 / 1.67 };

// Vox AC100 (OS/036, AC 100/2): the AC30's network again, with log pots, into the inverter's 1M grid leak.
constexpr StackParts ac100Parts { 50.0e-6, 0.1, 0.022, 0.022, 1.0, 0.000614, 1.0 };

// Fender Blues Junior (0057275000 rev. D): the Hot Rod's kind of network, straight from a plate. Bass is a "10A" pot.
constexpr StackParts juniorParts { 250.0e-6, 0.1, 0.022, 0.022, 0.25, 0.0, 22.0, 0.1 * 0.2135 / 0.3135 };
constexpr double juniorBassPot = 0.25, juniorMiddlePot = 0.025;

// Orange OR120: the "Graphic MkII" drawing with the parts list. Baxandall's passive network with log pots, solved in
// solveOrange, then the FAC, a switched coupling capacitor, and HF Drive, at the cathode where the feedback arrives.
constexpr double orangeSource = 0.062 * 0.22 / 0.282;
constexpr std::array<double, 5> facCaps { 0.0047, 0.0047, 0.0022, 0.001, 0.00033 }; // each position adds one in series
constexpr double facCoupling = 0.068, facResistance = orangeSource + 0.1 + 0.22 * 0.1 / 0.32;
constexpr double drivePot = 0.001, driveCap = 0.47, driveCathode = 0.0015 * 0.015 / 0.0165, drivePlate = 0.39, drivePlateCap = 0.001;
constexpr double drivePower = 1.68, driveFeedback = 0.015;

// ---- Dean DeLeo's amps. See Tools/derive_deleo.py. ----

// Demeter TGP-3: its values aren't published. This is the tweed Bassman's network, which its clean channel is said to come
// from, with the slope resistor and the middle of the range of treble capacitors that someone who traced a TGA-3 gives.
// The VHT Classic's drawing wasn't found either, so its Presence is the Marshall 1959's.
constexpr StackParts demeterParts { 250.0e-6, 0.033, 0.020, 0.020, 0.25, 0.0, 1.0, 0.000614 };
constexpr double demeterBassPot = 1.0, demeterMiddlePot = 0.025;

// Gretsch 6150: Valco's drawing. A 12AX7 with a 100k plate resistor and 0.01 uF into the 500k Volume, with 0.001 uF from
// its top to its wiper: the lower it's set, the brighter.
constexpr double valcoSource = 0.062 * 0.1 / 0.162, valcoCoupling = 0.01, valcoPot = 0.5, valcoBrightCap = 0.001;

constexpr double dcZeroHz = 20.0;

// Gallien-Krueger 800RB: active filters in series, from GK's published ranges and frequencies, because
// no legible drawing was found. How they were turned into these is in Tools/derive_gk.py.
constexpr double gkBassHz = 147.0, gkTrebleHz = 2176.0, gkBassDb = 12.0, gkTrebleDb = 16.0; // the middle of each shelf's slope, and where it levels off
constexpr double gkLowMidHz = 250.0, gkHighMidHz = 1000.0, gkMidQ = 0.7, gkMidBoostDb = 6.0, gkMidCutDb = 10.0;
constexpr double gkHiBoostZeroHz = 1723.0, gkHiBoostPoleHz = 5450.0;
constexpr double gkContourHz = 500.0, gkContourDb = -13.0, gkContourQ = 0.405, gkContourGainDb = 3.0;

// The made-up amps: three bells each, in panel order, that are in their voices. The Skywave Receiver's are the Skywave pedal's
// web page's (Tools/derive_skywave.py), and the others were chosen (Tools/derive_originals.py).
struct KnobBell { double hz, q, noonDb; };
using KnobBells = std::array<KnobBell, 3>;
constexpr KnobBells skywaveBells { { { 2300.0, 0.8, 4.5 }, { 430.0, 0.8, -3.0 }, { 125.0, 0.9, 2.5 } } };
constexpr KnobBells hadalBells { { { 2600.0, 0.7, 2.0 }, { 520.0, 0.7, -4.0 }, { 110.0, 0.8, 4.0 } } };
constexpr KnobBells calderaBells { { { 3000.0, 0.9, 4.0 }, { 750.0, 0.7, 3.5 }, { 105.0, 1.0, 3.5 } } };
constexpr KnobBells vacancyBells { { { 3600.0, 0.8, 4.5 }, { 600.0, 0.7, -5.0 }, { 140.0, 0.8, 2.5 } } };
constexpr KnobBells substationBells { { { 3400.0, 0.8, 4.5 }, { 620.0, 0.7, -5.5 }, { 95.0, 1.0, 4.0 } } };
constexpr KnobBells rollerrinkBells { { { 4200.0, 0.7, 4.0 }, { 850.0, 0.8, -2.5 }, { 125.0, 0.9, 2.0 } } };
constexpr KnobBells henhouseBells { { { 2900.0, 0.8, 5.0 }, { 520.0, 0.7, -3.0 }, { 120.0, 0.9, 1.0 } } };
constexpr KnobBells seanceBells { { { 2700.0, 0.8, 1.5 }, { 700.0, 0.7, 2.5 }, { 130.0, 0.9, 3.0 } } };
constexpr KnobBells satelliteBells { { { 2600.0, 0.8, 3.5 }, { 900.0, 0.7, 2.0 }, { 110.0, 0.9, 1.0 } } };
constexpr KnobBells insertcoinBells { { { 3200.0, 0.8, 2.5 }, { 800.0, 0.7, 3.0 }, { 110.0, 0.9, 2.5 } } };
constexpr double bellKnobDb = 9.0; // what a knob adds to its bell from noon to 10

const KnobBells* knobBellsOf (ToneCircuitType type) noexcept
{
    return type == ToneCircuitType::skywave ? &skywaveBells
         : type == ToneCircuitType::hadal   ? &hadalBells
         : type == ToneCircuitType::caldera ? &calderaBells
         : type == ToneCircuitType::vacancy ? &vacancyBells
         : type == ToneCircuitType::substation ? &substationBells
         : type == ToneCircuitType::rollerrink ? &rollerrinkBells
         : type == ToneCircuitType::henhouse ? &henhouseBells
         : type == ToneCircuitType::seance ? &seanceBells
         : type == ToneCircuitType::satellite ? &satelliteBells
         : type == ToneCircuitType::insertcoin ? &insertcoinBells
         : nullptr;
}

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
void setPresence (ToneCircuit& c, double r, double resistor, double openGain, double shunt = feedbackShunt) noexcept
{
    const double both = resistor * (r + shunt) + shunt * r;
    c.cutZero = presenceCap * both / (resistor + shunt);
    c.cutPole = presenceCap * (both + openGain * shunt * r) / (resistor + shunt + openGain * shunt);
}

// The Marshall's Presence, 0 to 1: the part of the pot above the wiper, then the part below it with the capacitor across it.
void setMarshallPresence (ToneCircuit& c, double presence, double resistor = marshallFeedbackResistor, double openGain = marshallOpenGain) noexcept
{
    const double lower = marshallPresencePot * presence, upper = marshallPresencePot - lower, tau = lower * presenceCap;
    c.cutZero = tau * (upper + resistor) / (marshallPresencePot + resistor);
    c.cutPole = tau * (upper * (1.0 + openGain) + resistor) / (marshallPresencePot * (1.0 + openGain) + resistor);
}

// Any network of resistors and capacitors, by its nodes. Node 0 is ground, and the input is a voltage at node 1.
class Network
{
public:
    explicit Network (int numNodes) noexcept : size (numNodes - 2) { jassert (size <= maxSize); }

    void resistor (int a, int b, double megohms) noexcept { add (a, b, 1.0 / megohms, 0.0); }
    void capacitor (int a, int b, double microfarads) noexcept { add (a, b, 0.0, microfarads); }

    // The voltage at a node, from the determinants of the nodal equations.
    void solve (int node, size_t order, ToneCircuit& out) const noexcept
    {
        auto swapped = y;
        for (int row = 0; row < size; ++row)
            swapped[(size_t) row][(size_t) (node - 2)] = input[(size_t) row];
        out.networkOrder = order;
        out.networkN = determinant (swapped);
        out.networkD = determinant (y);
        for (size_t i = order + 1; i < out.networkN.size(); ++i)
            out.networkN[i] = out.networkD[i] = 0.0; // only rounding: there are 'order' capacitors
        const double scale = 1.0 / out.networkD[0];
        for (size_t i = 0; i <= order; ++i)
        {
            out.networkN[i] *= scale;
            out.networkD[i] *= scale;
        }
    }

private:
    static constexpr int maxSize = 8;
    struct Admittance { double g = 0, c = 0; }; // g + s c
    using Matrix = std::array<std::array<Admittance, maxSize>, maxSize>;

    void add (int a, int b, double g, double c) noexcept
    {
        for (auto [from, to] : { std::pair { a, b }, std::pair { b, a } })
        {
            if (from < 2)
                continue;
            auto& row = y[(size_t) (from - 2)];
            row[(size_t) (from - 2)].g += g;
            row[(size_t) (from - 2)].c += c;
            auto& other = to >= 2 ? row[(size_t) (to - 2)] : input[(size_t) (from - 2)];
            const double sign = to >= 2 ? -1.0 : to == 1 ? 1.0 : 0.0;
            other.g += sign * g;
            other.c += sign * c;
        }
    }

    // Row by row over every set of columns used so far. Most entries are zero, so few are visited.
    NetworkPoly determinant (const Matrix& m) const noexcept
    {
        std::array<NetworkPoly, 1 << maxSize> minors {};
        minors[0][0] = 1.0;
        const size_t all = ((size_t) 1 << size) - 1;
        for (size_t used = 0; used < all; ++used)
        {
            const auto& minor = minors[used];
            if (std::all_of (minor.begin(), minor.end(), [] (double v) { return juce::exactlyEqual (v, 0.0); }))
                continue;
            int row = 0;
            for (size_t u = used; u != 0; u &= u - 1)
                ++row;
            int after = row; // used columns to the right of this one, which gives the sign
            for (int col = 0; col < size; ++col)
            {
                if ((used >> col & 1) != 0)
                {
                    --after;
                    continue;
                }
                const auto& e = m[(size_t) row][(size_t) col];
                if (juce::exactlyEqual (e.g, 0.0) && juce::exactlyEqual (e.c, 0.0))
                    continue;
                const double sign = after % 2 == 0 ? 1.0 : -1.0;
                auto& next = minors[used | (size_t) 1 << col];
                for (size_t k = 0; k < next.size(); ++k)
                    next[k] += sign * (e.g * minor[k] + (k > 0 ? e.c * minor[k - 1] : 0.0));
            }
        }
        return minors[all];
    }

    int size;
    Matrix y {};
    std::array<Admittance, maxSize> input {};
};

// Moves a zero at DC up to dcZeroHz (see the header).
void moveDcZero (ToneCircuit& c) noexcept
{
    const double w = radians (dcZeroHz);
    for (size_t i = 0; i < c.networkOrder; ++i)
        c.networkN[i] = c.networkN[i + 1];
    c.networkN[c.networkOrder] = 0.0;
    for (size_t i = c.networkOrder; i > 0; --i)
        c.networkN[i] = c.networkN[i - 1] + w * c.networkN[i];
    c.networkN[0] *= w;
}

ToneCircuit solveHiwatt (const ToneKnobs& k) noexcept
{
    const double t = juce::jlimit (1.0e-4, 1.0 - 1.0e-4, k[0]), m = juce::jlimit (1.0e-4, 1.0 - 1.0e-4, k[1]), p = juce::jlimit (0.0, 1.0, k[3]);
    enum { ground, in, a, x, j, y, z, top, wiper, mid, count };
    Network n (count);
    n.resistor (in, a, hiwattSource);
    n.resistor (a, x, 0.1);
    n.capacitor (x, ground, 0.047);
    n.capacitor (x, j, 0.047);
    n.capacitor (a, y, 0.001);
    n.resistor (y, z, 0.22);
    n.capacitor (y, top, 220.0e-6);
    n.resistor (top, wiper, 0.22 * (1.0 - t));
    n.resistor (wiper, z, 0.22 * t);
    n.resistor (z, mid, 0.022);
    n.resistor (mid, j, 0.1 * m);
    n.capacitor (mid, j, 0.001);
    n.resistor (j, ground, 0.47 * logTaper (k[2]));
    n.resistor (wiper, ground, hiwattLoad);

    ToneCircuit out {};
    n.solve (wiper, 5, out);
    moveDcZero (out);

    ToneCircuit presence {};
    setPresence (presence, hiwattPresencePot * (1.0 - p) + hiwattPresenceEnd, hiwattFeedbackResistor, hiwattOpenGain, hiwattFeedbackShunt);
    const double cutZero = (hiwattPresencePot * p + hiwattPresenceEnd) * hiwattCutCap, cutPole = cutZero + hiwattCutSource * hiwattCutCap;
    out.isActive = true;
    out.numActive = 1;
    out.active[0] = { cutZero * presence.cutZero, cutZero + presence.cutZero, 1.0, cutPole * presence.cutPole, cutPole + presence.cutPole, 1.0, 2000.0 };
    return out;
}

ToneCircuit solveValvestate (const ToneKnobs& k) noexcept
{
    const double t = juce::jlimit (1.0e-4, 1.0 - 1.0e-4, k[0]), m = juce::jlimit (1.0e-3, 1.0 - 1.0e-4, k[1]);
    enum { ground, in, a, top, wiper, b, slope, d, count };
    Network n (count);
    n.resistor (in, a, 0.00022);
    n.capacitor (a, top, 0.0047);
    n.resistor (top, wiper, 0.022 * (1.0 - t));
    n.resistor (wiper, b, 0.022 * t);
    n.resistor (a, slope, 0.0033);
    n.capacitor (slope, ground, 0.022);
    n.capacitor (slope, b, 0.22);
    n.capacitor (slope, d, 0.22);
    n.resistor (b, d, 0.1 * logTaper (k[2]) + 0.0047 * (1.0 - m));
    n.resistor (d, ground, 0.0047 * m);
    n.resistor (wiper, ground, 0.047);

    ToneCircuit out {};
    n.solve (wiper, 4, out);
    moveDcZero (out);
    out.isActive = true;
    out.numActive = 0;
    return out;
}

// The Bluesbreaker's kind of stack, as in solveStack, but its output capacitor needs the general solver.
ToneCircuit solveSuperLead (double t, double gBD, double gD, double presence) noexcept
{
    const auto& c = superLeadParts;
    enum { ground, in, a, top, wiper, b, slope, d, count };
    Network n (count);
    n.resistor (in, a, c.plateImpedance);
    n.capacitor (a, top, c.trebleCap);
    n.resistor (top, wiper, c.treblePot * (1.0 - t));
    n.resistor (wiper, b, c.treblePot * t);
    n.resistor (a, slope, c.slopeResistor);
    n.capacitor (slope, b, c.trebleReturnCap);
    n.capacitor (slope, d, c.bassCap);
    n.resistor (b, d, 1.0 / gBD);
    n.resistor (d, ground, 1.0 / gD);
    n.resistor (wiper, ground, c.load);
    n.capacitor (wiper, ground, superLeadLoadCap);

    ToneCircuit out {};
    n.solve (wiper, 4, out);
    moveDcZero (out);
    ToneCircuit p {};
    setMarshallPresence (p, std::max (1.0e-4, presence), superLeadFeedbackResistor, superLeadOpenGain); // at 0 it's no filter at all
    out.isActive = true;
    out.numActive = 1;
    out.active[0] = { 0.0, p.cutZero, 1.0, 0.0, p.cutPole, 1.0, 1000.0 };
    return out;
}

double facMicrofarads (double fac) noexcept
{
    std::array<double, 6> steps {};
    double sum = 1.0 / facCoupling;
    steps[0] = facCoupling;
    for (size_t i = 0; i < facCaps.size(); ++i)
        steps[i + 1] = 1.0 / (sum += 1.0 / facCaps[i]);
    const double x = juce::jlimit (0.0, 1.0, fac) * 5.0;
    const auto i = std::min ((size_t) x, (size_t) 4);
    return steps[i] * std::pow (steps[i + 1] / steps[i], x - (double) i);
}

ToneCircuit solveOrange (const ToneKnobs& k) noexcept
{
    const double t = logTaper (k[0]), b = logTaper (k[1]), d = juce::jlimit (0.0, 1.0, k[2]);
    enum { ground, in, plate, bassTop, bassWiper, bassEnd, trebleTop, wiper, trebleEnd, count };
    Network n (count);
    n.resistor (in, plate, orangeSource);
    n.resistor (plate, bassTop, 0.1);
    n.resistor (bassTop, bassWiper, 1.0 - b);
    n.capacitor (bassTop, bassWiper, 0.0022);
    n.resistor (bassWiper, bassEnd, b);
    n.capacitor (bassWiper, bassEnd, 0.010);
    n.resistor (bassEnd, ground, 0.022);
    n.resistor (bassWiper, wiper, 0.1);
    n.capacitor (plate, trebleTop, 330.0e-6);
    n.resistor (trebleTop, wiper, 1.0 - t);
    n.resistor (wiper, trebleEnd, t);
    n.capacitor (trebleEnd, ground, 0.0022);
    n.resistor (wiper, ground, 1.0); // Volume

    ToneCircuit out {};
    n.solve (wiper, 4, out);
    out.isActive = true;
    out.numActive = 2;

    // HF Drive. The cathode's impedance is r (1 + a s) / (1 + b s).
    const double upper = drivePot * (1.0 - d), lower = drivePot * d;
    const double r = driveCathode * drivePot / (driveCathode + drivePot);
    const double az = upper * lower * driveCap / drivePot, bz = lower * driveCap * (driveCathode + upper) / (driveCathode + drivePot);
    constexpr double tube = 0.062, tau = drivePlate * drivePlateCap, loop = 100.0 * drivePower / driveFeedback;
    const double still = tube + 101.0 * r, moving = tube * bz + 101.0 * r * az;
    const double scale = 1.0 / (still + drivePlate * (1.0 + loop * r));
    out.active[0] = { 0.0, drivePlate * scale * bz, drivePlate * scale,
                      moving * tau * scale, (moving + still * tau + drivePlate * (bz + loop * r * az)) * scale, 1.0, 2000.0 };

    // The FAC, with its zero at DC moved like the networks'.
    const double fac = facMicrofarads (k[3]) * facResistance;
    out.active[1] = { 0.0, fac, fac * radians (dcZeroHz), 0.0, fac, 1.0, 500.0 };
    return out;
}

ToneCircuit solveValco (double volume) noexcept
{
    const double lower = logTaper (volume);
    enum { ground, in, plate, top, wiper, count };
    Network n (count);
    n.resistor (in, plate, valcoSource);
    n.capacitor (plate, top, valcoCoupling);
    n.resistor (top, wiper, valcoPot * (1.0 - lower));
    n.capacitor (top, wiper, valcoBrightCap);
    n.resistor (wiper, ground, valcoPot * lower);

    ToneCircuit out {};
    n.solve (wiper, 2, out);
    moveDcZero (out);
    out.isActive = true;
    out.numActive = 0;
    return out;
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

ToneCircuit solveKnobBells (const KnobBells& bells, const ToneKnobs& knobs) noexcept
{
    ToneCircuit out {};
    out.isActive = true;
    for (size_t i = 0; i < bells.size(); ++i)
    {
        const auto& bell = bells[i];
        out.active[i] = peak (bell.hz, bell.noonDb + bellKnobDb * (2.0 * juce::jlimit (0.0, 1.0, knobs[i]) - 1.0), bell.q);
    }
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
    if (type == ToneCircuitType::valvestate || type == ToneCircuitType::bluesJunior)
        return { "Treble", "Middle", "Bass", nullptr };
    if (type == ToneCircuitType::ac50 || type == ToneCircuitType::ac100)
        return { "Treble", "Bass", nullptr, nullptr };
    if (type == ToneCircuitType::orange)
        return { "Treble", "Bass", "HF Drive", "FAC" };
    if (type == ToneCircuitType::hotRod || type == ToneCircuitType::triaxis || type == ToneCircuitType::bluesbreaker
        || type == ToneCircuitType::hiwatt || type == ToneCircuitType::superLead || type == ToneCircuitType::jcm900
        || type == ToneCircuitType::demeter || type == ToneCircuitType::jcm800)
        return { "Treble", "Middle", "Bass", "Presence" };
    if (type == ToneCircuitType::valco)
        return { "Volume", nullptr, nullptr, nullptr };
    if (type == ToneCircuitType::krueger)
        return { "Treble", "Hi-Mid", "Lo-Mid", "Bass" };
    if (type == ToneCircuitType::skywave)
        return { "Bite", "Mud", "Warmth", nullptr };
    if (type == ToneCircuitType::hadal)
        return { "Glint", "Pressure", "Abyss", nullptr };
    if (type == ToneCircuitType::caldera)
        return { "Flare", "Core", "Magma", nullptr };
    if (type == ToneCircuitType::vacancy)
        return { "Neon", "Dust", "Highway", nullptr };
    if (type == ToneCircuitType::substation)
        return { "Arc", "Load", "Ground", nullptr };
    if (type == ToneCircuitType::rollerrink)
        return { "Glitter", "Groove", "Bump", nullptr };
    if (type == ToneCircuitType::henhouse)
        return { "Cluck", "Yolk", "Straw", nullptr };
    if (type == ToneCircuitType::seance)
        return { "Candle", "Medium", "Grave", nullptr };
    if (type == ToneCircuitType::satellite)
        return { "Beacon", "Drift", "Gravity", nullptr };
    if (type == ToneCircuitType::insertcoin)
        return { "Pixel", "Combo", "Boss", nullptr };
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

    if (const auto* bells = knobBellsOf (type))
        return solveKnobBells (*bells, k);

    if (type == ToneCircuitType::hiwatt)
        return solveHiwatt (k);

    if (type == ToneCircuitType::valvestate)
        return solveValvestate (k);

    if (type == ToneCircuitType::orange)
        return solveOrange (k);

    if (type == ToneCircuitType::valco)
        return solveValco (k[0]);

    if (type == ToneCircuitType::demeter)
    {
        const double mid = juce::jlimit (1.0e-3, 1.0 - 1.0e-4, k[1]);
        auto c = solveStack (demeterParts, juce::jlimit (1.0e-4, 1.0 - 1.0e-4, k[0]), 1.0 / (demeterBassPot * logTaper (k[2]) + demeterMiddlePot * (1.0 - mid)),
                             1.0 / (demeterMiddlePot * mid));
        setMarshallPresence (c, juce::jlimit (0.0, 1.0, k[3]), superLeadFeedbackResistor, superLeadOpenGain);
        return c;
    }

    if (type == ToneCircuitType::ac50 || type == ToneCircuitType::ac100)
    {
        const bool big = type == ToneCircuitType::ac100;
        const double bass = logTaper (k[1]);
        return solveStack (big ? ac100Parts : ac50Parts, big ? logTaper (k[0]) : juce::jlimit (1.0e-4, 1.0 - 1.0e-4, k[0]), 1.0 / (voxBassPot * bass), 1.0 / (voxBassPot * (1.0 - bass)) + 1.0 / voxBassResistor);
    }

    if (type == ToneCircuitType::superLead || type == ToneCircuitType::jcm900 || type == ToneCircuitType::jcm800 || type == ToneCircuitType::bluesJunior)
    {
        const bool junior = type == ToneCircuitType::bluesJunior;
        const double treble = juce::jlimit (1.0e-4, 1.0 - 1.0e-4, k[0]), mid = juce::jlimit (1.0e-3, 1.0 - 1.0e-4, k[1]), presence = juce::jlimit (0.0, 1.0, k[3]);
        const double midPot = junior ? juniorMiddlePot : marshallMiddlePot, bassPot = junior ? juniorBassPot : marshallBassPot;
        const double gBD = 1.0 / (bassPot * logTaper (k[2]) + midPot * (1.0 - mid)), gD = 1.0 / (midPot * mid);
        if (junior)
            return solveStack (juniorParts, treble, gBD, gD);

        if (type == ToneCircuitType::superLead)
            return solveSuperLead (treble, gBD, gD, presence);

        if (type == ToneCircuitType::jcm800)
        {
            auto c = solveStack (jcm800Parts, treble, gBD, gD);
            setPresence (c, jcm800PresencePot * (1.0 - presence), jcm800FeedbackResistor, jcm800OpenGain);
            return c;
        }

        auto c = solveStack (jcm900Parts, treble, gBD, gD);
        const double r = jcm900PresenceResistor + jcm900PresencePot * (1.0 - presence), tube = 0.062 + jcm900Plate;
        c.cutZero = (jcm900Cathode + r) * jcm900PresenceCap;
        c.cutPole = jcm900PresenceCap * (tube * (jcm900Cathode + r) + 101.0 * jcm900Cathode * r) / (tube + 101.0 * jcm900Cathode);
        return c;
    }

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
        for (size_t i = 0; i < c.numActive; ++i)
            db += 10.0 * std::log10 (std::norm (analogResponse (c.active[i], hz)));
        if (c.networkOrder > 0)
        {
            const std::complex<double> s (0.0, juce::MathConstants<double>::twoPi * hz);
            std::complex<double> n, d;
            for (size_t i = c.networkOrder + 1; i-- > 0;)
            {
                n = n * s + c.networkN[i];
                d = d * s + c.networkD[i];
            }
            db += 10.0 * std::log10 (std::norm (n / d));
        }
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

// ---- NetworkFilter ---------------------------------------------------------------

namespace
{
// The poles of a network, as positive rad/s, ascending: as in polesOf, for any order.
std::array<double, maxNetworkOrder> networkPoles (const ToneCircuit& c) noexcept
{
    std::array<double, maxNetworkOrder> out {};
    auto d = c.networkD;
    for (size_t found = 0, degree = c.networkOrder; found < c.networkOrder; ++found, --degree)
    {
        double u = 0.0;
        for (int i = 0; i < 60; ++i)
        {
            double value = d[degree], slope = 0.0;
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
        // Two that meet would need infinite weights that cancel, so they're kept a hair apart.
        out[found] = u;
        for (size_t k = 0; k < degree; ++k)
            d[k] = (d[k] - (k > 0 ? d[k - 1] : 0.0)) / u;
    }

    // Newton's method crawls towards two poles that nearly meet, so all are refined together, on the whole polynomial.
    // Two that did meet would need infinite weights that cancel, so they're kept a hair apart.
    for (int round = 0; round < 12; ++round)
    {
        double moved = 0.0;
        for (size_t i = 0; i < c.networkOrder; ++i)
        {
            if (i > 0)
                out[i] = std::max (out[i], out[i - 1] * (1.0 + 1.0e-7));
            double value = 0.0, slope = 0.0, others = 0.0;
            for (size_t k = c.networkOrder + 1; k-- > 0;)
            {
                slope = value - out[i] * slope;
                value = c.networkD[k] - out[i] * value;
            }
            if (juce::exactlyEqual (value, 0.0) || juce::exactlyEqual (slope, 0.0))
                continue;
            for (size_t j = 0; j < c.networkOrder; ++j)
                if (j != i)
                    others += 1.0 / (out[i] - out[j]);
            const double newton = -value / slope, step = newton / (1.0 - newton * others);
            if (! std::isfinite (step) || std::abs (step) > 0.5 * out[i])
                continue;
            out[i] -= step;
            moved = std::max (moved, std::abs (step) / out[i]);
        }
        if (moved < 1.0e-14)
            break;
    }
    for (size_t i = 1; i < c.networkOrder; ++i)
        out[i] = std::max (out[i], out[i - 1] * (1.0 + 1.0e-7));
    return out;
}
} // namespace

NetworkFilter::Design NetworkFilter::design (const ToneCircuit& c, double fs) noexcept
{
    Design out;
    out.order = c.networkOrder;
    if (out.order == 0)
        return out;

    const auto poles = networkPoles (c);
    const double top = c.networkD[out.order];
    out.direct = c.networkN[out.order] / top;
    for (size_t i = 0; i < out.order; ++i)
    {
        double n = 0.0, rest = top;
        for (size_t k = out.order + 1; k-- > 0;)
            n = n * -poles[i] + c.networkN[k];
        for (size_t j = 0; j < out.order; ++j)
            if (j != i)
                rest *= poles[j] - poles[i];
        // A pole far above the audio band would ring, so it's brought down. Its weight keeps everything below it right.
        const double g = std::min (poles[i] / (2.0 * fs), 3.0);
        out.gain[i] = g / (1.0 + g);
        out.weight[i] = n / (rest * poles[i]);
    }
    return out;
}

Biquad NetworkFilter::correction (const ToneCircuit& c, const Design& design, double fs) noexcept
{
    auto wanted = [&c] (double w) // at s = jw
    {
        const std::complex<double> s (0.0, w);
        std::complex<double> n, d;
        for (size_t k = c.networkOrder + 1; k-- > 0;)
        {
            n = n * s + c.networkN[k];
            d = d * s + c.networkD[k];
        }
        return std::norm (n / d);
    };
    auto running = [&design] (double w) // radians per sample
    {
        const auto z1 = std::polar (1.0, -w);
        std::complex<double> h = design.direct;
        for (size_t i = 0; i < design.order; ++i)
            h += design.weight[i] * design.gain[i] * (1.0 + z1) / (1.0 - (1.0 - 2.0 * design.gain[i]) * z1);
        return std::norm (h);
    };

    // 1 / |A|^2 with |A|^2 = 1 - a x - b x^2 and x = 1 - cos w is a stable biquad with no zeros, 0 dB at DC. a and b
    // are what makes it right at two frequencies.
    const double top = std::min (16000.0, 0.42 * fs), lower = 0.65 * top;
    std::array<double, 2> x {}, lost {};
    for (size_t i = 0; i < 2; ++i)
    {
        const double w = radians (i == 0 ? lower : top) / fs;
        x[i] = 1.0 - std::cos (w);
        lost[i] = 1.0 - running (w) / wanted (w * fs);
    }
    const double det = x[0] * x[1] * (x[1] - x[0]);
    double a = (lost[0] * x[1] * x[1] - lost[1] * x[0] * x[0]) / det, b = (lost[1] * x[0] - lost[0] * x[1]) / det;
    const double nyquist = 1.0 - 2.0 * a - 4.0 * b; // must stay positive
    if (nyquist < 0.02)
    {
        const double less = 0.98 / (1.0 - nyquist);
        a *= less;
        b *= less;
    }

    // Spectral factorisation: |1 + ...|^2 from its values at DC (1), Nyquist and in between.
    const double rootNyquist = std::sqrt (std::max (0.02, 1.0 - 2.0 * a - 4.0 * b));
    const double w2 = 0.5 * (1.0 + rootNyquist), a1 = 0.5 * (1.0 - rootNyquist); // d0 + d2, d1
    const double product = -0.25 * (2.0 * b) * 0.5; // d0 d2: the coefficient of cos 2w is 2 d0 d2 = -b / 2
    const double d0 = 0.5 * (w2 + std::sqrt (std::max (0.0, w2 * w2 - 4.0 * product))), d2 = w2 - d0;
    return { 1.0 / d0, 0.0, 0.0, a1 / d0, d2 / d0 };
}

std::vector<Biquad> NetworkFilter::sections (const Design& d, bool inverse)
{
    if (d.order == 0)
        return {};

    // Back to polynomials, in u = (1 - 1/z) / (1 + 1/z), which is s / (2 fs).
    using Coefficients = std::vector<double>;
    Coefficients poles;
    for (size_t i = 0; i < d.order; ++i)
        poles.push_back (d.gain[i] / (1.0 - d.gain[i]));
    auto product = [&] (size_t skipped)
    {
        Coefficients p { 1.0 };
        for (size_t i = 0; i < d.order; ++i)
        {
            if (i == skipped)
                continue;
            p.push_back (0.0);
            for (size_t k = p.size(); --k > 0;)
                p[k] += p[k - 1] / poles[i];
        }
        return p;
    };
    auto top = product (d.order);
    for (auto& v : top)
        v *= d.direct;
    for (size_t i = 0; i < d.order; ++i)
    {
        const auto p = product (i);
        for (size_t k = 0; k < p.size(); ++k)
            top[k] += d.weight[i] * p[k];
    }

    // Its zeros, by Aberth's method. One far above the audio band is left out: it's at 1/z = -1.
    while (top.size() > 1 && std::abs (top.back()) * 1.0e4 < std::abs (top[top.size() - 2]))
        top.pop_back();
    std::vector<std::complex<double>> zeros (top.size() - 1);
    for (size_t i = 0; i < zeros.size(); ++i)
        zeros[i] = std::polar (std::pow (10.0, -3.0 + 0.7 * (double) i), 2.5 + 0.35 * (double) i);
    double moved = 1.0;
    for (int round = 0; round < 300 && moved > 1.0e-13; ++round)
    {
        moved = 0.0;
        for (auto& root : zeros)
        {
            std::complex<double> value, slope, others;
            for (size_t k = top.size(); k-- > 0;)
            {
                slope = slope * root + value;
                value = value * root + top[k];
            }
            if (std::abs (value) <= 0.0)
                continue;
            for (const auto& other : zeros)
                if (&other != &root)
                    others += 1.0 / (root - other);
            const auto newton = value / slope, change = newton / (1.0 - newton * others);
            if (! std::isfinite (std::abs (change))) // it landed on another one, or where the slope is 0
            {
                root *= 1.1;
                moved = 1.0;
                continue;
            }
            root -= change;
            moved = std::max (moved, std::abs (change) / std::abs (root));
        }
    }
    for (auto& root : zeros)
        if (std::abs (root.imag()) < 1.0e-7 * std::abs (root))
            root = root.real();
    std::sort (zeros.begin(), zeros.end(), [] (auto a, auto b) // complex pairs first, side by side
    {
        const bool aReal = std::abs (a.imag()) <= 0.0, bReal = std::abs (b.imag()) <= 0.0;
        if (aReal != bReal) return bReal;
        return aReal || ! juce::approximatelyEqual (a.real(), b.real()) ? a.real() > b.real() : a.imag() > b.imag();
    });

    std::vector<Biquad> out;
    for (size_t i = 0; i < d.order; i += 2)
    {
        // Two roots at a time, each (1 - u / root) times (1 + 1/z).
        auto pair = [&] (auto rootAt)
        {
            std::array<std::complex<double>, 3> p { 1.0, 0.0, 0.0 };
            for (size_t j = i; j < std::min (i + 2, d.order); ++j)
            {
                const std::complex<double> over = rootAt (j), c0 = 1.0 - over, c1 = 1.0 + over;
                p = { p[0] * c0, p[1] * c0 + p[0] * c1, p[2] * c0 + p[1] * c1 };
            }
            return std::array<double, 3> { p[0].real(), p[1].real(), p[2].real() };
        };
        auto b = pair ([&] (size_t j) { return j < zeros.size() ? 1.0 / zeros[j] : std::complex<double>(); });
        const auto a = pair ([&] (size_t j) { return std::complex<double> (-1.0 / poles[j]); });
        if (i == 0)
            for (auto& v : b)
                v *= top[0];
        const auto& n = inverse ? a : b;
        const auto& m = inverse ? b : a;
        out.push_back ({ n[0] / m[0], n[1] / m[0], n[2] / m[0], m[1] / m[0], m[2] / m[0] });
    }
    return out;
}

void NetworkFilter::rampTo (const Design& d, int numSamples) noexcept
{
    target = d;
    remaining = juce::jmax (1, numSamples);
    const double n = remaining;
    step.direct = (target.direct - now.direct) / n;
    for (size_t i = 0; i < now.order; ++i)
    {
        step.gain[i] = (target.gain[i] - now.gain[i]) / n;
        step.weight[i] = (target.weight[i] - now.weight[i]) / n;
    }
}

void NetworkFilter::stepRamp() noexcept
{
    if (--remaining == 0)
    {
        now = target;
        return;
    }
    now.direct += step.direct;
    for (size_t i = 0; i < now.order; ++i)
    {
        now.gain[i] += step.gain[i];
        now.weight[i] += step.weight[i];
    }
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
    sampleRate = fs;
    matcher.prepare (fs, 64);
    reference = solveToneCircuit (type, ref);
    recordedNetwork = NetworkFilter::design (reference, fs);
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

    for (auto& c : chains)
    {
        c.movingNetwork.set (network);
        c.fixedNetwork.set (recordedNetwork);
    }
    drivenChains = chains;
}

void ToneStage::restartDriven() noexcept
{
    // In the middle of a move they start where the move is going, which nobody hears: it fades in from silence.
    for (auto& c : drivenChains)
    {
        for (size_t i = 0; i < numSections; ++i)
        {
            c.moving[i].set (sections[i]);
            c.fixed[i].set (inverse[i]);
        }
        c.movingNetwork.set (network);
        c.fixedNetwork.set (recordedNetwork);
        c.lastIn = c.lastOut = 0.0;
    }
}

void ToneStage::undo (float* const* driven, int numChannels, int numSamples) noexcept
{
    numChannels = juce::jmin (numChannels, (int) drivenChains.size());
    for (int ch = 0; ch < numChannels; ++ch)
    {
        auto& chain = drivenChains[(size_t) ch];
        for (int i = 0; i < numSamples; ++i)
        {
            double x = driven[ch][i];
            if (network.order > 0)
            {
                // A network gives nothing at half the sample rate, so backwards it would ring there for ever at any
                // rounding error. Taking just that frequency out first stops it, and changes 16 kHz by 0.04 dB at 48 kHz.
                constexpr double r = 0.9;
                chain.lastOut = 0.5 * (1.0 + r) * (x + chain.lastIn) - r * chain.lastOut;
                chain.lastIn = x;
                x = chain.fixedNetwork.processInverse (chain.lastOut);
            }
            for (size_t s = 0; s < numSections; ++s) x = chain.fixed[s].processSample (x);
            driven[ch][i] = (float) x;
        }
    }
}

void ToneStage::setTarget (const ToneKnobs& k) noexcept
{
    for (size_t i = 0; i < numToneKnobs; ++i)
        knobs[i].target = k[i];
}

void ToneStage::design (const ToneKnobs& k) noexcept
{
    const auto circuit = solveToneCircuit (type, k);
    network = NetworkFilter::design (circuit, sampleRate);
    const auto analog = toneSections (circuit, reference);
    for (size_t i = 0; i < numSections; ++i)
        sections[i] = network.order > 0 && i == circuit.numActive ? NetworkFilter::correction (circuit, network, sampleRate) : matcher.match (analog[i]);
}

void ToneStage::process (float* const* channels, int numChannels, int numSamples, float* const* driven) noexcept
{
    numChannels = juce::jmin (numChannels, (int) chains.size());

    for (int start = 0; start < numSamples; start += updateInterval)
    {
        const int n = juce::jmin (updateInterval, numSamples - start);

        if (knobs[0].isMoving() || knobs[1].isMoving() || knobs[2].isMoving() || knobs[3].isMoving())
        {
            design ({ knobs[0].advance (easing), knobs[1].advance (easing), knobs[2].advance (easing), knobs[3].advance (easing) });
            for (auto* all : { &chains, driven != nullptr ? &drivenChains : nullptr })
            {
                if (all == nullptr)
                    continue;
                for (auto& chain : *all)
                {
                    for (size_t i = 0; i < numSections; ++i)
                        chain.moving[i].rampTo (sections[i], n);
                    chain.movingNetwork.rampTo (network, n);
                }
            }
        }

        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto* data = channels[ch] + start;
            auto& chain = chains[(size_t) ch];
            for (int i = 0; i < n; ++i)
            {
                double x = data[i];
                if (network.order > 0)
                    x = chain.movingNetwork.processSample (chain.fixedNetwork.processInverse (x));
                for (size_t s = 0; s < numSections; ++s) x = chain.fixed[s].processSample (x);
                for (size_t s = 0; s < numSections; ++s) x = chain.moving[s].processSample (x);
                data[i] = (float) x;
            }

            if (driven == nullptr)
                continue;
            auto* other = driven[ch] + start;
            auto& through = drivenChains[(size_t) ch];
            for (int i = 0; i < n; ++i)
            {
                double x = other[i];
                if (network.order > 0)
                    x = through.movingNetwork.processSample (x);
                for (size_t s = 0; s < numSections; ++s) x = through.moving[s].processSample (x);
                other[i] = (float) x;
            }
        }
    }
}
} // namespace lvas
