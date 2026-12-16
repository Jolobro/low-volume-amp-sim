#pragma once

#include <juce_dsp/juce_dsp.h>
#include "SignalTap.h"

// The level at each frequency of what comes through an SignalTap, drawn the way
// equalizers usually do it: rises at once, falls back gradually, and is tilted
// 4.5 dB per octave around 1 kHz so music looks roughly level.
class SpectrumAnalyser
{
public:
    static constexpr float floorDb = -90.0f; // the plot's bottom; its top is 0 dBFS
    static constexpr float tiltDbPerOctave = 4.5f;

    // Call about 30 times a second. hzAtPoint gives the frequency of each point to
    // work out. Returns true if there is anything new to draw.
    bool update (SignalTap&, double sampleRate, const std::vector<float>& hzAtPoint);

    // dB for each point, tilt included; floorDb or less where there's nothing.
    const std::vector<float>& getLevels() const noexcept { return levels; }

private:
    void prepare (double sampleRate);
    float measure (float hz, float previousHz, float nextHz) const; // dBFS of a sine there

    double fs = 0.0;
    int size = 0;
    std::unique_ptr<juce::dsp::FFT> fft;
    std::vector<float> window, ring, work, levels;
    int ringPosition = 0;
};
