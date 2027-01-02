#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "AmpEngine.h"
#include "SignalTap.h"

// The plugin: picks an amp and runs it.
//
// The host sees one set of controls, which always belong to the selected amp: their
// names follow it ("Knob 2: Mid", "Knob 2: Hi-Mid"). Behind them, every amp keeps its
// own settings, so switching amps never loses or misapplies one.
class LowVolumeAmpSimProcessor final : public juce::AudioProcessor,
                                       private juce::AudioProcessorParameter::Listener,
                                       private juce::AsyncUpdater,
                                       private juce::Timer
{
public:
    LowVolumeAmpSimProcessor();
    ~LowVolumeAmpSimProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}

    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override; // as long as the selected amp's reverb

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState& getState() noexcept { return state; }
    const std::vector<lvas::AmpModel>& getAmps() const noexcept { return amps; }

    static constexpr const char* ampParamId = "amp";
    static constexpr const char* sensitivityId = "sensitivity"; // suits the guitar, so shared by every amp

    // For the EQ view: an amp's settings as they are now, and the rate in use.
    lvas::AmpSettings readSettings (size_t ampIndex) const noexcept;
    int getSelectedAmp() const noexcept { return selectedAmp.load(); }
    double getCurrentRate() const noexcept { return getSampleRate() > 0.0 ? getSampleRate() : 48000.0; }

    // Whether the window shows the EQ curve instead of the grille. Saved with the
    // project, but not a parameter: it has nothing to do with the sound.
    bool isShowingEq() const { return state.state["showEq"]; }
    void setShowingEq (bool show) { state.state.setProperty ("showEq", show, nullptr); }

    // dB per line in the EQ view, saved the same way. 0 if never chosen.
    int getEqScale() const { return state.state["eqScale"]; }
    void setEqScale (int dbPerLine) { state.state.setProperty ("eqScale", dbPerLine, nullptr); }

    // The plugin's input and final output, for the spectra in the EQ view.
    SignalTap& getInputTap() noexcept { return inputTap; }
    SignalTap& getOutputTap() noexcept { return outputTap; }

    // For the meters: the level Artifacts sees, and what it's doing to the gain.
    float getArtifactsLevelDb() const noexcept { return meterLevelDb.load (std::memory_order_relaxed); }
    float getArtifactsGainDb() const noexcept  { return meterGainDb.load (std::memory_order_relaxed); }

    // The controls that belong to the selected amp, one parameter each.
    enum Slot
    {
        knob1, knob2, knob3, knob4, // treble, mid, bass and the amp's extra knob, if it has one
        switch1, switch2,
        artifacts, volume, lowCutFreq, lowCutSlope, highCutFreq, highCutSlope,
        channel, speaker, vibratoMode, vibratoSpeed, vibratoDepth,
        cabinet,
        drive,
        chorusMode, // its Speed and Depth are the vibrato's, and so are the tremolos'
        reverb, reverbWidth,
        special1, special2, // the made-up amps' own effects
        numSlots
    };
    static const char* slotId (size_t slot) noexcept; // parameter ID

    // How one amp uses them.
    struct AmpControls
    {
        std::array<bool, numSlots> used {};
        std::array<float, numSlots> defaults {}; // as recorded
        std::array<juce::String, numSlots> names, savedIds; // name shown by the host, and ID in saved projects
        std::array<size_t, lvas::numToneKnobs> toneSlots {}; // for each tone knob on the panel
        std::vector<int> speakerChoices; // for each of the amp's speakers, its place in the Speakers parameter
        int speakerFromChoice (int choice) const noexcept;
    };
    const AmpControls& getControls (size_t ampIndex) const noexcept { return controls[ampIndex]; }

    // Master volume in dB. The bottom of its range is silence.
    static constexpr float volumeOffDb = -60.0f, volumeMaxDb = 12.0f;

    // Slope menu: index -> dB/oct (0 = off).
    static constexpr std::array<int, 8> slopeChoices { 0, 6, 12, 18, 24, 30, 36, 48 };
    static juce::StringArray slopeNames();
    static juce::StringArray cabinetNames() { return { "Open back", "Closed 4x12" }; }
    static juce::StringArray vibratoModeNames() { return { "Vibrato", "Tremolo", "Off", "Vib + Trem" }; } // as in VibratoMode
    static juce::StringArray reverbWidthNames() { return { "Mono", "Stereo" }; }
    static juce::StringArray chorusModeNames() { return { "Vibrato", "Chorus off", "Manual chorus", "Fixed chorus" }; } // as in ChorusMode

private:
    template <typename Base> struct SharedParameter;

    static juce::StringArray allSpeakerNames (const std::vector<lvas::AmpModel>&);
    static std::vector<AmpControls> createControls (const std::vector<lvas::AmpModel>&);
    juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    void parameterValueChanged (int index, float value) override;
    void parameterGestureChanged (int, bool) override {}
    void handleAsyncUpdate() override { showSelectedAmp(); }
    void timerCallback() override;

    float getValue (size_t ampIndex, size_t slot) const noexcept;
    void storeChanges() noexcept;  // moved controls -> the active amp's settings
    void showSelectedAmp();        // the selected amp's settings -> controls, and their names
    void readAllSettings() noexcept;

    static float nothing() noexcept { return std::numeric_limits<float>::quiet_NaN(); }

    // These come before the parameters, which ask for names and defaults.
    std::vector<lvas::AmpModel> amps;
    std::vector<AmpControls> controls; // per amp
    std::atomic<int> selectedAmp { 0 }; // as the Amp parameter says

    // Every amp's settings: what the audio uses, and what's saved.
    using Values = std::array<std::atomic<float>, numSlots>;
    std::vector<Values> values;
    // Controls moved since the last storeChanges(), or NaN. They wait there so that when
    // the host changes the amp and a knob in the same block, in either order, the knob's
    // value goes to the new amp.
    Values moved;
    std::atomic<int> activeAmp { 0 }; // the amp that moved controls belong to
    int shownAmp = 0;                 // the amp the parameters show (message thread)

    juce::AudioProcessorValueTreeState state;
    std::atomic<float>* sensitivityParam = nullptr;
    int ampParamIndex = -1;
    std::vector<int> slotOfParam; // by parameter index; -1 if shared by every amp
    std::vector<lvas::AmpSettings> settings; // per amp

    lvas::AmpSelector selector;
    SignalTap inputTap, outputTap;
    std::atomic<float> meterLevelDb { -120.0f }, meterGainDb { 0.0f };
    // How loud this guitar gets, for Drive. Saved with the project, so that a bounce sounds like what was heard.
    lvas::PlayingLevel playingLevel;
    std::atomic<lvas::Playing> playing { lvas::Playing {} };
    static_assert (std::atomic<lvas::Playing>::is_always_lock_free);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LowVolumeAmpSimProcessor)
};
