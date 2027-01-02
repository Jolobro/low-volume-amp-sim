#include "PluginEditor.h"
#include <numeric>

// ---- Controls ------------------------------------------------------------------------

LowVolumeAmpSimEditor::Knob::Knob (const juce::String& name, APVTS& state, const juce::String& paramId,
                                   float defaultValue, juce::Component& popupParent, int x, int y, int radius)
    : juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox),
      attachment (state, paramId, *this)
{
    setTitle (name);
    constexpr float turn = juce::MathConstants<float>::twoPi;
    setRotaryParameters (turn - knobs::sweep, turn + knobs::sweep, true);
    setDoubleClickReturnValue (true, defaultValue);
    setPopupDisplayEnabled (true, true, &popupParent);
    setBounds (juce::Rectangle<int> (juce::roundToInt ((float) radius * 2.6f), juce::roundToInt ((float) radius * 2.6f)).withCentre ({ x, y }));
}

LowVolumeAmpSimEditor::SmallKnob::SmallKnob (const juce::String& name, APVTS& state, const juce::String& paramId,
                                             float defaultValue, juce::Component& popupParent, const layout::SmallRow& row, int x)
    : knob (name, state, paramId, defaultValue, popupParent, 0, 0, row.radius)
{
    addAndMakeVisible (knob);
    addAndMakeVisible (value);
    value.setTitle (name + " value");
    value.setEditable (true);
    value.setBorderSize ({ 0, 0, 0, 0 });
    placeAt (row, x);
    setInterceptsMouseClicks (false, true);

    knob.onValueChange = [this] { value.setText (knob.getTextFromValue (knob.getValue()), juce::dontSendNotification); };
    value.onTextChange = [this]
    {
        knob.setValue (knob.getValueFromText (value.getText()), juce::sendNotificationSync);
        knob.onValueChange(); // also tidies up text that didn't change the value
    };
    knob.onValueChange();
}

void LowVolumeAmpSimEditor::SmallKnob::placeAt (const layout::SmallRow& row, int x)
{
    const int left = x - (row.radius + 8), size = juce::roundToInt ((float) row.radius * 2.6f);
    knob.setBounds (juce::Rectangle<int> (size, size).withCentre ({ row.radius + 8, 36 }));
    value.setBounds (x + row.textOffset - left, 23, row.radius < layout::smallRadius ? 76 : 90, 17);
    setBounds (left, layout::smallY - 36, 170, 72);
}

void LowVolumeAmpSimEditor::SmallKnob::lookAndFeelChanged()
{
    if (auto* look = dynamic_cast<AmpLook*> (&getLookAndFeel()))
        value.setFont (look->valueFont());
}

LowVolumeAmpSimEditor::SmallMenu::SmallMenu (const juce::String& name, const juce::StringArray& items, APVTS& state, const juce::String& paramId, const layout::SmallRow& row, int x, int width)
{
    setTitle (name);
    addItemList (items, 1); // before the attachment selects one
    attachment = std::make_unique<APVTS::ComboBoxAttachment> (state, paramId, *this);
    setBounds (x + row.textOffset, layout::smallY + 9, width, 24);
}

LowVolumeAmpSimEditor::SpeakerMenu::SpeakerMenu (const lvas::AmpModel& amp, const LowVolumeAmpSimProcessor::AmpControls& controls, APVTS& state)
    : attachment (*state.getParameter (LowVolumeAmpSimProcessor::slotId (LowVolumeAmpSimProcessor::speaker)),
                  [this, &controls] (float v) { setSelectedItemIndex (controls.speakerFromChoice (juce::roundToInt (v)), juce::dontSendNotification); })
{
    setTitle ("Speakers");
    for (const auto& s : amp.speakers)
        addItem (s.name, getNumItems() + 1);
    attachment.sendInitialUpdate();
    onChange = [this, &controls]
    {
        if (const int index = getSelectedItemIndex(); index >= 0)
            attachment.setValueAsCompleteGesture ((float) controls.speakerChoices[(size_t) index]);
    };
}

