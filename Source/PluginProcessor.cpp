#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
int slopeIndex (int dbPerOct)
{
    const auto& choices = LowVolumeAmpSimProcessor::slopeChoices;
    const auto it = std::find (choices.begin(), choices.end(), dbPerOct);
    jassert (it != choices.end()); // the amp's own cut slope isn't in the menu
    return it != choices.end() ? (int) (it - choices.begin()) : 0;
}

int slopeFromIndex (float index) noexcept
{
    const auto& choices = LowVolumeAmpSimProcessor::slopeChoices;
    return choices[(size_t) juce::jlimit (0, (int) choices.size() - 1, juce::roundToInt (index))];
}
// Set while this thread moves the parameters to show an amp's settings, which mustn't
// count as someone turning the knobs.
thread_local bool showingSettings = false;

struct SlotInfo
{
    const char* id;   // the AC30's IDs from when each amp had its own, so its automation still works
    int versionHint;  // when it was added (see createLayout)
    const char* name; // when the selected amp doesn't have it, or if the name never changes
};

constexpr std::array<SlotInfo, LowVolumeAmpSimProcessor::numSlots> slots { {
    { "treble", 2, "Knob 1: Treble" },
    { "mid", 17, "Knob 2: Mid" },
    { "bass", 2, "Knob 3: Bass" },
    { "cut", 2, "Knob 4" },
    { "bright", 17, "Switch 1: Bright" },
    { "contour", 17, "Switch 2: Contour" },
    { "artifacts", 4, "Artifacts" },
    { "volume", 5, "Master" },
    { "lowCutFreq", 1, "Low Cut" },
    { "lowCutSlope", 1, "Low Cut Slope" },
    { "highCutFreq", 1, "High Cut" },
    { "highCutSlope", 1, "High Cut Slope" },
    { "channel", 6, "Channel" },
    { "speaker", 7, "Speakers" },
    { "vibratoMode", 6, "Vibrato Effect" },
    { "vibratoSpeed", 6, "Vibrato Speed" },
    { "vibratoDepth", 6, "Vibrato Depth" },
    { "cabinet", 18, "Cabinet" },
    { "drive", 19, "Drive" },
    { "chorusMode", 20, "Vib/Chorus" },
    { "reverb", 21, "Reverb" },
    { "reverbWidth", 21, "Reverb Width" },
    { "special1", 22, "Effect 1" },
    { "special2", 22, "Effect 2" },
} };

// Which knob a tone control is, so that Knob 3 is Bass on every amp.
size_t slotForTone (const juce::String& name)
{
    using P = LowVolumeAmpSimProcessor;
    static const juce::StringArray treble { "Treble", "Bite", "Glint", "Flare", "Neon", "Arc", "Glitter", "Cluck", "Candle", "Beacon", "Pixel" }, mid { "Mid", "Middle", "Hi-Mid", "FAC", "Mud", "Pressure", "Core", "Dust", "Load", "Groove", "Yolk", "Medium", "Drift", "Combo" },
                                   bass { "Bass", "Warmth", "Abyss", "Magma", "Highway", "Ground", "Bump", "Straw", "Grave", "Gravity", "Boss" };
    return treble.contains (name) ? P::knob1
         : mid.contains (name)    ? P::knob2
         : bass.contains (name)   ? P::knob3
         : P::knob4; // Presence, Cut, Lo-Mid, HF Drive, the Gretsch's Volume
}
} // namespace

// A parameter whose name and default are the selected amp's.
template <typename Base>
struct LowVolumeAmpSimProcessor::SharedParameter final : public Base
{
    template <typename... Args>
    SharedParameter (const LowVolumeAmpSimProcessor& p, size_t s, Args&&... args)
        : Base (juce::ParameterID { slots[s].id, slots[s].versionHint }, slots[s].name, std::forward<Args> (args)...), processor (p), slot (s) {}

    juce::String getName (int maxLength) const override { return own().names[slot].substring (0, maxLength); }
    float getDefaultValue() const override { return this->convertTo0to1 (own().defaults[slot]); }
    const AmpControls& own() const { return processor.controls[(size_t) processor.getSelectedAmp()]; }

