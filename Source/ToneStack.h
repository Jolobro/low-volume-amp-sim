#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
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
    fenderTmb,   // Treble, Mid, Bass: the classic Fender passive network
    fenderDeluxe, // Treble, Bass: the Deluxe Reverb's (AB763), the Twin's with a fixed resistor for Middle
    fenderTwin,  // Treble, Middle, Bass and a Bright switch: the Twin Reverb's (AB763)
    mesaClean,   // Treble, Mid, Bass, Presence: the Trem-O-Verb's Orange channel, set to Clean
    hotRod,      // Treble, Middle, Bass, Presence and a Bright switch: the Hot Rod DeVille's Normal channel
    triaxis,     // Treble, Middle, Bass, Presence: the TriAxis preamp's Rhythm Green mode
    jazzChorus,  // Treble, Middle, Bass and a Bright switch: the Roland Jazz Chorus's clean channel
    bluesbreaker, // Treble, Middle, Bass, Presence: the Marshall 1962 combo's
    krueger      // Treble, Hi-Mid, Lo-Mid, Bass, and Contour and Hi Boost switches: the Gallien-Krueger 800RB's active EQ
};

static constexpr size_t numToneKnobs = 4; // the most any amp has

// Knob rotations, 0 (fully down) to 1 (fully up), in the circuit's panel order.
using ToneKnobs = std::array<double, numToneKnobs>;

// Null for the knobs an amp doesn't have, which are the last ones.
std::array<const char*, numToneKnobs> toneKnobNames (ToneCircuitType) noexcept;
size_t toneKnobCount (ToneCircuitType) noexcept;

// Whether the amp has a Bright switch, and what switching it on adds. On the Twin
// it's a capacitor from the top of the volume pot to its wiper. The plugin has no such
// pot, so it's taken to be at 5; the lower a real one is, the stronger the effect. The
// Jazz Chorus has the same circuit, with the pot where it was for the recordings. On
// the Hot Rod DeVille it's a capacitor at a tube's cathode, which depends on no knob.
// The GK's is its Hi Boost.
bool hasBrightSwitch (ToneCircuitType) noexcept;
const char* brightSwitchName (ToneCircuitType) noexcept;
AnalogSection brightSection (ToneCircuitType) noexcept;

// The GK's Contour switch, which scoops out the mids.
bool hasContourSwitch (ToneCircuitType) noexcept;
AnalogSection contourSection (ToneCircuitType) noexcept;

// The circuit's transfer functions as polynomials in s (rad/s), up to a
// constant gain in Cut that cancels in the delta. Without a Cut control both of
// its time constants are 0. Presence has the same form, and takes its place.
//   tone stack: s (n[0] + n[1] s + n[2] s^2) (1 + loadZero s) / (d[0] + d[1] s + ... + d[4] s^4)
//   Cut:        (1 + cutZero s) / (1 + cutPole s)
// Only the Mesa has the fourth pole and loadZero, from a capacitor across the
// stack's output; for the others they are 0.
// An active EQ is none of this: it's just the sections in 'active', all flat at 5.
static constexpr size_t maxToneSections = 3;
struct ToneCircuit
{
    std::array<double, 3> n;
    std::array<double, 5> d;
    std::array<double, 4> poles; // the tone stack's, as positive rad/s, ascending
    double cutZero, cutPole;     // time constants in seconds
    double loadZero;
    bool isActive = false;
    std::array<AnalogSection, maxToneSections> active;
    bool hasFourthPole() const noexcept { return d[4] > 0.0; }
    size_t numSections() const noexcept { return isActive || hasFourthPole() ? 3 : 2; }
};

ToneCircuit solveToneCircuit (ToneCircuitType, const ToneKnobs&) noexcept;
double toneStackMagnitudeDb (const ToneCircuit&, double hz);   // without Cut
double toneCircuitMagnitudeDb (const ToneCircuit&, double hz); // with Cut

// The part of the circuit that moves with the knobs, as two analog sections, or
// three for a circuit with a fourth pole. The slowest pole comes with a zero at the reference's slowest pole, which stands in
// for the zero at DC (it cancels in the delta, and so has no usable inverse).
std::array<AnalogSection, maxToneSections> toneSections (const ToneCircuit&, const ToneCircuit& reference) noexcept;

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

// A switch that adds a filter: Bright, or Contour. Off, it leaves the audio untouched; switching fades over 30 ms.
class SwitchStage
{
public:
    void prepare (double sampleRate, int numChannels, const AnalogSection&, bool on);
    void jumpTo (bool on) noexcept;
    void process (float* const* channels, int numChannels, int numSamples, bool on) noexcept;

private:
    Biquad filter;
    std::vector<std::array<double, 2>> state; // per channel
    juce::SmoothedValue<double> mix;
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
    std::vector<Biquad> getSections() const
    {
        std::vector<Biquad> all (sections.begin(), sections.begin() + (int) numSections);
        all.insert (all.end(), inverse.begin(), inverse.begin() + (int) numSections);
        return all;
    }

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
    std::array<Biquad, maxToneSections> sections, inverse;
    size_t numSections = 2; // the ones in use

    struct Chain { std::array<SmoothBiquad, maxToneSections> moving, fixed; };
    std::vector<Chain> chains; // per channel
};
} // namespace lvas
