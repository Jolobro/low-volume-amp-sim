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

// One amp, as described by its JSON file in Amps/.
struct AmpModel
{
    juce::String id, name;
    int order = 0; // position in the Amp menu. Never change it once released:
                   // saved projects and automation refer to it.
    Voice real, refined;
    AmpLookType look = AmpLookType::voxPanel;
    ToneCircuitType toneCircuit = ToneCircuitType::voxTopBoost;
    ToneKnobs toneReference {}; // knob positions that mean "exactly as recorded"
    ArtifactsVoicing artifacts;
};

juce::Result parseAmpModel (const juce::var& json, AmpModel& out);

// Every amp compiled into the plugin from Amps/*.json, in menu order.
std::vector<AmpModel> loadBuiltInAmps();
} // namespace lvas