    const LowVolumeAmpSimProcessor& processor;
    const size_t slot;
};

const char* LowVolumeAmpSimProcessor::slotId (size_t slot) noexcept { return slots[slot].id; }

int LowVolumeAmpSimProcessor::AmpControls::speakerFromChoice (int choice) const noexcept
{
    const auto it = std::find (speakerChoices.begin(), speakerChoices.end(), choice);
    return it != speakerChoices.end() ? (int) (it - speakerChoices.begin()) : 0;
}

LowVolumeAmpSimProcessor::LowVolumeAmpSimProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::mono(), true)
                          .withOutput ("Output", juce::AudioChannelSet::mono(), true)),
      amps (lvas::loadBuiltInAmps()),
      controls (createControls (amps)),
      values (amps.size()),
      state (*this, nullptr, "LowVolumeAmpSim", createLayout()),
      settings (amps.size())
{
    jassert (! amps.empty());
    for (size_t i = 0; i < amps.size(); ++i)
        for (size_t s = 0; s < numSlots; ++s)
            values[i][s] = controls[i].defaults[s];
    for (auto& m : moved)
        m = nothing();

    sensitivityParam = state.getRawParameterValue (sensitivityId);
    ampParamIndex = state.getParameter (ampParamId)->getParameterIndex();
    slotOfParam.assign ((size_t) getParameters().size(), -1);
    for (size_t s = 0; s < numSlots; ++s)
        slotOfParam[(size_t) state.getParameter (slotId (s))->getParameterIndex()] = (int) s;
    for (auto* p : getParameters())
        p->addListener (this);
    startTimerHz (30);
}

LowVolumeAmpSimProcessor::~LowVolumeAmpSimProcessor()
{
    stopTimer();
    cancelPendingUpdate();
    for (auto* p : getParameters())
        p->removeListener (this);
}

juce::StringArray LowVolumeAmpSimProcessor::slopeNames()
{
    juce::StringArray names;
    for (auto s : slopeChoices)
        names.add (s == 0 ? juce::String ("Off") : juce::String (s) + " dB/oct");
    return names;
}

juce::StringArray LowVolumeAmpSimProcessor::allSpeakerNames (const std::vector<lvas::AmpModel>& amps)
{
    // In the first amp's order, then any that only others have. Never reorder them once
    // released: automation refers to them by position.
    juce::StringArray names;
    for (const auto& amp : amps)
        for (const auto& s : amp.speakers)
            names.addIfNotAlreadyThere (s.name);
    return names;
}

