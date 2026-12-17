#pragma once

#include "AmpModel.h"
#include "CutFilter.h"
#include "Vibrato.h"

namespace lvas
{
// One amp's knobs, as read from its parameters.
struct AmpSettings
{
    int channel = 0; // which input
    VibratoSettings vibrato; // heard on the Vibrato channel only
    ToneKnobs tone {};
    double artifacts = 0.0;     // 0 to 1
    double sensitivityDb = 0.0; // shifts the level Artifacts reacts to
    double lowCutHz = 80.0, highCutHz = 12000.0;
    int lowCutSlope = 0, highCutSlope = 0; // dB/oct, 0 = off
    double volume = 1.0; // Master, as a linear gain
};

// Every filter in an amp's path at these settings: tone controls, voice and cuts,
// exactly as the audio runs through them. Leaves out plain level (the voice's
// output gain and Master) and what keeps moving: Artifacts and the vibrato.
std::vector<Biquad> designEqCurve (const AmpModel&, const AmpSettings&, double sampleRate);

// An amp as it was recorded: tone knobs at their reference and the main voice's own
// cuts.
AmpSettings defaultSettings (const AmpModel&);

// One amp's whole signal path: vibrato circuit (on that channel only), tone controls,
// Artifacts, the channel's voice, then Low Cut and High Cut, then Master volume.
class AmpEngine
{
public:
    void prepare (const AmpModel&, double sampleRate, int numChannels, const AmpSettings&);

    // Starts afresh at these settings, for when the amp has been idle.
    void restart (const AmpSettings&);

    void process (float* const* channels, int numChannels, int numSamples, const AmpSettings&) noexcept;

    const ArtifactsStage& getArtifacts() const noexcept { return artifacts; }

private:
    void prepareCuts (const AmpSettings&);

    // The tone knobs as the selected input hears them.
    ToneKnobs toneFor (const AmpSettings&) const noexcept;

    double sampleRate = 48000.0;
    int channelCount = 1; // audio channels
    std::vector<AmpChannel> inputs;
    ToneKnobs toneReference {};
    double lowCutQ = 1.0, highCutQ = 1.0;

    ToneStage tone;
    ArtifactsStage artifacts;
    VibratoStage vibrato;
    // Every voice always runs, so switching can crossfade without clicks.
    struct RunningVoice
    {
        std::vector<Cascade> chains; // one per audio channel
        juce::SmoothedValue<double> mix;
    };
    std::vector<RunningVoice> voices;
    // Two one-pole smoothers in series, so the level moves without a corner.
    double volumeA = 1.0, volume = 1.0, volumeCoeff = 1.0;
    CutFilter lowCut { BandType::lowCut }, highCut { BandType::highCut };
};

// Every amp, with a short crossfade when switching between them. Only the
// selected amp uses CPU.
class AmpSelector
{
public:
    void prepare (const std::vector<AmpModel>&, double sampleRate, int maxBlock, int numChannels,
                  int selected, const std::vector<AmpSettings>&);
    void process (float* const* channels, int numChannels, int numSamples,
                  int selected, const std::vector<AmpSettings>&) noexcept;

    // The selected amp's, for the meters.
    const ArtifactsStage& getArtifacts() const noexcept { return engines[(size_t) current].getArtifacts(); }

private:
    std::vector<AmpEngine> engines;
    juce::AudioBuffer<float> outgoing;
    int current = 0, previous = 0;
    int fadeSamples = 0, fadeRemaining = 0;
};
} // namespace lvas
