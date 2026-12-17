#pragma once

#include "AmpLook.h"
#include "EqView.h"
#include "PluginProcessor.h"

class LowVolumeAmpSimEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit LowVolumeAmpSimEditor (LowVolumeAmpSimProcessor&);
    ~LowVolumeAmpSimEditor() override;

    void paint (juce::Graphics&) override;

private:
    using APVTS = juce::AudioProcessorValueTreeState;

    // A knob. Its value pops up while it's touched; double-click resets it.
    struct Knob final : public juce::Slider
    {
        Knob (const juce::String& name, APVTS&, const juce::String& paramId, juce::Component& popupParent, int x, int y, int radius);
        APVTS::SliderAttachment attachment;
    };

    // A small knob with its value printed beside it. Click the value to type one.
    struct SmallKnob final : public juce::Component
    {
        SmallKnob (const juce::String& name, APVTS&, const juce::String& paramId, juce::Component& popupParent, int x);
        void lookAndFeelChanged() override;

        Knob knob;
        juce::Label value;
    };

    // The menu under a small knob.
    struct SmallMenu final : public juce::ComboBox
    {
        SmallMenu (const juce::String& name, const juce::StringArray& items, APVTS&, const juce::String& paramId, int x);
        std::unique_ptr<APVTS::ComboBoxAttachment> attachment;
    };

    // One amp's own controls. Only the selected amp's panel is visible.
    struct AmpPanel final : public juce::Component
    {
        AmpPanel (const lvas::AmpModel&, APVTS&, juce::Component& popupParent);
        template <typename Control, typename... Args>
        Control& add (Args&&...);
        void showChannel (int);

        const lvas::AmpModel& amp;
        std::vector<std::unique_ptr<juce::Component>> controls;
        std::vector<juce::Component*> toneKnobs, vibratoControls;
        std::vector<InputJack*> jacks; // in channel order
        std::unique_ptr<juce::ParameterAttachment> channelAttachment;
    };

    void showSelectedAmp();
    void showEq (bool);
    void updateEqCurve();
    void timerCallback() override;

    LowVolumeAmpSimProcessor& ampProcessor;
    // Before the components that use them, so they outlive them.
    std::vector<std::unique_ptr<AmpLook>> looks;
    AmpLook* currentLook = nullptr;

    std::vector<std::unique_ptr<AmpPanel>> panels;
    // Shared by every amp.
    juce::ComboBox ampBox;
    SmallKnob sensitivity;
    NeedleMeter levelMeter, gainMeter;
    EqView eqView;
    juce::TextButton eqButton;
    std::unique_ptr<APVTS::ComboBoxAttachment> ampAttachment;
    float levelDb = -120.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LowVolumeAmpSimEditor)
};
