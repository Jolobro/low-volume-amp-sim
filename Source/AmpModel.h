#pragma once

#include "Artifacts.h"
#include "ToneStack.h"

namespace lvas
{
// Which style of window the amp gets (see AmpLook).
enum class AmpLookType
{
    voxPanel,   // maroon panel, black pointer knobs, brown diamond grille
    fenderPanel // black panel, red knobs, silver grille
};

// One of an amp's input channels.
struct AmpChannel
{
    juce::String name;                            // empty if the amp has only one
    size_t voice = 0;                             // into AmpModel::voices
    std::array<bool, numToneKnobs> knobActive {}; // tone knobs that are in this channel's path
    bool vibrato = false;                         // goes through the vibrato circuit
};

// One amp, as described by its JSON file in Amps/.
struct AmpModel
{
    juce::String id, name;
    int order = 0; // position in the Amp menu. Never change it once released:
                   // saved projects and automation refer to it.
    std::vector<Voice> voices;
    std::vector<AmpChannel> channels; // at least one; the first is the default, and their
                                      // order is fixed once released, like 'order'
    AmpLookType look = AmpLookType::voxPanel;
    ToneCircuitType toneCircuit = ToneCircuitType::voxTopBoost;
    ToneKnobs toneReference {}; // knob positions that mean "exactly as recorded"
    ArtifactsVoicing artifacts;

    const Voice& voiceOf (int channel) const { return voices[channels[(size_t) channel].voice]; }
    const Voice& mainVoice() const { return voiceOf (0); } // its cuts are the Low Cut / High Cut defaults
    bool hasVibrato() const
    {
        return std::any_of (channels.begin(), channels.end(), [] (const AmpChannel& c) { return c.vibrato; });
    }
};

juce::Result parseAmpModel (const juce::var& json, AmpModel& out);

// Every amp compiled into the plugin from Amps/*.json, in menu order.
std::vector<AmpModel> loadBuiltInAmps();
} // namespace lvas
