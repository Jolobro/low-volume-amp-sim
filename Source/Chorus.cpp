#include "Chorus.h"
#include "Vibrato.h" // softFade

namespace lvas
{
namespace
{
constexpr double twoPi = juce::MathConstants<double>::twoPi;

// How much of each speaker is in a single output. They partly cancel, so it's more than half: with this a guitar is
// on average about as loud as with the effect off.
constexpr double mixedGain = 0.8;
} // namespace

// A place in the delay lines, usually between two samples: it's read off the curve that fits the nearest six.
struct ChorusStage::Tap
{
    explicit Tap (double delay) noexcept : first ((size_t) delay - 2)
    {
        constexpr std::array<double, 6> scale { -1.0 / 120.0, 1.0 / 24.0, -1.0 / 12.0, 1.0 / 12.0, -1.0 / 24.0, 1.0 / 120.0 };
        const double x = delay - (double) first; // 2 to 3, among the points 0 to 5
        for (size_t i = 0; i < weights.size(); ++i)
        {
            weights[i] = scale[i];
            for (size_t other = 0; other < weights.size(); ++other)
                if (other != i)
                    weights[i] *= x - (double) other;
        }
    }

    double read (const std::vector<double>& line, size_t now) const noexcept
    {
        double sum = 0.0;
        for (size_t i = 0; i < weights.size(); ++i)
            sum += weights[i] * line[(now - first - i) & (line.size() - 1)];
        return sum;
    }

    size_t first; // samples ago
    std::array<double, 6> weights;
};

void ChorusStage::prepare (const ChorusModel& m, double fs, int numOutputs, const ChorusSettings& s)
{
    model = m;
    sampleRate = fs;
    middle = 0.0005 * (m.shortestMs + m.longestMs) * fs;
    follow = 1.0 - std::exp (-1.0 / (0.001 * fs));

    Speaker speaker;
    speaker.tone.setSections (designVoice (m.tone, fs), juce::Decibels::decibelsToGain (m.tone.outputGainDb));
    speaker.line.assign ((size_t) juce::nextPowerOfTwo ((int) (2.0 * middle) + 8), 0.0);
    speakers.assign ((size_t) numOutputs, speaker);

    for (auto* mix : { &chorusMix, &vibratoMix })
        mix->reset (fs, 0.03);
    for (auto* swing : { &chorusSwing, &vibratoSwing })
        swing->reset (fs, 0.1);
    jumpTo (s);
}

void ChorusStage::jumpTo (const ChorusSettings& s) noexcept
{
    for (auto& speaker : speakers)
    {
        speaker.tone.reset();
        std::fill (speaker.line.begin(), speaker.line.end(), 0.0);
    }
    phase = 0.0;
    setTarget (s);
    for (auto* v : { &chorusMix, &vibratoMix, &chorusSwing, &vibratoSwing })
        v->setCurrentAndTargetValue (v->getTargetValue());
    chorusDelay = middle + chorusSwing.getCurrentValue(); // where both are at phase 0
    vibratoDelay = middle + vibratoSwing.getCurrentValue();
}

void ChorusStage::setTarget (const ChorusSettings& s) noexcept
{
    const bool fixed = s.mode == ChorusMode::fixed, chorus = fixed || s.mode == ChorusMode::manual, vibrato = s.mode == ChorusMode::vibrato;
    chorusMix.setTargetValue (chorus ? 1.0 : 0.0);
    vibratoMix.setTargetValue (vibrato ? 1.0 : 0.0);
    if (chorus || vibrato) // on its way out it carries on as it was
        speed = fixed ? model.fixedHz : s.speedHz;

    if (chorus)
        chorusSwing.setTargetValue (0.0005 * (model.longestMs - model.shortestMs) * sampleRate * (fixed ? 1.0 : s.depth));
    if (vibrato)
    {
        // Moving the delay by a sine of this size bends the pitch by 2 pi x speed x size.
        const double bend = (std::exp2 (model.vibratoCents / 1200.0) - 1.0) / (twoPi * speed);
        vibratoSwing.setTargetValue (s.depth * juce::jmin (bend, 0.0005 * model.vibratoSweepMs) * sampleRate);
    }
}

void ChorusStage::process (float* const* outputs, int numOutputs, int numSamples) noexcept
{
    const auto count = juce::jmin ((size_t) numOutputs, speakers.size());
    const bool off = ! chorusMix.isSmoothing() && ! vibratoMix.isSmoothing()
                     && juce::exactlyEqual (chorusMix.getCurrentValue() + vibratoMix.getCurrentValue(), 0.0);

    for (int i = 0; i < numSamples; ++i)
    {
        // The lines are filled even when it's off, so there's something to fade to when it's switched on.
        ++position;
        for (size_t n = 0; n < count; ++n)
        {
            auto& line = speakers[n].line;
            line[position & (line.size() - 1)] = speakers[n].tone.processSample (outputs[n][i]);
        }
        if (off)
            continue;

        phase += speed / sampleRate;
        phase -= std::floor (phase);
        // The chorus's oscillator is a triangle, so its copy is either sharp or flat by the same amount all the time. The
        // vibrato's is a sine. The delay follows them with a lag of 1 ms, as in the CE-1, which rounds off the corners.
        chorusDelay += follow * (middle + chorusSwing.getNextValue() * (4.0 * std::abs (phase - 0.5) - 1.0) - chorusDelay);
        vibratoDelay += follow * (middle + vibratoSwing.getNextValue() * std::cos (twoPi * phase) - vibratoDelay);
        const Tap chorusTap (chorusDelay), vibratoTap (vibratoDelay);
        const double chorus = softFade (chorusMix.getNextValue()), vibrato = softFade (vibratoMix.getNextValue());

        for (size_t n = 0; n < count; ++n)
        {
            const double direct = speakers.size() == 1 ? mixedGain : n == 0 ? 1.0 : 0.0;
            const double effect = speakers.size() == 1 ? mixedGain : 1.0 - direct;
            const double x = outputs[n][i];
            outputs[n][i] = (float) ((1.0 - chorus - vibrato + chorus * direct) * x + chorus * effect * chorusTap.read (speakers[n].line, position)
                                     + vibrato * vibratoTap.read (speakers[n].line, position));
        }
    }
}
} // namespace lvas