template <typename Control, typename... Args>
Control& LowVolumeAmpSimEditor::AmpPanel::add (Args&&... args)
{
    auto owned = std::make_unique<Control> (std::forward<Args> (args)...);
    auto& control = *owned;
    controls.push_back (std::move (owned));
    addAndMakeVisible (control);
    return control;
}

LowVolumeAmpSimEditor::AmpPanel::AmpPanel (const lvas::AmpModel& a, const LowVolumeAmpSimProcessor::AmpControls& own, APVTS& state, juce::Component& popupParent) : amp (a)
{
    using P = LowVolumeAmpSimProcessor;
    auto addKnob = [&] (const char* name, size_t slot, int x, int y, int radius)
    -> Knob& { return add<Knob> (name, state, P::slotId (slot), own.defaults[slot], popupParent, x, y, radius); };
    const auto& row = layout::smallRow (amp);
    auto addSmallKnob = [&] (const juce::String& name, size_t slot, int x) -> SmallKnob&
    { return add<SmallKnob> (name, state, P::slotId (slot), own.defaults[slot], popupParent, row, x); };
    auto addSmallMenu = [&] (const char* name, const juce::StringArray& items, size_t slot, int x, int width) -> SmallMenu&
    { return add<SmallMenu> (name, items, state, P::slotId (slot), row, x, width); };
    const auto names = lvas::toneKnobNames (amp.toneCircuit);
    const auto slopes = P::slopeNames();
    const auto toneCount = lvas::toneKnobCount (amp.toneCircuit);
    const bool inRow = amp.look == lvas::AmpLookType::kruegerPanel;
    const auto bigCount = layout::bigToneKnobs (toneCount, inRow);
    for (size_t i = 0; i < bigCount; ++i)
        addKnob (names[i], own.toneSlots[i], layout::toneX (toneCount, i, inRow), layout::bigY, inRow ? layout::rowToneRadius : layout::toneRadius);
    AmpLook::setKnobColour (addKnob ("Drive", P::drive, layout::driveX, layout::bigY, layout::artifactsRadius), AmpLook::KnobColour::drive);
    AmpLook::setKnobColour (addKnob ("Artifacts", P::artifacts, layout::artifactsX, layout::bigY, layout::artifactsRadius), AmpLook::KnobColour::artifacts);
    addKnob ("Master", P::volume, layout::masterX, layout::bigY, layout::artifactsRadius);
    addSmallKnob ("Low Cut", P::lowCutFreq, row.lowCut);
    addSmallMenu ("Low Cut Slope", slopes, P::lowCutSlope, row.lowCut, row.cutMenu);
    addSmallKnob ("High Cut", P::highCutFreq, row.highCut);
    addSmallMenu ("High Cut Slope", slopes, P::highCutSlope, row.highCut, row.cutMenu);

    if (amp.hasVibrato())
        effectControls = { &addSmallKnob ("Vibrato Speed", P::vibratoSpeed, row.speed),
                           &addSmallMenu ("Vibrato Effect", P::vibratoModeNames(), P::vibratoMode, row.speed, row.speedMenu),
                           &addSmallKnob ("Vibrato Depth", P::vibratoDepth, row.depth) };
    if (amp.chorus)
    {
        effectControls = { &addSmallKnob ("Speed", P::vibratoSpeed, row.speed), &addSmallKnob ("Depth", P::vibratoDepth, row.depth) };
        addSmallMenu ("Vib/Chorus", P::chorusModeNames(), P::chorusMode, row.speed, row.speedMenu);
        chorusAttachment = std::make_unique<juce::ParameterAttachment> (*state.getParameter (P::slotId (P::chorusMode)), [this] (float v)
        {
            const auto mode = (lvas::ChorusMode) juce::roundToInt (v);
            enable (effectControls, mode == lvas::ChorusMode::manual || mode == lvas::ChorusMode::vibrato);
        });
        chorusAttachment->sendInitialUpdate();
    }
    if (amp.tremolo)
        effectControls = { &addSmallKnob ("Tremolo Speed", P::vibratoSpeed, row.speed), &addSmallKnob ("Tremolo " + amp.tremolo->knob, P::vibratoDepth, row.depth) };
    for (size_t i = 0; i < amp.specials.size(); ++i)
        addSmallKnob (amp.specials[i].knob, P::special1 + i, i == 0 ? row.speed : row.depth);
    if (amp.reverb)
    {
        reverbControls = { &addSmallKnob (amp.reverb->knob, P::reverb, row.reverb) };
        reverbWidth = &addSmallMenu ("Reverb Width", P::reverbWidthNames(), P::reverbWidth, row.reverb, row.reverbMenu);
    }

    if (amp.channels.size() > 1)
    {
        const auto jackCount = amp.channels.size();
        jassert (jackCount <= layout::threeJackX.size());
        channelAttachment = std::make_unique<juce::ParameterAttachment> (*state.getParameter (P::slotId (P::channel)),
                                                                         [this] (float v) { showChannel (juce::roundToInt (v)); });
        for (size_t i = 0; i < amp.channels.size(); ++i)
        {
            auto& jack = add<InputJack> (amp.channels[i].name);
            jack.placeAt (layout::jackX (jackCount, layout::jackPlace (jackCount, i, amp.look == lvas::AmpLookType::plexiPanel)));
            jack.onClick = [this, i, &jack]
            {
                if (jack.getToggleState()) // the one being unplugged reports too
                    channelAttachment->setValueAsCompleteGesture ((float) i);
            };
            jacks.push_back (&jack);
        }
        channelAttachment->sendInitialUpdate();
    }

    if (toneCount > bigCount)
    {
        jassert (amp.channels.size() < 3); // it goes in the third jack's place
        addKnob (names[3], own.toneSlots[3], layout::extraKnobX (amp.channels.size() > 1), layout::extraKnobY, layout::extraKnobRadius);
    }

    const bool hasContour = lvas::hasContourSwitch (amp.toneCircuit);
    if (lvas::hasBrightSwitch (amp.toneCircuit))
    {
        jassert (amp.channels.size() == 1); // the jacks would be in the way
        auto& toggle = add<ToggleSwitch> (lvas::brightSwitchName (amp.toneCircuit));
        toggle.placeAt (hasContour ? layout::brightBesideContourX : layout::brightX (toneCount > bigCount));
        brightAttachment = std::make_unique<APVTS::ButtonAttachment> (state, P::slotId (P::switch1), toggle);
    }
    if (hasContour)
    {
        auto& toggle = add<ToggleSwitch> ("Contour");
        toggle.placeAt (layout::contourX);
        contourAttachment = std::make_unique<APVTS::ButtonAttachment> (state, P::slotId (P::switch2), toggle);
    }

    if (amp.speakers.size() > 1)
    {
        speakerMenu = std::make_unique<SpeakerMenu> (amp, own, state);
        AmpLook::makeBadge (*speakerMenu);
    }
    if (amp.cabinet.hasChoice)
    {
        cabinetMenu = std::make_unique<SmallMenu> ("Cabinet", P::cabinetNames(), state, P::slotId (P::cabinet), row, 0, 0);
        cabinetMenu->setBounds (layout::cabinet);
        AmpLook::makeBadge (*cabinetMenu);
    }

    setInterceptsMouseClicks (false, true);
    setBounds (0, 0, layout::width, layout::height);
}

