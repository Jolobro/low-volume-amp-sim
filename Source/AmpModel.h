#pragma once

#include "Artifacts.h"
#include "Chorus.h"
#include "Drive.h"
#include "Reverb.h"
#include "Special.h"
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
    kruegerPanel, // black panel with a grey strip, black knobs, over a silver and black weave (Gallien-Krueger on an Ampeg cabinet)
    // The made-up amps, each with a picture instead of a cloth: see Scenes.h.
    skywavePanel, // mint panel with an amber tuning dial, teal knobs in coloured rings, northern lights (Skywave Receiver)
    hadalPanel,   // deep blue panel with a depth gauge, brass portholes for knobs, an ocean trench (Hadal Lantern)
    calderaPanel, // iron panel with a crack of lava across it, knobs whose rings heat up, a volcano (Caldera Forge)
    vacancyPanel, // cream panel with a road across it, turquoise knobs in neon rings, a desert motel (Vacancy Motel)
    substationPanel, // concrete grey panel with warning stripes, ribbed insulators for knobs, a storm over a substation (Substation 8)
    rollerrinkPanel, // brown panel with a 1970s rainbow across it, skate wheels for knobs, a rink under a mirror ball (Roller Rink)
    henhousePanel, // whitewashed panel with a gingham strip, fried eggs for knobs, a barn in the morning (Hen House)
    seancePanel, // dark red panel with a spirit board's letters across it, crystal balls for knobs, a haunted parlour (Whispering Parlour)
    satellitePanel, // white panel with a failing trace across it, knobs in rings of lights, a wreck in orbit (Derelict Satellite)
    insertcoinPanel // grey panel with a score across it, everything in pixels (Insert Coin)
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
    // Where these are when the amp is first chosen: the knobs 0 to 1, and whether its chorus is on. All but the made-up amps
    // start with everything off. Not in defaultSettings(), which is the clean amp.
    double startDrive = 0.0, startReverb = 0.0, startTremolo = 0.0;
    bool startChorus = false;
    juce::String group; // its heading in the amp menu. Empty for the real amps, which are grouped by maker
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
    std::vector<SpecialModel> specials; // at most maxSpecials, and not with any of the effects above but the reverb
    bool hasSpeedAndDepth() const { return hasVibrato() || chorus || tremolo; } // which these effects share
    juce::String depthName() const { return tremolo ? tremolo->knob : juce::String ("Depth"); }
};

juce::Result parseAmpModel (const juce::var& json, AmpModel& out);

// Every amp compiled into the plugin from Amps/*.json, in menu order.
std::vector<AmpModel> loadBuiltInAmps();
} // namespace lvas
