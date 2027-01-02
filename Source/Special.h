#pragma once

#include <array>
#include <memory>
#include <optional>
#include <vector>
#include <juce_core/juce_core.h>

namespace lvas
{
// What only the made-up amps have: effects that no real amp here does, one knob each.
enum class SpecialType
{
    gate,     // shuts when the playing stops, so a lot of gain is silent between notes
    squeeze,  // a compressor
    wah,      // a filter that opens as far as a note is played hard
    ring,     // multiplied by a tone that drifts, for clangs and bells
    dropouts, // a bad connection: it cuts out, and sticks
    crush,    // few levels and few samples, like an early games console
    sub,      // a square wave an octave below, following the guitar
    whisper,  // breath, shaped like the notes
    voices    // the formants of a mouth, whose vowel follows the playing
};

// One of an amp's, as described by its JSON file.
struct SpecialModel
{
    SpecialType type = SpecialType::gate;
    juce::String knob;  // what the amp calls it
    double start = 0.0; // where its knob is when the amp is first chosen, 0 to 1
};

static constexpr size_t maxSpecials = 2; // on one amp
using SpecialKnobs = std::array<double, maxSpecials>; // 0 to 1

// Empty if there's no such type.
std::optional<SpecialType> specialTypeFrom (const juce::String& name);

// They come after the amp and before its reverb, in the order listed. They judge the playing by what goes into the amp,
// since a distorted signal hardly changes in level. At 0 the audio isn't touched and none of it runs.
class SpecialStage
{
public:
    static constexpr int maxBlock = 256; // the longest it takes at once

    SpecialStage();
    ~SpecialStage();
    SpecialStage (SpecialStage&&) noexcept;
    SpecialStage& operator= (SpecialStage&&) noexcept;

    void prepare (const std::vector<SpecialModel>&, double sampleRate, const SpecialKnobs&, double sensitivityDb);
    void jumpTo (const SpecialKnobs&, double sensitivityDb) noexcept; // from silence

    // Call once per block before process().
    void setTarget (const SpecialKnobs&, double sensitivityDb) noexcept;
    void process (const float* playing, float* const* outputs, int numOutputs, int numSamples) noexcept;

    struct Effect;

private:
    // Two one-pole smoothers in series, so nothing moves with a corner.
    struct Knob
    {
        double first = 0.0, value = 0.0, target = 0.0;
        bool idle = true;
    };
    std::vector<std::unique_ptr<Effect>> effects;
    std::array<Knob, maxSpecials> knobs;
    double knobRate = 1.0, sensitivity = 1.0;
};
} // namespace lvas
