#pragma once

#include <juce_core/juce_core.h>

// How loud the playing gets: the loudest it has been over about 0.4 s. Drive needs it to keep its loudness, because an amp
// that has run out can't get any louder: the hotter the guitar, the more a clean one would have.
//
// It's a fact about the guitar and the interface, not about the moment, so it holds still while you play. It goes up as
// soon as something louder comes, and down so slowly (2 dB a minute, and only while you play) that nobody hears it.
namespace lvas
{
// What a guitar whose DI peaks at -12 dBFS reads, as the plugin asks for. This is where it starts.
constexpr double typicalPlayingDb = -26.5;

class PlayingLevel
{
public:
    void prepare (double newRate) noexcept
    {
        sampleRate = newRate;
        coeff = 1.0 - std::exp (-1.0 / (0.4 * newRate));
        power = 0.0;
    }

    // Takes the reading so far, in dB, and gives the new one.
    double process (const float* const* channels, int numChannels, int numSamples, double heldDb) noexcept
    {
        double loudest = 0.0;
        for (int i = 0; i < numSamples; ++i)
        {
            double x = 0.0;
            for (int ch = 0; ch < numChannels; ++ch)
                x = juce::jmax (x, juce::square ((double) channels[ch][i]));
            power += coeff * (x - power);
            loudest = juce::jmax (loudest, power);
        }
        if (! std::isfinite (power))
        {
            power = 0.0;
            return heldDb;
        }
        const double now = 10.0 * std::log10 (loudest + 1.0e-12);
        if (now > heldDb - 20.0) // still playing
            heldDb -= 2.0 / 60.0 * numSamples / sampleRate;
        return juce::jlimit (-80.0, 20.0, juce::jmax (heldDb, now));
    }

private:
    double sampleRate = 48000.0, coeff = 1.0, power = 0.0;
};
} // namespace lvas
