#include "PluginEditor.h"

LowVolumeAmpSimEditor::LowVolumeAmpSimEditor (LowVolumeAmpSimProcessor& p)
    : AudioProcessorEditor (&p)
{
    setSize (400, 200);
}

void LowVolumeAmpSimEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff202124));

    auto area = getLocalBounds().reduced (20);
    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    g.drawText ("Low Volume Amp Sim", area.removeFromTop (40), juce::Justification::centred);

    g.setColour (juce::Colours::lightgrey);
    g.setFont (juce::FontOptions (15.0f));
    g.drawText ("Phase 1: audio passes through unchanged", area, juce::Justification::centred);
}
