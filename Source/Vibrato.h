#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include "VoiceCurve.h"

namespace lvas
{
// Rounds off the ends of a 0 to 1 fade, so it has no corners to hear as ticks. Two
// opposite fades still add up to 1.
inline double softFade (double t) noexcept { return t * t * (3.0 - 2.0 * t); }

// In menu order, which is fixed: saved projects refer to it.
enum class VibratoMode { vibrato, tremolo, off, both };

struct VibratoSettings
{
    VibratoMode mode = VibratoMode::vibrato;
    double speedHz = 6.0;
    double depth = 0.7; // 0 to 1
};

// The AC30's Vibrato channel circuit, from M. Zollner's analysis ("Physics of the
// Electric Guitar", 10.8.2): the signal goes through two second-order all-pass
// networks, centred at 1040 and 4700 Hz, and the oscillator crossfades between
// them. That moves the phase (so the pitch) and, around the middle, the level. In
// the Tremolo position one network is switched off, which leaves its neighbour
// getting louder and quieter. (Both together isn't on the real amp: here the one
// oscillator drives the two at once.) A high-pass after the modulator, there to keep the
// oscillator's own throb out of the sound, takes away some bass.
//
// All of it is linear and adds no delay. When another channel is selected the
// audio isn't touched at all.
class VibratoStage
{
public:
    void prepare (double sampleRate, int numChannels, bool engaged, const VibratoSettings&);
    void jumpTo (bool engaged, const VibratoSettings&) noexcept;

    // Call once per block before process(). Changes fade over 30 ms.
    void setTarget (bool engaged, const VibratoSettings&) noexcept;
    void process (float* const* channels, int numChannels, int numSamples) noexcept;

    // The part that's there whatever the effect is doing.
    static Biquad designHighPass (double sampleRate);

    // One all-pass network (0 = lower, 1 = upper). Like the original it isn't
    // perfect: it dips about 2.5 dB at its centre.
    static Biquad designNetwork (int index, double sampleRate) noexcept;

private:
    struct Filter
    {
        Biquad c;
        double s1 = 0, s2 = 0;
        double process (double x) noexcept
        {
            const double y = c.b0 * x + s1;
            s1 = c.b1 * x - c.a1 * y + s2;
            s2 = c.b2 * x - c.a2 * y;
            return y;
        }
    };
    struct Channel { Filter lower, upper, highPass; };

    void clear() noexcept;

    std::vector<Channel> state;
    juce::SmoothedValue<double> engagedMix, vibratoMix, tremoloMix, bothMix;
    double speed = 6.0, speedTarget = 6.0, depth = 0.7, depthTarget = 0.7, glide = 1.0;
    double phase = 0.0, sampleRate = 48000.0;
};
} // namespace lvas
