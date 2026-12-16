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

// Vox Cut: a pot and capacitor in series between the phase inverter's two
// outputs. They carry opposite signals, so each side sees half the pot and
// twice the capacitor to ground.
constexpr double cutPot = 0.250, cutCap = 0.0047;
constexpr double inverterSource = 0.0383; // 12AX7 (62k) in parallel with its 100k plate resistor
constexpr double gridLeak = 0.220;
constexpr double cutSource = inverterSource * gridLeak / (inverterSource + gridLeak);

// A log ("audio") pot: 10% of its resistance at half rotation. The ends are
// held a hair (100 ohms in 1M) away from zero, like a real track.
double logTaper (double rotation) noexcept
{
    constexpr double k = 81.0;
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

    const Poly bB { gWB + gBD, c.trebleReturnCap, 0, 0 };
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

    const Poly den = wW * lower - wB * lowerW;
    const Poly num = wIn * lower - wB * lowerIn;

    ToneCircuit out {};
    out.n = { num[1], num[2], num[3] }; // num[0] is 0: the capacitors block DC
    out.d = den;
    out.poles = polesOf (out.d);
    return out;
}
} // namespace

std::array<const char*, numToneKnobs> toneKnobNames (ToneCircuitType type) noexcept
{
    if (type == ToneCircuitType::fenderTmb)
        return { "Treble", "Mid", "Bass" };
    return { "Treble", "Bass", "Cut" };
}

ToneCircuit solveToneCircuit (ToneCircuitType type, const ToneKnobs& k) noexcept
{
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
    const std::complex<double> s (0.0, juce::MathConstants<double>::twoPi * hz);
    const auto n = s * (c.n[0] + s * (c.n[1] + s * c.n[2]));
    const auto d = c.d[0] + s * (c.d[1] + s * (c.d[2] + s * c.d[3]));
    return 10.0 * std::log10 (std::norm (n / d));
}

double toneCircuitMagnitudeDb (const ToneCircuit& c, double hz)
{
    const std::complex<double> s (0.0, juce::MathConstants<double>::twoPi * hz);
    return toneStackMagnitudeDb (c, hz) + 10.0 * std::log10 (std::norm ((1.0 + s * c.cutZero) / (1.0 + s * c.cutPole)));
}

std::array<AnalogSection, 2> toneSections (const ToneCircuit& c, const ToneCircuit& ref) noexcept
{
    const double p1 = c.poles[0], p2 = c.poles[1], p3 = c.poles[2];
    constexpr double centre = 1000.0; // only used by the matcher's fallback
    return { {
        // Zeros of the tone stack over its two upper poles.
        { c.n[2] / c.d[3], c.n[1] / c.d[3], c.n[0] / c.d[3], 1.0, p2 + p3, p2 * p3, centre },
        // (s + reference p1) / (s + p1), and Cut.
        { c.cutZero, 1.0 + ref.poles[0] * c.cutZero, ref.poles[0], c.cutPole, 1.0 + p1 * c.cutPole, p1, centre },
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

// ---- ToneStage -------------------------------------------------------------------

void ToneStage::prepare (double fs, int numChannels, ToneCircuitType circuit, const ToneKnobs& ref, const ToneKnobs& initial)
{
    type = circuit;
    matcher.prepare (fs, 64);
    reference = solveToneCircuit (type, ref);
    easing = 1.0 - std::exp (-updateInterval / (0.012 * fs));
    design (ref);
    for (size_t i = 0; i < 2; ++i)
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
        for (size_t i = 0; i < 2; ++i)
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
    for (size_t i = 0; i < 2; ++i)
        sections[i] = matcher.match (analog[i]);
}

void ToneStage::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    numChannels = juce::jmin (numChannels, (int) chains.size());

    for (int start = 0; start < numSamples; start += updateInterval)
    {
        const int n = juce::jmin (updateInterval, numSamples - start);

        if (knobs[0].isMoving() || knobs[1].isMoving() || knobs[2].isMoving())
        {
            design ({ knobs[0].advance (easing), knobs[1].advance (easing), knobs[2].advance (easing) });
            for (auto& chain : chains)
                for (size_t i = 0; i < 2; ++i)
                    chain.moving[i].rampTo (sections[i], n);
        }

        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto* data = channels[ch] + start;
            auto& chain = chains[(size_t) ch];
            for (int i = 0; i < n; ++i)
            {
                double x = data[i];
                for (auto& f : chain.fixed)  x = f.processSample (x);
                for (auto& f : chain.moving) x = f.processSample (x);
                data[i] = (float) x;
            }
        }
    }
}
} // namespace lvas
