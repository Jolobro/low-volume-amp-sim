#include "AmpEngine.h"

namespace lvas
{
namespace
{
// Knobs that aren't in a channel's path stay at the reference, where they do nothing.
ToneKnobs activeKnobs (const AmpChannel& channel, const ToneKnobs& knobs, const ToneKnobs& reference) noexcept
{
    auto out = knobs;
    for (size_t i = 0; i < numToneKnobs; ++i)
        if (! channel.knobActive[i])
            out[i] = reference[i];
    return out;
}
} // namespace

std::vector<Biquad> designEqCurve (const AmpModel& amp, const AmpSettings& s, double fs)
{
    const auto& channel = amp.channels[(size_t) s.channel];
    ToneStage tone;
    tone.prepare (fs, 1, amp.toneCircuit, amp.toneReference, activeKnobs (channel, s.tone, amp.toneReference));
    auto all = tone.getSections();

    auto add = [&all] (const std::vector<Biquad>& more) { all.insert (all.end(), more.begin(), more.end()); };
    if (channel.vibrato)
        add ({ VibratoStage::designHighPass (fs) });
    add (designVoice (withoutCuts (amp.voiceOf (s.channel)), fs));

    const auto* lc = findCut (amp.mainVoice(), BandType::lowCut);
    const auto* hc = findCut (amp.mainVoice(), BandType::highCut);
    add (designCut (BandType::lowCut, s.lowCutHz, s.lowCutSlope, lc != nullptr ? lc->q : 1.0, fs));
    add (designCut (BandType::highCut, s.highCutHz, s.highCutSlope, hc != nullptr ? hc->q : 1.0, fs));
    return all;
}

AmpSettings defaultSettings (const AmpModel& amp)
{
    AmpSettings s;
    s.tone = amp.toneReference;
    if (const auto* c = findCut (amp.mainVoice(), BandType::lowCut))  { s.lowCutHz = c->freqHz;  s.lowCutSlope = c->slopeDbPerOct; }
    if (const auto* c = findCut (amp.mainVoice(), BandType::highCut)) { s.highCutHz = c->freqHz; s.highCutSlope = c->slopeDbPerOct; }
    return s;
}

void AmpEngine::prepare (const AmpModel& amp, double fs, int numChannels, const AmpSettings& s)
{
    sampleRate = fs;
    channelCount = numChannels;

    inputs = amp.channels;
    toneReference = amp.toneReference;

    vibrato.prepare (fs, numChannels, inputs[(size_t) s.channel].vibrato, s.vibrato);
    tone.prepare (fs, numChannels, amp.toneCircuit, amp.toneReference, toneFor (s));
    artifacts.prepare (fs, numChannels, amp.artifacts, s.artifacts, s.sensitivityDb);

    // The voices' own cuts are replaced by the adjustable Low Cut / High Cut.
    voices.clear();
    for (size_t v = 0; v < amp.voices.size(); ++v)
    {
        const auto sections = designVoice (withoutCuts (amp.voices[v]), fs);
        RunningVoice running;
        running.chains.assign ((size_t) numChannels, {});
        for (auto& c : running.chains)
            c.setSections (sections, juce::Decibels::decibelsToGain (amp.voices[v].outputGainDb));
        running.mix.reset (fs, 0.03);
        running.mix.setCurrentAndTargetValue (inputs[(size_t) s.channel].voice == v ? 1.0 : 0.0);
        voices.push_back (std::move (running));
    }

    const auto* lc = findCut (amp.mainVoice(), BandType::lowCut);
    const auto* hc = findCut (amp.mainVoice(), BandType::highCut);
    volumeCoeff = 1.0 - std::exp (-1.0 / (0.01 * fs));
    volume = volumeA = s.volume;
    lowCutQ = lc != nullptr ? lc->q : 1.0;
    highCutQ = hc != nullptr ? hc->q : 1.0;
    prepareCuts (s);
}

ToneKnobs AmpEngine::toneFor (const AmpSettings& s) const noexcept
{
    return activeKnobs (inputs[(size_t) s.channel], s.tone, toneReference);
}

void AmpEngine::prepareCuts (const AmpSettings& s)
{
    lowCut.prepare (sampleRate, channelCount, s.lowCutHz, s.lowCutSlope, lowCutQ);
    highCut.prepare (sampleRate, channelCount, s.highCutHz, s.highCutSlope, highCutQ);
}

void AmpEngine::restart (const AmpSettings& s)
{
    // Runs on the audio thread. Like a slope change in CutFilter, preparing the
    // cuts makes a few small allocations: accepted for a rare, deliberate edit.
    vibrato.jumpTo (inputs[(size_t) s.channel].vibrato, s.vibrato);
    tone.jumpTo (toneFor (s));
    artifacts.jumpTo (s.artifacts, s.sensitivityDb);
    for (size_t v = 0; v < voices.size(); ++v)
    {
        for (auto& c : voices[v].chains)
            c.reset();
        voices[v].mix.setCurrentAndTargetValue (inputs[(size_t) s.channel].voice == v ? 1.0 : 0.0);
    }
    volume = volumeA = s.volume;
    prepareCuts (s);
}

void AmpEngine::process (float* const* channels, int numChannels, int numSamples, const AmpSettings& s) noexcept
{
    numChannels = juce::jmin (numChannels, channelCount, 2);

    const auto& input = inputs[(size_t) s.channel];
    vibrato.setTarget (input.vibrato, s.vibrato);
    vibrato.process (channels, numChannels, numSamples);

    tone.setTarget (toneFor (s));
    tone.process (channels, numChannels, numSamples);

    artifacts.setTarget (s.artifacts, s.sensitivityDb);
    artifacts.process (channels, numChannels, numSamples);

    for (size_t v = 0; v < voices.size(); ++v)
        voices[v].mix.setTargetValue (input.voice == v ? 1.0 : 0.0);
    for (int i = 0; i < numSamples; ++i)
    {
        std::array<double, 2> out {};
        for (auto& voice : voices)
        {
            const double mix = voice.mix.getNextValue();
            for (int ch = 0; ch < numChannels; ++ch)
                out[(size_t) ch] += mix * voice.chains[(size_t) ch].processSample (channels[ch][i]);
        }
        for (int ch = 0; ch < numChannels; ++ch)
            channels[ch][i] = (float) out[(size_t) ch];
    }

    lowCut.setTarget (s.lowCutHz, s.lowCutSlope);
    highCut.setTarget (s.highCutHz, s.highCutSlope);
    lowCut.process (channels, numChannels, numSamples);
    highCut.process (channels, numChannels, numSamples);

    if (juce::exactlyEqual (volume, 1.0) && juce::exactlyEqual (volumeA, 1.0) && juce::exactlyEqual (s.volume, 1.0))
        return; // 0 dB: nothing to do
    for (int i = 0; i < numSamples; ++i)
    {
        volumeA += volumeCoeff * (s.volume - volumeA);
        volume += volumeCoeff * (volumeA - volume);
        if (std::abs (s.volume - volumeA) < 1.0e-7 && std::abs (s.volume - volume) < 1.0e-7)
            volume = volumeA = s.volume;
        for (int ch = 0; ch < numChannels; ++ch)
            channels[ch][i] = (float) (channels[ch][i] * volume);
    }
}

// ---- AmpSelector -------------------------------------------------------------------

void AmpSelector::prepare (const std::vector<AmpModel>& amps, double fs, int maxBlock, int numChannels,
                           int selected, const std::vector<AmpSettings>& settings)
{
    engines = std::vector<AmpEngine> (amps.size());
    for (size_t i = 0; i < amps.size(); ++i)
        engines[i].prepare (amps[i], fs, numChannels, settings[i]);

    outgoing.setSize (numChannels, juce::jmax (1, maxBlock));
    current = previous = selected;
    fadeSamples = juce::roundToInt (0.04 * fs);
    fadeRemaining = 0;
}

void AmpSelector::process (float* const* channels, int numChannels, int numSamples,
                           int selected, const std::vector<AmpSettings>& settings) noexcept
{
    numChannels = juce::jmin (numChannels, outgoing.getNumChannels());

    // Work in pieces no longer than the buffer: hosts may exceed the announced
    // block size.
    for (int start = 0; start < numSamples; start += outgoing.getNumSamples())
    {
        const int n = juce::jmin (outgoing.getNumSamples(), numSamples - start);
        std::array<float*, 2> data {};
        for (int ch = 0; ch < juce::jmin (numChannels, 2); ++ch)
            data[(size_t) ch] = channels[ch] + start;

        // A switch during a fade waits for that fade to finish.
        if (selected != current && fadeRemaining == 0)
        {
            previous = current;
            current = selected;
            engines[(size_t) current].restart (settings[(size_t) current]);
            fadeRemaining = fadeSamples;
        }

        const bool fading = fadeRemaining > 0;
        if (fading)
        {
            for (int ch = 0; ch < numChannels; ++ch)
                outgoing.copyFrom (ch, 0, data[(size_t) ch], n);
            engines[(size_t) previous].process (outgoing.getArrayOfWritePointers(), numChannels, n, settings[(size_t) previous]);
        }

        engines[(size_t) current].process (data.data(), numChannels, n, settings[(size_t) current]);

        if (fading)
        {
            for (int i = 0; i < n; ++i)
            {
                // Smoothstep, so the fade has no corners.
                const double t = 1.0 - double (juce::jmax (0, fadeRemaining - i)) / double (fadeSamples);
                const auto g = (float) (t * t * (3.0 - 2.0 * t));
                for (int ch = 0; ch < numChannels; ++ch)
                {
                    const float old = outgoing.getSample (ch, i);
                    data[(size_t) ch][i] = old + (data[(size_t) ch][i] - old) * g;
                }
            }
            fadeRemaining = juce::jmax (0, fadeRemaining - n);
        }
    }
}
} // namespace lvas
