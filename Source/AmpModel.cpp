#include "AmpModel.h"

namespace lvas
{
juce::Result parseAmpModel (const juce::var& json, AmpModel& out)
{
    out.id = json["id"].toString();
    out.name = json["name"].toString();
    if (out.id.isEmpty())
        return juce::Result::fail ("amp has no id");

    if (! json.hasProperty ("order"))
        return juce::Result::fail (out.id + " has no menu 'order'");
    out.order = json["order"];

    const auto look = json["look"].toString();
    if (look == "voxPanel")         out.look = AmpLookType::voxPanel;
    else if (look == "fenderPanel") out.look = AmpLookType::fenderPanel;
    else return juce::Result::fail (out.id + ": unknown look '" + look + "'");

    const auto circuit = json["tone"]["circuit"].toString();
    if (circuit == "voxTopBoost")    out.toneCircuit = ToneCircuitType::voxTopBoost;
    else if (circuit == "fenderTmb") out.toneCircuit = ToneCircuitType::fenderTmb;
    else return juce::Result::fail (out.id + ": unknown tone circuit '" + circuit + "'");

    // Knob positions are stored as 0-10, as on the panel.
    const auto reference = json["tone"]["reference"];
    const auto names = toneKnobNames (out.toneCircuit);
    for (size_t i = 0; i < numToneKnobs; ++i)
    {
        const auto key = juce::String (names[i]).toLowerCase();
        if (! reference.hasProperty (key))
            return juce::Result::fail (out.id + ": tone reference has no '" + key + "'");
        out.toneReference[i] = static_cast<double> (reference[juce::Identifier (key)]) / 10.0;
        if (out.toneReference[i] < 0.0 || out.toneReference[i] > 1.0)
            return juce::Result::fail (out.id + ": tone reference '" + key + "' must be 0 to 10");
    }

    // Channels, each with its voice. An amp with just one needn't list it.
    out.voices.clear();
    out.channels.clear();
    juce::Array<juce::var> channels { juce::var (new juce::DynamicObject()) };
    channels.getReference (0).getDynamicObject()->setProperty ("voice", "refined");
    if (const auto* listed = json["channels"].getArray(); listed != nullptr && ! listed->isEmpty())
        channels = *listed;

    juce::StringArray voiceKeys;
    for (const auto& c : channels)
    {
        AmpChannel channel;
        channel.name = c["name"].toString();
        channel.vibrato = c["vibrato"];
        const auto inactive = c["inactiveKnobs"];
        for (size_t i = 0; i < numToneKnobs; ++i)
            channel.knobActive[i] = ! (inactive.isArray() && inactive.getArray()->contains (juce::String (names[i]).toLowerCase()));

        const auto key = c["voice"].toString();
        if (! voiceKeys.contains (key)) // channels can share one
        {
            Voice voice;
            const auto r = parseVoice (json["voices"][juce::Identifier (key.isEmpty() ? "missing" : key)], voice);
            if (r.failed())
                return juce::Result::fail (out.id + " " + key + ": " + r.getErrorMessage());
            voiceKeys.add (key);
            out.voices.push_back (std::move (voice));
        }
        channel.voice = (size_t) voiceKeys.indexOf (key);
        out.channels.push_back (std::move (channel));
    }

    const auto artifacts = json["artifacts"];
    for (auto [key, value] : { std::pair { "sagDb", &out.artifacts.sagDb }, std::pair { "bloomDb", &out.artifacts.bloomDb },
                               std::pair { "lowGiveDb", &out.artifacts.lowGiveDb }, std::pair { "softenDb", &out.artifacts.softenDb } })
    {
        if (! artifacts.hasProperty (key))
            return juce::Result::fail (out.id + ": artifacts has no '" + key + "'");
        *value = artifacts[key];
        if (*value < 0.0 || *value > 12.0)
            return juce::Result::fail (out.id + ": artifacts '" + key + "' must be 0 to 12 dB");
    }
    return juce::Result::ok();
}
} // namespace lvas
