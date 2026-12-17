#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "AmpEngine.h"
#include "SignalTap.h"

// The plugin: picks an amp and runs it. Each amp has its own set of tone and cut
// parameters, so switching amps never loses or misapplies a setting.
class LowVolumeAmpSimProcessor final : public juce::AudioProcessor
{
public:
    LowVolumeAmpSimProcessor();
    ~LowVolumeAmpSimProcessor() override = default;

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
    double getTailLengthSeconds() const override { return 0.1; }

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
    int getSelectedAmp() const noexcept;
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

    // Parameter IDs of one amp's own controls.
    struct AmpParamIds
    {
        std::array<juce::String, lvas::numToneKnobs> tone;
        juce::String artifacts, volume, lowCutFreq, lowCutSlope, highCutFreq, highCutSlope;
        // Only amps with several channels, or a vibrato channel, have these.
        juce::String channel, vibratoMode, vibratoSpeed, vibratoDepth;
    };
    static AmpParamIds paramIds (const lvas::AmpModel&);

    // Master volume in dB. The bottom of its range is silence.
    static constexpr float volumeOffDb = -60.0f, volumeMaxDb = 12.0f;

    // Slope menu: index -> dB/oct (0 = off).
    static constexpr std::array<int, 8> slopeChoices { 0, 6, 12, 18, 24, 30, 36, 48 };
    static juce::StringArray slopeNames();
    static juce::StringArray vibratoModeNames() { return { "Vibrato", "Tremolo", "Off", "Vib + Trem" }; } // as in VibratoMode

private:
    using RawParam = std::atomic<float>*;
    struct AmpParams
    {
        std::array<RawParam, lvas::numToneKnobs> tone {};
        RawParam artifacts = nullptr, volume = nullptr, lowCutFreq = nullptr, lowCutSlope = nullptr, highCutFreq = nullptr, highCutSlope = nullptr;
        RawParam channel = nullptr, vibratoMode = nullptr, vibratoSpeed = nullptr, vibratoDepth = nullptr; // null if the amp has none
    };

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout (const std::vector<lvas::AmpModel>&);
    void readAllSettings() noexcept; // parameters -> settings

    std::vector<lvas::AmpModel> amps;
    juce::AudioProcessorValueTreeState state;
    RawParam ampParam = nullptr;
    RawParam sensitivityParam = nullptr;
    std::vector<AmpParams> params;           // per amp
    std::vector<lvas::AmpSettings> settings; // per amp

    lvas::AmpSelector selector;
    SignalTap inputTap, outputTap;
    std::atomic<float> meterLevelDb { -120.0f }, meterGainDb { 0.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LowVolumeAmpSimProcessor)
};
