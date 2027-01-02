#include "AmpModel.h"

namespace lvas
{
namespace
{
// Reads numbers that have to be above 0.
juce::Result readNumbers (const juce::var& json, const juce::String& what, std::initializer_list<std::pair<const char*, double*>> numbers)
{
    for (auto [key, value] : numbers)
    {
        *value = json[key];
        if (*value <= 0.0)
            return juce::Result::fail (what + " needs a '" + key + "' above 0");
    }
    return juce::Result::ok();
}

// An effect's "channels": the inputs that have it. Without a list, all do.
juce::Result markChannels (const juce::var& json, const juce::String& what, std::vector<AmpChannel>& channels, bool AmpChannel::* has)
{
    const auto* listed = json["channels"].getArray();
    for (auto& c : channels)
        c.*has = listed == nullptr || listed->contains (c.name);
    if (listed != nullptr)
        for (const auto& name : *listed)
            if (std::none_of (channels.begin(), channels.end(), [&] (const AmpChannel& c) { return c.name == name.toString(); }))
                return juce::Result::fail (what + " names an unknown channel '" + name.toString() + "'");
    return juce::Result::ok();
}
} // namespace

juce::Result parseAmpModel (const juce::var& json, AmpModel& out)
{
    out.id = json["id"].toString();
    out.name = json["name"].toString();
    if (out.id.isEmpty())
        return juce::Result::fail ("amp has no id");

    if (! json.hasProperty ("order"))
        return juce::Result::fail (out.id + " has no menu 'order'");
    out.order = json["order"];
    out.group = json["group"].toString();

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
    else if (look == "skywavePanel") out.look = AmpLookType::skywavePanel;
    else if (look == "hadalPanel") out.look = AmpLookType::hadalPanel;
    else if (look == "calderaPanel") out.look = AmpLookType::calderaPanel;
    else if (look == "vacancyPanel") out.look = AmpLookType::vacancyPanel;
    else if (look == "substationPanel") out.look = AmpLookType::substationPanel;
    else if (look == "rollerrinkPanel") out.look = AmpLookType::rollerrinkPanel;
    else if (look == "henhousePanel") out.look = AmpLookType::henhousePanel;
    else if (look == "seancePanel") out.look = AmpLookType::seancePanel;
    else if (look == "satellitePanel") out.look = AmpLookType::satellitePanel;
    else if (look == "insertcoinPanel") out.look = AmpLookType::insertcoinPanel;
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
    else if (circuit == "skywave") out.toneCircuit = ToneCircuitType::skywave;
    else if (circuit == "hadal") out.toneCircuit = ToneCircuitType::hadal;
    else if (circuit == "caldera") out.toneCircuit = ToneCircuitType::caldera;
    else if (circuit == "vacancy") out.toneCircuit = ToneCircuitType::vacancy;
    else if (circuit == "substation") out.toneCircuit = ToneCircuitType::substation;
    else if (circuit == "rollerrink") out.toneCircuit = ToneCircuitType::rollerrink;
    else if (circuit == "henhouse") out.toneCircuit = ToneCircuitType::henhouse;
    else if (circuit == "seance") out.toneCircuit = ToneCircuitType::seance;
    else if (circuit == "satellite") out.toneCircuit = ToneCircuitType::satellite;
    else if (circuit == "insertcoin") out.toneCircuit = ToneCircuitType::insertcoin;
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

    out.startDrive = out.startReverb = out.startTremolo = 0.0;
    out.startChorus = json["startsAt"]["chorus"];
    if (const auto start = json["startsAt"]; start.isObject())
        for (auto [key, value] : { std::pair { "drive", &out.startDrive }, std::pair { "reverb", &out.startReverb }, std::pair { "tremolo", &out.startTremolo } })
        {
            *value = static_cast<double> (start.getProperty (key, 0.0)) / 10.0;
            if (*value < 0.0 || *value > 1.0)
                return juce::Result::fail (out.id + ": startsAt '" + key + "' must be 0 to 10");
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

    out.chorus.reset();
    if (const auto chorus = json["chorus"]; chorus.isObject())
    {
        ChorusModel model;
        if (const auto r = readNumbers (chorus, out.id + ": chorus", { { "fixedHz", &model.fixedHz }, { "shortestMs", &model.shortestMs }, { "longestMs", &model.longestMs },
                                                                       { "vibratoCents", &model.vibratoCents }, { "vibratoSweepMs", &model.vibratoSweepMs } }); r.failed())
            return r;
        if (model.shortestMs < 0.5 || model.longestMs < model.shortestMs || model.vibratoSweepMs > model.longestMs)
            return juce::Result::fail (out.id + ": the chorus's delays are out of range");
        if (const auto r = parseVoice (chorus, model.tone); r.failed())
            return juce::Result::fail (out.id + " chorus: " + r.getErrorMessage());
        out.chorus = std::move (model);
    }

    out.reverb.reset();
    if (const auto reverb = json["reverb"]; reverb.isObject())
    {
        const auto what = out.id + ": reverb";
        ReverbModel model;
        const auto type = reverb["type"].toString();
        if (type == "spring")    model.type = ReverbModel::Type::spring;
        else if (type == "hall") model.type = ReverbModel::Type::hall;
        else if (type == "room") model.type = ReverbModel::Type::room;
        else if (type == "echo") model.type = ReverbModel::Type::echo;
        else return juce::Result::fail (what + " 'type' must be spring, hall, room or echo");
        const bool isRoom = model.type == ReverbModel::Type::room; // it has its own way of losing the treble
        if (model.type == ReverbModel::Type::echo)
        {
            if (const auto r = readNumbers (reverb, what, { { "startMs", &model.startMs } }); r.failed())
                return r;
            if (model.startMs < 20.0 || model.startMs > 1000.0)
                return juce::Result::fail (what + " 'startMs' must be 20 to 1000");
        }
        if (reverb.hasProperty ("knob"))
            model.knob = reverb["knob"].toString();
        if (const auto r = isRoom ? readNumbers (reverb, what, { { "seconds", &model.seconds }, { "startMs", &model.startMs } })
                                  : readNumbers (reverb, what, { { "seconds", &model.seconds }, { "topHz", &model.topHz }, { "bassHz", &model.bassHz } }); r.failed())
            return r;
        if (isRoom && (model.startMs < 5.0 || model.startMs > 100.0))
            return juce::Result::fail (what + " 'startMs' must be 5 to 100");
        model.fullDb = reverb["fullDb"];
        model.stereo = reverb["stereo"];
        if (const auto* delays = reverb["delaysMs"].getArray())
            for (const auto& ms : *delays)
                model.delaysMs.push_back (ms);
        if (model.isSpring() && (model.delaysMs.empty() || model.delaysMs.size() > 3 || *std::min_element (model.delaysMs.begin(), model.delaysMs.end()) < 10.0
                               || *std::max_element (model.delaysMs.begin(), model.delaysMs.end()) > 40.0 * 1.05))
            return juce::Result::fail (what + " needs 'delaysMs' for one to three springs, 10 to 42 ms each");
        if (const auto r = markChannels (reverb, what, out.channels, &AmpChannel::reverb); r.failed())
            return r;
        out.reverb = std::move (model);
    }

    out.tremolo.reset();
    if (const auto tremolo = json["tremolo"]; tremolo.isObject())
    {
        const auto what = out.id + ": tremolo";
        TremoloModel model;
        model.knob = tremolo["knob"].toString();
        if (model.knob.isEmpty())
            return juce::Result::fail (what + " has no 'knob'");
        if (const auto r = readNumbers (tremolo, what, { { "speedHz", &model.speedHz }, { "hardness", &model.hardness }, { "onMs", &model.onMs }, { "offMs", &model.offMs } }); r.failed())
            return r;
        const auto* curve = tremolo["curve"].getArray();
        if (curve == nullptr || curve->size() != (int) model.curve.size())
            return juce::Result::fail (what + "'s 'curve' needs a pair for each of 0 to 10");
        for (size_t i = 0; i < model.curve.size(); ++i)
            for (size_t k = 0; k < 2; ++k)
                if ((model.curve[i][k] = (*curve)[(int) i][(int) k]) < 0.0)
                    return juce::Result::fail (what + "'s 'curve' can't go below 0");
        if (const auto r = markChannels (tremolo, what, out.channels, &AmpChannel::tremolo); r.failed())
            return r;
        out.tremolo = std::move (model);
    }

    out.specials.clear();
    if (const auto* specials = json["specials"].getArray())
    {
        for (const auto& s : *specials)
        {
            const auto type = specialTypeFrom (s["type"].toString());
            if (! type || s["knob"].toString().isEmpty())
                return juce::Result::fail (out.id + ": a special effect needs a known 'type' and a 'knob'");
            out.specials.push_back ({ *type, s["knob"].toString(), static_cast<double> (s.getProperty ("start", 0.0)) / 10.0 });
            if (out.specials.back().start < 0.0 || out.specials.back().start > 1.0)
                return juce::Result::fail (out.id + ": a special effect's 'start' must be 0 to 10");
        }
        if (out.specials.size() > maxSpecials || out.hasSpeedAndDepth())
            return juce::Result::fail (out.id + ": the panel has room for two special effects, or one with Speed and Depth");
    }

    juce::StringArray channelNames;
    for (const auto& c : out.channels)
        channelNames.add (c.name);
    if (const auto r = parseDrive (json["drive"], channelNames, out.drive); r.failed())
        return juce::Result::fail (out.id + ": " + r.getErrorMessage());
    return juce::Result::ok();
}
} // namespace lvas
