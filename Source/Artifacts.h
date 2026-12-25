#pragma once

#include <juce_core/juce_core.h>
#include <array>
#include <vector>

// Artifacts: how a small clean amp's power section moves under the player's hands.
// Four slow or gentle gain changes driven by the playing level, with no waveshaping
// anywhere:
//   sag          the level drops after a hard hit, then recovers
//   bloom        as the sag recovers, the note swells slightly past where it was
//   low give     the bass gives way more than the mids
//   softening    the very front of a hard pick attack is rounded off
//
// The level is measured as the length of a 90-degree phase-split pair, which is
// constant for a steady note. A plain rectifier would ripple at twice the note's
// frequency, and the gain would turn that ripple into distortion.
namespace lvas
{
// Each amp's amounts, in dB with the knob fully up.
struct ArtifactsVoicing
{
    double sagDb = 0, bloomDb = 0, lowGiveDb = 0, softenDb = 0;
};

class ArtifactsStage
{
public:
    void prepare (double sampleRate, int numChannels, const ArtifactsVoicing&, double amount, double sensitivityDb);

    // Clears the detectors and goes straight to these settings.
    void jumpTo (double amount, double sensitivityDb) noexcept;

    // amount is 0 to 1. At 0 (once the knob has settled) the audio isn't touched.
    // sensitivityDb shifts the level the stage reacts to, not the audio.
    void setTarget (double amount, double sensitivityDb) noexcept;

    // 'key' is what to judge the playing by, if it isn't the audio itself: with Drive up, the clean amp's signal,
    // because a distorted one hardly changes in level.
    void process (float* const* channels, int numChannels, int numSamples, const float* const* key = nullptr) noexcept;

    // For the meters and tests, as of the last sample processed.
    double getLevelDb() const noexcept { return levelDb; }  // peak level, with sensitivity
    double getGainDb() const noexcept  { return highGainDb; } // above the bass band
    double getLowGainDb() const noexcept { return lowGainDb; }

private:
    // y = c + z^-1 / 1 + c z^-1
    struct Allpass
    {
        double c = 0, x1 = 0, y1 = 0;
        double process (double x) noexcept
        {
            const double y = c * (x - y1) + x1;
            x1 = x;
            y1 = y;
            return y;
        }
    };

    // One-pole follower with its own attack and release.
    struct Follower
    {
        double attack = 1, release = 1, value = 0;
        double process (double x) noexcept { return value += (x > value ? attack : release) * (x - value); }
    };

    struct Channel
    {
        std::array<Allpass, 6> real, imaginary;
        double lowAudio = 0, lowReal = 0, lowImaginary = 0;
    };

    double rate (double ms) const noexcept { return 1.0 - std::exp (-1000.0 / (ms * sampleRate)); }

    double sampleRate = 48000.0;
    ArtifactsVoicing voicing;
    std::vector<Channel> channels;

    Follower fast, slow, low;           // levels, as power
    Follower sagFast, sagSlow, bloom;   // 0 to 1
    double lowCoeff = 0, knobCoeff = 1;
    double amountTarget = 0, amountA = 0, amount = 0;
    double sensitivityTarget = 0, sensitivity = 0;
    double levelDb = -120.0, highGainDb = 0, lowGainDb = 0;
};
} // namespace lvas
