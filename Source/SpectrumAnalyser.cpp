#include "SpectrumAnalyser.h"

void SpectrumAnalyser::prepare (double sampleRate)
{
    // About 170 ms of sound, whatever the rate: fine enough to separate low notes.
    fs = sampleRate;
    const int order = juce::jlimit (12, 15, juce::roundToInt (std::log2 (0.17 * fs)));
    size = 1 << order;
    fft = std::make_unique<juce::dsp::FFT> (order);
    window.resize ((size_t) size);
    for (int i = 0; i < size; ++i) // Hann, scaled so a full-scale sine reads 0 dB
        window[(size_t) i] = (float) ((1.0 - std::cos (juce::MathConstants<double>::twoPi * i / size)) * 2.0 / size);
    ring.assign ((size_t) size, 0.0f);
    work.assign ((size_t) size * 2, 0.0f);
    ringPosition = 0;
}

float SpectrumAnalyser::measure (float hz, float previousHz, float nextHz) const
{
    const float binHz = (float) (fs / size);
    const int last = size / 2 - 1;
    const float bin = hz / binHz;
    const float from = 0.5f * (previousHz + hz) / binHz, to = 0.5f * (hz + nextHz) / binHz;
    if (bin >= (float) last)
        return -200.0f;

    auto db = [this] (int i) { return 20.0f * std::log10 (work[(size_t) i] + 1.0e-10f); };
    if (to - from > 1.0f) // several bins share this point: show the loudest
    {
        float top = -200.0f;
        for (int i = (int) std::ceil (from); i <= juce::jmin (last, (int) to); ++i)
            top = juce::jmax (top, db (i));
        return top;
    }

    // Several points share a bin: a smooth curve through the bins around it.
    const int i = juce::jlimit (1, last - 2, (int) bin);
    const float t = bin - (float) i;
    const float a = db (i - 1), b = db (i), c = db (i + 1), d = db (i + 2);
    return b + 0.5f * t * (c - a + t * (2.0f * a - 5.0f * b + 4.0f * c - d + t * (3.0f * (b - c) + d - a)));
}

bool SpectrumAnalyser::update (SignalTap& tap, double sampleRate, const std::vector<float>& hzAtPoint)
{
    if (! juce::approximatelyEqual (sampleRate, fs))
        prepare (sampleRate);
    if (levels.size() != hzAtPoint.size())
        levels.assign (hzAtPoint.size(), floorDb);

    const int arrived = tap.pull ([this] (float x)
    {
        ring[(size_t) ringPosition] = x;
        ringPosition = (ringPosition + 1) % size;
    });

    if (arrived > 0)
    {
        for (int i = 0; i < size; ++i)
            work[(size_t) i] = ring[(size_t) ((ringPosition + i) % size)] * window[(size_t) i];
        std::fill (work.begin() + size, work.end(), 0.0f);
        fft->performFrequencyOnlyForwardTransform (work.data(), true);
    }

    bool visible = false;
    for (size_t i = 0; i < levels.size(); ++i)
    {
        float now = -200.0f; // nothing arrived: the host has stopped, so fall away
        if (arrived > 0)
        {
            const float hz = hzAtPoint[i];
            now = measure (hz, hzAtPoint[i > 0 ? i - 1 : 0], hzAtPoint[juce::jmin (i + 1, levels.size() - 1)])
                  + tiltDbPerOctave * std::log2 (hz / 1000.0f);
        }
        auto& level = levels[i];
        visible = visible || level > floorDb;
        level = now > level ? level + 0.7f * (now - level)
                            : juce::jmax (now, level - 1.2f, floorDb - 1.0f); // 36 dB a second
        visible = visible || level > floorDb;
    }
    return visible;
}
