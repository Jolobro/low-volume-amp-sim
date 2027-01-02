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
    hiwatt,      // Treble, Middle, Bass, Presence: the Hiwatt Custom 50's
    superLead,   // Treble, Middle, Bass, Presence: the Marshall 1959's, for the Studio Vintage
    jcm900,      // Treble, Middle, Bass, Presence: the Marshall JCM900's
    jcm800,      // Treble, Middle, Bass, Presence: the Marshall JCM800 2203's
    valvestate,  // Treble, Middle, Bass: the Marshall Valvestate 8080's Normal channel
    ac50,        // Treble, Bass: the Vox AC50's
    ac100,       // Treble, Bass: the Vox AC100's
    orange,      // Treble, Bass, HF Drive, FAC: the Orange OR120's
    bluesJunior, // Treble, Middle, Bass: the Fender Blues Junior's
    demeter,     // Treble, Middle, Bass, Presence: an approximation of the Demeter TGP-3's clean channel into a VHT Classic
    valco,       // Volume: the Gretsch 6150's only control, which changes its brightness too
    krueger,     // Treble, Hi-Mid, Lo-Mid, Bass, and Contour and Hi Boost switches: the Gallien-Krueger 800RB's active EQ
    // The made-up amps', one bell each.
    skywave,     // Bite, Mud, Warmth: the Skywave Receiver
    hadal,       // Glint, Pressure, Abyss: the Hadal Lantern
    caldera,     // Flare, Core, Magma: the Caldera Forge
    vacancy,     // Neon, Dust, Highway: the Vacancy Motel
    substation, // Arc, Load, Ground: the Substation 8
    rollerrink, // Glitter, Groove, Bump: the Roller Rink
    henhouse, // Cluck, Yolk, Straw: the Hen House
    seance, // Candle, Medium, Grave: the Whispering Parlour
    satellite, // Beacon, Drift, Gravity: the Derelict Satellite
    insertcoin // Pixel, Combo, Boss: the Insert Coin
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
//
// The networks of the Hiwatt, the 1959, the Valvestate and the Orange don't fit it either. They are solved node by
// node into networkN / networkD, up to a constant gain, with any Presence or other single
// control beside them in 'active'. A zero at DC has no usable inverse, so it's moved up to
// dcZeroHz: at every setting alike, so it cancels in the delta.
static constexpr size_t maxToneSections = 3, maxNetworkOrder = 5;
using NetworkPoly = std::array<double, maxNetworkOrder + 1>; // in s, low order first
struct ToneCircuit
{
    std::array<double, 3> n;
    std::array<double, 5> d;
    std::array<double, 4> poles; // the tone stack's, as positive rad/s, ascending
    double cutZero, cutPole;     // time constants in seconds
    double loadZero;
    bool isActive = false;
    std::array<AnalogSection, maxToneSections> active;
    size_t numActive = maxToneSections;
    size_t networkOrder = 0; // 0 for none
    NetworkPoly networkN {}, networkD {};
    bool hasFourthPole() const noexcept { return d[4] > 0.0; }
    size_t numSections() const noexcept { return isActive ? numActive + (networkOrder > 0 ? 1 : 0) : hasFourthPole() ? 3 : 2; } // a network's last one is its correction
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

// A resistor and capacitor network as one-pole filters side by side. Such a network's poles are always real,
// but its zeros can pair up or cross as a knob turns, and biquads in series would then have to swap zeros, which
// clicks. Here nothing ever swaps. It can also run backwards, as its own exact inverse.
class NetworkFilter
{
public:
    struct Design
    {
        size_t order = 0;
        double direct = 1.0;
        std::array<double, maxNetworkOrder> gain {}, weight {}; // each pole's coefficient, and how much of it is heard
    };
    static Design design (const ToneCircuit&, double sampleRate) noexcept;

    // What that and the transform behind design() lose towards the top of the range, to run after it.
    static Biquad correction (const ToneCircuit&, const Design&, double sampleRate) noexcept;
    // The same response as biquads, for drawing and checking it.
    static std::vector<Biquad> sections (const Design&, bool inverse);

    void set (const Design& d) noexcept { now = target = d; state = {}; remaining = 0; }
    void rampTo (const Design&, int numSamples) noexcept;

    double processSample (double x) noexcept
    {
        if (remaining > 0)
            stepRamp();
        double y = now.direct * x;
        for (size_t i = 0; i < now.order; ++i)
            y += now.weight[i] * advance (i, x);
        return y;
    }

    // Finds the input that would have given this output. For a filter that isn't moving.
    double processInverse (double y) noexcept
    {
        double through = now.direct;
        for (size_t i = 0; i < now.order; ++i)
        {
            y -= now.weight[i] * (1.0 - now.gain[i]) * state[i];
            through += now.weight[i] * now.gain[i];
        }
        const double x = y / through;
        for (size_t i = 0; i < now.order; ++i)
            advance (i, x);
        return x;
    }

private:
    double advance (size_t i, double x) noexcept
    {
        const double v = (x - state[i]) * now.gain[i], low = v + state[i];
        state[i] = low + v;
        return low;
    }
    void stepRamp() noexcept;

    Design now, target, step;
    std::array<double, maxNetworkOrder> state {};
    int remaining = 0;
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
    // 'driven' is the same signal on its way through Drive. It only gets the circuit as it is now, so that the stages
    // after it see what they would in the amp. undo() then takes off the circuit as it was recorded, which the voice
    // already has. Without distortion in between, the two give the same as the audio's own.
    void process (float* const* channels, int numChannels, int numSamples, float* const* driven = nullptr) noexcept;
    void undo (float* const* driven, int numChannels, int numSamples) noexcept;
    void restartDriven() noexcept; // from silence, at the current settings

    // Every section at the current knobs, for checking the response.
    std::vector<Biquad> getSections() const
    {
        std::vector<Biquad> all (sections.begin(), sections.begin() + (int) numSections);
        all.insert (all.end(), inverse.begin(), inverse.begin() + (int) numSections);
        for (const auto& more : { NetworkFilter::sections (network, false), NetworkFilter::sections (recordedNetwork, true) })
            all.insert (all.end(), more.begin(), more.end());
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

    void design (const ToneKnobs&) noexcept; // into 'sections' and 'network'

    SectionMatcher matcher;
    ToneCircuitType type = ToneCircuitType::voxTopBoost;
    ToneCircuit reference {};
    NetworkFilter::Design network, recordedNetwork; // at the current knobs, and at the reference
    double sampleRate = 48000.0;
    std::array<EasedValue, numToneKnobs> knobs;
    double easing = 1.0; // per update
    // The circuit at the current knobs, and the exact digital inverse of the
    // circuit at the reference, so the two cancel completely at the reference.
    std::array<Biquad, maxToneSections> sections, inverse;
    size_t numSections = 2; // the ones in use

    struct Chain
    {
        std::array<SmoothBiquad, maxToneSections> moving, fixed;
        NetworkFilter movingNetwork, fixedNetwork; // the second runs backwards
        double lastIn = 0, lastOut = 0;            // see undo()
    };
    std::vector<Chain> chains, drivenChains; // per channel
};
} // namespace lvas
