#pragma once

#include "PluginProcessor.h"

class LowVolumeAmpSimEditor final : public juce::AudioProcessorEditor
{
public:
    explicit LowVolumeAmpSimEditor (LowVolumeAmpSimProcessor&);

    void paint (juce::Graphics&) override;
    void resized() override {}

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LowVolumeAmpSimEditor)
};
