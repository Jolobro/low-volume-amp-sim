#pragma once

#include <juce_core/juce_core.h>

// How loud the playing gets. Drive needs it to keep its loudness, because an amp that has run out can't get any louder:
// the hotter the guitar, the more a clean one would have.
//
// It's a fact about the guitar and the interface, not about the moment. So it's learned from the first seconds of playing,
// and from then on it holds nearly still, through a quiet verse or a cable being plugged in. Only when something clearly
// louder goes on for a few seconds does it start to learn again.
namespace lvas
{
// What a guitar whose DI peaks at -12 dBFS reads, as the plugin asks for. This is where it starts.
constexpr double typicalPlayingDb = -26.5;

// What's known so far. Small enough for any thread to read or write in one go.
struct Playing
{
    float db = (float) typicalPlayingDb;
    float heard = 0.0f; // how sure that is: the seconds of playing behind it, up to PlayingLevel::learning. 0 before the first
};

class PlayingLevel
{
public:
    static constexpr float learning = 20.0f; // seconds of playing until it's sure

    void prepare (double newRate) noexcept
    {
        coeff = 1.0 - std::exp (-1.0 / (0.4 * newRate));
        stepLength = juce::jmax (1, juce::roundToInt (stepSeconds * newRate));
        untilStep = stepLength;
        power = 0.0;
    }

    // Takes what's known so far, and gives what's known after this. It comes out the same whatever the host's block size.
    Playing process (const float* const* channels, int numChannels, int numSamples, Playing p) noexcept
    {
        for (int i = 0; i < numSamples; ++i)
        {
            double x = 0.0;
            for (int ch = 0; ch < numChannels; ++ch)
                x = juce::jmax (x, juce::square ((double) channels[ch][i]));
            power += coeff * (x - power);
            if (--untilStep > 0)
                continue;
            untilStep = stepLength;
            if (std::isfinite (power))
                p = learn (p, 10.0 * std::log10 (power + 1.0e-12));
            else
                power = 0.0;
        }
        return p;
    }

private:
    static constexpr double stepSeconds = 0.01;

    // nowDb: how loud it's been over the last 0.4 s or so.
    static Playing learn (Playing p, double nowDb) noexcept
    {
        nowDb += 1.5; // at these speeds it settles about this far under the loudest moments
        const double above = nowDb - p.db, unsure = 1.0 - p.heard / learning;
        if (above < -20.0)
            return p; // not playing
        const double up = 0.1 + 6.0 * unsure, down = 2.0 / 60.0 + unsure; // dB a second
        p.db = (float) juce::jlimit (-80.0, 20.0, above > 0.0 ? juce::jmin (nowDb, p.db + up * stepSeconds) : juce::jmax (nowDb, p.db - down * stepSeconds));
        p.heard = (float) juce::jlimit (stepSeconds, (double) learning, p.heard + stepSeconds * (above > 3.0 ? -5.0 : 1.0));
        return p;
    }

    double coeff = 1.0, power = 0.0;
    int stepLength = 480, untilStep = 480;
};
} // namespace lvas
