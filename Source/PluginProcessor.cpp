#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
int slopeIndex (int dbPerOct)
{
    const auto& choices = LowVolumeAmpSimProcessor::slopeChoices;
    const auto it = std::find (choices.begin(), choices.end(), dbPerOct);
    jassert (it != choices.end()); // the amp's own cut slope isn't in the menu
    return it != choices.end() ? (int) (it - choices.begin()) : 0;
}

int slopeFromIndex (float index) noexcept
{
    const auto& choices = LowVolumeAmpSimProcessor::slopeChoices;
    return choices[(size_t) juce::jlimit (0, (int) choices.size() - 1, juce::roundToInt (index))];
}
} // namespace

LowVolumeAmpSimProcessor::LowVolumeAmpSimProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::mono(), true)
                          .withOutput ("Output", juce::AudioChannelSet::mono(), true)),
      amps (lvas::loadBuiltInAmps()),
      state (*this, nullptr, "LowVolumeAmpSim", createLayout (amps)),
      settings (amps.size())
{
    jassert (! amps.empty());
    ampParam = state.getRawParameterValue (ampParamId);
    sensitivityParam = state.getRawParameterValue (sensitivityId);
    for (const auto& amp : amps)
    {
        const auto ids = paramIds (amp);
        AmpParams p;
        for (size_t i = 0; i < lvas::numToneKnobs; ++i)
            p.tone[i] = state.getRawParameterValue (ids.tone[i]);
        p.volume = state.getRawParameterValue (ids.volume);
        p.artifacts = state.getRawParameterValue (ids.artifacts);
        p.lowCutFreq = state.getRawParameterValue (ids.lowCutFreq);
        p.lowCutSlope = state.getRawParameterValue (ids.lowCutSlope);
        p.highCutFreq = state.getRawParameterValue (ids.highCutFreq);
        p.highCutSlope = state.getRawParameterValue (ids.highCutSlope);
        p.channel = state.getRawParameterValue (ids.channel); // null for parameters that don't exist
        p.vibratoMode = state.getRawParameterValue (ids.vibratoMode);
        p.vibratoSpeed = state.getRawParameterValue (ids.vibratoSpeed);
        p.vibratoDepth = state.getRawParameterValue (ids.vibratoDepth);
        params.push_back (p);
    }
}

juce::StringArray LowVolumeAmpSimProcessor::slopeNames()
{
    juce::StringArray names;
    for (auto s : slopeChoices)
        names.add (s == 0 ? juce::String ("Off") : juce::String (s) + " dB/oct");
    return names;
}

LowVolumeAmpSimProcessor::AmpParamIds LowVolumeAmpSimProcessor::paramIds (const lvas::AmpModel& amp)
{
    // The AC30 came first, so its IDs have no prefix: changing them would lose
    // the settings in saved projects.
    auto id = [&] (const juce::String& name) { return amp.id == "ac30" ? name : amp.id + "_" + name; };

    AmpParamIds ids;
    const auto names = lvas::toneKnobNames (amp.toneCircuit);
    for (size_t i = 0; i < lvas::numToneKnobs; ++i)
        ids.tone[i] = id (juce::String (names[i]).toLowerCase());
    ids.artifacts = id ("artifacts");
    ids.volume = id ("volume");
    ids.lowCutFreq = id ("lowCutFreq");
    ids.lowCutSlope = id ("lowCutSlope");
    ids.highCutFreq = id ("highCutFreq");
    ids.highCutSlope = id ("highCutSlope");
    ids.channel = id ("channel");
    ids.vibratoMode = id ("vibratoMode");
    ids.vibratoSpeed = id ("vibratoSpeed");
    ids.vibratoDepth = id ("vibratoDepth");
    return ids;
}

