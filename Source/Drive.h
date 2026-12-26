#pragma once

#include <juce_dsp/juce_dsp.h>
#include "DriveCurves.h"
#include "PlayingLevel.h"
#include "VoiceCurve.h"

// Drive: the distortion of the amp turned up. The knob is the real amp's own Volume (or Gain), and the
// signal goes through the amp's stages in order, each bending it the way that circuit does.
//
// The voice curves already hold everything the amp does to a quiet signal. So whatever a stage does to
// the tone on the way in is taken off again at the end: quiet playing sounds as it does at 0, and only
// what gets distorted, and how, depends on it. At 0 none of this runs.
namespace lvas
{
// One step of the way through an amp.
struct DriveStep
{
    enum Type
    {
        bend,   // a stage that distorts
        gain,   // a plain change of level, such as a mixing resistor's loss
        shelf,  // (1 + s / zero) / (1 + s / pole): what a stage's capacitors do to the tone
        volume, // the knob, or a Master that goes up with it
        tone    // where the amp's tone controls are
    };
    Type type = gain;
    std::shared_ptr<const StageCurves> curves; // bend
    double amount = 1.0;                       // gain
    double zeroHz = 0, poleHz = 0;             // shelf
    // volume: how far this control is turned with Drive at 0 and at 10, its half-way resistance, and any capacitor
    // across its upper part, which fades as it's turned up. The voices were made with that at 'recorded'.
    double from = 0, to = 1, taper = 0.1;
    double potOhms = 1.0e6, sourceOhms = 0, brightFarads = 0, recorded = 0.5;
    // tone: on an input that doesn't really have them, only their change from the reference is heard, and nothing
    // of theirs is in the way of the stages after it.
    bool changeOnly = false;
};

// The level changes that keep the loudness the same as Drive goes up. A row for each of several playing levels, 6 dB
// apart with the typical one in the middle, since louder playing has more to lose.
struct DriveLevels
{
    // Where on the knob, 0 to 10. They're closer together at the bottom, where a hot guitar starts to distort all at once.
    // The first is for just above 0, since at 0 the amp is clean.
    static constexpr std::array<double, 16> knobs { 0.0, 0.2, 0.5, 1.0, 1.5, 2.0, 2.5, 3.0, 3.5, 4.0, 5.0, 6.0, 7.0, 8.0, 9.0, 10.0 };
    static constexpr size_t numRows = 7;
    static constexpr double playingDb (size_t row) noexcept { return typicalPlayingDb + 6.0 * ((double) row - 3.0); }
    double at (double knob, double playingDb) const noexcept; // knob: 0 to 1

    std::array<std::array<double, knobs.size()>, numRows> rows {};
};

struct DriveChain
{
    std::vector<DriveStep> steps;
    DriveLevels levels;
};

struct DriveModel
{
    std::vector<DriveChain> chains;
    std::vector<size_t> chainOf; // for each of the amp's inputs
};

// channelNames: the amp's inputs, in order.
juce::Result parseDrive (const juce::var& json, const juce::StringArray& channelNames, DriveModel& out);

// The volts that full scale stands for: a DI that peaks at -12 dBFS, as the plugin asks for, is a guitar peaking at 0.3 V.
constexpr double driveFullScaleVolts = 1.2;

class DriveStage
{
public:
    static constexpr int maxBlock = 128; // the longest it takes at once

    // playingDb: see PlayingLevel. Without the sensitivity, which is added to it here.
    void prepare (const DriveModel&, double sampleRate, int numChannels, double knob, double sensitivityDb, double playingDb, size_t input);

    // Goes straight to these settings, from silence.
    void jumpTo (double knob, double sensitivityDb, double playingDb, size_t input) noexcept;

    // Call once per block. False if Drive is at 0 and has faded out: the rest needn't run. 'started' says that it was
    // idle until now, so anything run alongside it should start from silence too.
    bool update (double knob, double sensitivityDb, double playingDb, size_t input, bool& started) noexcept;

    // Moves the settings on, and says how many of the samples left to process together.
    int advance (int samplesLeft) noexcept;

    // The two halves of the amp, before and after its tone controls.
    void beforeTone (float* const* audio, int numSamples) noexcept;
    void afterTone (float* const* audio, int numSamples) noexcept;
    bool isToneChangeOnly() const noexcept { return chains[active].changeOnly; }

    // How much of it to hear over the clean amp, 0 to 1, for the next sample.
    double nextMix() noexcept;

private:
    static constexpr int updateInterval = 16; // samples between new settings while the knob moves

    // What a step needs to run, for each audio channel.
    struct State
    {
        double charge = 0, offset = 0, load = 0;                // bend
        double input = 0, area = 0, loadedArea = 0, output = 0; // likewise: the last sample's
        double low = 0;                                         // shelf
    };
    struct Step
    {
        DriveStep model;
        std::vector<State> state;
        double chargeRate = 0, leakRate = 0, attack = 0, release = 0; // bend
        double level = 1, target = 1;                                // gain and volume
        double pole = 0, ratio = 1;                                  // shelf, and a volume's capacitor
    };
    struct Chain
    {
        std::vector<Step> before, after; // the last few of 'after' undo what the shelves did
        DriveLevels levels;
        bool changeOnly = false;
    };
    using Oversampler = juce::dsp::Oversampling<double>;

    void restartChain (size_t) noexcept;
    void setKnob (bool jump) noexcept;
    void run (std::vector<Step>&, Oversampler&, float* const*, int numSamples, bool last) noexcept;
    static void setShelf (Step&, double zeroHz, double poleHz, double rate) noexcept;

    std::vector<Chain> chains;
    std::vector<size_t> chainOf;
    size_t active = 0;
    std::unique_ptr<Oversampler> first, second;
    std::vector<Cascade> between; // per audio channel: see prepare()
    juce::AudioBuffer<double> block;
    double sampleRate = 48000.0, innerRate = 384000.0;
    int channelCount = 1;
    double offsetRate = 0;

    double knobTarget = 0, knobA = 0, knob = 0, knobCoeff = 1; // two smoothers in series
    double inputVolts = driveFullScaleVolts, inputTarget = driveFullScaleVolts;
    double playing = typicalPlayingDb, playingTarget = typicalPlayingDb;
    double outputLevel = 1, outputTarget = 1;
    juce::SmoothedValue<double> mix;
};
} // namespace lvas
