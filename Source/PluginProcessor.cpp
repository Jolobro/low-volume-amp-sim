#include "PluginProcessor.h"
#include "PluginEditor.h"

LowVolumeAmpSimProcessor::LowVolumeAmpSimProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::mono(), true)
                          .withOutput ("Output", juce::AudioChannelSet::mono(), true))
{
}

void LowVolumeAmpSimProcessor::prepareToPlay (double, int)
{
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

    // Input and output share the same buffer, so leaving the input channels
    // untouched passes audio through bit-for-bit. Only clear output channels
    // that have no matching input (never the case with the layouts above).
    for (auto ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());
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
