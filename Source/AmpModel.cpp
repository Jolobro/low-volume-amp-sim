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
    else if (look == "voxGreyPanel") out.look = AmpLookType::voxGreyPanel;
    else if (look == "fenderPanel") out.look = AmpLookType::fenderPanel;
    else if (look == "blackPanel")  out.look = AmpLookType::blackPanel;
    else if (look == "mesaPanel")   out.look = AmpLookType::mesaPanel;
    else if (look == "hotRodPanel") out.look = AmpLookType::hotRodPanel;
    else if (look == "rackPanel")   out.look = AmpLookType::rackPanel;
    else if (look == "jazzPanel")   out.look = AmpLookType::jazzPanel;
    else if (look == "plexiPanel")  out.look = AmpLookType::plexiPanel;
    else if (look == "goldPanel")   out.look = AmpLookType::goldPanel;
    else if (look == "jcmPanel")    out.look = AmpLookType::jcmPanel;
    else if (look == "hiwattPanel") out.look = AmpLookType::hiwattPanel;
    else if (look == "orangePanel") out.look = AmpLookType::orangePanel;
    else if (look == "kruegerPanel") out.look = AmpLookType::kruegerPanel;
    else return juce::Result::fail (out.id + ": unknown look '" + look + "'");

    out.numCones = json.getProperty ("cones", 1);

    const auto circuit = json["tone"]["circuit"].toString();
    if (circuit == "voxTopBoost")    out.toneCircuit = ToneCircuitType::voxTopBoost;
    else if (circuit == "fenderTmb") out.toneCircuit = ToneCircuitType::fenderTmb;
    else if (circuit == "fenderDeluxe") out.toneCircuit = ToneCircuitType::fenderDeluxe;
    else if (circuit == "fenderTwin") out.toneCircuit = ToneCircuitType::fenderTwin;
    else if (circuit == "mesaClean") out.toneCircuit = ToneCircuitType::mesaClean;
    else if (circuit == "hotRod") out.toneCircuit = ToneCircuitType::hotRod;
    else if (circuit == "triaxis") out.toneCircuit = ToneCircuitType::triaxis;
    else if (circuit == "jazzChorus") out.toneCircuit = ToneCircuitType::jazzChorus;
    else if (circuit == "bluesbreaker") out.toneCircuit = ToneCircuitType::bluesbreaker;
    else if (circuit == "hiwatt") out.toneCircuit = ToneCircuitType::hiwatt;
    else if (circuit == "superLead") out.toneCircuit = ToneCircuitType::superLead;
    else if (circuit == "jcm900") out.toneCircuit = ToneCircuitType::jcm900;
    else if (circuit == "jcm800") out.toneCircuit = ToneCircuitType::jcm800;
    else if (circuit == "valvestate") out.toneCircuit = ToneCircuitType::valvestate;
    else if (circuit == "ac50") out.toneCircuit = ToneCircuitType::ac50;
    else if (circuit == "ac100") out.toneCircuit = ToneCircuitType::ac100;
    else if (circuit == "orange") out.toneCircuit = ToneCircuitType::orange;
    else if (circuit == "bluesJunior") out.toneCircuit = ToneCircuitType::bluesJunior;
    else if (circuit == "demeter") out.toneCircuit = ToneCircuitType::demeter;
    else if (circuit == "valco") out.toneCircuit = ToneCircuitType::valco;
    else if (circuit == "krueger") out.toneCircuit = ToneCircuitType::krueger;
    else return juce::Result::fail (out.id + ": unknown tone circuit '" + circuit + "'");

    // Knob positions are stored as 0-10, as on the panel.
    const auto reference = json["tone"]["reference"];
    const auto names = toneKnobNames (out.toneCircuit);
    for (size_t i = 0; i < toneKnobCount (out.toneCircuit); ++i)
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

    // Speakers. The first is the one the voices were recorded with, so it changes nothing.
    out.speakers.assign (1, {});
    if (const auto* listed = json["speakers"].getArray(); listed != nullptr && ! listed->isEmpty())
    {
        out.speakers.clear();
        for (const auto& s : *listed)
        {
            AmpSpeaker speaker;
            speaker.name = s["name"].toString();
            if (const auto from = s["from"].toString(); from.isNotEmpty())
                speaker.name << " (" << from << ")"; // the amp these speakers belong to
            if (! out.speakers.empty())
            {
                const auto r = parseVoice (s, speaker.change);
                if (r.failed())
                    return juce::Result::fail (out.id + " speaker " + speaker.name + ": " + r.getErrorMessage());
            }
            else if (s.hasProperty ("bands") || s.hasProperty ("outputGainDb"))
                return juce::Result::fail (out.id + ": the first speaker is the one recorded, so it can't change the sound");
            out.speakers.push_back (std::move (speaker));
        }
    }

    out.cabinet = {};
    if (const auto cabinet = json["cabinet"]; cabinet.isObject())
    {
        const auto built = cabinet["builtWith"].toString();
        if (built != "open" && built != "closed")
            return juce::Result::fail (out.id + ": cabinet 'builtWith' must be open or closed");
        out.cabinet.hasChoice = true;
        out.cabinet.builtClosed = built == "closed";
        if (const auto r = parseVoice (cabinet, out.cabinet.change); r.failed())
            return juce::Result::fail (out.id + " cabinet: " + r.getErrorMessage());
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

    juce::StringArray channelNames;
    for (const auto& c : out.channels)
        channelNames.add (c.name);
    if (const auto r = parseDrive (json["drive"], channelNames, out.drive); r.failed())
        return juce::Result::fail (out.id + ": " + r.getErrorMessage());
    return juce::Result::ok();
}
} // namespace lvas