juce::AudioProcessorValueTreeState::ParameterLayout LowVolumeAmpSimProcessor::createLayout (const std::vector<lvas::AmpModel>& amps)
{
    auto hzRange = [] (float lo, float hi, float centre)
    {
        juce::NormalisableRange<float> r (lo, hi);
        r.setSkewForCentre (centre);
        return r;
    };
    auto hzAttrs = juce::AudioParameterFloatAttributes()
                       .withLabel ("Hz")
                       .withStringFromValueFunction ([] (float v, int)
                           { return v < 1000.0f ? juce::String (juce::roundToInt (v)) + " Hz"
                                                : juce::String (v / 1000.0f, 2) + " kHz"; })
                       .withValueFromStringFunction ([] (const juce::String& text)
                           { return text.getFloatValue() * (text.containsIgnoreCase ("k") ? 1000.0f : 1.0f); });
    auto knobAttrs = juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1); });

    juce::NormalisableRange<float> volumeRange (volumeOffDb, volumeMaxDb);
    volumeRange.setSkewForCentre (0.0f);
    auto volumeAttrs = juce::AudioParameterFloatAttributes()
                           .withLabel ("dB")
                           .withStringFromValueFunction ([] (float v, int)
                               { return v <= volumeOffDb ? juce::String ("Off")
                                                         : (v > 0.04f ? "+" : "") + juce::String (std::abs (v) < 0.05f ? 0.0f : v, 1) + " dB"; })
                           .withValueFromStringFunction ([] (const juce::String& text)
                               { return text.trim().equalsIgnoreCase ("off") ? volumeOffDb : text.getFloatValue(); });

    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    juce::StringArray ampNames;
    for (const auto& amp : amps)
        ampNames.add (amp.name);

    // Version hints mark when a parameter was added (1 cuts, 2 AC30 tone, 3 amp
    // choice and Deluxe 85, 4 Artifacts,
    // 5 Master, 6 channels and vibrato), so hosts keep earlier ones in order.
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ampParamId, 3 }, "Amp", ampNames, 0));
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { sensitivityId, 4 }, "Sensitivity",
                                                             juce::NormalisableRange<float> (-24.0f, 24.0f), 0.0f,
                                                             juce::AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (
                                                                 [] (float v, int) { return (v > 0.04f ? "+" : "") + juce::String (v, 1) + " dB"; })));

    for (const auto& amp : amps)
    {
        const auto ids = paramIds (amp);
        const auto prefix = amp.name + " ";
        const bool first = amp.id == "ac30";
        const int cutHint = first ? 1 : 3, toneHint = first ? 2 : 3;

        // Defaults are the main voice's own cuts and the tone reference, so a
        // fresh instance reproduces that curve exactly.
        const auto* lc = lvas::findCut (amp.mainVoice(), lvas::BandType::lowCut);
        const auto* hc = lvas::findCut (amp.mainVoice(), lvas::BandType::highCut);

        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { ids.lowCutFreq, cutHint }, prefix + "Low Cut",
                                                                 hzRange (20.0f, 600.0f, 120.0f),
                                                                 lc != nullptr ? (float) lc->freqHz : 80.0f, hzAttrs));
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids.lowCutSlope, cutHint }, prefix + "Low Cut Slope",
                                                                  slopeNames(), lc != nullptr ? slopeIndex (lc->slopeDbPerOct) : 0));
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { ids.highCutFreq, cutHint }, prefix + "High Cut",
                                                                 hzRange (1000.0f, 20000.0f, 6000.0f),
                                                                 hc != nullptr ? (float) hc->freqHz : 12000.0f, hzAttrs));
        layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids.highCutSlope, cutHint }, prefix + "High Cut Slope",
                                                                  slopeNames(), hc != nullptr ? slopeIndex (hc->slopeDbPerOct) : 0));

        const auto knobNames = lvas::toneKnobNames (amp.toneCircuit);
        for (size_t i = 0; i < lvas::numToneKnobs; ++i)
            layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { ids.tone[i], toneHint }, prefix + knobNames[i],
                                                                     juce::NormalisableRange<float> (0.0f, 10.0f),
                                                                     (float) (amp.toneReference[i] * 10.0), knobAttrs));

        // Off by default: at 0 the stage leaves the audio untouched.
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { ids.artifacts, 4 }, prefix + "Artifacts",
                                                                 juce::NormalisableRange<float> (0.0f, 10.0f), 0.0f, knobAttrs));

        // 0 dB sits at the middle of the knob. Per amp, so amps can be balanced.
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { ids.volume, 5 }, prefix + "Master",
                                                                 volumeRange, 0.0f, volumeAttrs));

        if (amp.channels.size() > 1)
        {
            juce::StringArray names;
            for (const auto& c : amp.channels)
                names.add (c.name);
            layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids.channel, 6 }, prefix + "Channel", names, 0));
        }
        if (amp.hasVibrato())
        {
            layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids.vibratoMode, 6 }, prefix + "Vibrato Effect",
                                                                      vibratoModeNames(), 0));
            // The real amp runs from 4 to 12 Hz. This goes slower, with 4 Hz at the middle.
            juce::NormalisableRange<float> speedRange (0.5f, 12.0f);
            speedRange.setSkewForCentre (4.0f);
            layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { ids.vibratoSpeed, 6 }, prefix + "Vibrato Speed",
                                                                     speedRange, 6.0f,
                                                                     juce::AudioParameterFloatAttributes().withLabel ("Hz").withStringFromValueFunction (
                                                                         [] (float v, int) { return juce::String (v, 1) + " Hz"; })));
            layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { ids.vibratoDepth, 6 }, prefix + "Vibrato Depth",
                                                                     juce::NormalisableRange<float> (0.0f, 10.0f), 7.0f, knobAttrs));
        }
    }
    return layout;
}

