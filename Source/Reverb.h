#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include "VoiceCurve.h"

namespace lvas
{
struct ReverbSettings
{
    double level = 0.0;  // the knob, 0 to 1. At 0 there's none
    bool stereo = false; // a tank for each side instead of one in the middle. Does nothing on a single output
};

// One amp's reverb, as described by its JSON file.
struct ReverbModel
{
    enum class Type { spring, hall, room, echo }; // a spring tank, a digital hall, the Skywave Receiver's made-up room, or plain echoes
    Type type = Type::spring;
    bool isSpring() const noexcept { return type == Type::spring; }
    std::vector<double> delaysMs; // through each spring, once
    double seconds = 0.0;         // to die away by 60 dB
    double topHz = 0.0, bassHz = 0.0; // nothing gets through much above and below these. Not for the room
    double startMs = 0.0;         // before the room is heard, or between echoes
    double fullDb = 0.0;          // how loud it is with the knob up, against the direct sound
    bool stereo = false;          // how the real one is
    juce::String knob { "Reverb" }; // what the amp calls it
};

// What makes the reverb: see Reverb.cpp.
class ReverbTank
{
public:
    virtual ~ReverbTank() = default;
    virtual void clear() noexcept = 0;
    // One sample of what it's sent and what it gives back. In mono only the first of each is used.
    virtual void process (const std::array<double, 2>& sent, std::array<double, 2>& heard, bool stereo) noexcept = 0;
};

// The amp's reverb, added to its sound. The real ones sit just before the power amp. This comes after the whole amp
// instead, which is the same thing while the amp is clean, and lets it be stereo without running the amp twice. With
// Drive up it stays clear where a real one would distort too.
//
// All of it is linear. At 0 the audio isn't touched and none of this runs.
class ReverbStage
{
public:
    void prepare (const ReverbModel&, double sampleRate, int numOutputs, const ReverbSettings&);
    void jumpTo (const ReverbSettings&) noexcept; // from silence

    // Call once per block before process().
    void setTarget (const ReverbSettings&) noexcept;
    void process (float* const* outputs, int numOutputs, int numSamples) noexcept;

private:
    std::unique_ptr<ReverbTank> tank;
    void clear() noexcept;

    juce::SmoothedValue<double> level, fade; // fade: out and back in when it changes between mono and stereo
    juce::SmoothedValue<double> feed;        // into the empty tank, or a note that's already sounding would hit it with a click
    double full = 1.0;
    int outputCount = 1;
    bool stereo = false, wanted = false, idle = true;
};
} // namespace lvas
