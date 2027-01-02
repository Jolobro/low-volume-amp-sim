#include "AmpEngine.h"

namespace lvas
{
double rollOffAmount (double hz, int slope, double recordedHz) noexcept
{
    if (slope <= 0)
        return 0.0;
    if (hz <= recordedHz || recordedHz >= highCutMaxHz)
        return 1.0;
    return juce::jlimit (0.0, 1.0, std::log (highCutMaxHz / hz) / std::log (highCutMaxHz / recordedHz));
}

std::vector<Biquad> designEqCurve (const AmpModel& amp, const AmpSettings& s, double fs)
{
    const auto& channel = amp.channels[(size_t) s.channel];
    ToneStage tone;
    tone.prepare (fs, 1, amp.toneCircuit, amp.toneReference, s.tone);
    auto all = tone.getSections();

    auto add = [&all] (const std::vector<Biquad>& more) { all.insert (all.end(), more.begin(), more.end()); };
    if (s.bright && hasBrightSwitch (amp.toneCircuit))
        add ({ matchSection (brightSection (amp.toneCircuit), fs) });
    if (s.contour && hasContourSwitch (amp.toneCircuit))
        add ({ matchSection (contourSection (amp.toneCircuit), fs) });
    if (channel.vibrato)
        add ({ VibratoStage::designHighPass (fs) });
    const auto* lc = findCut (amp.mainVoice(), BandType::lowCut);
    const auto* hc = findCut (amp.mainVoice(), BandType::highCut);
    const auto voice = withoutCuts (amp.voiceOf (s.channel));
    add (designVoice (withoutRollOff (voice), fs));
    add (designVoice (rollOffOf (voice, rollOffAmount (s.highCutHz, s.highCutSlope, hc != nullptr ? hc->freqHz : highCutMaxHz)), fs));
    auto addChange = [&] (const Voice& change)
    {
        add (designVoice (change, fs));
        Biquad level;
        level.b0 = juce::Decibels::decibelsToGain (change.outputGainDb);
        add ({ level });
    };
    addChange (amp.speakers[(size_t) s.speaker].change);
    if (amp.cabinet.hasChoice && s.closedBack != amp.cabinet.builtClosed)
        addChange (amp.cabinet.change);

    add (designCut (BandType::lowCut, s.lowCutHz, s.lowCutSlope, lc != nullptr ? lc->q : 1.0, fs));
    add (designCut (BandType::highCut, s.highCutHz, s.highCutSlope, hc != nullptr ? hc->q : 1.0, fs));
    return all;
}

AmpSettings defaultSettings (const AmpModel& amp)
{
    AmpSettings s;
    s.tone = amp.toneReference;
    s.closedBack = amp.cabinet.builtClosed;
    if (amp.chorus) // where Manual sounds as Fixed does
        s.chorus = { ChorusMode::off, amp.chorus->fixedHz, 1.0 };
    if (amp.reverb)
        s.reverb.stereo = amp.reverb->stereo;
    if (amp.tremolo)
        s.tremolo.speedHz = amp.tremolo->speedHz;
    if (const auto* c = findCut (amp.mainVoice(), BandType::lowCut))  { s.lowCutHz = c->freqHz;  s.lowCutSlope = c->slopeDbPerOct; }
    if (const auto* c = findCut (amp.mainVoice(), BandType::highCut)) { s.highCutHz = c->freqHz; s.highCutSlope = c->slopeDbPerOct; }
    return s;
}

// ---- CurveBank ---------------------------------------------------------------------

void AmpEngine::CurveBank::prepare (const std::vector<Voice>& choices, double fs, int numChannels, size_t selected, double rollOffNow)
{
    sampleRate = fs;
    rollOff.reset (fs, 0.05);
    curves.clear();
    for (const auto& choice : choices)
    {
        Curve curve;
        curve.chains.assign ((size_t) numChannels, {});
        for (auto& c : curve.chains)
            c.setSections (designVoice (withoutRollOff (choice), fs), juce::Decibels::decibelsToGain (choice.outputGainDb));
        curve.voice = choice;
        if (! rollOffOf (choice, 1.0).bands.empty())
            curve.rollOffs.assign ((size_t) numChannels, {});
        curve.mix.reset (fs, 0.03);
        curves.push_back (std::move (curve));
    }
    restart (selected, rollOffNow);
}

void AmpEngine::CurveBank::restart (size_t selected, double rollOffNow)
{
    rollOff.setCurrentAndTargetValue (rollOffNow);
    untilUpdate = 0;
    for (size_t i = 0; i < curves.size(); ++i)
    {
        wake (curves[i]);
        curves[i].mix.setCurrentAndTargetValue (selected == i ? 1.0 : 0.0);
        curves[i].idle = selected != i;
    }
}

void AmpEngine::CurveBank::wake (Curve& curve) noexcept
{
    for (auto& c : curve.chains)
        c.reset();
    if (curve.rollOffs.empty())
        return;
    // A few small allocations, accepted for a rare, deliberate edit as in CutFilter.
    const auto sections = designVoice (rollOffOf (curve.voice, rollOff.getCurrentValue()), sampleRate);
    for (auto& c : curve.rollOffs)
        c.setSections (sections, 1.0);
}

// Glides the bells towards the knob in small steps, as CutFilter does with its own.
void AmpEngine::CurveBank::moveRollOff() noexcept
{
    if (untilUpdate > 0)
    {
        --untilUpdate;
        return;
    }
    if (! rollOff.isSmoothing())
        return;
    const double amount = rollOff.skip (CutFilter::updateInterval);
    untilUpdate = CutFilter::updateInterval - 1;
    for (auto& curve : curves)
    {
        if (curve.idle || curve.rollOffs.empty())
            continue; // wake() brings an idle one up to date
        const auto sections = designVoice (rollOffOf (curve.voice, amount), sampleRate);
        for (auto& c : curve.rollOffs)
            c.rampTo (sections, CutFilter::updateInterval);
    }
}

void AmpEngine::CurveBank::select (size_t selected) noexcept
{
    for (size_t i = 0; i < curves.size(); ++i)
    {
        if (selected == i && curves[i].idle)
        {
            // It starts from silence, and has settled by the time it's heard: the fade begins slowly.
            wake (curves[i]);
            curves[i].idle = false;
        }
        curves[i].mix.setTargetValue (selected == i ? 1.0 : 0.0);
    }
}

void AmpEngine::CurveBank::processFrame (std::array<double, 2>& frame, int numChannels) noexcept
{
    moveRollOff();
    std::array<double, 2> out {};
    for (auto& curve : curves)
    {
        if (curve.idle)
            continue;
        const double mix = softFade (curve.mix.getNextValue());
        for (size_t ch = 0; ch < (size_t) numChannels; ++ch)
        {
            double y = curve.chains[ch].processSample (frame[ch]);
            if (! curve.rollOffs.empty())
                y = curve.rollOffs[ch].processSample (y);
            out[ch] += mix * y;
        }
        if (! curve.mix.isSmoothing() && juce::exactlyEqual (curve.mix.getTargetValue(), 0.0))
            curve.idle = true; // faded out
    }
    frame = out;
}

// ---- AmpEngine ---------------------------------------------------------------------

void AmpEngine::prepare (const AmpModel& amp, double fs, int numChannels, const AmpSettings& s, int numOutputs)
{
    sampleRate = fs;
    channelCount = numChannels;
    outputCount = juce::jmax (numChannels, numOutputs);

    inputs = amp.channels;

    vibrato.prepare (fs, numChannels, inputs[(size_t) s.channel].vibrato, s.vibrato);
    tone.prepare (fs, numChannels, amp.toneCircuit, amp.toneReference, s.tone);
    brightSwitch = hasBrightSwitch (amp.toneCircuit);
    bright.prepare (fs, numChannels, brightSection (amp.toneCircuit), brightSwitch && s.bright);
    contourSwitch = hasContourSwitch (amp.toneCircuit);
    contour.prepare (fs, numChannels, contourSection (amp.toneCircuit), contourSwitch && s.contour);
    drivenBright = bright;
    drivenContour = contour;
    drive.prepare (amp.drive, fs, numChannels, s.drive, s.sensitivityDb, s.playingDb, (size_t) s.channel);
    artifacts.prepare (fs, numChannels, amp.artifacts, s.artifacts, s.sensitivityDb);

    const auto* lc = findCut (amp.mainVoice(), BandType::lowCut);
    const auto* hc = findCut (amp.mainVoice(), BandType::highCut);
    recordedHighCutHz = hc != nullptr ? hc->freqHz : highCutMaxHz;

    // The voices' own cuts are replaced by the adjustable Low Cut / High Cut.
    std::vector<Voice> curves;
    for (const auto& v : amp.voices)
        curves.push_back (withoutCuts (v));
    voices.prepare (curves, fs, numChannels, inputs[(size_t) s.channel].voice, rollOffAmount (s.highCutHz, s.highCutSlope, recordedHighCutHz));

    curves.clear();
    for (const auto& speaker : amp.speakers)
        curves.push_back (speaker.change);
    speakers.prepare (curves, fs, numChannels, (size_t) s.speaker);

    cabinetChoice = amp.cabinet.hasChoice;
    builtClosed = amp.cabinet.builtClosed;
    curves.assign (1, {}); // the one the voices were made with changes nothing
    if (cabinetChoice)
        curves.push_back (amp.cabinet.change);
    cabinets.prepare (curves, fs, numChannels, cabinetCurve (s));

    volumeCoeff = 1.0 - std::exp (-1.0 / (0.01 * fs));
    volume = volumeA = s.volume;
    lowCutQ = lc != nullptr ? lc->q : 1.0;
    highCutQ = hc != nullptr ? hc->q : 1.0;
    prepareCuts (s);

    special.reset();
    if (! amp.specials.empty())
        special.emplace().prepare (amp.specials, fs, s.specials, s.sensitivityDb);
    reverb.reset();
    if (amp.reverb)
        reverb.emplace().prepare (*amp.reverb, fs, outputCount, reverbOn (s));
    tremolo.reset();
    if (amp.tremolo)
        tremolo.emplace().prepare (*amp.tremolo, fs, tremoloOn (s));
    chorus.reset();
    if (amp.chorus)
        chorus.emplace().prepare (*amp.chorus, fs, outputCount, s.chorus);
}

ReverbSettings AmpEngine::reverbOn (const AmpSettings& s) const noexcept
{
    return inputs[(size_t) s.channel].reverb ? s.reverb : ReverbSettings { 0.0, s.reverb.stereo };
}

TremoloSettings AmpEngine::tremoloOn (const AmpSettings& s) const noexcept
{
    return inputs[(size_t) s.channel].tremolo ? s.tremolo : TremoloSettings { s.tremolo.speedHz, 0.0 };
}

void AmpEngine::prepareCuts (const AmpSettings& s)
{
    lowCut.prepare (sampleRate, channelCount, s.lowCutHz, s.lowCutSlope, lowCutQ);
    highCut.prepare (sampleRate, channelCount, s.highCutHz, s.highCutSlope, highCutQ);
}

void AmpEngine::restart (const AmpSettings& s)
{
    // Runs on the audio thread. Like a slope change in CutFilter, preparing the
    // cuts makes a few small allocations: accepted for a rare, deliberate edit.
    vibrato.jumpTo (inputs[(size_t) s.channel].vibrato, s.vibrato);
    tone.jumpTo (s.tone);
    bright.jumpTo (brightSwitch && s.bright);
    contour.jumpTo (contourSwitch && s.contour);
    drivenBright.jumpTo (brightSwitch && s.bright);
    drivenContour.jumpTo (contourSwitch && s.contour);
    drive.jumpTo (s.drive, s.sensitivityDb, s.playingDb, (size_t) s.channel);
    artifacts.jumpTo (s.artifacts, s.sensitivityDb);
    voices.restart (inputs[(size_t) s.channel].voice, rollOffAmount (s.highCutHz, s.highCutSlope, recordedHighCutHz));
    speakers.restart ((size_t) s.speaker);
    cabinets.restart (cabinetCurve (s));
    volume = volumeA = s.volume;
    prepareCuts (s);
    if (special)
        special->jumpTo (s.specials, s.sensitivityDb);
    if (reverb)
        reverb->jumpTo (reverbOn (s));
    if (tremolo)
        tremolo->jumpTo (tremoloOn (s));
    if (chorus)
        chorus->jumpTo (s.chorus);
}

// The clean amp keeps running beside the driven one: Artifacts judges the playing by it, and it's there to fade to.
void AmpEngine::processDriven (float* const* channels, int numChannels, int numSamples, const AmpSettings& s) noexcept
{
    std::array<std::array<float, DriveStage::maxBlock>, 2> buffer;
    std::array<float*, 2> driven { buffer[0].data(), buffer[1].data() }, clean {};
    for (int start = 0; start < numSamples;)
    {
        const int n = drive.advance (numSamples - start);
        for (int ch = 0; ch < 2; ++ch) // Drive works on every channel it was prepared for, so give it silence in any that's missing
        {
            if (ch < numChannels)
            {
                clean[(size_t) ch] = channels[ch] + start;
                std::copy_n (clean[(size_t) ch], n, driven[(size_t) ch]);
            }
            else
                std::fill_n (driven[(size_t) ch], n, 0.0f);
        }

        drive.beforeTone (driven.data(), n);
        tone.process (clean.data(), numChannels, n, driven.data());
        bright.process (clean.data(), numChannels, n, brightSwitch && s.bright);
        contour.process (clean.data(), numChannels, n, contourSwitch && s.contour);
        drivenBright.process (driven.data(), numChannels, n, brightSwitch && s.bright);
        drivenContour.process (driven.data(), numChannels, n, contourSwitch && s.contour);
        if (drive.isToneChangeOnly())
            tone.undo (driven.data(), numChannels, n);
        drive.afterTone (driven.data(), n);
        if (! drive.isToneChangeOnly())
            tone.undo (driven.data(), numChannels, n);

        for (int i = 0; i < n; ++i)
        {
            const auto mix = (float) drive.nextMix();
            for (size_t ch = 0; ch < (size_t) numChannels; ++ch)
            {
                const float dry = clean[ch][i];
                clean[ch][i] = dry + mix * (driven[ch][i] - dry);
                driven[ch][i] = dry;
            }
        }
        artifacts.process (clean.data(), numChannels, n, driven.data());
        start += n;
    }
}

void AmpEngine::process (float* const* channels, int numChannels, int numSamples, const AmpSettings& s) noexcept
{
    if (! special)
    {
        processBlock (channels, numChannels, numSamples, s, nullptr);
        return;
    }
    // The special effects judge the playing by what comes in, so that's kept, a little at a time.
    std::array<float, SpecialStage::maxBlock> playing;
    for (int start = 0; start < numSamples; start += SpecialStage::maxBlock)
    {
        const int n = juce::jmin (SpecialStage::maxBlock, numSamples - start), heard = juce::jmin (numChannels, channelCount, 2);
        std::array<float*, 2> part {};
        for (int ch = 0; ch < juce::jmin (numChannels, 2); ++ch)
            part[(size_t) ch] = channels[ch] + start;
        for (int i = 0; i < n; ++i)
            playing[(size_t) i] = heard > 1 ? 0.5f * (part[0][i] + part[1][i]) : part[0][i];
        processBlock (part.data(), juce::jmin (numChannels, 2), n, s, playing.data());
    }
}

void AmpEngine::processBlock (float* const* channels, int numChannels, int numSamples, const AmpSettings& s, const float* playing) noexcept
{
    const int numOutputs = juce::jmin (numChannels, outputCount, 2);
    numChannels = juce::jmin (numChannels, channelCount, 2);

    const auto& input = inputs[(size_t) s.channel];
    vibrato.setTarget (input.vibrato, s.vibrato);
    vibrato.process (channels, numChannels, numSamples);

    tone.setTarget (s.tone);
    artifacts.setTarget (s.artifacts, s.sensitivityDb);
    bool started = false;
    if (drive.update (s.drive, s.sensitivityDb, s.playingDb, (size_t) s.channel, started))
    {
        if (started)
        {
            tone.restartDriven();
            drivenBright.jumpTo (brightSwitch && s.bright);
            drivenContour.jumpTo (contourSwitch && s.contour);
        }
        processDriven (channels, numChannels, numSamples, s);
    }
    else
    {
        tone.process (channels, numChannels, numSamples);
        bright.process (channels, numChannels, numSamples, brightSwitch && s.bright);
        contour.process (channels, numChannels, numSamples, contourSwitch && s.contour);
        artifacts.process (channels, numChannels, numSamples);
    }

    voices.setRollOff (rollOffAmount (s.highCutHz, s.highCutSlope, recordedHighCutHz));
    voices.select (input.voice);
    speakers.select ((size_t) s.speaker);
    cabinets.select (cabinetCurve (s));
    for (int i = 0; i < numSamples; ++i)
    {
        std::array<double, 2> frame {};
        for (int ch = 0; ch < numChannels; ++ch)
            frame[(size_t) ch] = channels[ch][i];
        voices.processFrame (frame, numChannels);
        speakers.processFrame (frame, numChannels);
        cabinets.processFrame (frame, numChannels);
        for (int ch = 0; ch < numChannels; ++ch)
            channels[ch][i] = (float) frame[(size_t) ch];
    }

    lowCut.setTarget (s.lowCutHz, s.lowCutSlope);
    highCut.setTarget (s.highCutHz, s.highCutSlope);
    lowCut.process (channels, numChannels, numSamples);
    highCut.process (channels, numChannels, numSamples);

    for (int ch = numChannels; ch < numOutputs; ++ch)
        std::copy_n (channels[0], numSamples, channels[ch]);
    if (special)
    {
        special->setTarget (s.specials, s.sensitivityDb);
        special->process (playing, channels, numOutputs, numSamples);
    }
    if (reverb)
    {
        reverb->setTarget (reverbOn (s));
        reverb->process (channels, numOutputs, numSamples);
    }
    if (tremolo)
    {
        tremolo->setTarget (tremoloOn (s));
        tremolo->process (channels, numOutputs, numSamples);
    }
    if (chorus)
    {
        chorus->setTarget (s.chorus);
        chorus->process (channels, numOutputs, numSamples);
    }

    if (juce::exactlyEqual (volume, 1.0) && juce::exactlyEqual (volumeA, 1.0) && juce::exactlyEqual (s.volume, 1.0))
        return; // 0 dB: nothing to do
    for (int i = 0; i < numSamples; ++i)
    {
        volumeA += volumeCoeff * (s.volume - volumeA);
        volume += volumeCoeff * (volumeA - volume);
        if (std::abs (s.volume - volumeA) < 1.0e-7 && std::abs (s.volume - volume) < 1.0e-7)
            volume = volumeA = s.volume;
        for (int ch = 0; ch < numOutputs; ++ch)
            channels[ch][i] = (float) (channels[ch][i] * volume);
    }
}

// ---- AmpSelector -------------------------------------------------------------------

void AmpSelector::prepare (const std::vector<AmpModel>& amps, double fs, int maxBlock, int numChannels,
                           int selected, const std::vector<AmpSettings>& settings, int numOutputs)
{
    engines = std::vector<AmpEngine> (amps.size());
    for (size_t i = 0; i < amps.size(); ++i)
        engines[i].prepare (amps[i], fs, numChannels, settings[i], numOutputs);

    outgoing.setSize (juce::jmax (numChannels, numOutputs), juce::jmax (1, maxBlock));
    current = previous = selected;
    fadeSamples = juce::roundToInt (0.04 * fs);
    fadeRemaining = 0;
}

void AmpSelector::process (float* const* channels, int numChannels, int numSamples,
                           int selected, const std::vector<AmpSettings>& settings) noexcept
{
    numChannels = juce::jmin (numChannels, outgoing.getNumChannels());

    // Work in pieces no longer than the buffer: hosts may exceed the announced
    // block size.
    for (int start = 0; start < numSamples; start += outgoing.getNumSamples())
    {
        const int n = juce::jmin (outgoing.getNumSamples(), numSamples - start);
        std::array<float*, 2> data {};
        for (int ch = 0; ch < juce::jmin (numChannels, 2); ++ch)
            data[(size_t) ch] = channels[ch] + start;

        // A switch during a fade waits for that fade to finish.
        if (selected != current && fadeRemaining == 0)
        {
            previous = current;
            current = selected;
            engines[(size_t) current].restart (settings[(size_t) current]);
            fadeRemaining = fadeSamples;
        }

        const bool fading = fadeRemaining > 0;
        if (fading)
        {
            for (int ch = 0; ch < numChannels; ++ch)
                outgoing.copyFrom (ch, 0, data[(size_t) ch], n);
            engines[(size_t) previous].process (outgoing.getArrayOfWritePointers(), numChannels, n, settings[(size_t) previous]);
        }

        engines[(size_t) current].process (data.data(), numChannels, n, settings[(size_t) current]);

        if (fading)
        {
            for (int i = 0; i < n; ++i)
            {
                // Smoothstep, so the fade has no corners.
                const double t = 1.0 - double (juce::jmax (0, fadeRemaining - i)) / double (fadeSamples);
                const auto g = (float) (t * t * (3.0 - 2.0 * t));
                for (int ch = 0; ch < numChannels; ++ch)
                {
                    const float old = outgoing.getSample (ch, i);
                    data[(size_t) ch][i] = old + (data[(size_t) ch][i] - old) * g;
                }
            }
            fadeRemaining = juce::jmax (0, fadeRemaining - n);
        }
    }
}
} // namespace lvas
