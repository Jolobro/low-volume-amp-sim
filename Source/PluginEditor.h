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
        Knob (const juce::String& name, APVTS&, const juce::String& paramId, float defaultValue, juce::Component& popupParent, int x, int y, int radius);
        APVTS::SliderAttachment attachment;
    };

    // A small knob with its value printed beside it. Click the value to type one.
    struct SmallKnob final : public juce::Component
    {
        SmallKnob (const juce::String& name, APVTS&, const juce::String& paramId, float defaultValue, juce::Component& popupParent, const layout::SmallRow&, int x);
        void placeAt (const layout::SmallRow&, int x);
        void lookAndFeelChanged() override;

        Knob knob;
        juce::Label value;
    };

    // The menu under a small knob.
    struct SmallMenu final : public juce::ComboBox
    {
        SmallMenu (const juce::String& name, const juce::StringArray& items, APVTS&, const juce::String& paramId, const layout::SmallRow&, int x, int width);
        std::unique_ptr<APVTS::ComboBoxAttachment> attachment;
    };

    // The amp's speakers, in its own order: the parameter lists every amp's.
    struct SpeakerMenu final : public juce::ComboBox
    {
        SpeakerMenu (const lvas::AmpModel&, const LowVolumeAmpSimProcessor::AmpControls&, APVTS&);
        juce::ParameterAttachment attachment;
    };

    // One amp's own controls. Only the selected amp's panel is visible: the parameters
    // are shared, and show that amp's settings.
    struct AmpPanel final : public juce::Component
    {
        AmpPanel (const lvas::AmpModel&, const LowVolumeAmpSimProcessor::AmpControls&, APVTS&, juce::Component& popupParent);
        template <typename Control, typename... Args>
        Control& add (Args&&...);
        void showChannel (int);
        void showOutputs (int count); // of the plugin: the reverb needs two to be stereo
        void updateReverb();
        static void enable (const std::vector<juce::Component*>&, bool heard);

        const lvas::AmpModel& amp;
        std::vector<std::unique_ptr<juce::Component>> controls;
        // Dimmed when they do nothing.
        std::vector<juce::Component*> effectControls, reverbControls;
        juce::Component* reverbWidth = nullptr;
        bool reverbHeard = true, twoOutputs = true;
        std::vector<InputJack*> jacks; // in channel order
        std::unique_ptr<juce::ParameterAttachment> channelAttachment, chorusAttachment;
        std::unique_ptr<APVTS::ButtonAttachment> brightAttachment, contourAttachment; // null without the switch
        std::unique_ptr<juce::ComboBox> cabinetMenu; // likewise, but only with the grille showing
        std::unique_ptr<SpeakerMenu> speakerMenu; // null without a choice. It's on the grille, so the editor shows it.
    };

    void fillAmpMenu();
    void showSelectedAmp();
    void showEq (bool);
    void placeBadges();
    void updateEqCurve();
    void timerCallback() override;

    LowVolumeAmpSimProcessor& ampProcessor;
    // Before the components that use them, so they outlive them.
    std::vector<std::unique_ptr<AmpLook>> looks;
    AmpLook* currentLook = nullptr;

    std::vector<std::unique_ptr<AmpPanel>> panels;
    // Shared by every amp.
    juce::ComboBox ampBox; // grouped by maker, so its item IDs give the amps: each is the amp's place in getAmps() + 1
    SmallKnob sensitivity;
    NeedleMeter levelMeter, gainMeter;
    EqView eqView;
    juce::TextButton eqButton;
    juce::ParameterAttachment ampAttachment;
    float levelDb = -120.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LowVolumeAmpSimEditor)
};