std::vector<LowVolumeAmpSimProcessor::AmpControls> LowVolumeAmpSimProcessor::createControls (const std::vector<lvas::AmpModel>& amps)
{
    const auto speakerNames = allSpeakerNames (amps);
    std::vector<AmpControls> result;
    for (const auto& amp : amps)
    {
        AmpControls c;
        // Projects are saved with an ID per amp and control. The AC30 came first, so its
        // IDs have no prefix: changing them would lose the settings in saved projects.
        auto use = [&] (size_t slot, float defaultValue, juce::String savedId = {})
        {
            c.used[slot] = true;
            c.defaults[slot] = defaultValue;
            if (savedId.isEmpty())
                savedId = slots[slot].id;
            c.savedIds[slot] = amp.id == "ac30" ? savedId : amp.id + "_" + savedId;
            c.names[slot] = slots[slot].name;
        };

        const auto knobNames = lvas::toneKnobNames (amp.toneCircuit);
        for (size_t i = 0; i < lvas::toneKnobCount (amp.toneCircuit); ++i)
        {
            const juce::String name (knobNames[i]);
            const auto slot = c.toneSlots[i] = slotForTone (name);
            jassert (! c.used[slot]); // two of the amp's knobs would share a parameter
            // Master is already saved as "volume".
            use (slot, (float) (amp.toneReference[i] * 10.0), name == "Volume" ? juce::String ("ampVolume") : name.toLowerCase());
            c.names[slot] = "Knob " + juce::String (slot + 1) + ": " + name;
        }
        if (lvas::hasBrightSwitch (amp.toneCircuit))
        {
            use (switch1, 0.0f);
            c.names[switch1] = juce::String ("Switch 1: ") + lvas::brightSwitchName (amp.toneCircuit);
        }
        if (lvas::hasContourSwitch (amp.toneCircuit))
            use (switch2, 0.0f);

        // Defaults are the main voice's own cuts and the tone reference, so a
        // fresh instance reproduces that curve exactly.
        const auto* lc = lvas::findCut (amp.mainVoice(), lvas::BandType::lowCut);
        const auto* hc = lvas::findCut (amp.mainVoice(), lvas::BandType::highCut);
        use (lowCutFreq, lc != nullptr ? (float) lc->freqHz : 80.0f);
        use (lowCutSlope, lc != nullptr ? (float) slopeIndex (lc->slopeDbPerOct) : 0.0f);
        use (highCutFreq, hc != nullptr ? (float) hc->freqHz : 12000.0f);
        use (highCutSlope, hc != nullptr ? (float) slopeIndex (hc->slopeDbPerOct) : 0.0f);
        use (drive, (float) (10.0 * amp.startDrive)); // nearly always 0: clean, as it was before there was a Drive
        use (artifacts, 0.0f); // off: the stage leaves the audio untouched
        use (volume, 0.0f);

        if (amp.channels.size() > 1)
            use (channel, 0.0f);
        for (const auto& s : amp.speakers)
            c.speakerChoices.push_back (speakerNames.indexOf (s.name));
        if (amp.speakers.size() > 1)
            use (speaker, (float) c.speakerChoices[0]);
        if (amp.hasVibrato())
        {
            use (vibratoMode, 0.0f);
            use (vibratoSpeed, 6.0f);
            use (vibratoDepth, 7.0f);
        }
        c.defaults[chorusMode] = (float) lvas::ChorusMode::off;
        if (amp.chorus)
        {
            // Speed and Depth start where Manual sounds as Fixed does.
            use (chorusMode, (float) (amp.startChorus ? lvas::ChorusMode::fixed : lvas::ChorusMode::off));
            use (vibratoSpeed, (float) amp.chorus->fixedHz, "chorusSpeed");
            use (vibratoDepth, 10.0f, "chorusDepth");
            c.names[vibratoSpeed] = "Vib/Chorus Speed";
            c.names[vibratoDepth] = "Vib/Chorus Depth";
        }
        if (amp.tremolo)
        {
            use (vibratoSpeed, (float) amp.tremolo->speedHz, "tremoloSpeed");
            use (vibratoDepth, (float) (10.0 * amp.startTremolo), "tremoloDepth"); // nearly always 0: off
            c.names[vibratoSpeed] = "Tremolo Speed";
            c.names[vibratoDepth] = "Tremolo " + amp.tremolo->knob;
        }
        if (amp.reverb)
        {
            use (reverb, (float) (10.0 * amp.startReverb)); // likewise
            use (reverbWidth, amp.reverb->stereo ? 1.0f : 0.0f);
            c.names[reverb] = amp.reverb->knob;
            c.names[reverbWidth] = amp.reverb->knob + " Width";
        }
        for (size_t i = 0; i < amp.specials.size(); ++i)
        {
            use (special1 + i, (float) (10.0 * amp.specials[i].start));
            c.names[special1 + i] = "Effect " + juce::String (i + 1) + ": " + amp.specials[i].knob;
        }
        if (amp.cabinet.hasChoice)
            use (cabinet, amp.cabinet.builtClosed ? 1.0f : 0.0f);

        for (size_t s = 0; s < numSlots; ++s)
            if (! c.used[s])
                c.names[s] = juce::String (slots[s].name) + " (not used)";
        result.push_back (std::move (c));
    }
    return result;
}

