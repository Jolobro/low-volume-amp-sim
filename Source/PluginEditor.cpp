#include "PluginEditor.h"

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
                                             float defaultValue, juce::Component& popupParent, int x)
    : knob (name, state, paramId, defaultValue, popupParent, layout::smallRadius + 8, 36, layout::smallRadius)
{
    addAndMakeVisible (knob);
    addAndMakeVisible (value);
    value.setTitle (name + " value");
    value.setEditable (true);
    value.setBorderSize ({ 0, 0, 0, 0 });
    const int left = x - (layout::smallRadius + 8), top = layout::smallY - 36;
    value.setBounds (x + layout::smallTextOffset - left, layout::smallY - 13 - top, 90, 17);
    setBounds (left, top, 170, 72);
    setInterceptsMouseClicks (false, true);

    knob.onValueChange = [this] { value.setText (knob.getTextFromValue (knob.getValue()), juce::dontSendNotification); };
    value.onTextChange = [this]
    {
        knob.setValue (knob.getValueFromText (value.getText()), juce::sendNotificationSync);
        knob.onValueChange(); // also tidies up text that didn't change the value
    };
    knob.onValueChange();
}

void LowVolumeAmpSimEditor::SmallKnob::lookAndFeelChanged()
{
    if (auto* look = dynamic_cast<AmpLook*> (&getLookAndFeel()))
        value.setFont (look->valueFont());
}

LowVolumeAmpSimEditor::SmallMenu::SmallMenu (const juce::String& name, const juce::StringArray& items, APVTS& state, const juce::String& paramId, int x)
{
    setTitle (name);
    addItemList (items, 1); // before the attachment selects one
    attachment = std::make_unique<APVTS::ComboBoxAttachment> (state, paramId, *this);
    setBounds (x + layout::smallTextOffset, layout::smallY + 9, layout::menuWidth, 24);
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
    auto addSmallKnob = [&] (const char* name, size_t slot, int x) -> SmallKnob&
    { return add<SmallKnob> (name, state, P::slotId (slot), own.defaults[slot], popupParent, x); };
    const auto names = lvas::toneKnobNames (amp.toneCircuit);
    const auto slopes = P::slopeNames();
    const auto& row = layout::smallRow (amp.hasVibrato());
    const auto toneCount = lvas::toneKnobCount (amp.toneCircuit);
    const bool inRow = amp.look == lvas::AmpLookType::kruegerPanel;
    const auto bigCount = layout::bigToneKnobs (toneCount, inRow);
    for (size_t i = 0; i < bigCount; ++i)
        addKnob (names[i], own.toneSlots[i], layout::toneX (toneCount, i, inRow), layout::bigY, inRow ? layout::rowToneRadius : layout::toneRadius);
    AmpLook::setKnobColour (addKnob ("Drive", P::drive, layout::driveX, layout::bigY, layout::artifactsRadius), AmpLook::KnobColour::drive);
    AmpLook::setKnobColour (addKnob ("Artifacts", P::artifacts, layout::artifactsX, layout::bigY, layout::artifactsRadius), AmpLook::KnobColour::artifacts);
    addKnob ("Master", P::volume, layout::masterX, layout::bigY, layout::artifactsRadius);
    addSmallKnob ("Low Cut", P::lowCutFreq, row.lowCut);
    add<SmallMenu> ("Low Cut Slope", slopes, state, P::slotId (P::lowCutSlope), row.lowCut);
    addSmallKnob ("High Cut", P::highCutFreq, row.highCut);
    add<SmallMenu> ("High Cut Slope", slopes, state, P::slotId (P::highCutSlope), row.highCut);

    if (amp.hasVibrato())
        vibratoControls = { &addSmallKnob ("Vibrato Speed", P::vibratoSpeed, row.speed),
                            &add<SmallMenu> ("Vibrato Effect", P::vibratoModeNames(), state, P::slotId (P::vibratoMode), row.speed),
                            &addSmallKnob ("Vibrato Depth", P::vibratoDepth, row.depth) };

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
        cabinetMenu = std::make_unique<SmallMenu> ("Cabinet", P::cabinetNames(), state, P::slotId (P::cabinet), 0);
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

    // The vibrato's controls are dimmed when they do nothing.
    for (auto* c : vibratoControls)
    {
        c->setEnabled (channel.vibrato);
        c->setAlpha (channel.vibrato ? 1.0f : 0.35f);
    }
}

// ---- Editor --------------------------------------------------------------------------

LowVolumeAmpSimEditor::LowVolumeAmpSimEditor (LowVolumeAmpSimProcessor& p)
    : AudioProcessorEditor (&p),
      ampProcessor (p),
      sensitivity ("Sensitivity", p.getState(), LowVolumeAmpSimProcessor::sensitivityId, 0.0f, *this, layout::threeSmall.sensitivity),
      // The target for hard playing is -12 dB, where the red begins.
      levelMeter ("LEVEL", { { "-40", -40.0f, 0.05f }, { "-24", -24.0f, 0.4f }, { "-12", -12.0f, 0.75f }, { "0", 0.0f, 1.0f } }, true),
      gainMeter ("ARTIFACTS dB", { { "-12", -12.0f, 0.0f }, { "0", 0.0f, 0.5f }, { "+12", 12.0f, 1.0f } }, false)
{
    setOpaque (true);
    for (const auto& amp : p.getAmps())
    {
        looks.push_back (std::make_unique<AmpLook> (amp));
        panels.push_back (std::make_unique<AmpPanel> (amp, p.getControls (panels.size()), p.getState(), *this));
        panels.back()->setLookAndFeel (looks.back().get());
        addChildComponent (*panels.back());
        ampBox.addItem (amp.name, ampBox.getNumItems() + 1);
    }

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

    // Also called when the host changes the amp, through the attachment.
    ampBox.onChange = [this] { showSelectedAmp(); };
    ampAttachment = std::make_unique<APVTS::ComboBoxAttachment> (p.getState(), LowVolumeAmpSimProcessor::ampParamId, ampBox);
    showSelectedAmp();
    showEq (p.isShowingEq());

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

void LowVolumeAmpSimEditor::showSelectedAmp()
{
    const auto selected = (size_t) juce::jlimit (0, (int) panels.size() - 1, ampBox.getSelectedItemIndex());
    for (size_t i = 0; i < panels.size(); ++i)
        panels[i]->setVisible (i == selected);
    // The shared controls sit where this amp's layout has room.
    const auto& amp = ampProcessor.getAmps()[selected];
    const int meterShift = looks[selected]->raisesMeters() ? layout::meterShift : 0;
    levelMeter.setBounds (layout::levelMeter.translated (0, meterShift));
    gainMeter.setBounds (layout::gainMeter.translated (0, meterShift));
    sensitivity.setCentrePosition (layout::smallRow (amp.hasVibrato()).sensitivity + sensitivity.getWidth() / 2 - (layout::smallRadius + 8), sensitivity.getBounds().getCentreY());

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