void LowVolumeAmpSimEditor::AmpPanel::showChannel (int index)
{
    index = juce::jlimit (0, (int) amp.channels.size() - 1, index); // another amp may have more
    const auto& channel = amp.channels[(size_t) index];
    for (size_t i = 0; i < jacks.size(); ++i)
        jacks[i]->setToggleState ((int) i == index, juce::dontSendNotification);

    enable (effectControls, channel.vibrato || channel.tremolo);
    reverbHeard = channel.reverb;
    updateReverb();
}

void LowVolumeAmpSimEditor::AmpPanel::showOutputs (int count)
{
    if (std::exchange (twoOutputs, count > 1) != twoOutputs)
        updateReverb();
}

void LowVolumeAmpSimEditor::AmpPanel::updateReverb()
{
    enable (reverbControls, reverbHeard);
    if (reverbWidth != nullptr)
        enable ({ reverbWidth }, reverbHeard && twoOutputs);
}

void LowVolumeAmpSimEditor::AmpPanel::enable (const std::vector<juce::Component*>& these, bool heard)
{
    for (auto* c : these)
    {
        c->setEnabled (heard);
        c->setAlpha (heard ? 1.0f : 0.35f);
    }
}

// ---- Editor --------------------------------------------------------------------------

LowVolumeAmpSimEditor::LowVolumeAmpSimEditor (LowVolumeAmpSimProcessor& p)
    : AudioProcessorEditor (&p),
      ampProcessor (p),
      sensitivity ("Sensitivity", p.getState(), LowVolumeAmpSimProcessor::sensitivityId, 0.0f, *this, layout::threeSmall, layout::threeSmall.sensitivity),
      // The target for hard playing is -12 dB, where the red begins.
      levelMeter ("LEVEL", { { "-40", -40.0f, 0.05f }, { "-24", -24.0f, 0.4f }, { "-12", -12.0f, 0.75f }, { "0", 0.0f, 1.0f } }, true),
      gainMeter ("ARTIFACTS dB", { { "-12", -12.0f, 0.0f }, { "0", 0.0f, 0.5f }, { "+12", 12.0f, 1.0f } }, false),
      ampAttachment (*p.getState().getParameter (LowVolumeAmpSimProcessor::ampParamId), [this] (float v)
      {
          ampBox.setSelectedId (juce::roundToInt (v) + 1, juce::dontSendNotification);
          showSelectedAmp();
      })
{
    setOpaque (true);
    for (const auto& amp : p.getAmps())
    {
        looks.push_back (std::make_unique<AmpLook> (amp));
        panels.push_back (std::make_unique<AmpPanel> (amp, p.getControls (panels.size()), p.getState(), *this));
        panels.back()->setLookAndFeel (looks.back().get());
        addChildComponent (*panels.back());
    }
    fillAmpMenu();

    AmpLook::makeBadge (ampBox);
    ampBox.setTitle ("Amp");
    ampBox.setBounds (layout::badge);
    eqView.setBounds (layout::eqView);
    eqButton.setBounds (layout::eqButton);
    eqButton.setDescription ("Switch between the grille and the amp's EQ curve");
    eqButton.onClick = [this]
    {
        ampProcessor.setShowingEq (! ampProcessor.isShowingEq());
        showEq (ampProcessor.isShowingEq());
    };
    eqView.onScaleChosen = [this] (int dbPerLine) { ampProcessor.setEqScale (dbPerLine); };
    addChildComponent (eqView); // first, so the badge and button stay on top
    for (auto* c : std::initializer_list<juce::Component*> { &eqButton, &ampBox, &sensitivity, &levelMeter, &gainMeter })
        addAndMakeVisible (c);
    for (auto& panel : panels)
        for (auto* menu : std::initializer_list<juce::ComboBox*> { panel->speakerMenu.get(), panel->cabinetMenu.get() })
            if (menu != nullptr)
                addChildComponent (*menu);

    ampBox.onChange = [this]
    {
        if (const int id = ampBox.getSelectedId(); id > 0)
            ampAttachment.setValueAsCompleteGesture ((float) (id - 1)); // which shows it
    };
    ampAttachment.sendInitialUpdate();
    showEq (p.isShowingEq());
    timerCallback();

    setSize (layout::width, layout::height);
    startTimerHz (30);
}

