#include "Vibrato.h"

namespace lvas
{
namespace
{
constexpr double networkHz[] { 1040.0, 4700.0 };
// Read off the published phase and level plots: -90 degrees at about 300 Hz for
// the lower network, and the dip at each centre.
constexpr double networkQ = 0.25, networkCentreGain = 0.75;

// Two equal real poles, which follow the published bass curve: -12 dB at 100 Hz
// and -5 dB at 200 Hz.
constexpr double highPassHz = 166.0;

// Each of these parts takes away some level. These gains put it back, so a guitar
// is on average as loud as on the Normal channel (worked out with the weighting
// in Tools/derive_channel.py).
constexpr double highPassMakeUp = 1.288; // 2.2 dB
constexpr double vibratoMakeUp = 1.409;  // 3.0 dB
constexpr double tremoloMakeUp = 1.102;  // 0.8 dB
} // namespace

Biquad VibratoStage::designHighPass (double fs)
{
    const double w = juce::MathConstants<double>::twoPi * highPassHz;
    return matchSection ({ highPassMakeUp, 0.0, 0.0, 1.0, 2.0 * w, w * w, highPassHz }, fs);
}

Biquad VibratoStage::designNetwork (int index, double fs) noexcept
{
    const double k = std::tan (juce::MathConstants<double>::pi * networkHz[index] / fs);
    const double middle = k / networkQ, norm = 1.0 / (1.0 + middle + k * k);
    Biquad b;
    b.b0 = (1.0 - networkCentreGain * middle + k * k) * norm;
    b.b1 = b.a1 = 2.0 * (k * k - 1.0) * norm;
    b.b2 = (1.0 + networkCentreGain * middle + k * k) * norm;
    b.a2 = (1.0 - middle + k * k) * norm;
    return b;
}

void VibratoStage::prepare (double fs, int numChannels, bool engaged, const VibratoSettings& s)
{
    sampleRate = fs;
    Channel c;
    c.lower.c = designNetwork (0, fs);
    c.upper.c = designNetwork (1, fs);
    c.highPass.c = designHighPass (fs);
    state.assign ((size_t) numChannels, c);
    for (auto* mix : { &engagedMix, &vibratoMix, &tremoloMix, &bothMix })
        mix->reset (fs, 0.03);
    glide = 1.0 - std::exp (-1.0 / (0.02 * fs));
    jumpTo (engaged, s);
}

void VibratoStage::clear() noexcept
{
    for (auto& c : state)
        for (auto* f : { &c.lower, &c.upper, &c.highPass })
            f->s1 = f->s2 = 0.0;
}

void VibratoStage::jumpTo (bool engaged, const VibratoSettings& s) noexcept
{
    clear();
    phase = 0.0;
    speed = speedTarget = s.speedHz;
    depth = depthTarget = s.depth;
    engagedMix.setCurrentAndTargetValue (engaged ? 1.0 : 0.0);
    vibratoMix.setCurrentAndTargetValue (s.mode == VibratoMode::vibrato ? 1.0 : 0.0);
    tremoloMix.setCurrentAndTargetValue (s.mode == VibratoMode::tremolo ? 1.0 : 0.0);
    bothMix.setCurrentAndTargetValue (s.mode == VibratoMode::both ? 1.0 : 0.0);
}

void VibratoStage::setTarget (bool engaged, const VibratoSettings& s) noexcept
{
    if (engaged && ! engagedMix.isSmoothing() && engagedMix.getCurrentValue() < 0.5)
        jumpTo (false, s); // it was idle: start clean
    engagedMix.setTargetValue (engaged ? 1.0 : 0.0);
    vibratoMix.setTargetValue (s.mode == VibratoMode::vibrato ? 1.0 : 0.0);
    tremoloMix.setTargetValue (s.mode == VibratoMode::tremolo ? 1.0 : 0.0);
    bothMix.setTargetValue (s.mode == VibratoMode::both ? 1.0 : 0.0);
    speedTarget = s.speedHz;
    depthTarget = s.depth;
}

void VibratoStage::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    if (! engagedMix.isSmoothing() && juce::exactlyEqual (engagedMix.getCurrentValue(), 0.0))
        return;

    numChannels = juce::jmin (numChannels, (int) state.size());
    for (int i = 0; i < numSamples; ++i)
    {
        speed += glide * (speedTarget - speed);
        depth += glide * (depthTarget - depth);
        phase += speed / sampleRate;
        phase -= std::floor (phase);
        const double swing = 0.5 * depth * std::sin (juce::MathConstants<double>::twoPi * phase);

        const double engaged = softFade (engagedMix.getNextValue()), vibrato = softFade (vibratoMix.getNextValue()), tremolo = softFade (tremoloMix.getNextValue()),
                     both = softFade (bothMix.getNextValue());
        const double towardsUpper = 0.5 + swing;

        // Tremolo falls to (1 - depth) of its peak, and keeps the same average power.
        const double middle = 1.0 - 0.5 * depth;
        const double tremoloGain = (middle + swing) / std::sqrt (middle * middle + 0.125 * depth * depth);

        const double vibratoGain = vibratoMakeUp * (vibrato + both * tremoloGain);
        const double lowerGain = vibratoGain * (1.0 - towardsUpper);
        const double upperGain = vibratoGain * towardsUpper + tremolo * tremoloMakeUp * tremoloGain;
        const double plainGain = 1.0 - vibrato - tremolo - both;

        for (int ch = 0; ch < numChannels; ++ch)
        {
            auto& s = state[(size_t) ch];
            const double x = channels[ch][i];
            const double wet = s.highPass.process (plainGain * x + lowerGain * s.lower.process (x) + upperGain * s.upper.process (x));
            channels[ch][i] = (float) (x + engaged * (wet - x));
        }
    }
}
} // namespace lvas
