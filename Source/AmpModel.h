#pragma once

#include "Artifacts.h"
#include "Chorus.h"
#include "Drive.h"
#include "Reverb.h"
#include "ToneStack.h"
#include "Tremolo.h"

namespace lvas
{
// Which style of window the amp gets (see AmpLook).
enum class AmpLookType
{
    voxPanel,   // maroon panel, black pointer knobs, brown diamond grille
    voxGreyPanel, // grey panel, the same knobs, black diamond grille (Vox from 1965)
    fenderPanel, // black panel, red knobs, silver grille (1980s)
    blackPanel,  // black panel, numbered black knobs with silver caps, silver cloth (1960s Fender)
    mesaPanel,   // black panel, domed chrome knobs, black grille
    hotRodPanel, // black panel, ivory pointer knobs, aged silver cloth (current Fender)
    rackPanel,   // black rack panel, knobs with red LED readouts, black cabinet cloth (TriAxis)
    jazzPanel,   // slate green and gold panel, black knobs with aluminium caps, black cloth with a white grid (Roland)
    plexiPanel,  // gold panel, black knobs with gold caps, black and white cloth (1960s Marshall)
    goldPanel,   // the same gold panel and knobs, over black cloth (1990s Marshall)
    jcmPanel,    // the same again, with white piping round the cloth (1980s Marshall)
    hiwattPanel, // black panel, white piping and lettering, black knobs, grey salt-and-pepper cloth
    orangePanel, // orange covering, cream panel, black knobs, brown basket weave
    kruegerPanel // black panel with a grey strip, black knobs, over a silver and black weave (Gallien-Krueger on an Ampeg cabinet)
};

// One of an amp's input channels.
struct AmpChannel
{
    juce::String name;    // empty if the amp has only one
    size_t voice = 0;     // into AmpModel::voices
    bool vibrato = false; // goes through the vibrato circuit
    bool reverb = false, tremolo = false; // has the amp's
};

// One of the sets of speakers an amp can have.
struct AmpSpeaker
{
    juce::String name; // empty if the amp has only one
    Voice change;      // what it adds to the voices: nothing for the speaker they were recorded with
};

// An open-backed combo or a closed 4x12, for amps that have the choice. The voices were made with
// one of them, and 'change' is what the other adds.
struct AmpCabinet
{
    bool hasChoice = false, builtClosed = false;
    Voice change;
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
    AmpCabinet cabinet;
    AmpLookType look = AmpLookType::voxPanel;
    int numCones = 1; // 1, 2 or 4 across, drawn behind the grille
    ToneCircuitType toneCircuit = ToneCircuitType::voxTopBoost;
    ToneKnobs toneReference {}; // knob positions that mean "exactly as recorded"
    ArtifactsVoicing artifacts;
    DriveModel drive;
    std::optional<ChorusModel> chorus; // only the Jazz Chorus has one
    std::optional<ReverbModel> reverb; // these are on some of the channels, or all
    std::optional<TremoloModel> tremolo;

    const Voice& voiceOf (int channel) const { return voices[channels[(size_t) channel].voice]; }
    const Voice& mainVoice() const { return voiceOf (0); } // its cuts are the Low Cut / High Cut defaults
    bool hasVibrato() const
    {
        return std::any_of (channels.begin(), channels.end(), [] (const AmpChannel& c) { return c.vibrato; });
    }
    bool hasSpeedAndDepth() const { return hasVibrato() || chorus || tremolo; } // which these effects share
    juce::String depthName() const { return tremolo ? tremolo->knob : juce::String ("Depth"); }
};

juce::Result parseAmpModel (const juce::var& json, AmpModel& out);

// Every amp compiled into the plugin from Amps/*.json, in menu order.
std::vector<AmpModel> loadBuiltInAmps();
} // namespace lvas
