#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

namespace lvas
{
struct TremoloSettings
{
    double speedHz = 5.0, depth = 0.0; // depth is the amp's Intensity, 0 to 1. At 0 there's none
};

// One amp's tremolo, as described by its JSON file.
struct TremoloModel
{
    juce::String knob;     // what the amp calls its depth
    double speedHz = 5.0;  // where Speed starts
    double hardness = 1.0; // how suddenly the oscillator turns the part on and off: a sine clipped at both ends
    double onMs = 1.0, offMs = 1.0; // how fast it follows
    // With the part turned on by u, 0 to 1, the level is (1 + a u) / (1 + b u) of what it is without. For each whole number
    // on the knob, a and b.
    std::array<std::array<double, 2>, 11> curve {};
};

// The amps' own tremolo: something in the circuit whose resistance an oscillator changes, a photoresistor lit by a lamp in the
// Fenders and a transistor in the Marshall. The AC30's is another circuit (see Vibrato).
//
// The average loudness stays the same at any setting. At 0 the audio isn't touched.
class TremoloStage
{
public:
    void prepare (const TremoloModel&, double sampleRate, const TremoloSettings&);
    void jumpTo (const TremoloSettings&) noexcept;

    // Call once per block before process().
    void setTarget (const TremoloSettings&) noexcept;
    void process (float* const* outputs, int numOutputs, int numSamples) noexcept;

private:
    double driven (double turn) const noexcept; // what the oscillator does to the part, 0 to 1
    double levelWith (double depth, double on) const noexcept;

    // Two one-pole smoothers in series, so nothing moves with a corner.
    struct Glide
    {
        double first = 0.0, value = 0.0;
        void jump (double to) noexcept { first = value = to; }
        double next (double to, double rate) noexcept { first += rate * (to - first); return value += rate * (first - value); }
    };

    TremoloModel model;
    TremoloSettings target;
    Glide depth, makeUp, level;
    double makeUpTarget = 1.0, knobRate = 1.0, levelRate = 1.0;
    double phase = 0.0, on = 0.0, onRate = 1.0, offRate = 1.0, sampleRate = 48000.0;
    bool idle = true;
};
} // namespace lvas