juce::AudioProcessorValueTreeState::ParameterLayout LowVolumeAmpSimProcessor::createLayout()
{
    auto hzRange = [] (float lo, float hi, float centre)
    {
        juce::NormalisableRange<float> r (lo, hi);
        r.setSkewForCentre (centre);
        return r;
    };
    auto hzAttrs = juce::AudioParameterFloatAttributes()
                       .withLabel ("Hz")
                       .withStringFromValueFunction ([] (float v, int)
                           { return v < 1000.0f ? juce::String (juce::roundToInt (v)) + " Hz"
                                                : juce::String (v / 1000.0f, 2) + " kHz"; })
                       .withValueFromStringFunction ([] (const juce::String& text)
                           { return text.getFloatValue() * (text.containsIgnoreCase ("k") ? 1000.0f : 1.0f); });
    auto knobAttrs = juce::AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1); });

    juce::NormalisableRange<float> volumeRange (volumeOffDb, volumeMaxDb);
    volumeRange.setSkewForCentre (0.0f);
    auto volumeAttrs = juce::AudioParameterFloatAttributes()
                           .withLabel ("dB")
                           .withStringFromValueFunction ([] (float v, int)
                               { return v <= volumeOffDb ? juce::String ("Off")
                                                         : (v > 0.04f ? "+" : "") + juce::String (std::abs (v) < 0.05f ? 0.0f : v, 1) + " dB"; })
                           .withValueFromStringFunction ([] (const juce::String& text)
                               { return text.trim().equalsIgnoreCase ("off") ? volumeOffDb : text.getFloatValue(); });

    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    juce::StringArray ampNames;
    for (const auto& amp : amps)
        ampNames.add (amp.name);

    // Version hints mark when a parameter was added (1 cuts, 2 AC30 tone, 3 amp choice,
    // 4 Artifacts, 5 Master, 6 channels and vibrato, 7 speakers, 17 one set of controls for
    // every amp, replacing the other amps' own, 18 cabinets, 19 Drive, 20 chorus, 21 reverb, 22 the made-up amps' effects), so hosts keep earlier ones in order.
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ampParamId, 3 }, "Amp", ampNames, 0,
                                                              juce::AudioParameterChoiceAttributes().withMeta (true))); // it moves the others
    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { sensitivityId, 4 }, "Sensitivity",
                                                             juce::NormalisableRange<float> (-24.0f, 24.0f), 0.0f,
                                                             juce::AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (
                                                                 [] (float v, int) { return (v > 0.04f ? "+" : "") + juce::String (v, 1) + " dB"; })));

    const auto& first = controls.front();
    auto addFloat = [&] (size_t slot, juce::NormalisableRange<float> range, const juce::AudioParameterFloatAttributes& attrs)
    {
        layout.add (std::make_unique<SharedParameter<juce::AudioParameterFloat>> (*this, slot, range, first.defaults[slot], attrs));
    };
    auto addChoice = [&] (size_t slot, const juce::StringArray& names)
    {
        layout.add (std::make_unique<SharedParameter<juce::AudioParameterChoice>> (*this, slot, names, (int) first.defaults[slot]));
    };

    const juce::NormalisableRange<float> knobRange (0.0f, 10.0f);
    for (auto slot : { knob1, knob2, knob3, knob4 })
        addFloat (slot, knobRange, knobAttrs);
    for (auto slot : { switch1, switch2 })
        layout.add (std::make_unique<SharedParameter<juce::AudioParameterBool>> (*this, slot, false));
    addFloat (artifacts, knobRange, knobAttrs);
    addFloat (volume, volumeRange, volumeAttrs); // 0 dB sits at the middle of the knob
    addFloat (lowCutFreq, hzRange (20.0f, 600.0f, 120.0f), hzAttrs);
    addChoice (lowCutSlope, slopeNames());
    addFloat (highCutFreq, hzRange (1000.0f, (float) lvas::highCutMaxHz, 6000.0f), hzAttrs);
    addChoice (highCutSlope, slopeNames());

    // Numbered, because hosts read a menu's items only once, whatever the amp.
    size_t mostChannels = 2;
    for (const auto& amp : amps)
        mostChannels = juce::jmax (mostChannels, amp.channels.size());
    juce::StringArray channelNames;
    for (size_t i = 0; i < mostChannels; ++i)
        channelNames.add ("Channel " + juce::String (i + 1));
    addChoice (channel, channelNames);
    addChoice (speaker, allSpeakerNames (amps));

    addChoice (vibratoMode, vibratoModeNames());
    // The real amp runs from 4 to 12 Hz. This goes slower, with 4 Hz at the middle.
    juce::NormalisableRange<float> speedRange (0.5f, 12.0f);
    speedRange.setSkewForCentre (4.0f);
    addFloat (vibratoSpeed, speedRange,
              juce::AudioParameterFloatAttributes().withLabel ("Hz").withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " Hz"; }));
    addFloat (vibratoDepth, knobRange, knobAttrs);
    addChoice (cabinet, cabinetNames());
    addFloat (drive, knobRange, knobAttrs);
    addChoice (chorusMode, chorusModeNames());
    addFloat (reverb, knobRange, knobAttrs);
    addChoice (reverbWidth, reverbWidthNames());
    for (auto slot : { special1, special2 })
        addFloat (slot, knobRange, knobAttrs);
    return layout;
}