LowVolumeAmpSimEditor::~LowVolumeAmpSimEditor()
{
    ampProcessor.getInputTap().setActive (false);
    ampProcessor.getOutputTap().setActive (false);
    setLookAndFeel (nullptr);
    for (auto& p : panels)
        p->setLookAndFeel (nullptr);
}

// By maker, the first word of the name, with a line between makers. Then those with a group of their own, such as the
// made-up amps, under its heading. The amps themselves
// stay in their saved order (see AmpModel::order).
void LowVolumeAmpSimEditor::fillAmpMenu()
{
    const auto& amps = ampProcessor.getAmps();
    std::vector<size_t> sorted (amps.size());
    std::iota (sorted.begin(), sorted.end(), (size_t) 0);
    std::sort (sorted.begin(), sorted.end(), [&] (size_t a, size_t b)
    {
        const int groups = amps[a].group.compareNatural (amps[b].group); // none comes first
        return groups != 0 ? groups < 0 : amps[a].name.compareNatural (amps[b].name) < 0;
    });

    juce::String lastMaker, lastGroup;
    for (const auto i : sorted)
    {
        const auto& group = amps[i].group;
        const auto maker = group.isNotEmpty() ? group : amps[i].name.upToFirstOccurrenceOf (" ", false, false);
        if (lastMaker.isNotEmpty() && maker != lastMaker)
            ampBox.addSeparator();
        if (group != std::exchange (lastGroup, group))
            ampBox.addSectionHeading (group);
        ampBox.addItem (amps[i].name, (int) i + 1);
        lastMaker = maker;
    }
}

