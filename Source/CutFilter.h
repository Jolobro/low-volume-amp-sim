#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include "VoiceCurve.h"

namespace lvas
{
// The sections of one such cut. Empty when the slope is 0 (off).
std::vector<Biquad> designCut (BandType, double hz, int slopeDbPerOct, double proQ, double sampleRate);

// An adjustable low cut or high cut (Butterworth, 6-48 dB/oct, or off), built
// with the same matched design as the voice curves so that at the voice's own
// settings it reproduces the voice's cut exactly.
//
// Click-free changes:
//  - Frequency is smoothed (in octaves). While it moves, the coefficients
//    are recomputed every few samples and glide linearly in between, keeping
//    the filter state.
//  - A slope change alters the number of sections, so the old filter keeps
//    running and is crossfaded into the new one.
class CutFilter
{
public:
    explicit CutFilter (BandType lowOrHighCut) : type (lowOrHighCut) {}

    // proQ: the cut's resonance in Pro-Q terms (1 = none). It stays fixed at the
    // voice's own value, so the default settings reproduce the voice exactly.
    void prepare (double sampleRate, int numChannels, double hz, int slopeDbPerOct, double proQ = 1.0);

    // Call once per block before process().
    void setTarget (double hz, int slopeDbPerOct) noexcept;

    void process (float* const* channels, int numChannels, int numSamples) noexcept;

    static constexpr int updateInterval = 16; // samples between coefficient updates while sweeping

private:
    std::vector<Biquad> design (double hz, int slopeDbPerOct) const;
    void startSlopeChange (int newSlope);

    BandType type;
    double sampleRate = 48000.0;
    int slope = 0, previousSlope = 0;
    double q = 1.0;
    juce::SmoothedValue<double, juce::ValueSmoothingTypes::Multiplicative> freq;

    std::vector<Cascade> current, previous; // per channel
    int fadeSamples = 0, fadeRemaining = 0;
};
} // namespace lvas