// ---- Which amp the controls belong to ------------------------------------------------

void LowVolumeAmpSimProcessor::parameterValueChanged (int index, float value)
{
    if (showingSettings)
        return;

    if (index == ampParamIndex)
    {
        // From the window, everything happens in order: knobs moved before this belong
        // to the old amp. From the host, the next block sorts it out.
        const bool inOrder = juce::MessageManager::existsAndIsCurrentThread();
        if (inOrder)
            storeChanges();
        selectedAmp = juce::jlimit (0, (int) amps.size() - 1, juce::roundToInt (state.getParameter (ampParamId)->convertFrom0to1 (value)));
        if (inOrder)
        {
            activeAmp = selectedAmp.load();
            triggerAsyncUpdate(); // later, since a host may be waiting for this to return
        }
    }
    else if (const int slot = slotOfParam[(size_t) index]; slot >= 0)
    {
        const float v = state.getParameter (slotId ((size_t) slot))->convertFrom0to1 (value);
        if (juce::MessageManager::existsAndIsCurrentThread()) // from the window: it's this amp's, even if no audio is running
        {
            moved[(size_t) slot] = nothing();
            values[(size_t) activeAmp.load()][(size_t) slot] = v;
        }
        else
            moved[(size_t) slot] = v;
    }
}

float LowVolumeAmpSimProcessor::getValue (size_t ampIndex, size_t slot) const noexcept
{
    if ((int) ampIndex == activeAmp.load())
        if (const float m = moved[slot].load(); ! std::isnan (m))
            return m;
    return values[ampIndex][slot].load();
}

void LowVolumeAmpSimProcessor::storeChanges() noexcept
{
    auto& own = values[(size_t) activeAmp.load()];
    for (size_t s = 0; s < numSlots; ++s)
        if (const float m = moved[s].exchange (nothing()); ! std::isnan (m))
            own[s] = m;
}

void LowVolumeAmpSimProcessor::showSelectedAmp()
{
    const int amp = selectedAmp.load();
    if (amp == shownAmp)
        return;
    shownAmp = amp;

    const juce::ScopedValueSetter<bool> showing (showingSettings, true);
    for (size_t s = 0; s < numSlots; ++s)
    {
        if (! controls[(size_t) amp].used[s])
            continue;
        auto& param = *state.getParameter (slotId (s));
        const float value = param.convertTo0to1 (getValue ((size_t) amp, s));
        if (! juce::exactlyEqual (value, param.getValue()))
            param.setValueNotifyingHost (value);
    }
    updateHostDisplay (ChangeDetails().withParameterInfoChanged (true)); // new names and defaults
}

void LowVolumeAmpSimProcessor::timerCallback()
{
    // The host changed the amp from another thread. The audio normally notices first,
    // but it may not be running.
    if (activeAmp != selectedAmp)
    {
        activeAmp = selectedAmp.load();
        storeChanges();
    }
    showSelectedAmp();
}

