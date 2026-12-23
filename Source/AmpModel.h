#pragma once

#include "Artifacts.h"
#include "ToneStack.h"

namespace lvas
{
// Which style of window the amp gets (see AmpLook).
enum class AmpLookType
{
    voxPanel,   // maroon panel, black pointer knobs, brown diamond grille
    fenderPanel, // black panel, red knobs, silver grille (1980s)
    blackPanel,  // black panel, numbered black knobs with silver caps, silver cloth (1960s Fender)
    mesaPanel,   // black panel, domed chrome knobs, black grille
    hotRodPanel, // black panel, ivory pointer knobs, aged silver cloth (current Fender)
    rackPanel,   // black rack panel, knobs with red LED readouts, black cabinet cloth (TriAxis)
    jazzPanel,   // slate green and gold panel, black knobs with aluminium caps, black cloth with a white grid (Roland)
    plexiPanel,  // gold panel, black knobs with gold caps, black and white cloth (1960s Marshall)
    kruegerPanel // black panel with a grey strip, black knobs, over a silver and black weave (Gallien-Krueger on an Ampeg cabinet)
};

// One of an amp's input channels.
struct AmpChannel
{
    juce::String name;    // empty if the amp has only one
    size_t voice = 0;     // into AmpModel::voices
    bool vibrato = false; // goes through the vibrato circuit
};

// One of the sets of speakers an amp can have.
struct AmpSpeaker
{
    juce::String name; // empty if the amp has only one
    Voice change;      // what it adds to the voices: nothing for the speaker they were recorded with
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
    std::vector<AmpSpeaker> speakers; // likewise: at least one, the first is the one recorded, in a fixed order
    AmpLookType look = AmpLookType::voxPanel;
    int numCones = 1; // 1, 2 or 4 across, drawn behind the grille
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
