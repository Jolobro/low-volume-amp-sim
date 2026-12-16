#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

// Hands a mono copy of a signal (the plugin's input or output) from the audio thread to the window. It
// never waits and never touches the audio, so it adds no latency. If the window
// falls behind, samples are dropped from the copy only.
class SignalTap
{
public:
    // Only copies while the spectrum is on screen.
    void setActive (bool shouldCopy) noexcept { active.store (shouldCopy, std::memory_order_relaxed); }

    // Audio thread.
    void push (const juce::AudioBuffer<float>& audio, int numChannels, int numSamples) noexcept
    {
        if (! active.load (std::memory_order_relaxed) || numChannels < 1)
            return;
        const float gain = 1.0f / (float) numChannels;
        int done = 0;
        fifo.write (juce::jmin (numSamples, fifo.getFreeSpace())).forEach ([&] (int index)
        {
            float sum = 0.0f;
            for (int ch = 0; ch < numChannels; ++ch)
                sum += audio.getSample (ch, done);
            samples[(size_t) index] = sum * gain;
            ++done;
        });
    }

    // Window's thread: calls use (sample) for everything that has arrived.
    template <typename Use>
    int pull (Use&& use)
    {
        const int ready = fifo.getNumReady();
        fifo.read (ready).forEach ([&] (int index) { use (samples[(size_t) index]); });
        return ready;
    }

private:
    static constexpr int size = 1 << 15;
    juce::AbstractFifo fifo { size };
    std::array<float, (size_t) size> samples {};
    std::atomic<bool> active { false };
};