void LowVolumeAmpSimEditor::showSelectedAmp()
{
    const auto selected = (size_t) juce::jlimit (0, (int) panels.size() - 1, ampBox.getSelectedId() - 1);
    for (size_t i = 0; i < panels.size(); ++i)
        panels[i]->setVisible (i == selected);
    // The shared controls sit where this amp's layout has room.
    const auto& amp = ampProcessor.getAmps()[selected];
    const int meterShift = looks[selected]->raisesMeters() ? layout::meterShift : 0;
    levelMeter.setBounds (layout::levelMeter.translated (0, meterShift));
    gainMeter.setBounds (layout::gainMeter.translated (0, meterShift));
    const auto& row = layout::smallRow (amp);
    sensitivity.placeAt (row, row.sensitivity);

    placeBadges();

    currentLook = looks[selected].get();
    setLookAndFeel (currentLook); // restyles the shared controls
    repaint();
}

void LowVolumeAmpSimEditor::showEq (bool show)
{
    eqView.setVisible (show);
    ampProcessor.getInputTap().setActive (show);
    ampProcessor.getOutputTap().setActive (show);
    eqButton.setButtonText (show ? "Grille" : "EQ");
    placeBadges();
    updateEqCurve();
}

// The menus on the grille: smaller, in the strip above the curve, while the EQ shows.
void LowVolumeAmpSimEditor::placeBadges()
{
    const bool eq = eqView.isVisible();
    ampBox.setBounds (eq ? layout::smallBadge : layout::badge);
    for (auto& panel : panels)
        if (auto* menu = panel->speakerMenu.get())
        {
            menu->setBounds (eq ? layout::smallSpeakers : layout::speakers);
            menu->setVisible (panel->isVisible());
        }
    for (auto& panel : panels)
        if (panel->cabinetMenu != nullptr)
            panel->cabinetMenu->setVisible (panel->isVisible() && ! eq); // there's no room above the curve
}

void LowVolumeAmpSimEditor::updateEqCurve()
{
    if (! eqView.isVisible())
        return;
    eqView.setScale (ampProcessor.getEqScale()); // may have come from a loaded project
    const auto index = (size_t) ampProcessor.getSelectedAmp();
    eqView.update (ampProcessor.getAmps()[index], ampProcessor.readSettings (index), ampProcessor.getCurrentRate());
}

void LowVolumeAmpSimEditor::timerCallback()
{
    if (eqView.isVisible() != ampProcessor.isShowingEq()) // a project was loaded
        showEq (ampProcessor.isShowingEq());
    updateEqCurve();
    for (auto& panel : panels)
        panel->showOutputs (ampProcessor.getTotalNumOutputChannels());
    if (eqView.isVisible())
        eqView.updateSpectra (ampProcessor.getInputTap(), ampProcessor.getOutputTap(), ampProcessor.getCurrentRate());

    // The level falls back slowly enough to read; the needles add their own lag.
    levelDb = juce::jmax (ampProcessor.getArtifactsLevelDb(), levelDb - 1.0f);
    levelMeter.setValue (levelDb);
    gainMeter.setValue (ampProcessor.getArtifactsGainDb());
}

void LowVolumeAmpSimEditor::paint (juce::Graphics& g)
{
    if (currentLook == nullptr)
        return;
    const float scale = juce::jlimit (1.0f, 3.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    g.drawImage (currentLook->getBackground (scale), getLocalBounds().toFloat());
}
