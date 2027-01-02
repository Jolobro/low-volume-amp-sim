#include "Drive.h"

namespace lvas
{
namespace
{
constexpr double twoPi = juce::MathConstants<double>::twoPi;

// A pot's lower part, 0 to 1. As in ToneStack.cpp, a log one is 'middle' of its resistance half-way; 0.5 is a linear one.
double turned (double rotation, double middle) noexcept
{
    rotation = juce::jlimit (0.0, 1.0, rotation);
    if (std::abs (middle - 0.5) < 1.0e-6)
        return std::max (rotation, 1.0e-4);
    const double k = juce::square ((1.0 - middle) / middle);
    return std::max ((std::pow (k, rotation) - 1.0) / (k - 1.0), 1.0e-4);
}

// Every capacitor between two stages blocks DC, so the distortion of one can't shift the next for good.
constexpr double dcBlockHz = 5.0;
constexpr double maxVolts = 300.0; // more than any stage could be fed
} // namespace

double DriveLevels::at (double knob, double playingDb) const noexcept
{
    const double x = juce::jlimit (0.0, 10.0, knob * 10.0), y = juce::jlimit (0.0, double (numRows - 1), (playingDb - DriveLevels::playingDb (0)) / 6.0);
    const auto row = std::min ((size_t) y, numRows - 2);
    size_t column = 0;
    while (column + 2 < knobs.size() && x >= knobs[column + 1])
        ++column;
    const double along = (x - knobs[column]) / (knobs[column + 1] - knobs[column]);
    auto across = [&] (const std::array<double, knobs.size()>& r) { return r[column] + along * (r[column + 1] - r[column]); };
    const double lower = across (rows[row]);
    return lower + (y - (double) row) * (across (rows[row + 1]) - lower);
}

// ---- Reading -----------------------------------------------------------------------

juce::Result parseDrive (const juce::var& json, const juce::StringArray& channelNames, DriveModel& out)
{
    out = {};
    if (! json.isObject())
        return juce::Result::fail ("no 'drive'");
    const auto* listed = json["chains"].getArray();
    if (listed == nullptr || listed->isEmpty())
        return juce::Result::fail ("drive has no 'chains'");

    // "power": null says that there's no power amp to distort, so that one can't be left out by mistake.
    std::shared_ptr<StageCurves> power;
    if (! json.hasProperty ("power"))
        return juce::Result::fail ("drive has no 'power'");
    if (! json["power"].isVoid())
    {
        power = std::make_shared<StageCurves>();
        if (const auto r = solveStage (json["power"], *power); r.failed())
            return juce::Result::fail ("drive: " + r.getErrorMessage());
    }

    out.chainOf.assign ((size_t) channelNames.size(), (size_t) 0);
    std::vector<bool> covered ((size_t) channelNames.size(), false);
    for (const auto& c : *listed)
    {
        DriveChain chain;
        int tones = 0, volumes = 0;
        const auto* steps = c["steps"].getArray();
        if (steps == nullptr)
            return juce::Result::fail ("a drive chain has no 'steps'");
        for (const auto& s : *steps)
        {
            DriveStep step;
            const auto type = s["type"].toString();
            auto number = [&s] (const char* key, double fallback) { return (double) s.getProperty (key, fallback); };
            if (type == "gain")
            {
                step.type = DriveStep::gain;
                step.amount = number ("amount", 0.0);
                if (step.amount <= 0.0)
                    return juce::Result::fail ("a drive gain has no 'amount'");
            }
            else if (type == "shelf")
            {
                step.type = DriveStep::shelf;
                step.zeroHz = number ("zeroHz", 0.0);
                step.poleHz = number ("poleHz", 0.0);
                if (step.zeroHz <= 0.0 || step.poleHz <= 0.0)
                    return juce::Result::fail ("a drive shelf needs a zeroHz and a poleHz");
            }
            else if (type == "volume")
            {
                step.type = DriveStep::volume;
                step.from = number ("from", 0.0) / 10.0;
                step.to = number ("to", 10.0) / 10.0;
                step.taper = number ("taper", 0.1);
                step.potOhms = 1000.0 * number ("pot", 1000.0);
                step.sourceOhms = 1000.0 * number ("source", 0.0);
                step.brightFarads = 1.0e-12 * number ("brightPf", 0.0);
                step.recorded = number ("recorded", 5.0) / 10.0;
                if (step.taper <= 0.0 || step.taper >= 1.0 || step.from < 0.0 || step.to > 1.0 || step.from >= step.to)
                    return juce::Result::fail ("a drive volume's settings are out of range");
                if (step.from <= 0.0)
                    ++volumes; // one has to reach silence, or low settings wouldn't be clean
            }
            else if (type == "tone")
            {
                step.type = DriveStep::tone;
                step.changeOnly = s["changeOnly"];
                ++tones;
            }
            else
            {
                auto curves = std::make_shared<StageCurves>();
                if (const auto r = solveStage (s, *curves); r.failed())
                    return juce::Result::fail ("drive: " + r.getErrorMessage());
                step.type = DriveStep::bend;
                step.curves = std::move (curves);
            }
            chain.steps.push_back (std::move (step));
        }
        if (tones != 1 || volumes < 1)
            return juce::Result::fail ("a drive chain needs one 'tone' and a 'volume' from 0");

        if (power != nullptr)
        {
            DriveStep last;
            last.type = DriveStep::bend;
            last.curves = power;
            chain.steps.push_back (std::move (last));
        }

        if (const auto* levels = c["levelDb"].getArray())
        {
            auto& rows = chain.levels.rows;
            if (levels->size() != (int) rows.size())
                return juce::Result::fail ("a drive chain's 'levelDb' needs " + juce::String (rows.size()) + " rows");
            for (size_t r = 0; r < rows.size(); ++r)
            {
                const auto* row = (*levels)[(int) r].getArray();
                if (row == nullptr || row->size() != (int) rows[r].size())
                    return juce::Result::fail ("each row of a drive chain's 'levelDb' needs " + juce::String (rows[r].size()) + " values");
                for (size_t i = 0; i < rows[r].size(); ++i)
                    rows[r][i] = (*row)[(int) i];
            }
        }

        const auto* names = c["channels"].getArray();
        for (int i = 0; i < channelNames.size(); ++i)
            if (names == nullptr || names->contains (channelNames[i]))
            {
                if (covered[(size_t) i])
                    return juce::Result::fail ("two drive chains are for '" + channelNames[i] + "'");
                covered[(size_t) i] = true;
                out.chainOf[(size_t) i] = out.chains.size();
            }
        if (names != nullptr)
            for (const auto& name : *names)
                if (! channelNames.contains (name.toString()))
                    return juce::Result::fail ("drive names an unknown channel '" + name.toString() + "'");
        out.chains.push_back (std::move (chain));
    }
    if (std::find (covered.begin(), covered.end(), false) != covered.end())
        return juce::Result::fail ("an input has no drive chain");
    return juce::Result::ok();
}

// ---- DriveStage --------------------------------------------------------------------

void DriveStage::prepare (const DriveModel& model, double fs, int numChannels, double newKnob, double sensitivityDb, double playingDb, size_t input)
{
    sampleRate = fs;
    channelCount = numChannels;
    chainOf = model.chainOf;

    // Distortion makes harmonics far above the audio range, which would fold back down as wrong notes. So it runs
    // several times faster, 8x at 44.1 and 48 kHz, and each stage averages its curve from one sample to the next.
    const int doublings = fs < 60000.0 ? 3 : fs < 120000.0 ? 2 : 1;
    innerRate = fs * (1 << doublings);
    for (auto* o : { &first, &second })
    {
        *o = std::make_unique<Oversampler> ((size_t) numChannels, (size_t) doublings, Oversampler::filterHalfBandPolyphaseIIR, true);
        (*o)->initProcessing ((size_t) maxBlock);
    }
    block.setSize (numChannels, maxBlock);

    // Coming back down, harmonics just above half the sample rate fold to just below it. Nobody hears them there, but the
    // stages after the tone controls would mix them down to where they're heard. An 8th-order Butterworth takes them out:
    // flat to 20 kHz at 48 kHz.
    std::vector<Biquad> steep;
    const double w = std::tan (juce::MathConstants<double>::pi * 0.44);
    for (int i = 0; i < 4; ++i)
    {
        const double damping = 2.0 * std::sin (juce::MathConstants<double>::pi * (2 * i + 1) / 16.0), a0 = 1.0 + damping * w + w * w;
        steep.push_back ({ w * w / a0, 2.0 * w * w / a0, w * w / a0, 2.0 * (w * w - 1.0) / a0, (1.0 - damping * w + w * w) / a0 });
    }
    between.assign ((size_t) numChannels, {});
    for (auto& b : between)
        b.setSections (steep, 1.0);

    offsetRate = 1.0 - std::exp (-twoPi * dcBlockHz / innerRate);
    knobCoeff = 1.0 - std::exp (-updateInterval / (0.02 * fs));
    mix.reset (fs, 0.03);

    chains.clear();
    for (const auto& c : model.chains)
    {
        Chain chain;
        chain.levels = c.levels;
        std::vector<Step> undo;
        bool toneSeen = false;
        for (const auto& s : c.steps)
        {
            if (s.type == DriveStep::tone)
            {
                toneSeen = true;
                chain.changeOnly = s.changeOnly;
                continue;
            }
            Step step;
            step.model = s;
            step.state.assign ((size_t) numChannels, {});
            if (s.type == DriveStep::gain)
                step.level = step.target = s.amount;
            else if (s.type == DriveStep::shelf)
            {
                setShelf (step, s.zeroHz, s.poleHz, innerRate);
                auto back = step;
                setShelf (back, s.poleHz, s.zeroHz, innerRate);
                undo.push_back (std::move (back));
            }
            else if (s.type == DriveStep::volume && s.brightFarads > 0.0)
            {
                // Undone as it was recorded, wherever the knob is.
                const double lower = turned (s.recorded, s.taper), zero = 1.0 / (twoPi * s.brightFarads * s.potOhms * (1.0 - lower));
                auto back = step;
                back.model.type = DriveStep::shelf;
                setShelf (back, zero * (s.sourceOhms + s.potOhms) / (s.sourceOhms + s.potOhms * lower), zero, innerRate);
                undo.push_back (std::move (back));
            }
            else if (s.type == DriveStep::bend)
            {
                const auto& curves = *s.curves;
                if (! curves.gridCurrent.isEmpty())
                {
                    step.chargeRate = 1.0 / (curves.couplingFarads * innerRate);
                    step.leakRate = 1.0 / (curves.leakOhms * curves.couplingFarads * innerRate);
                }
                step.attack = 1.0 - std::exp (-1000.0 / (curves.attackMs * innerRate));
                step.release = 1.0 - std::exp (-1000.0 / (curves.releaseMs * innerRate));
            }
            (toneSeen ? chain.after : chain.before).push_back (std::move (step));
        }
        for (auto& u : undo)
            chain.after.push_back (std::move (u));
        chains.push_back (std::move (chain));
    }
    jumpTo (newKnob, sensitivityDb, playingDb, input);
}

void DriveStage::setShelf (Step& s, double zeroHz, double poleHz, double rate) noexcept
{
    // (1 + s / zero) / (1 + s / pole) is a one-pole low-pass at the pole mixed with the signal itself. Without
    // prewarping, the same with the two swapped cancels it exactly.
    const double g = juce::MathConstants<double>::pi * poleHz / rate;
    s.pole = g / (1.0 + g);
    s.ratio = poleHz / zeroHz;
}

void DriveStage::restartChain (size_t chain) noexcept
{
    active = chain;
    for (auto* steps : { &chains[chain].before, &chains[chain].after })
        for (auto& s : *steps)
            std::fill (s.state.begin(), s.state.end(), State {});
    for (auto& b : between)
        b.reset();
    first->reset();
    second->reset();
    knob = knobA = knobTarget;
    inputVolts = inputTarget;
    playing = playingTarget;
    setKnob (true);
}

void DriveStage::jumpTo (double newKnob, double sensitivityDb, double playingDb, size_t input) noexcept
{
    knobTarget = newKnob;
    playingTarget = playingDb;
    inputTarget = driveFullScaleVolts * juce::Decibels::decibelsToGain (sensitivityDb);
    restartChain (chainOf[input]);
    mix.setCurrentAndTargetValue (newKnob > 0.0 ? 1.0 : 0.0);
}

bool DriveStage::update (double newKnob, double sensitivityDb, double playingDb, size_t input, bool& started) noexcept
{
    if (std::abs (playingDb - playingTarget) >= 0.5) // in steps, so that it isn't on the move all the time
        playingTarget = playingDb;
    started = false;
    const bool wanted = newKnob > 0.0, silent = ! mix.isSmoothing() && juce::exactlyEqual (mix.getCurrentValue(), 0.0);
    inputTarget = driveFullScaleVolts * juce::Decibels::decibelsToGain (sensitivityDb);
    if (silent)
    {
        if (! wanted)
            return false;
        knobTarget = newKnob;
        restartChain (chainOf[input]);
        started = true;
    }
    if (wanted)
        knobTarget = newKnob; // on its way out it stays where it was: the fade does the rest
    // Another input can have other stages. It fades to the clean amp, which sounds much the same, and back from there.
    mix.setTargetValue (wanted && active == chainOf[input] ? 1.0 : 0.0);
    return true;
}

double DriveStage::nextMix() noexcept
{
    const double t = mix.getNextValue();
    return t * t * (3.0 - 2.0 * t);
}

// Works out every level that follows the knob.
void DriveStage::setKnob (bool jump) noexcept
{
    auto& chain = chains[active];
    double whole = inputVolts;
    for (auto* steps : { &chain.before, &chain.after })
        for (auto& s : *steps)
        {
            const auto& m = s.model;
            if (m.type == DriveStep::volume)
            {
                const double rotation = m.from + (m.to - m.from) * knob, lower = turned (rotation, m.taper);
                s.target = lower;
                if (m.brightFarads > 0.0)
                {
                    // Below the recorded setting it's left as it was, or a clean amp would turn thin.
                    const double at = std::max (lower, turned (m.recorded, m.taper));
                    const double zero = 1.0 / (twoPi * m.brightFarads * m.potOhms * std::max (1.0 - at, 1.0e-4));
                    setShelf (s, zero, zero * (m.sourceOhms + m.potOhms) / (m.sourceOhms + m.potOhms * at), innerRate);
                }
                whole *= s.target;
            }
            else if (m.type == DriveStep::gain)
                whole *= m.amount;
            else if (m.type == DriveStep::bend)
                whole *= m.curves->gain;
            if (jump)
                s.level = s.target;
        }

    const double sensitivityDb = juce::Decibels::gainToDecibels (inputVolts / driveFullScaleVolts);
    outputTarget = juce::Decibels::decibelsToGain (chain.levels.at (knob, playing + sensitivityDb)) / whole;
    if (jump)
        outputLevel = outputTarget;
}

void DriveStage::run (std::vector<Step>& steps, Oversampler& oversampler, float* const* audio, int numSamples, bool last) noexcept
{
    if (steps.empty()) // nothing distorts after the tone controls, so there's only the level to set
    {
        jassert (last);
        const double change = (outputTarget - outputLevel) / numSamples;
        for (int ch = 0; ch < channelCount; ++ch)
        {
            double level = outputLevel;
            for (int i = 0; i < numSamples; ++i)
                audio[ch][i] = (float) (audio[ch][i] * (level += change));
        }
        outputLevel = outputTarget;
        return;
    }

    for (int ch = 0; ch < channelCount; ++ch)
    {
        auto* wide = block.getWritePointer (ch);
        for (int i = 0; i < numSamples; ++i)
            wide[i] = audio[ch][i];
    }
    juce::dsp::AudioBlock<double> outer (block.getArrayOfWritePointers(), (size_t) channelCount, (size_t) numSamples);
    auto inner = oversampler.processSamplesUp (outer);
    const auto n = inner.getNumSamples();

    for (auto& s : steps)
    {
        const double step = (s.target - s.level) / (double) n;
        for (size_t ch = 0; ch < (size_t) channelCount; ++ch)
        {
            auto* x = inner.getChannelPointer (ch);
            auto& state = s.state[ch];
            if (s.model.type == DriveStep::bend)
            {
                const auto& c = *s.model.curves;
                double charge = state.charge, offset = state.offset, load = state.load;
                double before = state.input, area = state.area, loadedArea = state.loadedArea, flat = state.output;
                const bool charges = ! c.gridCurrent.isEmpty(), sags = ! c.loaded.isEmpty();
                const double scale = 2.0 / (c.fullOutput * c.fullOutput); // 1 for a sine that only just fits
                for (size_t i = 0; i < n; ++i)
                {
                    const double in = juce::jlimit (-maxVolts, maxVolts, x[i]) - charge;
                    if (charges)
                        charge += s.chargeRate * c.gridCurrent (in) - s.leakRate * charge;
                    const double moved = in - before, areaNow = c.shape.area (in);
                    const bool still = std::abs (moved) < 1.0e-4; // too little to divide by: the middle is as good
                    double y = still ? c.shape (in - 0.5 * moved) : (areaNow - area) / moved;
                    area = areaNow;
                    before = in;
                    if (sags)
                    {
                        const double loadedNow = c.loaded.area (in);
                        y += load * ((still ? c.loaded (in - 0.5 * moved) : (loadedNow - loadedArea) / moved) - y);
                        loadedArea = loadedNow;
                        const double now = std::min (1.0, scale * y * y);
                        load += (now > load ? s.attack : s.release) * (now - load);
                    }
                    flat = 1.5 * y - 0.5 * flat; // the averaging takes a little off the top, and this puts it back
                    y = flat;
                    offset += offsetRate * (y - offset);
                    x[i] = c.gain * (y - offset);
                }
                state.charge = charge;
                state.offset = offset;
                state.load = load;
                state.input = before;
                state.area = area;
                state.loadedArea = loadedArea;
                state.output = flat;
                continue;
            }

            const bool filters = s.model.type == DriveStep::shelf || s.model.brightFarads > 0.0;
            double low = state.low, level = s.level;
            for (size_t i = 0; i < n; ++i)
            {
                double y = x[i];
                if (filters)
                {
                    const double v = (y - low) * s.pole, lowNow = v + low;
                    low = lowNow + v;
                    y = lowNow + s.ratio * (y - lowNow);
                }
                if (s.model.type != DriveStep::shelf)
                {
                    level += step;
                    y *= level;
                }
                x[i] = y;
            }
            state.low = low;
        }
        s.level = s.target;
    }

    oversampler.processSamplesDown (outer);
    const double step = last ? (outputTarget - outputLevel) / numSamples : 0.0;
    for (int ch = 0; ch < channelCount; ++ch)
    {
        const auto* wide = block.getReadPointer (ch);
        double level = last ? outputLevel : 1.0;
        for (int i = 0; i < numSamples; ++i)
        {
            level += step;
            audio[ch][i] = (float) (wide[i] * level);
        }
    }
    if (last)
        outputLevel = outputTarget;
}

int DriveStage::advance (int remaining) noexcept
{
    const bool moving = ! juce::exactlyEqual (knob, knobTarget) || ! juce::exactlyEqual (inputVolts, inputTarget) || ! juce::exactlyEqual (playing, playingTarget);
    if (! moving)
        return juce::jmin (remaining, maxBlock);

    knobA += knobCoeff * (knobTarget - knobA);
    knob += knobCoeff * (knobA - knob);
    if (std::abs (knobTarget - knob) < 1.0e-5 && std::abs (knobTarget - knobA) < 1.0e-5)
        knob = knobA = knobTarget;
    inputVolts += knobCoeff * (inputTarget - inputVolts);
    if (std::abs (inputTarget - inputVolts) < 1.0e-5 * inputTarget)
        inputVolts = inputTarget;
    playing += knobCoeff * (playingTarget - playing);
    if (std::abs (playingTarget - playing) < 1.0e-4)
        playing = playingTarget;
    setKnob (false);
    return juce::jmin (remaining, updateInterval);
}

void DriveStage::beforeTone (float* const* audio, int numSamples) noexcept
{
    for (int ch = 0; ch < channelCount; ++ch)
        juce::FloatVectorOperations::multiply (audio[ch], (float) inputVolts, numSamples);
    if (! chains[active].before.empty())
    {
        run (chains[active].before, *first, audio, numSamples, false);
        for (int ch = 0; ch < channelCount; ++ch)
            for (int i = 0; i < numSamples; ++i)
                audio[ch][i] = (float) between[(size_t) ch].processSample (audio[ch][i]);
    }
}

void DriveStage::afterTone (float* const* audio, int numSamples) noexcept
{
    run (chains[active].after, *second, audio, numSamples, true);
}
} // namespace lvas