int LowVolumeAmpSimProcessor::getSelectedAmp() const noexcept
{
    return juce::jlimit (0, (int) amps.size() - 1, juce::roundToInt (ampParam->load()));
}

lvas::AmpSettings LowVolumeAmpSimProcessor::readSettings (size_t ampIndex) const noexcept
{
    const auto& p = params[ampIndex];
    lvas::AmpSettings s;
    if (p.channel != nullptr)
        s.channel = juce::jlimit (0, (int) amps[ampIndex].channels.size() - 1, juce::roundToInt (p.channel->load()));
    if (p.vibratoMode != nullptr)
    {
        s.vibrato.mode = (lvas::VibratoMode) juce::jlimit (0, 3, juce::roundToInt (p.vibratoMode->load()));
        s.vibrato.speedHz = p.vibratoSpeed->load();
        s.vibrato.depth = p.vibratoDepth->load() / 10.0;
    }
    for (size_t k = 0; k < lvas::numToneKnobs; ++k)
        s.tone[k] = p.tone[k]->load() / 10.0;
    s.artifacts = p.artifacts->load() / 10.0;
    s.sensitivityDb = sensitivityParam->load();
    s.lowCutHz = p.lowCutFreq->load();
    s.lowCutSlope = slopeFromIndex (p.lowCutSlope->load());
    s.highCutHz = p.highCutFreq->load();
    s.highCutSlope = slopeFromIndex (p.highCutSlope->load());

    // The knob's curve can land a hair off 0 dB; make that exactly no change.
    const double volumeDb = p.volume->load();
    s.volume = std::abs (volumeDb) < 0.001 ? 1.0 : juce::Decibels::decibelsToGain (volumeDb, (double) volumeOffDb);
    return s;
}

void LowVolumeAmpSimProcessor::readAllSettings() noexcept
{
    for (size_t i = 0; i < params.size(); ++i)
        settings[i] = readSettings (i);
}

void LowVolumeAmpSimProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    readAllSettings();
    selector.prepare (amps, sampleRate, samplesPerBlock, juce::jmax (1, getTotalNumInputChannels()), getSelectedAmp(), settings);
}

// Mono in / mono out is the main layout (per the plan). Stereo in / stereo out
// is also allowed so the plugin loads on stereo tracks; each channel is
// processed the same way.
bool LowVolumeAmpSimProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in  = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();

    if (in != out)
        return false;

    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void LowVolumeAmpSimProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();

    for (auto ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);

    inputTap.push (buffer, getTotalNumInputChannels(), numSamples);

    readAllSettings();
    selector.process (buffer.getArrayOfWritePointers(), getTotalNumInputChannels(), numSamples, getSelectedAmp(), settings);
    outputTap.push (buffer, getTotalNumInputChannels(), numSamples);

    const auto& artifacts = selector.getArtifacts();
    meterLevelDb.store ((float) artifacts.getLevelDb(), std::memory_order_relaxed);
    meterGainDb.store ((float) artifacts.getGainDb(), std::memory_order_relaxed);
}

void LowVolumeAmpSimProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = state.copyState().createXml())
        copyXmlToBinary (*xml, dest);
}

void LowVolumeAmpSimProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (state.state.getType()))
            state.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* LowVolumeAmpSimProcessor::createEditor()
{
    return new LowVolumeAmpSimEditor (*this);
}

// Entry point JUCE uses to create the plugin.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new LowVolumeAmpSimProcessor();
}
