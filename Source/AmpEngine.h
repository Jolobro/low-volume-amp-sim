#pragma once

#include "AmpModel.h"
#include "Chorus.h"
#include "CutFilter.h"
#include "Vibrato.h"

namespace lvas
{
// One amp's knobs, as read from its parameters.
struct AmpSettings
{
    int channel = 0; // which input
    int speaker = 0; // which of the amp's speakers
    bool closedBack = false; // the 4x12 instead of an open-backed combo; only amps with the choice
    VibratoSettings vibrato; // heard on the Vibrato channel only
    ChorusSettings chorus; // these three only on amps that have them, and channels that do
    ReverbSettings reverb;
    TremoloSettings tremolo;
    SpecialKnobs specials {}; // the made-up amps' own effects
    ToneKnobs tone {};
    bool bright = false; // only amps with a Bright switch
    bool contour = false; // likewise
    double drive = 0.0;         // 0 to 1. At 0 the amp is clean
    double artifacts = 0.0;     // likewise
    double sensitivityDb = 0.0; // shifts the level Artifacts and Drive react to
    double playingDb = typicalPlayingDb; // how loud the playing gets, for Drive to keep its loudness: not a knob, see PlayingLevel
    double lowCutHz = 80.0, highCutHz = 12000.0;
    int lowCutSlope = 0, highCutSlope = 0; // dB/oct, 0 = off
    double volume = 1.0; // Master, as a linear gain
};

// The top of the High Cut knob.
constexpr double highCutMaxHz = 20000.0;

// How much of the voice's own treble roll-off (its rollOff bells) is left: all of it up
// to the recorded cut, fading to none with High Cut at the top of its range or off.
double rollOffAmount (double highCutHz, int highCutSlope, double recordedHighCutHz) noexcept;

// Every filter in an amp's path at these settings: tone controls, voice and cuts,
// exactly as the audio runs through them. Leaves out plain level (the voice's
// output gain and Master, but not a speaker's or cabinet's, so those can be compared), Drive, and what keeps moving: Artifacts and the effects.
std::vector<Biquad> designEqCurve (const AmpModel&, const AmpSettings&, double sampleRate);

// An amp as it was recorded: tone knobs at their reference and the main voice's own
// cuts, through the speaker it was recorded with.
AmpSettings defaultSettings (const AmpModel&);

// One amp's whole signal path: vibrato circuit (on that channel only), tone controls (with Drive's stages
// around them), Artifacts, the channel's voice, the speaker's change to it and the cabinet's, then Low Cut and High Cut, then
// any special effects, its reverb, tremolo and chorus, then Master volume.
class AmpEngine
{
public:
    // numOutputs: 2 with one channel in gives both sides the same sound, or a chorus its two speakers. 0 for as many as go in.
    void prepare (const AmpModel&, double sampleRate, int numChannels, const AmpSettings&, int numOutputs = 0);

    // Starts afresh at these settings, for when the amp has been idle.
    void restart (const AmpSettings&);

    // numChannels: those going in or coming out, whichever is more.
    void process (float* const* channels, int numChannels, int numSamples, const AmpSettings&) noexcept;

    const ArtifactsStage& getArtifacts() const noexcept { return artifacts; }

private:
    void prepareCuts (const AmpSettings&);
    ReverbSettings reverbOn (const AmpSettings&) const noexcept; // none on a channel without it
    TremoloSettings tremoloOn (const AmpSettings&) const noexcept;
    void processBlock (float* const* channels, int numChannels, int numSamples, const AmpSettings&, const float* playing) noexcept;
    void processDriven (float* const* channels, int numChannels, int numSamples, const AmpSettings&) noexcept;

    double sampleRate = 48000.0;
    int channelCount = 1, outputCount = 1; // audio channels
    std::vector<AmpChannel> inputs;
    double lowCutQ = 1.0, highCutQ = 1.0, recordedHighCutHz = highCutMaxHz;

    ToneStage tone;
    bool brightSwitch = false, contourSwitch = false;
    SwitchStage bright, contour, drivenBright, drivenContour;
    DriveStage drive;
    ArtifactsStage artifacts;
    VibratoStage vibrato;
    // A set of curves to choose from, with a crossfade when switching. Only the one in
    // use runs, and during a fade those fading out.
    class CurveBank
    {
    public:
        void prepare (const std::vector<Voice>&, double sampleRate, int numChannels, size_t selected, double rollOff = 1.0);
        void restart (size_t selected, double rollOff = 1.0);
        void setRollOff (double amount) noexcept { rollOff.setTargetValue (amount); }
        void select (size_t) noexcept;
        void processFrame (std::array<double, 2>&, int numChannels) noexcept; // one sample of each channel

    private:
        struct Curve
        {
            std::vector<Cascade> chains;   // one per audio channel
            Voice voice;                   // for its rollOff bells
            std::vector<Cascade> rollOffs; // likewise; empty if it has no such bells
            juce::SmoothedValue<double> mix;
            bool idle = false; // silent, so not worth running
        };
        void wake (Curve&) noexcept; // from silence, at the current roll-off
        void moveRollOff() noexcept;

        std::vector<Curve> curves;
        double sampleRate = 48000.0;
        juce::SmoothedValue<double> rollOff { 1.0 };
        int untilUpdate = 0; // samples
    };
    size_t cabinetCurve (const AmpSettings& s) const noexcept { return cabinetChoice && s.closedBack != builtClosed ? 1 : 0; }
    bool cabinetChoice = false, builtClosed = false;
    CurveBank voices, speakers, cabinets;
    // Two one-pole smoothers in series, so the level moves without a corner.
    double volumeA = 1.0, volume = 1.0, volumeCoeff = 1.0;
    CutFilter lowCut { BandType::lowCut }, highCut { BandType::highCut };
    std::optional<SpecialStage> special;
    std::optional<ReverbStage> reverb;
    std::optional<TremoloStage> tremolo;
    std::optional<ChorusStage> chorus;
};

// Every amp, with a short crossfade when switching between them. Only the
// selected amp uses CPU.
class AmpSelector
{
public:
    void prepare (const std::vector<AmpModel>&, double sampleRate, int maxBlock, int numChannels,
                  int selected, const std::vector<AmpSettings>&, int numOutputs = 0); // as for one amp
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
