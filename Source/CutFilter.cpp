#include "CutFilter.h"

namespace lvas
{
std::vector<Biquad> designCut (BandType type, double hz, int slopeDbPerOct, double proQ, double sampleRate)
{
    if (slopeDbPerOct <= 0)
        return {};

    Voice v;
    Band b;
    b.type = type;
    b.freqHz = juce::jmin (hz, 0.45 * sampleRate);
    b.q = proQ;
    b.slopeDbPerOct = slopeDbPerOct;
    v.bands.push_back (b);
    return designVoice (v, sampleRate);
}

std::vector<Biquad> CutFilter::design (double hz, int slopeDbPerOct) const
{
    return designCut (type, hz, slopeDbPerOct, q, sampleRate);
}

void CutFilter::prepare (double fs, int numChannels, double hz, int slopeDbPerOct, double proQ)
{
    sampleRate = fs;
    q = proQ;
    slope = previousSlope = slopeDbPerOct;
    freq.reset (fs, 0.05);
    freq.setCurrentAndTargetValue (hz);

    const auto sections = design (hz, slope);
    current.assign ((size_t) numChannels, {});
    previous.assign ((size_t) numChannels, {});
    for (auto& c : current)
        c.setSections (sections, 1.0);

    fadeSamples = juce::roundToInt (0.02 * fs);
    fadeRemaining = 0;
}

void CutFilter::setTarget (double hz, int slopeDbPerOct) noexcept
{
    freq.setTargetValue (hz);
    if (slopeDbPerOct != slope)
        startSlopeChange (slopeDbPerOct);
}

void CutFilter::startSlopeChange (int newSlope)
{
    // Runs on the audio thread: a slope change is a rare, deliberate edit, and
    // the few small allocations here are an accepted cost for now.
    std::swap (current, previous);
    previousSlope = slope;
    slope = newSlope;
    const auto sections = design (freq.getCurrentValue(), slope);
    for (auto& c : current)
        c.setSections (sections, 1.0);
    fadeRemaining = fadeSamples;
}

void CutFilter::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    numChannels = juce::jmin (numChannels, (int) current.size());

    for (int start = 0; start < numSamples; start += updateInterval)
    {
        const int n = juce::jmin (updateInterval, numSamples - start);

        if (freq.isSmoothing())
        {
            const double hz = freq.skip (n);
            const auto sections = design (hz, slope);
            for (auto& c : current)
                c.rampTo (sections, n);
            if (fadeRemaining > 0)
            {
                const auto previousSections = design (hz, previousSlope);
                for (auto& c : previous)
                    c.rampTo (previousSections, n);
            }
        }

        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto* data = channels[ch] + start;
            auto& cur = current[(size_t) ch];
            if (fadeRemaining <= 0)
            {
                if (cur.numSections() > 0) // "Off" has no sections: leave the audio untouched
                    for (int i = 0; i < n; ++i)
                        data[i] = (float) cur.processSample (data[i]);
                continue;
            }

            auto& prev = previous[(size_t) ch];
            for (int i = 0; i < n; ++i)
            {
                const double g = 1.0 - double (juce::jmax (0, fadeRemaining - i)) / double (fadeSamples);
                const double x = data[i];
                data[i] = (float) (prev.processSample (x) * (1.0 - g) + cur.processSample (x) * g);
            }
        }

        if (fadeRemaining > 0)
            fadeRemaining = juce::jmax (0, fadeRemaining - n);
    }
}
} // namespace lvas