lvas::AmpSettings LowVolumeAmpSimProcessor::readSettings (size_t ampIndex) const noexcept
{
    const auto& amp = amps[ampIndex];
    const auto& own = controls[ampIndex];
    auto value = [&] (size_t slot) { return getValue (ampIndex, slot); };
    auto on = [&] (size_t slot) { return own.used[slot] && value (slot) > 0.5f; };

    lvas::AmpSettings s;
    if (own.used[channel])
        s.channel = juce::jlimit (0, (int) amp.channels.size() - 1, juce::roundToInt (value (channel)));
    if (own.used[speaker])
        s.speaker = own.speakerFromChoice (juce::roundToInt (value (speaker)));
    s.closedBack = on (cabinet);
    if (own.used[vibratoMode])
    {
        s.vibrato.mode = (lvas::VibratoMode) juce::jlimit (0, 3, juce::roundToInt (value (vibratoMode)));
        s.vibrato.speedHz = value (vibratoSpeed);
        s.vibrato.depth = value (vibratoDepth) / 10.0;
    }
    if (own.used[chorusMode])
        s.chorus = { (lvas::ChorusMode) juce::jlimit (0, 3, juce::roundToInt (value (chorusMode))), value (vibratoSpeed), value (vibratoDepth) / 10.0 };
    if (own.used[reverb])
        s.reverb = { value (reverb) / 10.0, on (reverbWidth) };
    if (amp.tremolo)
        s.tremolo = { value (vibratoSpeed), value (vibratoDepth) / 10.0 };
    for (size_t i = 0; i < amp.specials.size(); ++i)
        s.specials[i] = value (special1 + i) / 10.0;
    for (size_t k = 0; k < lvas::toneKnobCount (amp.toneCircuit); ++k)
        s.tone[k] = value (own.toneSlots[k]) / 10.0;
    s.bright = on (switch1);
    s.contour = on (switch2);
    s.drive = value (drive) / 10.0;
    s.artifacts = value (artifacts) / 10.0;
    s.sensitivityDb = sensitivityParam->load();
    s.playingDb = playing.load().db;
    s.lowCutHz = value (lowCutFreq);
    s.lowCutSlope = slopeFromIndex (value (lowCutSlope));
    s.highCutHz = value (highCutFreq);
    s.highCutSlope = slopeFromIndex (value (highCutSlope));

    // The knob's curve can land a hair off 0 dB; make that exactly no change.
    const double volumeDb = value (volume);
    s.volume = std::abs (volumeDb) < 0.001 ? 1.0 : juce::Decibels::decibelsToGain (volumeDb, (double) volumeOffDb);
    return s;
}

double LowVolumeAmpSimProcessor::getTailLengthSeconds() const
{
    const auto index = (size_t) getSelectedAmp();
    const auto& amp = amps[index];
    return amp.reverb && readSettings (index).reverb.level > 0.0 ? amp.reverb->seconds : 0.1;
}

void LowVolumeAmpSimProcessor::readAllSettings() noexcept
{
    activeAmp = selectedAmp.load();
    storeChanges();
    for (size_t i = 0; i < amps.size(); ++i)
        settings[i] = readSettings (i);
}

void LowVolumeAmpSimProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    playingLevel.prepare (sampleRate);
    readAllSettings();
    selector.prepare (amps, sampleRate, samplesPerBlock, juce::jmax (1, getTotalNumInputChannels()), getSelectedAmp(), settings, getTotalNumOutputChannels());
}

// Mono in / mono out is the main layout (per the plan). Mono in / stereo out gives
// the Jazz Chorus its two speakers; the other amps are the same on both sides.
// Stereo in / stereo out also works, so the plugin loads on stereo tracks: each
// side goes through an amp of its own.
bool LowVolumeAmpSimProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    return (in == mono && (out == mono || out == stereo)) || (in == stereo && out == stereo);
}

void LowVolumeAmpSimProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();

    for (auto ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);

    inputTap.push (buffer, getTotalNumInputChannels(), numSamples);

    // Also with Drive at 0, so it's known by the time the knob goes up. Until something's been heard, Sensitivity is the best
    // clue: it's there to make up for a guitar that's quieter or hotter than usual. If a project was opened meanwhile, that one's stands.
    auto known = playing.load(), start = known;
    if (start.heard <= 0.0f)
        start.db = (float) lvas::typicalPlayingDb - sensitivityParam->load();
    playing.compare_exchange_strong (known, playingLevel.process (buffer.getArrayOfReadPointers(), getTotalNumInputChannels(), numSamples, start));

    readAllSettings();
    selector.process (buffer.getArrayOfWritePointers(), getTotalNumOutputChannels(), numSamples, getSelectedAmp(), settings);
    outputTap.push (buffer, getTotalNumOutputChannels(), numSamples);

    const auto& artifacts = selector.getArtifacts();
    meterLevelDb.store ((float) artifacts.getLevelDb(), std::memory_order_relaxed);
    meterGainDb.store ((float) artifacts.getGainDb(), std::memory_order_relaxed);
}

