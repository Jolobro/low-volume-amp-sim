#include "PluginEditor.h"

// ---- Controls ------------------------------------------------------------------------

LowVolumeAmpSimEditor::Knob::Knob (const juce::String& name, APVTS& state, const juce::String& paramId,
                                   juce::Component& popupParent, int x, int y, int radius)
    : juce::Slider (juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox),
      attachment (state, paramId, *this)
{
    setTitle (name);
    constexpr float turn = juce::MathConstants<float>::twoPi;
    setRotaryParameters (turn - knobs::sweep, turn + knobs::sweep, true);
    const auto& param = *state.getParameter (paramId);
    setDoubleClickReturnValue (true, param.convertFrom0to1 (param.getDefaultValue()));
    setPopupDisplayEnabled (true, true, &popupParent);
    setBounds (juce::Rectangle<int> (juce::roundToInt ((float) radius * 2.6f), juce::roundToInt ((float) radius * 2.6f)).withCentre ({ x, y }));
}

LowVolumeAmpSimEditor::SmallKnob::SmallKnob (const juce::String& name, APVTS& state, const juce::String& paramId,
                                             juce::Component& popupParent, int x)
    : knob (name, state, paramId, popupParent, layout::smallRadius + 8, 36, layout::smallRadius)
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

template <typename Control, typename... Args>
Control& LowVolumeAmpSimEditor::AmpPanel::add (Args&&... args)
{
    auto owned = std::make_unique<Control> (std::forward<Args> (args)...);
    auto& control = *owned;
    controls.push_back (std::move (owned));
    addAndMakeVisible (control);
    return control;
}

LowVolumeAmpSimEditor::AmpPanel::AmpPanel (const lvas::AmpModel& a, APVTS& state, juce::Component& popupParent) : amp (a)
{
    const auto ids = LowVolumeAmpSimProcessor::paramIds (amp);
    const auto names = lvas::toneKnobNames (amp.toneCircuit);
    const auto slopes = LowVolumeAmpSimProcessor::slopeNames();
    const auto& row = layout::smallRow (amp.hasVibrato());
    for (size_t i = 0; i < lvas::numToneKnobs; ++i)
        toneKnobs.push_back (&add<Knob> (names[i], state, ids.tone[i], popupParent, layout::toneX[i], layout::bigY, layout::toneRadius));
    add<Knob> ("Artifacts", state, ids.artifacts, popupParent, layout::artifactsX, layout::bigY, layout::artifactsRadius);
    add<Knob> ("Master", state, ids.volume, popupParent, layout::masterX, layout::bigY, layout::artifactsRadius);
    add<SmallKnob> ("Low Cut", state, ids.lowCutFreq, popupParent, row.lowCut);
    add<SmallMenu> ("Low Cut Slope", slopes, state, ids.lowCutSlope, row.lowCut);
    add<SmallKnob> ("High Cut", state, ids.highCutFreq, popupParent, row.highCut);
    add<SmallMenu> ("High Cut Slope", slopes, state, ids.highCutSlope, row.highCut);

    if (amp.hasVibrato())
        vibratoControls = { &add<SmallKnob> ("Vibrato Speed", state, ids.vibratoSpeed, popupParent, row.speed),
                            &add<SmallMenu> ("Vibrato Effect", LowVolumeAmpSimProcessor::vibratoModeNames(), state, ids.vibratoMode, row.speed),
                            &add<SmallKnob> ("Vibrato Depth", state, ids.vibratoDepth, popupParent, row.depth) };

    if (amp.channels.size() > 1)
    {
        jassert (amp.channels.size() == layout::jackX.size());
        channelAttachment = std::make_unique<juce::ParameterAttachment> (*state.getParameter (ids.channel),
                                                                         [this] (float v) { showChannel (juce::roundToInt (v)); });
        for (size_t i = 0; i < amp.channels.size(); ++i)
        {
            auto& jack = add<InputJack> (amp.channels[i].name);
            jack.placeAt (layout::jackX[layout::jackX.size() - 1 - i]); // the main channel is on the right
            jack.onClick = [this, i, &jack]
            {
                if (jack.getToggleState()) // the one being unplugged reports too
                    channelAttachment->setValueAsCompleteGesture ((float) i);
            };
            jacks.push_back (&jack);
        }
        channelAttachment->sendInitialUpdate();
    }

    setInterceptsMouseClicks (false, true);
    setBounds (0, 0, layout::width, layout::height);
}

void LowVolumeAmpSimEditor::AmpPanel::showChannel (int index)
{
    const auto& channel = amp.channels[(size_t) juce::jlimit (0, (int) amp.channels.size() - 1, index)];
    for (size_t i = 0; i < jacks.size(); ++i)
        jacks[i]->setToggleState ((int) i == index, juce::dontSendNotification);

    // Controls that this channel doesn't go through are dimmed.
    auto setActive = [] (juce::Component& c, bool active)
    {
        c.setEnabled (active);
        c.setAlpha (active ? 1.0f : 0.35f);
    };
    for (size_t i = 0; i < toneKnobs.size(); ++i)
        setActive (*toneKnobs[i], channel.knobActive[i]);
    for (auto* c : vibratoControls)
        setActive (*c, channel.vibrato);
}

// ---- Editor --------------------------------------------------------------------------

LowVolumeAmpSimEditor::LowVolumeAmpSimEditor (LowVolumeAmpSimProcessor& p)
    : AudioProcessorEditor (&p),
      ampProcessor (p),
      sensitivity ("Sensitivity", p.getState(), LowVolumeAmpSimProcessor::sensitivityId, *this, layout::threeSmall.sensitivity),
      // The target for hard playing is -12 dB, where the red begins.
      levelMeter ("LEVEL", { { "-40", -40.0f, 0.05f }, { "-24", -24.0f, 0.4f }, { "-12", -12.0f, 0.75f }, { "0", 0.0f, 1.0f } }, true),
      gainMeter ("ARTIFACTS dB", { { "-12", -12.0f, 0.0f }, { "0", 0.0f, 0.5f }, { "+12", 12.0f, 1.0f } }, false)
{
    setOpaque (true);
    for (const auto& amp : p.getAmps())
    {
        looks.push_back (std::make_unique<AmpLook> (amp));
        panels.push_back (std::make_unique<AmpPanel> (amp, p.getState(), *this));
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
    const int meterShift = amp.channels.size() > 1 ? layout::meterShift : 0;
    levelMeter.setBounds (layout::levelMeter.translated (0, meterShift));
    gainMeter.setBounds (layout::gainMeter.translated (0, meterShift));
    sensitivity.setCentrePosition (layout::smallRow (amp.hasVibrato()).sensitivity + sensitivity.getWidth() / 2 - (layout::smallRadius + 8), sensitivity.getBounds().getCentreY());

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
    ampBox.setBounds (show ? layout::smallBadge : layout::badge);
    updateEqCurve();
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
