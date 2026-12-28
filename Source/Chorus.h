#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include "VoiceCurve.h"

namespace lvas
{
// In the order on the amp's switch, which is fixed: saved projects refer to it.
enum class ChorusMode { vibrato, off, manual, fixed };

struct ChorusSettings
{
    ChorusMode mode = ChorusMode::off;
    double speedHz = 1.0, depth = 1.0; // depth is 0 to 1. Neither does anything on Fixed
};

// One amp's chorus, as described by its JSON file.
struct ChorusModel
{
    double fixedHz = 0.0;                     // its speed on Fixed
    double shortestMs = 0.0, longestMs = 0.0; // what the delay runs between, on Fixed or with Depth up
    double vibratoCents = 0.0;                // how far the vibrato bends a note with Depth up...
    double vibratoSweepMs = 0.0;              // ...unless that takes the delay further than this, as it would at slow speeds
    Voice tone;                               // what the late copy's own circuit does to it
};

// The Jazz Chorus's effect. One speaker plays the amp's sound and the other a copy that's a few milliseconds late.
// How late keeps changing, which bends the copy's pitch up and down, and the two mix in the air. On Vibrato both
// speakers play the copy.
//
// All of it is linear. When it's off the audio isn't touched at all.
class ChorusStage
{
public:
    // numOutputs: 2 for the two speakers, or 1 to have them mixed, as at the amp's own L/MONO line out.
    void prepare (const ChorusModel&, double sampleRate, int numOutputs, const ChorusSettings&);
    void jumpTo (const ChorusSettings&) noexcept; // from silence

    // Call once per block before process(). Switching fades over 30 ms, and Depth glides.
    void setTarget (const ChorusSettings&) noexcept;

    // Each output holds what the amp would play there without the effect: left, then right.
    void process (float* const* outputs, int numOutputs, int numSamples) noexcept;

private:
    struct Tap;
    struct Speaker
    {
        Cascade tone;
        std::vector<double> line; // the last few milliseconds
    };

    ChorusModel model;
    std::vector<Speaker> speakers;
    size_t position = 0; // in the lines, whose length is a power of two
    juce::SmoothedValue<double> chorusMix, vibratoMix;
    juce::SmoothedValue<double> chorusSwing, vibratoSwing; // how far the delay goes either side of the middle, in samples
    double middle = 0.0, chorusDelay = 0.0, vibratoDelay = 0.0, follow = 1.0; // likewise in samples
    double speed = 1.0, phase = 0.0, sampleRate = 48000.0;
};
} // namespace lvas