// ---- Saving --------------------------------------------------------------------------

// Projects hold every amp's settings under IDs of their own, from when each was a
// parameter, so projects from before and after that open the same way.
void LowVolumeAmpSimProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto tree = state.copyState();
    const auto known = playing.load();
    tree.setProperty ("playingDb", known.db, nullptr);
    tree.setProperty ("playingHeard", known.heard, nullptr);
    for (size_t s = 0; s < numSlots; ++s)
        tree.removeChild (tree.getChildWithProperty ("id", slotId (s)), nullptr);

    for (size_t i = 0; i < amps.size(); ++i)
        for (size_t s = 0; s < numSlots; ++s)
            if (controls[i].used[s])
            {
                float value = getValue (i, s);
                if (s == speaker) // saved as its place in the amp's own list
                    value = (float) controls[i].speakerFromChoice (juce::roundToInt (value));
                tree.appendChild ({ "PARAM", { { "id", controls[i].savedIds[s] }, { "value", value } } }, nullptr);
            }

    if (auto xml = tree.createXml())
        copyXmlToBinary (*xml, dest);
}

void LowVolumeAmpSimProcessor::setStateInformation (const void* data, int size)
{
    const auto xml = getXmlFromBinary (data, size);
    if (xml == nullptr || ! xml->hasTagName (state.state.getType()))
        return;
    auto tree = juce::ValueTree::fromXml (*xml);

    const float db = tree.getProperty ("playingDb", lvas::typicalPlayingDb), heard = tree.getProperty ("playingHeard", 0.0f);
    playing = std::isfinite (db) && std::isfinite (heard) ? lvas::Playing { juce::jlimit (-80.0f, 20.0f, db), juce::jlimit (0.0f, lvas::PlayingLevel::learning, heard) }
                                                          : lvas::Playing {};
    tree.removeProperty ("playingDb", nullptr);
    tree.removeProperty ("playingHeard", nullptr);

    // Moves a saved value out of the tree.
    auto take = [&tree] (const juce::String& id, float fallback)
    {
        const auto child = tree.getChildWithProperty ("id", id);
        const float value = child.hasProperty ("value") ? (float) child["value"] : fallback;
        tree.removeChild (child, nullptr);
        return std::isfinite (value) ? value : fallback;
    };

    const int amp = juce::jlimit (0, (int) amps.size() - 1, juce::roundToInt ((float) tree.getChildWithProperty ("id", ampParamId).getProperty ("value", 0.0f)));
    for (auto& m : moved)
        m = nothing();
    for (size_t i = 0; i < amps.size(); ++i)
        for (size_t s = 0; s < numSlots; ++s)
        {
            const auto& own = controls[i];
            if (! own.used[s])
                continue;
            float value = own.defaults[s];
            if (s == speaker)
            {
                const auto index = juce::roundToInt (take (own.savedIds[s], 0.0f));
                value = (float) own.speakerChoices[(size_t) juce::jlimit (0, (int) own.speakerChoices.size() - 1, index)];
            }
            else
                value = state.getParameterRange (slotId (s)).snapToLegalValue (take (own.savedIds[s], value));
            values[i][s] = value;
        }
    selectedAmp = amp;
    activeAmp = amp;

    // The parameters show the selected amp.
    for (size_t s = 0; s < numSlots; ++s)
        tree.appendChild ({ "PARAM", { { "id", slotId (s) }, { "value", values[(size_t) amp][s].load() } } }, nullptr);
    {
        const juce::ScopedValueSetter<bool> showing (showingSettings, true);
        state.replaceState (tree);
    }
    updateHostDisplay (ChangeDetails().withParameterInfoChanged (true));
}

juce::AudioProcessorEditor* LowVolumeAmpSimProcessor::createEditor()
{
    return new LowVolumeAmpSimEditor (*this);
}

// Entry point JUCE uses to create the plugin.
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new LowVolumeAmpSimProcessor();
}
