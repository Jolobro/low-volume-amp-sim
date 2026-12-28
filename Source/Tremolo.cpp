#include "Tremolo.h"

namespace lvas
{
namespace
{
double rateFor (double ms, double stepsPerSecond) noexcept { return 1.0 - std::exp (-1000.0 / (ms * stepsPerSecond)); }
} // namespace

double TremoloStage::driven (double turn) const noexcept
{
    return juce::jlimit (0.0, 1.0, 0.5 + model.hardness * std::sin (juce::MathConstants<double>::twoPi * turn));
}

double TremoloStage::levelWith (double knob, double u) const noexcept
{
    const double place = juce::jlimit (0.0, 10.0, 10.0 * knob);
    const auto below = std::min ((size_t) place, model.curve.size() - 2);
    const auto &low = model.curve[below], &high = model.curve[below + 1];
    const double along = place - (double) below;
    return (1.0 + (low[0] + along * (high[0] - low[0])) * u) / (1.0 + (low[1] + along * (high[1] - low[1])) * u);
}

void TremoloStage::prepare (const TremoloModel& m, double fs, const TremoloSettings& s)
{
    model = m;
    sampleRate = fs;
    onRate = rateFor (m.onMs, fs);
    offRate = rateFor (m.offMs, fs);
    knobRate = rateFor (20.0, fs);
    levelRate = rateFor (1.5, fs);
    jumpTo (s);
}

void TremoloStage::jumpTo (const TremoloSettings& s) noexcept
{
    phase = on = 0.0;
    target = { -1.0, -1.0 }; // so that it's worked out afresh
    setTarget (s);
    depth.jump (s.depth);
    makeUp.jump (makeUpTarget);
    level.jump (1.0);
    idle = s.depth <= 0.0;
}

void TremoloStage::setTarget (const TremoloSettings& s) noexcept
{
    if (juce::exactlyEqual (s.speedHz, target.speedHz) && juce::exactlyEqual (s.depth, target.depth))
        return;
    target = s;
    idle = idle && s.depth <= 0.0;

    // A few cycles in coarse steps, for how loud it is on average.
    constexpr int steps = 64;
    double u = 0.0, power = 0.0;
    for (int i = 0; i < 3 * steps; ++i)
    {
        const double wanted = driven ((double) i / steps);
        u += rateFor (wanted > u ? model.onMs : model.offMs, steps * s.speedHz) * (wanted - u);
        if (i >= 2 * steps)
            power += juce::square (levelWith (s.depth, u)) / steps;
    }
    makeUpTarget = 1.0 / std::sqrt (power);
}

void TremoloStage::process (float* const* outputs, int numOutputs, int numSamples) noexcept
{
    if (idle)
        return;
    for (int i = 0; i < numSamples; ++i)
    {
        phase += target.speedHz / sampleRate;
        phase -= std::floor (phase);
        const double wanted = driven (phase);
        on += (wanted > on ? onRate : offRate) * (wanted - on);
        // The Marshall's transistor would step at once. A few ms make it thump rather than tick.
        const double gain = makeUp.next (makeUpTarget, knobRate) * level.next (levelWith (depth.next (target.depth, knobRate), on), levelRate);
        for (int ch = 0; ch < numOutputs; ++ch)
            outputs[ch][i] = (float) (gain * outputs[ch][i]);
    }
    if (target.depth <= 0.0 && depth.value < 1.0e-6 && std::abs (makeUp.value - 1.0) < 1.0e-6 && std::abs (level.value - 1.0) < 1.0e-6)
    {
        depth.jump (0.0);
        makeUp.jump (1.0);
        level.jump (1.0);
        idle = true;
    }
}
} // namespace lvas
