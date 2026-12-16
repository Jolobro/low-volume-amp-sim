#pragma once

#include <juce_core/juce_core.h>
#include "VoiceCurve.h"

// The amps' tone controls, modelled from their circuits.
//
// The voice curve already contains the amp's tone circuit at whatever settings
// it was recorded with, so this stage applies only the *change*: the modelled
// circuit's response at the current knobs divided by its response at the
// reference knobs. At the reference it is exactly flat.
namespace lvas
{
enum class ToneCircuitType
{
    voxTopBoost, // Treble, Bass, Cut
    fenderTmb    // Treble, Mid, Bass: the classic Fender passive network
};

static constexpr size_t numToneKnobs = 3;

// Knob rotations, 0 (fully down) to 1 (fully up), in the circuit's panel order.
using ToneKnobs = std::array<double, numToneKnobs>;

std::array<const char*, numToneKnobs> toneKnobNames (ToneCircuitType) noexcept;

// The circuit's transfer functions as polynomials in s (rad/s), up to a
// constant gain in Cut that cancels in the delta. Without a Cut control both of
// its time constants are 0.
//   tone stack: s (n[0] + n[1] s + n[2] s^2) / (d[0] + d[1] s + d[2] s^2 + d[3] s^3)
//   Cut:        (1 + cutZero s) / (1 + cutPole s)
struct ToneCircuit
{
    std::array<double, 3> n;
    std::array<double, 4> d;
    std::array<double, 3> poles; // the tone stack's, as positive rad/s, ascending
    double cutZero, cutPole;     // time constants in seconds
};

ToneCircuit solveToneCircuit (ToneCircuitType, const ToneKnobs&) noexcept;
double toneStackMagnitudeDb (const ToneCircuit&, double hz);   // without Cut
double toneCircuitMagnitudeDb (const ToneCircuit&, double hz); // with Cut

// The part of the circuit that moves with the knobs, as two analog sections. The
// slowest pole comes with a zero at the reference's slowest pole, which stands in
// for the zero at DC (it cancels in the delta, and so has no usable inverse).
std::array<AnalogSection, 2> toneSections (const ToneCircuit&, const ToneCircuit& reference) noexcept;

// A biquad run as a state-variable filter (trapezoidal integrators). The response
// is identical, but its state stays well behaved while coefficients move, even
// with the poles near DC that this circuit has.
class SmoothBiquad
{
public:
    void set (const Biquad&) noexcept;                  // jumps, and clears the state
    void rampTo (const Biquad&, int numSamples) noexcept; // glides

    double processSample (double x) noexcept
    {
        if (rampRemaining > 0)
            stepRamp();

        const double v3 = x - s2;
        const double v1 = a1 * s1 + a2 * v3;
        const double v2 = s2 + a2 * s1 + a3 * v3;
        s1 = 2.0 * v1 - s1;
        s2 = 2.0 * v2 - s2;
        return c.m0 * x + c.m1 * v1 + c.m2 * v2;
    }

private:
    struct Coeffs { double g = 0, k = 1, m0 = 1, m1 = 0, m2 = 0; };
    static Coeffs convert (const Biquad&) noexcept;
    void update() noexcept;
    void stepRamp() noexcept;

    Coeffs c, target, step;
    double a1 = 1, a2 = 0, a3 = 0;
    double s1 = 0, s2 = 0;
    int rampRemaining = 0;
};

class ToneStage
{
public:
    void prepare (double sampleRate, int numChannels, ToneCircuitType, const ToneKnobs& reference, const ToneKnobs& initial);

    // Clears the filters and goes straight to these settings.
    void jumpTo (const ToneKnobs&) noexcept;

    // Call once per block before process().
    void setTarget (const ToneKnobs&) noexcept;

    // Allocation-free. Knob moves are eased in and out over roughly 0.1 s; while
    // they move, the coefficients are recomputed every few samples and glide in
    // between.
    void process (float* const* channels, int numChannels, int numSamples) noexcept;

    // Every section at the current knobs, for checking the response.
    std::vector<Biquad> getSections() const { return { sections[0], sections[1], inverse[0], inverse[1] }; }

    static constexpr int updateInterval = 16;

private:
    // Four one-pole smoothers in series, so moves start and stop very gently. That
    // matters because the last sliver of Bass changes the circuit a lot: a
    // sharper start from 10 is audible as a tick on low notes.
    struct EasedValue
    {
        double target = 0;
        std::array<double, 4> stages {};

        void jump (double v) noexcept { target = v; stages.fill (v); }

        bool isMoving() const noexcept
        {
            for (auto s : stages)
                if (! juce::exactlyEqual (s, target))
                    return true;
            return false;
        }

        double advance (double amount) noexcept
        {
            double input = target, furthest = 0;
            for (auto& s : stages)
            {
                s += amount * (input - s);
                input = s;
                furthest = std::max (furthest, std::abs (target - s));
            }
            if (furthest < 1.0e-6)
                jump (target);
            return stages.back();
        }
    };

    void design (const ToneKnobs&) noexcept; // into 'sections'

    SectionMatcher matcher;
    ToneCircuitType type = ToneCircuitType::voxTopBoost;
    ToneCircuit reference {};
    std::array<EasedValue, numToneKnobs> knobs;
    double easing = 1.0; // per update
    // The circuit at the current knobs, and the exact digital inverse of the
    // circuit at the reference, so the two cancel completely at the reference.
    std::array<Biquad, 2> sections, inverse;

    struct Chain { std::array<SmoothBiquad, 2> moving, fixed; };
    std::vector<Chain> chains; // per channel
};
} // namespace lvas
