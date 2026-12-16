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

LowVolumeAmpSimEditor::SlopeMenu::SlopeMenu (const juce::String& name, APVTS& state, const juce::String& paramId, int x)
{
    setTitle (name);
    addItemList (LowVolumeAmpSimProcessor::slopeNames(), 1); // before the attachment selects one
    attachment = std::make_unique<APVTS::ComboBoxAttachment> (state, paramId, *this);
    setBounds (x + layout::smallTextOffset, layout::smallY + 9, 102, 24);
}

LowVolumeAmpSimEditor::AmpPanel::AmpPanel (const lvas::AmpModel& amp, APVTS& state, juce::Component& popupParent)
{
    const auto ids = LowVolumeAmpSimProcessor::paramIds (amp);
    const auto names = lvas::toneKnobNames (amp.toneCircuit);
    for (size_t i = 0; i < lvas::numToneKnobs; ++i)
        controls.push_back (std::make_unique<Knob> (names[i], state, ids.tone[i], popupParent, layout::toneX[i], layout::bigY, layout::toneRadius));
    controls.push_back (std::make_unique<Knob> ("Artifacts", state, ids.artifacts, popupParent,
                                                layout::artifactsX, layout::bigY, layout::artifactsRadius));
    controls.push_back (std::make_unique<Knob> ("Master", state, ids.volume, popupParent,
                                                layout::masterX, layout::bigY, layout::artifactsRadius));
    controls.push_back (std::make_unique<SmallKnob> ("Low Cut", state, ids.lowCutFreq, popupParent, layout::lowCutX));
    controls.push_back (std::make_unique<SlopeMenu> ("Low Cut Slope", state, ids.lowCutSlope, layout::lowCutX));
    controls.push_back (std::make_unique<SmallKnob> ("High Cut", state, ids.highCutFreq, popupParent, layout::highCutX));
    controls.push_back (std::make_unique<SlopeMenu> ("High Cut Slope", state, ids.highCutSlope, layout::highCutX));
    for (auto& c : controls)
        addAndMakeVisible (*c);

    setInterceptsMouseClicks (false, true);
    setBounds (0, 0, layout::width, layout::height);
}

// ---- Editor --------------------------------------------------------------------------

LowVolumeAmpSimEditor::LowVolumeAmpSimEditor (LowVolumeAmpSimProcessor& p)
    : AudioProcessorEditor (&p),
      ampProcessor (p),
      sensitivity ("Sensitivity", p.getState(), LowVolumeAmpSimProcessor::sensitivityId, *this, layout::sensitivityX),
      // The target for hard playing is -12 dB, where the red begins.
      levelMeter ("LEVEL", { { "-40", -40.0f, 0.05f }, { "-24", -24.0f, 0.4f }, { "-12", -12.0f, 0.75f }, { "0", 0.0f, 1.0f } }, true),
      gainMeter ("ARTIFACTS dB", { { "-12", -12.0f, 0.0f }, { "0", 0.0f, 0.5f }, { "+12", 12.0f, 1.0f } }, false),
      voiceAttachment (p.getState(), LowVolumeAmpSimProcessor::voiceParamId, voiceSwitch)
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
    voiceSwitch.setBounds (juce::Rectangle<int> (40, 56).withCentre (layout::voiceSwitch));
    levelMeter.setBounds (layout::levelMeter);
    gainMeter.setBounds (layout::gainMeter);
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
    for (auto* c : std::initializer_list<juce::Component*> { &eqButton, &ampBox, &voiceSwitch, &sensitivity, &levelMeter, &gainMeter })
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
