// AmpTool: offline checks and helpers for the amp voice curves.
//
//   AmpTool test AMP.json
//       Runs every voice's real DSP (the Cascade class) on an impulse at
//       44.1, 48, 88.2 and 96 kHz and compares the measured response with the
//       analog Pro-Q target from 40 Hz to 16 kHz. Fails above 0.5 dB.
//
//   AmpTool reduce AMP.json VOICE MAX_BANDS
//       Fits a voice with too many bands down to MAX_BANDS (cuts kept, bells
//       removed one at a time with a least-squares refit after each removal).
//       The original bands are kept in the voice as "sourceBands".
//
//   AmpTool impulse OUT.wav SAMPLE_RATE
//       Writes a 2 s mono 32-bit float WAV with a single full-scale sample,
//       for bouncing through a Pro-Q preset in Logic.
//
//   AmpTool compare BOUNCE.wav AMP.json VOICE
//       Compares a bounced impulse with the plugin's response for VOICE (and
//       with the original bands, if the voice was reduced). Set the
//       environment variable AMPTOOL_TABLE=1 to also print both responses at
//       third-octave points.
//
//   AmpTool cuts AMP.json
//       Checks the adjustable Low Cut / High Cut: at their default settings
//       the plugin's chain (voice without cuts, then the cut filters) must
//       equal the full voice, and fast knob sweeps and slope changes must not
//       click.
//
//   AmpTool tone AMP.json
//       Checks the amp's tone controls: the circuit model against a published
//       simulation (Vox only), an exactly flat response at the reference knobs,
//       the digital filters against the circuit across the knobs' range, no
//       clicks while knobs move, and the cost of moving them. Also prints what
//       each knob does.
//
//   AmpTool artifacts AMP.json
//       Checks the Artifacts knob: untouched audio at 0, no added harmonics at 10,
//       no clicks when the knob moves, the same behaviour at every sample rate.
//       Prints how the gain moves through a hard and a soft note.
//
//   AmpTool drive AMP.json
//       Checks the Drive knob: untouched audio at 0, the same tone as at 0 for quiet
//       playing, steady loudness, little aliasing, no clicks, the same behaviour at
//       every sample rate, and nothing worse than loud when it's pushed too hard.
//       Prints each stage's working point, to compare with the amp's drawing, and
//       the harmonics at each setting.
//
//   AmpTool drivelevel AMP.json
//       For Tools/derive_drive.py: plays chords, lead notes and palm mutes through
//       every drive chain, from quiet to hot, and prints the level change that keeps
//       their loudness the same, on average: a row for each playing level in
//       DriveLevels, with a value for each of its places on the knob.
//
//   AmpTool playing
//       Checks how the plugin finds out how loud the playing gets, which Drive goes by:
//       that it knows a hot or a quiet guitar within seconds, and that neither a soft
//       verse nor plugging in a cable misleads it.
//
//   AmpTool render AMP.json IN.wav OUT.wav [DRIVE]
//       Plays a DI recording through the amp at its default settings, with Drive at
//       0 to 10 (0 if not given).
//
//   AmpTool engine AMP.json [AMP.json ...]
//       Runs the plugin's whole signal path: every amp at its default settings
//       must reproduce its Refined voice, switching amps must not click, and
//       Master must only change the level. Also
//       checks that the EQ curve shown in the window is what the audio measures.
//
//   AmpTool rolloff AMP.json
//       Checks that High Cut opens the voice's own treble roll-off (its rollOff
//       bells): all of it at the recorded cut and below, none at the top or with the
//       slope off, the same in the EQ view as in the sound, and no clicks between.
//
//   AmpTool diff REFERENCE.wav TEST.wav
//       For two recordings of the same source (e.g. pink noise through Pro-Q
//       and through the plugin): prints how much louder or quieter TEST is than
//       REFERENCE in third-octave bands (Welch-averaged power spectra).
//
//   AmpTool fitbounce BOUNCE.wav AMP.json VOICE MAX_BANDS
//       Fits VOICE to an impulse bounced through its Pro-Q preset (exact match
//       regardless of how Pro-Q shapes its bells). Keeps the preset's cuts,
//       refits its bells and adds bells up to MAX_BANDS bands in total.
//
//   AmpTool sections AMP.json VOICE SAMPLE_RATE
//       Debug: prints each filter section's coefficients and its worst error
//       against the analog prototype.

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include "../Source/VoiceCurve.h"
#include "../Source/CutFilter.h"
#include "../Source/AmpEngine.h"

using namespace lvas;

namespace
{
constexpr double testLowHz = 40.0, testHighHz = 16000.0, toleranceDb = 0.5;

juce::var loadJson (const juce::File& f)
{
    auto v = juce::JSON::parse (f);
    if (! v.isObject())
        throw std::runtime_error (("could not read JSON: " + f.getFullPathName()).toStdString());
    return v;
}

Voice getVoice (const juce::var& amp, const juce::String& key, const char* bandsProperty = "bands")
{
    auto v = amp["voices"][juce::Identifier (key)];
    if (! v.isObject())
        throw std::runtime_error (("no voice named " + key).toStdString());
    juce::DynamicObject::Ptr copy (v.getDynamicObject()->clone().release());
    copy->setProperty ("bands", v[bandsProperty]);
    Voice voice;
    auto r = parseVoice (juce::var (copy.get()), voice);
    if (r.failed())
        throw std::runtime_error ((key + ": " + r.getErrorMessage()).toStdString());
    return voice;
}

AmpModel getAmp (const juce::File& f)
{
    AmpModel amp;
    const auto r = parseAmpModel (loadJson (f), amp);
    if (r.failed())
        throw std::runtime_error (r.getErrorMessage().toStdString());
    return amp;
}

std::vector<double> logFrequencies (int n)
{
    std::vector<double> f;
    for (int i = 0; i < n; ++i)
        f.push_back (testLowHz * std::pow (testHighHz / testLowHz, i / double (n - 1)));
    return f;
}

// Magnitude spectrum (dB) of a signal, zero-padded to 2^order.
std::vector<double> spectrumDb (const std::vector<float>& signal, int order)
{
    juce::dsp::FFT fft (order);
    std::vector<float> buf (size_t (2 << order), 0.0f);
    std::copy_n (signal.begin(), std::min (signal.size(), size_t (1 << order)), buf.begin());
    fft.performFrequencyOnlyForwardTransform (buf.data(), true);
    std::vector<double> db (size_t ((1 << order) / 2 + 1));
    for (size_t i = 0; i < db.size(); ++i)
        db[i] = 20.0 * std::log10 (std::max (double (buf[i]), 1.0e-15));
    return db;
}

std::vector<float> impulseThrough (const Voice& v, double fs, int length)
{
    Cascade c;
    c.setSections (designVoice (v, fs), juce::Decibels::decibelsToGain (v.outputGainDb));
    std::vector<float> out (static_cast<size_t> (length));
    for (int i = 0; i < length; ++i)
        out[size_t (i)] = float (c.processSample (i == 0 ? 1.0 : 0.0));
    return out;
}

struct ErrorStats { double maxDb = 0, atHz = 0, rmsDb = 0; };

// Compare a measured spectrum (FFT bins) with a reference function of Hz.
template <typename Ref>
ErrorStats compareSpectrum (const std::vector<double>& specDb, double fs, int order, Ref&& refDb, double floorDb = -200.0)
{
    ErrorStats e;
    double sum = 0;
    int n = 0;
    const double binHz = fs / double (1 << order);
    for (size_t i = 1; i < specDb.size(); ++i)
    {
        const double hz = double (i) * binHz;
        if (hz < testLowHz || hz > testHighHz)
            continue;
        const double wanted = refDb (hz), err = specDb[i] - wanted;
        if (wanted < floorDb)
            continue;
        sum += err * err;
        ++n;
        if (std::abs (err) > std::abs (e.maxDb)) { e.maxDb = err; e.atHz = hz; }
    }
    e.rmsDb = std::sqrt (sum / std::max (n, 1));
    return e;
}

int runTest (const juce::File& ampFile)
{
    const auto amp = loadJson (ampFile);
    bool ok = true;
    std::printf ("%s: response test, %g Hz to %g kHz, tolerance %.1f dB\n",
                 amp["name"].toString().toRawUTF8(), testLowHz, testHighHz / 1000.0, toleranceDb);

    for (const auto& prop : amp["voices"].getDynamicObject()->getProperties())
    {
        const auto voice = getVoice (amp, prop.name.toString());
        for (double fs : { 44100.0, 48000.0, 88200.0, 96000.0 })
        {
            constexpr int order = 17;
            const auto spec = spectrumDb (impulseThrough (voice, fs, 1 << order), order);
            const auto sections = analogSections (voice);
            const auto e = compareSpectrum (spec, fs, order, [&] (double hz)
                                            { return analogMagnitudeDb (sections, voice.outputGainDb, hz); });
            const bool pass = std::abs (e.maxDb) <= toleranceDb;
            ok &= pass;
            std::printf ("  %-8s %6.1f kHz  max %+6.3f dB at %7.0f Hz  rms %.3f dB  %s\n",
                         prop.name.toString().toRawUTF8(), fs / 1000.0, e.maxDb, e.atHz, e.rmsDb,
                         pass ? "PASS" : "FAIL");
        }
    }
    std::printf (ok ? "ALL PASS\n" : "FAILED\n");
    return ok ? 0 : 1;
}

// ---- Band reduction (Levenberg-Marquardt) ---------------------------------------

struct Fitter
{
    std::vector<Band> fixed;       // cuts, never changed
    std::vector<double> freqs, target;
    double outputGainDb = 0;
    std::vector<int> slopes;       // each bell's slope, never changed (empty: all 12 dB/oct)
    double gainPenalty = 0;        // > 0 discourages large bell gains (keeps fits well-conditioned)

    static std::vector<Band> unpack (const std::vector<double>& p)
    {
        std::vector<Band> bells;
        for (size_t i = 0; i < p.size(); i += 3)
        {
            Band b;
            b.freqHz = std::exp (juce::jlimit (std::log (20.0), std::log (20000.0), p[i]));
            b.gainDb = juce::jlimit (-30.0, 30.0, p[i + 1]);
            b.q = std::exp (juce::jlimit (std::log (0.1), std::log (40.0), p[i + 2]));
            bells.push_back (b);
        }
        return bells;
    }

    static std::vector<double> pack (const std::vector<Band>& bells)
    {
        std::vector<double> p;
        for (const auto& b : bells)
            p.insert (p.end(), { std::log (b.freqHz), b.gainDb, std::log (b.q) });
        return p;
    }

    std::vector<Band> withSlopes (std::vector<Band> bells) const
    {
        for (size_t i = 0; i < std::min (bells.size(), slopes.size()); ++i)
            bells[i].slopeDbPerOct = slopes[i];
        return bells;
    }

    std::vector<double> residuals (const std::vector<double>& p) const
    {
        Voice v;
        v.outputGainDb = outputGainDb;
        v.bands = fixed;
        for (const auto& b : withSlopes (unpack (p)))
            v.bands.push_back (b);
        const auto sections = analogSections (v);
        std::vector<double> r (freqs.size());
        for (size_t i = 0; i < freqs.size(); ++i)
            r[i] = analogMagnitudeDb (sections, v.outputGainDb, freqs[i]) - target[i];
        if (gainPenalty > 0)
            for (size_t i = 1; i < p.size(); i += 3)
                r.push_back (gainPenalty * p[i]);
        return r;
    }

    static double sumSq (const std::vector<double>& r)
    {
        double s = 0;
        for (auto x : r) s += x * x;
        return s;
    }

    // Returns the final sum of squares; p is updated in place.
    double fit (std::vector<double>& p, int iterations) const
    {
        const size_t n = p.size(), m = freqs.size();
        auto r = residuals (p);
        double cost = sumSq (r), lambda = 1.0e-3;

        for (int it = 0; it < iterations && n > 0; ++it)
        {
            std::vector<std::vector<double>> J (m, std::vector<double> (n));
            for (size_t j = 0; j < n; ++j)
            {
                auto q = p;
                const double h = 1.0e-5 * std::max (1.0, std::abs (p[j]));
                q[j] += h;
                const auto rj = residuals (q);
                for (size_t i = 0; i < m; ++i)
                    J[i][j] = (rj[i] - r[i]) / h;
            }

            std::vector<std::vector<double>> JtJ (n, std::vector<double> (n, 0.0));
            std::vector<double> Jtr (n, 0.0);
            for (size_t i = 0; i < m; ++i)
                for (size_t a = 0; a < n; ++a)
                {
                    Jtr[a] += J[i][a] * r[i];
                    for (size_t b = a; b < n; ++b)
                        JtJ[a][b] += J[i][a] * J[i][b];
                }
            for (size_t a = 0; a < n; ++a)
                for (size_t b = 0; b < a; ++b)
                    JtJ[a][b] = JtJ[b][a];

            bool improved = false;
            for (int tries = 0; tries < 10 && ! improved; ++tries)
            {
                auto M = JtJ;
                auto rhs = Jtr;
                for (size_t a = 0; a < n; ++a)
                    M[a][a] += lambda * std::max (M[a][a], 1.0e-9);

                // Gaussian elimination with partial pivoting.
                std::vector<double> delta (n);
                for (size_t c = 0; c < n; ++c)
                {
                    size_t piv = c;
                    for (size_t rr = c + 1; rr < n; ++rr)
                        if (std::abs (M[rr][c]) > std::abs (M[piv][c])) piv = rr;
                    std::swap (M[c], M[piv]);
                    std::swap (rhs[c], rhs[piv]);
                    for (size_t rr = c + 1; rr < n; ++rr)
                    {
                        const double f = M[rr][c] / M[c][c];
                        for (size_t k = c; k < n; ++k) M[rr][k] -= f * M[c][k];
                        rhs[rr] -= f * rhs[c];
                    }
                }
                for (size_t c = n; c-- > 0;)
                {
                    double s = rhs[c];
                    for (size_t k = c + 1; k < n; ++k) s -= M[c][k] * delta[k];
                    delta[c] = s / M[c][c];
                }

                auto trial = p;
                for (size_t a = 0; a < n; ++a) trial[a] -= delta[a];
                const auto rt = residuals (trial);
                const double ct = sumSq (rt);
                if (std::isfinite (ct) && ct < cost)
                {
                    p = trial; r = rt; cost = ct;
                    lambda = std::max (lambda * 0.3, 1.0e-9);
                    improved = true;
                }
                else
                    lambda *= 10.0;
            }
            if (! improved)
                break;
        }
        return cost;
    }
};

int runReduce (const juce::File& ampFile, const juce::String& key, int maxBands)
{
    auto amp = loadJson (ampFile);
    auto voiceVar = amp["voices"][juce::Identifier (key)];
    const bool alreadyReduced = voiceVar.hasProperty ("sourceBands");
    const auto original = getVoice (amp, key, alreadyReduced ? "sourceBands" : "bands");

    if ((int) original.bands.size() <= maxBands)
    {
        std::printf ("%s already has %d bands; nothing to do\n", key.toRawUTF8(), (int) original.bands.size());
        return 0;
    }

    Fitter fitter;
    fitter.outputGainDb = original.outputGainDb;
    fitter.freqs = logFrequencies (300);
    for (auto hz : fitter.freqs)
        fitter.target.push_back (analogMagnitudeDb (original, hz));

    std::vector<Band> bells;
    for (const auto& b : original.bands)
        (b.type == BandType::bell ? bells : fitter.fixed).push_back (b);

    const auto maxBells = maxBands - (int) fitter.fixed.size();
    auto rms = [&] (double cost) { return std::sqrt (cost / double (fitter.freqs.size())); };

    while ((int) bells.size() > maxBells)
    {
        double bestCost = std::numeric_limits<double>::max();
        std::vector<double> bestParams;
        std::vector<int> bestSlopes;
        size_t bestDrop = 0;
        for (size_t drop = 0; drop < bells.size(); ++drop)
        {
            auto trial = bells;
            trial.erase (trial.begin() + long (drop));
            auto p = Fitter::pack (trial);
            fitter.slopes.clear();
            for (const auto& b : trial)
                fitter.slopes.push_back (b.slopeDbPerOct);
            const double cost = fitter.fit (p, 25);
            if (cost < bestCost) { bestCost = cost; bestParams = p; bestSlopes = fitter.slopes; bestDrop = drop; }
        }
        std::printf ("  removed bell at %7.1f Hz (%+.2f dB, Q %.2f): rms error %.3f dB\n",
                     bells[bestDrop].freqHz, bells[bestDrop].gainDb, bells[bestDrop].q, rms (bestCost));
        fitter.slopes = bestSlopes;
        bells = fitter.withSlopes (Fitter::unpack (bestParams));
    }

    auto p = Fitter::pack (bells);
    const double cost = fitter.fit (p, 200);
    bells = fitter.withSlopes (Fitter::unpack (p));
    std::sort (bells.begin(), bells.end(), [] (const Band& a, const Band& b) { return a.freqHz < b.freqHz; });
    fitter.slopes.clear();
    for (const auto& b : bells)
        fitter.slopes.push_back (b.slopeDbPerOct);

    std::vector<Band> result = fitter.fixed;
    result.insert (result.end(), bells.begin(), bells.end());

    // Report fit quality.
    double maxErr = 0, maxAt = 0;
    const auto r = fitter.residuals (Fitter::pack (bells));
    for (size_t i = 0; i < r.size(); ++i)
        if (std::abs (r[i]) > std::abs (maxErr)) { maxErr = r[i]; maxAt = fitter.freqs[i]; }
    std::printf ("%s: %d -> %d bands, rms error %.3f dB, max %+.3f dB at %.0f Hz (40 Hz-16 kHz)\n",
                 key.toRawUTF8(), (int) original.bands.size(), (int) result.size(), rms (cost), maxErr, maxAt);

    auto* obj = voiceVar.getDynamicObject();
    if (! alreadyReduced)
        obj->setProperty ("sourceBands", obj->getProperty ("bands"));
    obj->setProperty ("bands", bandsToVar (result));
    obj->setProperty ("note", "bands fitted from sourceBands (" + juce::String ((int) original.bands.size())
                                  + ") down to " + juce::String ((int) result.size()) + " by AmpTool reduce");

    ampFile.replaceWithText (juce::JSON::toString (amp) + "\n");
    return 0;
}

// ---- Impulse and bounce comparison -----------------------------------------------

int runImpulse (const juce::File& out, double fs)
{
    juce::AudioBuffer<float> buf (1, int (2.0 * fs));
    buf.clear();
    buf.setSample (0, 0, 1.0f);

    out.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> stream (out.createOutputStream().release());
    auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}
                                                   .withSampleRate (fs)
                                                   .withNumChannels (1)
                                                   .withBitsPerSample (32)
                                                   .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
    if (writer == nullptr || ! writer->writeFromAudioSampleBuffer (buf, 0, buf.getNumSamples()))
        throw std::runtime_error ("could not write WAV");
    std::printf ("wrote %s (%g Hz, 2 s, 32-bit float, impulse at sample 0)\n",
                 out.getFullPathName().toRawUTF8(), fs);
    return 0;
}

int runCompare (const juce::File& bounce, const juce::File& ampFile, const juce::String& key)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (bounce));
    if (reader == nullptr)
        throw std::runtime_error ("could not read " + bounce.getFullPathName().toStdString());

    const double fs = reader->sampleRate;
    constexpr int order = 17;
    juce::AudioBuffer<float> buf (int (reader->numChannels), int (std::min<juce::int64> (reader->lengthInSamples, 1 << order)));
    reader->read (&buf, 0, buf.getNumSamples(), 0, true, true);
    std::vector<float> sig (buf.getReadPointer (0), buf.getReadPointer (0) + buf.getNumSamples());

    // Start the analysis a little before the peak so any bounce offset doesn't matter.
    const auto peak = std::max_element (sig.begin(), sig.end(), [] (float a, float b) { return std::abs (a) < std::abs (b); });
    sig.erase (sig.begin(), sig.begin() + std::max<long> (0, long (peak - sig.begin()) - 64));
    const auto spec = spectrumDb (sig, order);

    const auto amp = loadJson (ampFile);
    const auto voice = getVoice (amp, key);
    const auto design = designVoice (voice, fs);

    auto report = [&] (const char* label, const ErrorStats& e)
    {
        std::printf ("  %-34s max %+6.3f dB at %7.0f Hz  rms %.3f dB  %s\n", label, e.maxDb, e.atHz, e.rmsDb,
                     std::abs (e.maxDb) <= toleranceDb ? "PASS" : "FAIL");
    };

    std::printf ("%s vs %s/%s at %g Hz (40 Hz-16 kHz):\n", bounce.getFileName().toRawUTF8(),
                 amp["name"].toString().toRawUTF8(), key.toRawUTF8(), fs);
    report ("plugin voice", compareSpectrum (spec, fs, order, [&] (double hz)
            { return digitalMagnitudeDb (design, hz, fs) + voice.outputGainDb; }));

    if (juce::SystemStats::getEnvironmentVariable ("AMPTOOL_TABLE", {}).isNotEmpty())
    {
        const double binHz = fs / double (1 << order);
        std::printf ("       Hz   bounce dB   plugin dB\n");
        for (double hz = 31.25; hz < 0.5 * fs; hz *= std::pow (2.0, 1.0 / 3.0))
        {
            const auto bin = (size_t) std::lround (hz / binHz);
            std::printf ("  %7.0f  %+9.2f  %+9.2f\n", hz, spec[bin], digitalMagnitudeDb (design, double (bin) * binHz, fs) + voice.outputGainDb);
        }
    }

    if (amp["voices"][juce::Identifier (key)].hasProperty ("sourceBands"))
    {
        const auto source = getVoice (amp, key, "sourceBands");
        const auto sourceDesign = designVoice (source, fs);
        report ("original bands (Pro-Q model check)", compareSpectrum (spec, fs, order, [&] (double hz)
                { return digitalMagnitudeDb (sourceDesign, hz, fs) + source.outputGainDb; }));
    }
    return 0;
}

// ---- Adjustable cut checks ---------------------------------------------------------

int runCuts (const juce::File& ampFile)
{
    const auto amp = loadJson (ampFile);
    bool ok = true;
    constexpr int order = 17, length = 1 << order;

    // 1. Default settings reproduce each full voice.
    for (const auto& prop : amp["voices"].getDynamicObject()->getProperties())
    {
        const auto voice = getVoice (amp, prop.name.toString());
        for (double fs : { 44100.0, 48000.0, 96000.0 })
        {
            const auto* lc = findCut (voice, BandType::lowCut);
            const auto* hc = findCut (voice, BandType::highCut);
            CutFilter low (BandType::lowCut), high (BandType::highCut);
            low.prepare (fs, 1, lc ? lc->freqHz : 20.0, lc ? lc->slopeDbPerOct : 0, lc ? lc->q : 1.0);
            high.prepare (fs, 1, hc ? hc->freqHz : 20000.0, hc ? hc->slopeDbPerOct : 0, hc ? hc->q : 1.0);

            auto chain = impulseThrough (withoutCuts (voice), fs, length);
            float* chans[] = { chain.data() };
            low.process (chans, 1, length);
            high.process (chans, 1, length);
            const auto full = impulseThrough (voice, fs, length);

            const auto a = spectrumDb (chain, order), b = spectrumDb (full, order);
            const auto e = compareSpectrum (a, fs, order, [&] (double hz)
                                            { return b[(size_t) std::lround (hz * double (length) / fs)]; });
            const bool pass = std::abs (e.maxDb) < 0.01;
            ok &= pass;
            std::printf ("  defaults %-8s %5.1f kHz: chain vs full voice max %+.4f dB  %s\n",
                         prop.name.toString().toRawUTF8(), fs / 1000.0, e.maxDb, pass ? "PASS" : "FAIL");
        }
    }

    // 2. Click test: a sine through each cut while the frequency sweeps fast and
    //    the slope steps through every setting. A click shows up as a jump in the
    //    sample-to-sample second difference far above the sine's own.
    const double fs = 48000.0;
    for (auto type : { BandType::lowCut, BandType::highCut })
    {
        const bool isLow = type == BandType::lowCut;
        const double toneHz = isLow ? 1000.0 : 300.0, amplitude = 0.25;
        const double sweepFrom = isLow ? 20.0 : 20000.0, sweepTo = isLow ? 600.0 : 1000.0;
        CutFilter cut (type);
        cut.prepare (fs, 1, sweepFrom, 24);

        const int block = 256, seconds = 4, total = int (fs) * seconds;
        std::vector<float> out ((size_t) total);
        const std::array<int, 8> slopes { 24, 0, 6, 12, 18, 30, 36, 48 };
        for (int start = 0; start < total; start += block)
        {
            const double t = start / fs;
            // Sweep there and back every 0.5 s (much faster than a hand on a knob).
            const double phase = std::fmod (t, 0.5) / 0.5;
            const double pos = phase < 0.5 ? phase * 2.0 : 2.0 - phase * 2.0;
            const double hz = sweepFrom * std::pow (sweepTo / sweepFrom, pos);
            cut.setTarget (hz, slopes[(size_t) (int (t / 0.5) % 8)]);

            for (int i = 0; i < block; ++i)
                out[(size_t) (start + i)] = float (amplitude * std::sin (2.0 * juce::MathConstants<double>::pi * toneHz * (start + i) / fs));
            float* chans[] = { out.data() + start };
            cut.process (chans, 1, block);
        }

        const double sineD2 = amplitude * juce::square (2.0 * juce::MathConstants<double>::pi * toneHz / fs);
        double worst = 0, worstAt = 0;
        for (size_t i = 2400; i + 1 < out.size(); ++i) // skip the start-up
        {
            const double d2 = std::abs (double (out[i + 1]) - 2.0 * out[i] + out[i - 1]);
            if (d2 > worst) { worst = d2; worstAt = double (i) / fs; }
        }
        const double ratio = worst / sineD2;
        const bool pass = ratio < 2.0;
        ok &= pass;
        std::printf ("  clicks   %-8s sweep + slope changes: worst jump %.2fx the sine's own at %.4f s  %s\n",
                     isLow ? "lowCut" : "highCut", ratio, worstAt, pass ? "PASS" : "FAIL");
    }

    std::printf (ok ? "ALL PASS\n" : "FAILED\n");
    return ok ? 0 : 1;
}

// ---- Tone control checks -------------------------------------------------------------

int runTone (const juce::File& ampFile)
{
    const auto amp = getAmp (ampFile);
    const auto type = amp.toneCircuit;
    const auto ref = amp.toneReference;
    const auto names = toneKnobNames (type);
    const int knobCount = (int) toneKnobCount (type);
    const auto refCircuit = solveToneCircuit (type, ref);
    bool ok = true;
    auto verdict = [&ok] (bool pass) { ok &= pass; return pass ? "PASS" : "FAIL"; };

    // 1. Treble/Bass circuit against the SPICE plot of the same network at
    //    ampbooks.com/mobile/classic-circuits/vox-ac30 (values read off the plot).
    if (type == ToneCircuitType::voxTopBoost)
    {
        struct Published { double treble, bass, hz, db; };
        double worst = 0;
        for (auto p : { Published { 0, 0, 100, -21.5 }, { 0, 0, 1000, -21.0 }, { 0, 0, 10000, -20.4 },
                        { 1, 0, 100, -29.1 }, { 1, 0, 1000, -18.7 }, { 1, 0, 10000, -2.7 },
                        { 0, 1, 100, -5.9 }, { 0, 1, 1000, -22.8 }, { 0, 1, 10000, -41.3 },
                        { 1, 1, 100, -14.8 }, { 1, 1, 480, -39.0 }, { 1, 1, 1000, -21.5 }, { 1, 1, 10000, -2.7 } })
        {
            const double e = toneStackMagnitudeDb (solveToneCircuit (type, { p.treble, p.bass, 0.0 }), p.hz) - p.db;
            if (std::abs (e) > std::abs (worst)) worst = e;
        }
        std::printf ("  circuit vs published plot: max %+.2f dB  %s\n", worst, verdict (std::abs (worst) < 0.6));
    }

    // The same for the Deluxe Reverb, against Tools/derive_deluxe.py (its output with no arguments).
    if (type == ToneCircuitType::fenderDeluxe)
    {
        struct Solved { ToneKnobs knobs; std::array<double, 4> db; };
        constexpr std::array<double, 4> hz { 80, 400, 2000, 8000 };
        double worst = 0;
        for (const auto& p : { Solved { { 0.5, 0.5 }, { -17.76, -22.73, -16.57, -13.17 } }, Solved { { 1, 0 }, { -27.17, -19.89, -8.31, -4.17 } },
                               Solved { { 0, 1 }, { -11.46, -22.22, -25.26, -24.81 } }, Solved { { 0.8, 0.3 }, { -22.66, -21.26, -11.54, -7.82 } } })
            for (size_t i = 0; i < hz.size(); ++i)
                worst = std::max (worst, std::abs (toneStackMagnitudeDb (solveToneCircuit (type, p.knobs), hz[i]) - p.db[i]));
        std::printf ("  circuit vs nodal solution of the drawing: max %.2f dB  %s\n", worst, verdict (worst < 0.05));
    }

    // And for the Twin, against the separate nodal solution in Tools/derive_twin.py
    // (its output with no arguments).
    if (type == ToneCircuitType::fenderTwin)
    {
        struct Solved { ToneKnobs knobs; std::array<double, 4> db; };
        constexpr std::array<double, 4> hz { 80, 400, 2000, 8000 };
        double worst = 0;
        for (const auto& p : { Solved { { 0.5, 0.5, 0.5 }, { -19.10, -25.80, -17.82, -14.14 } }, Solved { { 1, 0.5, 0 }, { -31.47, -20.58, -8.50, -4.32 } },
                               Solved { { 0, 1, 1 }, { -11.38, -20.81, -22.35, -21.73 } }, Solved { { 0.8, 0, 0.3 }, { -28.60, -24.80, -12.37, -8.49 } } })
            for (size_t i = 0; i < hz.size(); ++i)
                worst = std::max (worst, std::abs (toneStackMagnitudeDb (solveToneCircuit (type, p.knobs), hz[i]) - p.db[i]));
        std::printf ("  circuit vs nodal solution of the drawing: max %.2f dB  %s\n", worst, verdict (worst < 0.5));
    }

    // The Jazz Chorus, against Tools/derive_jc40.py (its output with no arguments).
    if (type == ToneCircuitType::jazzChorus)
    {
        struct Solved { ToneKnobs knobs; std::array<double, 4> db; };
        constexpr std::array<double, 4> hz { 80, 400, 2000, 8000 }, brightDb { 0.05, 1.01, 8.43, 16.09 };
        double worst = 0, worstBright = 0;
        for (const auto& p : { Solved { { 0.5, 0.5, 0.5 }, { -16.10, -24.19, -15.60, -8.93 } }, Solved { { 1, 0.5, 0 }, { -28.38, -22.91, -10.72, -3.30 } },
                               Solved { { 0, 1, 1 }, { -10.20, -19.43, -21.24, -20.12 } }, Solved { { 0.8, 0, 0.3 }, { -24.20, -28.20, -12.89, -5.54 } } })
            for (size_t i = 0; i < hz.size(); ++i)
                worst = std::max (worst, std::abs (toneStackMagnitudeDb (solveToneCircuit (type, p.knobs), hz[i]) - p.db[i]));
        for (size_t i = 0; i < hz.size(); ++i)
            worstBright = std::max (worstBright, std::abs (20.0 * std::log10 (std::abs (analogResponse (brightSection (type), hz[i]))) - brightDb[i]));
        std::printf ("  circuit vs nodal solution of the drawing: max %.2f dB, Bright %.2f dB  %s\n", worst, worstBright, verdict (worst < 0.05 && worstBright < 0.05));
    }

    // And the Mesa, against Tools/derive_mesa.py: its stack with the fixed treble
    // roll-off, then Presence, as the change from 80 Hz.
    if (type == ToneCircuitType::mesaClean)
    {
        struct Solved { ToneKnobs knobs; std::array<double, 4> db; };
        constexpr std::array<double, 4> hz { 80, 400, 2000, 8000 };
        double worst = 0, worstPresence = 0;
        for (const auto& p : { Solved { { 0.5, 0.5, 0.5, 0 }, { -13.29, -17.36, -17.42, -15.75 } }, Solved { { 1, 0.5, 0, 0 }, { -22.11, -19.97, -15.91, -6.76 } },
                               Solved { { 0, 1, 1, 0 }, { -6.88, -10.03, -12.06, -12.55 } }, Solved { { 0.8, 0, 0.3, 0 }, { -18.78, -22.58, -17.31, -11.78 } } })
            for (size_t i = 0; i < hz.size(); ++i)
                worst = std::max (worst, std::abs (toneStackMagnitudeDb (solveToneCircuit (type, p.knobs), hz[i]) - p.db[i]));
        for (const auto& p : { Solved { { 0.5, 0.5, 0.5, 0 }, { 0.67, 1.00, 1.02, 1.02 } }, Solved { { 0.5, 0.5, 0.5, 0.5 }, { 0.67, 1.76, 1.89, 1.89 } },
                               Solved { { 0.5, 0.5, 0.5, 1 }, { 0.16, 2.81, 11.53, 14.64 } } })
            for (size_t i = 0; i < hz.size(); ++i)
            {
                const auto c = solveToneCircuit (type, p.knobs);
                worstPresence = std::max (worstPresence, std::abs (toneCircuitMagnitudeDb (c, hz[i]) - toneStackMagnitudeDb (c, hz[i]) - p.db[i]));
            }
        std::printf ("  circuit vs nodal solution of the drawing: max %.2f dB, Presence %.2f dB  %s\n", worst, worstPresence, verdict (worst < 0.05 && worstPresence < 0.05));
    }

    // The Hot Rod DeVille, against Tools/derive_deville.py, all as printed with no arguments.
    if (type == ToneCircuitType::hotRod)
    {
        struct Solved { ToneKnobs knobs; std::array<double, 4> db; };
        constexpr std::array<double, 4> hz { 80, 400, 2000, 8000 };
        double worst = 0, worstPresence = 0, worstBright = 0;
        for (const auto& p : { Solved { { 0.5, 0.5, 0.5, 0 }, { -15.46, -19.80, -12.36, -8.84 } }, Solved { { 1, 0.5, 0, 0 }, { -20.80, -18.12, -7.68, -3.57 } },
                               Solved { { 0, 1, 1, 0 }, { -10.52, -16.67, -17.40, -16.54 } }, Solved { { 0.8, 0, 0.3, 0 }, { -18.84, -24.29, -10.17, -6.04 } } })
            for (size_t i = 0; i < hz.size(); ++i)
                worst = std::max (worst, std::abs (toneStackMagnitudeDb (solveToneCircuit (type, p.knobs), hz[i]) - p.db[i]));
        for (const auto& p : { Solved { { 0.5, 0.5, 0.5, 0 }, { 0.32, 0.47, 0.47, 0.47 } }, Solved { { 0.5, 0.5, 0.5, 0.5 }, { 0.29, 1.09, 1.23, 1.23 } },
                               Solved { { 0.5, 0.5, 0.5, 1 }, { 0.12, 1.67, 3.73, 3.92 } } })
            for (size_t i = 0; i < hz.size(); ++i)
            {
                const auto c = solveToneCircuit (type, p.knobs);
                worstPresence = std::max (worstPresence, std::abs (toneCircuitMagnitudeDb (c, hz[i]) - toneStackMagnitudeDb (c, hz[i]) - p.db[i]));
            }
        constexpr std::array<double, 4> brightDb { 0.01, 0.22, 2.99, 6.41 };
        for (size_t i = 0; i < hz.size(); ++i)
            worstBright = std::max (worstBright, std::abs (20.0 * std::log10 (std::abs (analogResponse (brightSection (type), hz[i]))) - brightDb[i]));
        std::printf ("  circuit vs nodal solution of the drawing: max %.2f dB, Presence %.2f dB, Bright %.2f dB  %s\n", worst, worstPresence, worstBright,
                     verdict (worst < 0.05 && worstPresence < 0.05 && worstBright < 0.05));
    }

    // The TriAxis, against Tools/derive_triaxis.py, as printed with no arguments.
    if (type == ToneCircuitType::triaxis)
    {
        struct Solved { ToneKnobs knobs; std::array<double, 4> db; };
        constexpr std::array<double, 4> hz { 80, 400, 2000, 8000 };
        double worst = 0, worstPresence = 0;
        for (const auto& p : { Solved { { 0.5, 0.5, 0.5, 0 }, { -19.41, -26.13, -18.19, -14.55 } }, Solved { { 1, 0.5, 0, 0 }, { -31.80, -20.92, -8.87, -4.75 } },
                               Solved { { 0, 1, 1, 0 }, { -11.66, -21.13, -22.70, -22.12 } }, Solved { { 0.8, 0, 0.3, 0 }, { -28.93, -25.14, -12.74, -8.92 } } })
            for (size_t i = 0; i < hz.size(); ++i)
                worst = std::max (worst, std::abs (toneStackMagnitudeDb (solveToneCircuit (type, p.knobs), hz[i]) - p.db[i]));
        for (const auto& p : { Solved { { 0.5, 0.5, 0.5, 0 }, { 0.00, -0.11, -2.14, -10.48 } }, Solved { { 0.5, 0.5, 0.5, 0.5 }, { -0.01, -0.34, -3.29, -5.11 } },
                               Solved { { 0.5, 0.5, 0.5, 1 }, { -0.04, -0.65, -1.82, -1.95 } } })
            for (size_t i = 0; i < hz.size(); ++i)
            {
                const auto c = solveToneCircuit (type, p.knobs);
                worstPresence = std::max (worstPresence, std::abs (toneCircuitMagnitudeDb (c, hz[i]) - toneStackMagnitudeDb (c, hz[i]) - p.db[i]));
            }
        std::printf ("  circuit vs nodal solution of the drawing: max %.2f dB, Presence %.2f dB  %s\n", worst, worstPresence, verdict (worst < 0.05 && worstPresence < 0.05));
    }

    // The Marshall, against Tools/derive_bluesbreaker.py, as printed with no arguments. Presence is
    // relative to 0, since the plugin leaves out the output stage's fixed gain.
    if (type == ToneCircuitType::bluesbreaker)
    {
        struct Solved { ToneKnobs knobs; std::array<double, 4> db; };
        constexpr std::array<double, 4> hz { 80, 400, 2000, 8000 };
        double worst = 0, worstPresence = 0;
        for (const auto& p : { Solved { { 0.5, 0.5, 0.5, 0 }, { -5.98, -11.00, -10.22, -5.48 } }, Solved { { 1, 0.5, 0, 0 }, { -14.48, -12.51, -6.19, -0.90 } },
                               Solved { { 0, 1, 1, 0 }, { -2.52, -8.89, -10.45, -9.90 } }, Solved { { 0.8, 0, 0.3, 0 }, { -10.71, -14.89, -9.52, -3.08 } } })
            for (size_t i = 0; i < hz.size(); ++i)
                worst = std::max (worst, std::abs (toneStackMagnitudeDb (solveToneCircuit (type, p.knobs), hz[i]) - p.db[i]));
        for (const auto& p : { Solved { { 0.5, 0.5, 0.5, 0 }, { 0.00, 0.00, 0.00, 0.00 } }, Solved { { 0.5, 0.5, 0.5, 0.5 }, { 0.03, 0.60, 2.94, 3.49 } },
                               Solved { { 0.5, 0.5, 0.5, 1 }, { 0.16, 2.72, 9.61, 11.16 } } })
            for (size_t i = 0; i < hz.size(); ++i)
            {
                const auto c = solveToneCircuit (type, p.knobs);
                worstPresence = std::max (worstPresence, std::abs (toneCircuitMagnitudeDb (c, hz[i]) - toneStackMagnitudeDb (c, hz[i]) - p.db[i]));
            }
        std::printf ("  circuit vs nodal solution of the drawing: max %.2f dB, Presence %.2f dB  %s\n", worst, worstPresence, verdict (worst < 0.05 && worstPresence < 0.05));
    }

    // Noel Gallagher's amps, against Tools/derive_gallagher.py, as printed with no arguments: every knob moved
    // at once, relative to all at noon.
    {
        struct Solved { ToneCircuitType type; std::array<std::array<double, 4>, 3> db; };
        constexpr std::array<double, 4> hz { 80, 400, 2000, 8000 };
        constexpr std::array<ToneKnobs, 3> settings { { { 1, 0.5, 0, 0 }, { 0, 1, 1, 1 }, { 0.8, 0, 0.3, 0.7 } } };
        for (const auto& solved : {
             Solved { ToneCircuitType::hiwatt, { { { -16.05, -0.27, 2.81, 0.53 }, { 6.32, 5.59, 8.14, 8.27 }, { -7.66, -6.31, 0.27, 4.40 } } } },
             Solved { ToneCircuitType::superLead, { { { -7.53, -1.15, -0.64, -0.48 }, { 2.92, 3.97, 5.90, 6.13 }, { -4.12, -2.26, 2.12, 3.63 } } } },
             Solved { ToneCircuitType::jcm900, { { { -7.78, -1.39, 3.05, 3.62 }, { 2.93, 3.63, 3.30, 1.69 }, { -4.44, -2.62, 1.49, 2.73 } } } },
             Solved { ToneCircuitType::valvestate, { { { -4.81, -0.70, 2.57, 5.64 }, { 3.17, 3.31, 1.12, -4.75 }, { -3.70, -5.34, 0.17, 3.36 } } } },
             Solved { ToneCircuitType::ac50, { { { -2.58, -3.34, 3.09, 5.84 }, { 8.29, 4.25, -13.49, -31.00 }, { -13.49, -3.59, 2.61, 3.62 } } } },
             Solved { ToneCircuitType::orange, { { { 14.77, 5.08, 7.00, 12.46 }, { -4.01, -11.73, -1.47, -8.27 }, { -16.11, -6.67, 2.36, 3.87 } } } },
             Solved { ToneCircuitType::bluesJunior, { { { -3.48, 0.69, 4.76, 4.82 }, { 7.87, 2.47, -3.37, -6.10 }, { -4.48, -4.71, 1.71, 2.19 } } } },
             // The JCM800, against Tools/derive_jcm800.py.
             Solved { ToneCircuitType::jcm800, { { { -7.74, -1.31, 3.10, 3.63 }, { 2.90, 3.17, 4.07, 2.72 }, { -4.43, -2.64, 1.47, 2.68 } } } },
             // And Dean DeLeo's, against Tools/derive_deleo.py.
             Solved { ToneCircuitType::demeter, { { { -7.82, -2.64, -0.07, 0.53 }, { 3.69, 4.25, 7.39, 4.99 }, { -4.52, -2.32, 1.07, 3.84 } } } },
             // The AC100, against Tools/derive_ac100.py.
             Solved { ToneCircuitType::ac100, { { { -4.94, -6.66, 8.31, 13.70 }, { 5.38, 0.28, -9.31, -23.60 }, { -14.23, -6.79, 4.69, 6.55 } } } },
             Solved { ToneCircuitType::valco, { { { 20.31, 17.14, 7.84, 4.63 }, { -60.06, -59.49, -57.49, -53.77 }, { 12.37, 10.57, 5.90, 3.70 } } } }
             })
        {
            if (solved.type != type)
                continue;
            const auto noon = solveToneCircuit (type, { 0.5, 0.5, 0.5, 0.5 });
            double worst = 0;
            for (size_t k = 0; k < settings.size(); ++k)
                for (size_t i = 0; i < hz.size(); ++i)
                {
                    const double e = std::abs (toneCircuitMagnitudeDb (solveToneCircuit (type, settings[k]), hz[i]) - toneCircuitMagnitudeDb (noon, hz[i]) - solved.db[k][i]);
                    if (e > worst || std::isnan (e)) worst = e; // a NaN stays, and fails
                }
            std::printf ("  circuit vs nodal solution of the drawing: max %.2f dB  %s\n", worst, verdict (worst < 0.05));
        }
    }

    // The networks that run as one-pole filters: what comes out, against the sections that stand for them.
    if (refCircuit.networkOrder > 0)
        for (double fs : { 44100.0, 96000.0 })
        {
            double worst = 0;
            for (const auto& k : { ToneKnobs { 0.8, 0.2, 0.7, 0.9 }, ToneKnobs { 0.1, 0.9, 1.0, 0.0 }, ToneKnobs { 1.0, 0.0, 0.0, 1.0 } })
            {
                constexpr int order = 17;
                ToneStage stage;
                stage.prepare (fs, 1, type, ref, k);
                std::vector<float> x ((size_t) 1 << order);
                x[0] = 1.0f;
                float* chans[] = { x.data() };
                stage.process (chans, 1, (int) x.size());
                const auto spec = spectrumDb (x, order);
                const auto sections = stage.getSections();
                for (double wanted : logFrequencies (200))
                {
                    const auto bin = (size_t) std::lround (wanted * (double) x.size() / fs);
                    const double e = std::abs (spec[bin] - digitalMagnitudeDb (sections, (double) bin * fs / (double) x.size(), fs));
                    if (e > worst || std::isnan (e)) worst = e;
                }
            }
            std::printf ("  %4.1f kHz: rendered vs its sections max %.3f dB  %s\n", fs / 1000.0, worst, verdict (worst < 0.05));
        }

    // The GK, against Tools/derive_gk.py, as printed with no arguments.
    if (type == ToneCircuitType::krueger)
    {
        struct Solved { ToneKnobs knobs; std::array<double, 4> db; };
        constexpr std::array<double, 4> hz { 80, 400, 2000, 8000 }, boostDb { 0.01, 0.20, 3.16, 8.54 }, contourDb { 0.77, -9.43, -1.28, 2.58 };
        double worst = 0, worstSwitch = 0;
        for (const auto& p : { Solved { { 0.5, 0.5, 0.5, 0.5 }, { 0.00, 0.00, 0.00, 0.00 } }, Solved { { 1, 0.5, 0, 1 }, { 6.71, -4.12, 7.17, 14.37 } },
                               Solved { { 0, 1, 1, 0 }, { -7.60, 3.45, -4.49, -14.17 } }, Solved { { 0.8, 0, 0.3, 0.6 }, { 0.87, -5.38, -0.47, 8.44 } } })
            for (size_t i = 0; i < hz.size(); ++i)
                worst = std::max (worst, std::abs (toneCircuitMagnitudeDb (solveToneCircuit (type, p.knobs), hz[i]) - p.db[i]));
        for (size_t i = 0; i < hz.size(); ++i)
            for (auto [section, wanted] : { std::pair { brightSection (type), boostDb[i] }, std::pair { contourSection (type), contourDb[i] } })
                worstSwitch = std::max (worstSwitch, std::abs (20.0 * std::log10 (std::abs (analogResponse (section, hz[i]))) - wanted));
        std::printf ("  filters vs GK's figures: max %.2f dB, switches %.2f dB  %s\n", worst, worstSwitch, verdict (worst < 0.05 && worstSwitch < 0.05));
    }

    auto checkSwitch = [&] (const char* name, const AnalogSection& section)
    {
        // Untouched when off, the circuit's curve when on, no clicks between.
        auto addsDb = [&section] (double hz) { return 20.0 * std::log10 (std::abs (analogResponse (section, hz))); };
        for (double fs : { 44100.0, 48000.0, 96000.0 })
        {
            const auto b = matchSection (section, fs);
            double worst = 0;
            for (double hz : logFrequencies (200))
                worst = std::max (worst, std::abs (digitalMagnitudeDb ({ b }, hz, fs) - addsDb (hz)));
            SwitchStage stage;
            stage.prepare (fs, 1, section, false);
            std::vector<float> x (4096);
            juce::Random rng (1);
            for (auto& v : x) v = rng.nextFloat() - 0.5f;
            auto y = x;
            float* chans[] = { y.data() };
            stage.process (chans, 1, (int) y.size(), false);
            std::printf ("  %-8s %4.1f kHz: off changes nothing  %s;  on vs circuit max %.3f dB  %s\n", name, fs / 1000.0, verdict (x == y), worst, verdict (worst <= toleranceDb));
        }
        for (double toneHz : { 110.0, 1000.0 })
        {
            SwitchStage stage;
            stage.prepare (48000.0, 1, section, false);
            std::vector<float> x (48000 * 2);
            const double w = juce::MathConstants<double>::twoPi * toneHz / 48000.0;
            for (size_t i = 0; i < x.size(); ++i) x[i] = float (0.1 * std::sin (w * double (i)));
            for (int start = 0; start < (int) x.size(); start += 480)
            {
                float* chans[] = { x.data() + start };
                stage.process (chans, 1, 480, (start / 12000) % 2 == 1);
            }
            double peak = 0, jump = 0;
            for (size_t i = 0; i + 2 < x.size(); ++i)
            {
                peak = std::max (peak, std::abs (double (x[i])));
                jump = std::max (jump, std::abs (double (x[i + 2]) - 2.0 * x[i + 1] + x[i]));
            }
            std::printf ("  clicks   %-9s %5.0f Hz sine: worst jump %.2fx the sine's own  %s\n", name, toneHz, jump / (peak * w * w), verdict (jump / (peak * w * w) < 2.0));
        }
        std::printf ("  %s adds at 60, 500, 1k, 2k, 3k, 5k, 8k:", name);
        for (double hz : { 60.0, 500.0, 1000.0, 2000.0, 3000.0, 5000.0, 8000.0 })
            std::printf (" %+.1f", addsDb (hz));
        std::printf (" dB\n");
    };
    if (hasBrightSwitch (type))
        checkSwitch (brightSwitchName (type), brightSection (type));
    if (hasContourSwitch (type))
        checkSwitch ("Contour", contourSection (type));

    // 2 and 3. The real filters, measured through ToneStage.
    auto deltaDb = [&] (const ToneCircuit& c, double hz) { return toneCircuitMagnitudeDb (c, hz) - toneCircuitMagnitudeDb (refCircuit, hz); };
    const auto freqs = logFrequencies (200);
    for (double fs : { 44100.0, 48000.0, 88200.0, 96000.0 })
    {
        ToneStage stage;
        stage.prepare (fs, 1, type, ref, ref);
        std::vector<float> x (48000);
        juce::Random rng (1);
        for (auto& v : x) v = rng.nextFloat() - 0.5f;
        auto y = x;
        float* chans[] = { y.data() };
        stage.process (chans, 1, (int) y.size());
        double residual = 0;
        for (size_t i = 0; i < x.size(); ++i) residual = std::max (residual, std::abs (double (y[i]) - double (x[i])));
        const double nullDb = 20.0 * std::log10 (std::max (residual, 1.0e-10) / 0.5);

        double worstDb = 0, worstHz = 0;
        ToneKnobs worstKnobs {};
        int positions = 0;
        for (int i = 0, all = knobCount > 3 ? 11 * 11 * 11 * 4 : knobCount > 2 ? 11 * 11 * 11 : knobCount > 1 ? 11 * 11 : 11; i < all; ++i)
                {
                    ++positions;
                    const ToneKnobs k { (i % 11) / 10.0, (i / 11 % 11) / 10.0, (i / 121 % 11) / 10.0, (i / 1331) / 3.0 };
                    const auto circuit = solveToneCircuit (type, k);
                    stage.prepare (fs, 1, type, ref, k);
                    const auto sections = stage.getSections();
                    for (double hz : freqs)
                    {
                        const double e = digitalMagnitudeDb (sections, hz, fs) - deltaDb (circuit, hz);
                        if (! (std::abs (e) <= std::abs (worstDb))) { worstDb = e; worstHz = hz; worstKnobs = k; }
                    }
                }
        std::printf ("  %4.1f kHz: default nulls to %.0f dB  %s;  %d knob positions vs circuit: max %+.3f dB at %.0f Hz (knobs %.0f %.0f %.0f %.1f)  %s\n",
                     fs / 1000.0, nullDb, verdict (nullDb < -120.0), positions, worstDb, worstHz,
                     worstKnobs[0] * 10, worstKnobs[1] * 10, worstKnobs[2] * 10, worstKnobs[3] * 10, verdict (std::abs (worstDb) <= toleranceDb));
    }

    // 4. Clicks: a sine while one knob jumps end to end every 0.25 s (worse than
    //    any hand), judged like the cut filters.
    const double fs = 48000.0;
    for (int knob = 0; knob <= knobCount; ++knob) // the last time round, all of them
        for (double toneHz : { 110.0, 1000.0 })
        {
            ToneStage stage;
            stage.prepare (fs, 1, type, ref, ref);
            std::vector<float> out ((size_t) (4 * 48000));
            constexpr int block = 128;
            for (int start = 0; start < (int) out.size(); start += block)
            {
                const double v = (start / 12000) % 2 == 0 ? 0.0 : 1.0;
                auto k = ref;
                for (int i = 0; i < knobCount; ++i)
                    if (knob == i || knob == knobCount)
                        k[(size_t) i] = v;
                stage.setTarget (k);
                for (int i = 0; i < block; ++i)
                    out[(size_t) (start + i)] = float (0.1 * std::sin (juce::MathConstants<double>::twoPi * toneHz * (start + i) / fs));
                float* chans[] = { out.data() + start };
                stage.process (chans, 1, block);
            }
            // The knob can boost the sine, so compare with the loudest settled level.
            double peak = 0, worstD2 = 0;
            for (size_t i = 0; i + 2 < out.size(); ++i)
            {
                peak = std::max (peak, std::abs (double (out[i])));
                worstD2 = std::max (worstD2, std::abs (double (out[i + 2]) - 2.0 * out[i + 1] + out[i]));
            }
            const double ratio = worstD2 / (peak * juce::square (juce::MathConstants<double>::twoPi * toneHz / fs));
            std::printf ("  clicks   %-9s %5.0f Hz sine: worst jump %.2fx the sine's own  %s\n", knob < knobCount ? names[(size_t) knob] : "all", toneHz, ratio, verdict (ratio < 2.0));
        }

    // 5. Cost while knobs move continuously: the fastest of three goes, since whatever
    // else the computer is doing can only slow one down.
    {
        double percent = 1.0e9;
        for (int go = 0; go < 3; ++go)
        {
            ToneStage stage;
            stage.prepare (fs, 1, type, ref, ref);
            std::vector<float> buf (480000, 0.1f);
            const auto begin = juce::Time::getMillisecondCounterHiRes();
            for (int start = 0; start + 480 <= (int) buf.size(); start += 480)
            {
                const double v = 0.5 + 0.5 * std::sin (start * 1.0e-4);
                stage.setTarget ({ v, 1.0 - v, v, knobCount > 3 ? v : 0.0 });
                float* chans[] = { buf.data() + start };
                stage.process (chans, 1, 480);
            }
            percent = std::min (percent, (juce::Time::getMillisecondCounterHiRes() - begin) / 10000.0 * 100.0);
        }
        std::printf ("  CPU with all knobs moving, 48 kHz mono: %.2f%% of one core  %s\n", percent, verdict (percent < 5.0));
    }

    // What each knob does, relative to the default sound.
    std::printf ("\n  change in dB at     60   100   200   400   800  1.6k    3k    5k    8k\n");
    for (size_t knob = 0; knob < (size_t) knobCount; ++knob)
        for (double v : { 0.0, 0.25, 0.75, 1.0 })
        {
            auto k = ref;
            k[knob] = v;
            std::printf ("  %-8s %4.1f  ", names[knob], v * 10);
            for (double hz : { 60.0, 100.0, 200.0, 400.0, 800.0, 1600.0, 3000.0, 5000.0, 8000.0 })
                std::printf (" %+5.1f", deltaDb (solveToneCircuit (type, k), hz));
            std::printf ("\n");
        }

    std::printf (ok ? "ALL PASS\n" : "FAILED\n");
    return ok ? 0 : 1;
}

// ---- Artifacts checks ----------------------------------------------------------------

// A plucked-string stand-in: 14 decaying harmonics with a 2 ms pick noise burst.
std::vector<float> pluck (double f0, double peakDb, double fs, double seconds)
{
    std::vector<float> x ((size_t) (seconds * fs));
    float top = 0;
    juce::Random rng (3);
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double t = double (i) / fs;
        double v = 0;
        for (int h = 1; h <= 14; ++h)
            v += std::sin (juce::MathConstants<double>::twoPi * f0 * h * t + h * h) / h * std::exp (-t * (1.2 + 0.5 * h));
        v *= 1.0 - std::exp (-t / 0.0015);
        v += 0.5 * (rng.nextDouble() - 0.5) * std::exp (-t / 0.002);
        x[i] = (float) v;
        top = std::max (top, std::abs (x[i]));
    }
    for (auto& v : x) v *= (float) juce::Decibels::decibelsToGain (peakDb) / top;
    return x;
}

int runArtifacts (const juce::File& ampFile)
{
    const auto amp = getAmp (ampFile);
    bool ok = true;
    auto verdict = [&ok] (bool pass) { ok &= pass; return pass ? "PASS" : "FAIL"; };
    auto run = [] (ArtifactsStage& stage, std::vector<float>& x, size_t start, size_t n)
    {
        float* chans[] = { x.data() + start };
        stage.process (chans, 1, (int) n);
    };

    // 1. At 0 the audio is bit-for-bit untouched, including after the knob returns.
    {
        ArtifactsStage stage;
        stage.prepare (48000.0, 1, amp.artifacts, 1.0, 0.0);
        auto x = pluck (110.0, -6.0, 48000.0, 3.0);
        const auto dry = x;
        stage.setTarget (0.0, 0.0);
        run (stage, x, 0, x.size());
        std::printf ("  at 0: audio %s\n", verdict (std::equal (x.begin() + 24000, x.end(), dry.begin() + 24000)));
    }

    // 2. Harmonics of a loud steady sine, fully up. Bins are chosen so the sine fits
    //    the window exactly; everything outside the sine's own bins counts.
    for (double want : { 82.4, 110.0, 220.0, 440.0, 1000.0, 3000.0 })
    {
        constexpr int order = 16, n = 1 << order;
        constexpr double fs = 48000.0;
        const int bin = (int) std::lround (want * n / fs);
        ArtifactsStage stage;
        stage.prepare (fs, 1, amp.artifacts, 1.0, 0.0);
        std::vector<float> x (size_t (n * 8));
        for (size_t i = 0; i < x.size(); ++i)
            x[i] = float (0.5 * std::sin (juce::MathConstants<double>::twoPi * bin * double (i % n) / n));
        run (stage, x, 0, x.size());
        // Goertzel-style sums in double precision: a float FFT's own noise is too high.
        auto level = [&] (int k)
        {
            std::complex<double> sum;
            const auto step = std::polar (1.0, -juce::MathConstants<double>::twoPi * k / n);
            std::complex<double> w (1.0, 0.0);
            for (size_t i = x.size() - n; i < x.size(); ++i, w *= step)
                sum += double (x[i]) * w;
            return std::abs (sum);
        };
        const double fundamental = level (bin);
        double worst = 0;
        int worstH = 0;
        for (int h = 2; h <= 10 && bin * h < n / 2; ++h)
            if (const double l = level (bin * h); l > worst) { worst = l; worstH = h; }
        const double db = 20.0 * std::log10 (worst / fundamental + 1.0e-20);
        std::printf ("  sine %5.0f Hz at -6 dBFS, knob 10: loudest harmonic %.0f dB (number %d)  %s\n", want, db, worstH, verdict (db < -100.0));
    }

    // 3. Clicks while the knob jumps end to end.
    {
        ArtifactsStage stage;
        stage.prepare (48000.0, 1, amp.artifacts, 0.0, 0.0);
        std::vector<float> x (48000 * 4);
        for (size_t i = 0; i < x.size(); ++i)
            x[i] = float (0.25 * std::sin (juce::MathConstants<double>::twoPi * 110.0 * double (i) / 48000.0));
        for (size_t start = 0; start < x.size(); start += 128)
        {
            stage.setTarget ((start / 12000) % 2 == 0 ? 0.0 : 1.0, 0.0);
            run (stage, x, start, std::min<size_t> (128, x.size() - start));
        }
        double peak = 0, worst = 0;
        for (size_t i = 0; i + 2 < x.size(); ++i)
        {
            peak = std::max (peak, std::abs (double (x[i])));
            worst = std::max (worst, std::abs (double (x[i + 2]) - 2.0 * x[i + 1] + x[i]));
        }
        const double ratio = worst / (peak * juce::square (juce::MathConstants<double>::twoPi * 110.0 / 48000.0));
        std::printf ("  clicks   knob jumping, 110 Hz sine: worst jump %.2fx the sine's own  %s\n", ratio, verdict (ratio < 2.0));
    }

    // 4. Gain through a note: A2 plucked, at several levels. Also compared across
    //    sample rates.
    const std::array<double, 12> times { 1, 3, 10, 20, 40, 70, 100, 200, 400, 700, 1000, 2000 };
    auto trace = [&] (double peakDb, double fs, double amount)
    {
        ArtifactsStage stage;
        stage.prepare (fs, 1, amp.artifacts, amount, 0.0);
        auto x = pluck (110.0, peakDb, fs, 2.1);
        std::vector<std::pair<double, double>> g;
        size_t pos = 0;
        for (double ms : times)
        {
            const auto end = (size_t) std::lround (ms * 0.001 * fs);
            run (stage, x, pos, end - pos);
            pos = end;
            g.push_back ({ stage.getGainDb(), stage.getLowGainDb() });
        }
        return g;
    };
    // The pick (first 8 ms) must come out no louder, relative to the note that
    // follows (60 to 200 ms), than it went in: rounded off, not emphasised.
    {
        ArtifactsStage stage;
        stage.prepare (48000.0, 1, amp.artifacts, 1.0, 0.0);
        const auto dry = pluck (110.0, -9.0, 48000.0, 1.0);
        auto wet = dry;
        run (stage, wet, 0, wet.size());
        auto peakDb = [] (const std::vector<float>& x, size_t from, size_t to)
        {
            float p = 0;
            for (size_t i = from; i < to; ++i) p = std::max (p, std::abs (x[i]));
            return juce::Decibels::gainToDecibels (double (p));
        };
        const double change = (peakDb (wet, 0, 384) - peakDb (wet, 2880, 9600)) - (peakDb (dry, 0, 384) - peakDb (dry, 2880, 9600));
        std::printf ("  pick attack relative to the note: %+.1f dB  %s\n", change, verdict (change <= 0.0));
    }

    double worstRate = 0;
    for (double fs : { 44100.0, 96000.0 })
    {
        const auto a = trace (-9.0, 48000.0, 1.0), b = trace (-9.0, fs, 1.0);
        for (size_t i = 3; i < a.size(); ++i) // the pick noise differs, so skip the first ms
            worstRate = std::max ({ worstRate, std::abs (a[i].first - b[i].first), std::abs (a[i].second - b[i].second) });
    }
    std::printf ("  44.1 and 96 kHz behave like 48 kHz: within %.2f dB  %s\n", worstRate, verdict (worstRate < 0.3));

    std::printf ("\n  gain in dB, ms after the pick:  ");
    for (double ms : times) std::printf ("%6.0f", ms);
    for (auto [label, db, amount] : { std::tuple { "hard  (-6 dBFS) knob 10", -6.0, 1.0 }, std::tuple { "usual (-12)     knob 10", -12.0, 1.0 },
                                      std::tuple { "soft  (-26)     knob 10", -26.0, 1.0 }, std::tuple { "usual (-12)     knob 5", -12.0, 0.5 } })
    {
        const auto g = trace (db, 48000.0, amount);
        std::printf ("\n  %-24s mids ", label);
        for (auto& v : g) std::printf (" %+5.1f", v.first);
        std::printf ("\n  %-24s bass ", "");
        for (auto& v : g) std::printf (" %+5.1f", v.second);
    }
    std::printf (ok ? "\nALL PASS\n" : "\nFAILED\n");
    return ok ? 0 : 1;
}

// ---- Drive -----------------------------------------------------------------------

// A few bars of guitar: an open chord, single notes up the neck, a lower chord and damped low notes. Peaks at -12 dBFS.
std::vector<float> guitarPart (double fs)
{
    std::vector<float> x ((size_t) (5.0 * fs), 0.0f);
    auto play = [&] (double at, double hz, double level, double seconds)
    {
        const auto note = pluck (hz, level, fs, std::min (seconds, 5.0 - at));
        const auto start = (size_t) (at * fs);
        for (size_t i = 0; i < note.size() && start + i < x.size(); ++i)
        {
            const double left = double (note.size() - i) / (0.02 * fs);
            x[start + i] += note[i] * (float) std::min (1.0, left);
        }
    };
    int string = 0;
    for (double hz : { 82.41, 123.47, 164.81, 196.0, 246.94, 329.63 })
        play (0.012 * string++, hz, -20.0, 1.6);
    play (1.6, 220.0, -14.0, 0.5);
    play (2.0, 329.63, -14.0, 0.5);
    play (2.4, 440.0, -15.0, 0.6);
    string = 0;
    for (double hz : { 110.0, 164.81, 220.0, 277.18 })
        play (3.0 + 0.01 * string++, hz, -18.0, 1.2);
    for (int i = 0; i < 4; ++i)
        play (4.2 + 0.2 * i, 98.0, -14.0, 0.15);
    float top = 0;
    for (auto v : x) top = std::max (top, std::abs (v));
    for (auto& v : x) v *= (float) juce::Decibels::decibelsToGain (-12.0) / top;
    return x;
}

// Several ways to play, to level Drive by. It treats them differently: an amp that keeps the bass out of its distortion and
// puts it back afterwards makes low notes louder and high ones quieter, and only what rings gains from the sustain.
// share: how much each counts for. These come closest to what 96 real performances (loops that come with Logic) do on every amp:
// most have few palm mutes and plenty of single notes.
struct WayToPlay { const char* name; double share; std::vector<float> audio; };
std::vector<WayToPlay> waysToPlay (double fs)
{
    // pick: how much further the front of a note stands out.
    auto part = [fs] (const std::vector<std::vector<double>>& strums, double apart, double length, double pick)
    {
        std::vector<float> x ((size_t) (1.6 * fs), 0.0f);
        for (int k = 0; k * apart < 1.55; ++k)
        {
            double at = k * apart;
            for (double hz : strums[(size_t) k % strums.size()])
            {
                const auto note = pluck (hz, -20.0, fs, length);
                const auto start = (size_t) (at * fs);
                for (size_t i = 0; i < note.size() && start + i < x.size(); ++i)
                {
                    const double t = double (i) / fs;
                    x[start + i] += note[i] * (float) ((1.0 + pick * std::exp (-t / 0.006)) * std::min (1.0, (length - t) / 0.02));
                }
                at += 0.01;
            }
        }
        return x;
    };
    return { { "ringing chords", 0.2, part ({ { 98.0, 123.47, 146.83, 196.0, 246.94, 392.0 }, { 130.81, 164.81, 196.0, 261.63, 329.63 } }, 0.8, 0.78, 0.0) },
             { "picked chords", 0.2, part ({ { 110.0, 164.81, 220.0, 261.63 }, { 146.83, 220.0, 293.66, 349.23 } }, 0.4, 0.38, 1.5) },
             { "short notes", 0.2, part ({ { 293.66 }, { 349.23 }, { 392.0 }, { 523.25 } }, 0.4, 0.24, 0.3) },
             { "lead", 0.3, part ({ { 392.0 }, { 440.0 }, { 523.25 }, { 698.46 }, { 587.33 }, { 523.25 } }, 0.27, 0.29, 0.3) },
             { "palm mutes", 0.1, part ({ { 98.0, 146.83 }, { 98.0, 146.83 }, { 87.31, 130.81 } }, 0.2, 0.13, 1.0) } };
}

// Loudness as broadcasters measure it (ITU-R BS.1770, without its gates), at 48 kHz.
double loudnessDb (const std::vector<float>& x)
{
    Cascade k;
    k.setSections ({ { 1.53512485958697, -2.69169618940638, 1.19839281085285, -1.69065929318241, 0.73248077421585 },
                     { 1.0, -2.0, 1.0, -1.99004745483398, 0.99007225036621 } }, 1.0);
    double sum = 0;
    for (auto v : x)
        sum += juce::square (k.processSample (v));
    return 10.0 * std::log10 (sum / (double) x.size() + 1.0e-20);
}

// How loud the playing gets: the loudest it is over about 0.4 s. The plugin finds this out by itself, given time (see runPlaying).
double playingDbOf (const std::vector<float>& x, double fs)
{
    const double coeff = 1.0 - std::exp (-1.0 / (0.4 * fs));
    double power = 0, loudest = 0;
    for (auto v : x)
    {
        power += coeff * (juce::square ((double) v) - power);
        loudest = std::max (loudest, power);
    }
    return 10.0 * std::log10 (loudest + 1.0e-12);
}

std::vector<float> scaled (std::vector<float> x, double db)
{
    for (auto& v : x) v *= (float) juce::Decibels::decibelsToGain (db);
    return x;
}

std::vector<float> throughEngine (const AmpModel& amp, const AmpSettings& s, std::vector<float> x, double fs, size_t block = 480)
{
    AmpEngine engine;
    engine.prepare (amp, fs, 1, s);
    for (size_t start = 0; start < x.size(); start += block)
    {
        float* chans[] = { x.data() + start };
        engine.process (chans, 1, (int) std::min (block, x.size() - start), s);
    }
    return x;
}

// The amp without its speaker, mic and cuts, so that what's measured is Drive's own.
AmpModel withoutVoice (AmpModel amp)
{
    for (auto& v : amp.voices)
        v = {};
    return amp;
}
AmpSettings withoutCuts (AmpSettings s) { s.lowCutSlope = s.highCutSlope = 0; return s; }

// The first input that uses each chain.
std::vector<int> inputsOfChains (const AmpModel& amp)
{
    std::vector<int> inputs;
    for (size_t c = 0; c < amp.drive.chains.size(); ++c)
        inputs.push_back ((int) (std::find (amp.drive.chainOf.begin(), amp.drive.chainOf.end(), c) - amp.drive.chainOf.begin()));
    return inputs;
}

// Plays guitar parts at the follower that tells Drive how loud the playing gets, with the things that could mislead it.
int runPlaying()
{
    constexpr double fs = 48000.0;
    bool ok = true;
    auto verdict = [&ok] (bool pass) { ok &= pass; return pass ? "PASS" : "FAIL"; };
    auto parts = waysToPlay (fs);
    parts.push_back ({ "a bit of each", 1.0, guitarPart (fs) });
    for (auto& p : parts)
        p.audio = scaled (p.audio, typicalPlayingDb - playingDbOf (p.audio, fs));

    // A scene is played by a new plugin. Its error is how far off the typical level it is at the end, where the part really is.
    struct Scene
    {
        const std::vector<float>& part;
        PlayingLevel level;
        Playing known;
        size_t at = 0;

        void play (double shiftDb, double seconds)
        {
            const auto gain = (float) juce::Decibels::decibelsToGain (shiftDb);
            hear (seconds, [&] (size_t) { return gain * part[at++ % part.size()]; });
        }
        // A cable being plugged in, a hum from touching it, or silence.
        void noise (double top, double seconds, double hz)
        {
            hear (seconds, [&] (size_t i) { return (float) (top * std::cos (juce::MathConstants<double>::twoPi * hz * double (i) / 48000.0)); });
            hear (3.0, [] (size_t) { return 0.0f; });
        }
        void hear (double seconds, const std::function<float (size_t)>& sample)
        {
            std::vector<float> x ((size_t) (seconds * 48000.0));
            for (size_t i = 0; i < x.size(); ++i) x[i] = sample (i);
            for (size_t start = 0; start < x.size(); start += 512)
            {
                const float* chans[] = { x.data() + start };
                known = level.process (chans, 1, (int) std::min<size_t> (512, x.size() - start), known);
            }
        }
    };
    struct Case { const char* what; std::function<void (Scene&)> act; double lowest, highest; };
    const Case cases[] {
        { "a usual guitar, after 30 s", [] (Scene& s) { s.play (0, 30); }, -3.0, 3.0 },
        { "after 3 minutes", [] (Scene& s) { s.play (0, 180); }, -3.0, 3.0 },
        { "one 12 dB hotter, after 8 s", [] (Scene& s) { s.known.db -= 12.0f; s.play (0, 8); }, -3.0, 3.0 },
        { "one 9 dB quieter, after 15 s", [] (Scene& s) { s.known.db += 9.0f; s.play (0, 15); }, -3.0, 3.0 },
        { "30 s of quiet playing, then 10 s at full level", [] (Scene& s) { s.play (-12, 30); s.play (0, 10); }, -3.0, 3.0 },
        { "30 s of a pedal's hum, then 10 s of playing", [] (Scene& s) { s.noise (0.0095, 30, 100); s.play (0, 10); }, -3.0, 3.0 },
        { "plugging in a cable, then 5 s", [] (Scene& s) { s.noise (1.0, 0.05, 0); s.play (0, 5); }, -3.0, 3.0 },
        { "a minute, then plugging in a cable", [] (Scene& s) { s.play (0, 60); s.noise (1.0, 0.05, 0); }, -3.0, 4.0 },
        { "a minute, then a loud hum for 1 s, then 10 s", [] (Scene& s) { s.play (0, 60); s.noise (0.5, 1, 60); s.play (0, 10); }, -3.0, 4.0 },
        { "a minute, then 45 s that are 8 dB softer", [] (Scene& s) { s.play (0, 60); s.play (-8, 45); }, -4.0, 3.0 },
        { "a minute, then 60 s with the guitar turned down 15 dB", [] (Scene& s) { s.play (0, 60); s.play (-15, 60); }, -4.0, 3.0 } };
    for (const auto& c : cases)
    {
        double low = 100, high = -100;
        for (const auto& p : parts)
        {
            Scene s { p.audio, {}, {}, 0 };
            s.level.prepare (fs);
            c.act (s);
            low = std::min (low, s.known.db - typicalPlayingDb);
            high = std::max (high, s.known.db - typicalPlayingDb);
        }
        std::printf ("  %-55s %+5.1f to %+.1f dB from how loud it gets  %s\n", c.what, low, high, verdict (low > c.lowest && high < c.highest));
    }

    // The host's block size makes no difference, so a bounce goes like playing did.
    Playing bySize[2];
    for (int i = 0; i < 2; ++i)
    {
        PlayingLevel level;
        level.prepare (fs);
        const auto& x = parts.back().audio;
        const size_t block = i == 0 ? 37 : 2048;
        for (size_t start = 0; start < x.size(); start += block)
        {
            const float* chans[] = { x.data() + start };
            bySize[i] = level.process (chans, 1, (int) std::min (block, x.size() - start), bySize[i]);
        }
    }
    std::printf ("  blocks of 37 and of 2048: the same  %s\n", verdict (juce::exactlyEqual (bySize[0].db, bySize[1].db) && juce::exactlyEqual (bySize[0].heard, bySize[1].heard)));

    std::printf (ok ? "ALL PASS\n" : "FAILED\n");
    return ok ? 0 : 1;
}

int runDriveLevel (const juce::File& ampFile)
{
    auto amp = getAmp (ampFile);
    for (auto& c : amp.drive.chains)
        c.levels = {};
    const auto ways = waysToPlay (48000.0);
    const auto inputs = inputsOfChains (amp);
    for (size_t c = 0; c < inputs.size(); ++c)
    {
        auto s = defaultSettings (amp);
        s.channel = inputs[c];
        for (size_t row = 0; row < DriveLevels::numRows; ++row)
        {
            std::array<double, DriveLevels::knobs.size()> change {};
            for (const auto& way : ways)
            {
                const auto dry = scaled (way.audio, DriveLevels::playingDb (row) - playingDbOf (way.audio, 48000.0));
                s.drive = 0.0;
                const double clean = loudnessDb (throughEngine (amp, s, dry, 48000.0));
                for (size_t k = 0; k < change.size(); ++k)
                {
                    s.drive = std::max (0.01, DriveLevels::knobs[k]) / 10.0; // the first is for just above 0
                    change[k] += way.share * (clean - loudnessDb (throughEngine (amp, s, dry, 48000.0)));
                }
            }
            std::printf ("chain %d level:", (int) c);
            for (double db : change)
                std::printf (" %.1f", db);
            std::printf ("\n");
        }
    }
    return 0;
}

// How strong each of the first harmonics of a steady sine is, in dB below the first, and everything else up to
// 20 kHz.
struct Harmonics { std::array<double, 7> db {}; double others = 0, total = 0; };
Harmonics harmonicsOf (const std::vector<float>& x, int bin, int order, double fs)
{
    const size_t n = (size_t) 1 << order;
    juce::dsp::FFT fft (order);
    std::vector<float> buf (2 * n, 0.0f);
    std::copy (x.end() - (std::ptrdiff_t) n, x.end(), buf.begin());
    fft.performFrequencyOnlyForwardTransform (buf.data(), true);
    double all = 0, harmonic = 0, other = 0;
    const double first = buf[(size_t) bin];
    for (size_t i = 8; i < n / 2; ++i)
    {
        const double p = juce::square ((double) buf[i]);
        all += p;
        if (i % (size_t) bin == 0)
            harmonic += p;
        else if ((double) i * fs / (double) n < 20000.0)
            other += p;
    }
    Harmonics h;
    for (size_t k = 0; k < h.db.size(); ++k)
        h.db[k] = (k + 1) * (size_t) bin < n / 2 ? 20.0 * std::log10 (buf[(k + 1) * (size_t) bin] / first + 1.0e-9) : -180.0;
    h.others = 10.0 * std::log10 (other / all + 1.0e-18);
    h.total = 100.0 * std::sqrt (std::max (0.0, harmonic - first * first) / (first * first));
    return h;
}

int runDrive (const juce::File& ampFile)
{
    const auto json = loadJson (ampFile);
    const auto amp = getAmp (ampFile);
    const auto bare = withoutVoice (amp);
    const auto inputs = inputsOfChains (amp);
    bool ok = true;
    auto verdict = [&ok] (bool pass) { ok &= pass; return pass ? "PASS" : "FAIL"; };
    constexpr double fs = 48000.0;
    const auto guitar = guitarPart (fs);
    auto sine = [] (double hz, double db, double rate, size_t length)
    {
        std::vector<float> x (length);
        for (size_t i = 0; i < length; ++i)
            x[i] = float (juce::Decibels::decibelsToGain (db) * std::sin (juce::MathConstants<double>::twoPi * hz * double (i) / rate));
        return x;
    };

    std::printf ("%s\n  power amp: %s\n", amp.name.toRawUTF8(), describeStage (json["drive"]["power"]).toRawUTF8());
    for (const auto& c : *json["drive"]["chains"].getArray())
    {
        std::printf ("  %s\n", c.hasProperty ("channels") ? juce::JSON::toString (c["channels"], true).toRawUTF8() : "every input");
        for (const auto& s : *c["steps"].getArray())
            if (const auto type = s["type"].toString(); type != "gain" && type != "shelf" && type != "volume" && type != "tone")
                std::printf ("    %s: %s\n", type.toRawUTF8(), describeStage (s).toRawUTF8());
    }

    // 1. At 0 it's the clean amp, bit for bit: also once the knob has been up and is back down.
    {
        auto s = defaultSettings (amp);
        s.artifacts = 0.5;
        auto never = guitar, returned = guitar;
        AmpEngine a, b;
        a.prepare (amp, fs, 1, s);
        b.prepare (amp, fs, 1, s);
        for (size_t start = 0; start + 480 <= guitar.size(); start += 480)
        {
            float* one[] = { never.data() + start };
            float* two[] = { returned.data() + start };
            a.process (one, 1, 480, s);
            auto moved = s;
            moved.drive = start < 48000 ? 0.8 : 0.0;
            b.process (two, 1, 480, moved);
        }
        double worst = 0; // the voice's filters remember for a while, so this is a difference that dies away
        for (size_t i = 144000; i < guitar.size(); ++i)
            worst = std::max (worst, std::abs (double (never[i]) - double (returned[i])));
        std::printf ("  at 0, 2 s after the knob has been up: %.0f dB from the clean amp  %s\n", juce::Decibels::gainToDecibels (worst, -300.0), verdict (worst < 1.0e-7));
    }

    for (size_t chain = 0; chain < inputs.size(); ++chain)
    {
        auto s = defaultSettings (amp);
        s.channel = inputs[chain];
        s.vibrato.mode = VibratoMode::off;
        auto flat = withoutCuts (s);
        std::printf ("  -- %s\n", amp.channels[(size_t) s.channel].name.isEmpty() ? "input" : amp.channels[(size_t) s.channel].name.toRawUTF8());

        // 2. Quiet playing keeps the clean amp's tone. Above the setting the voice was made at, bright capacitors fade.
        for (double knob : { 0.2, 0.5, 1.0 })
        {
            constexpr int order = 15;
            std::vector<float> x ((size_t) 1 << order, 0.0f);
            x[0] = 1.0e-5f;
            auto driven = flat;
            driven.drive = knob;
            const auto clean = spectrumDb (throughEngine (bare, flat, x, fs), order), wet = spectrumDb (throughEngine (bare, driven, x, fs), order);
            auto at = [&] (double hz) { const auto i = (size_t) std::lround (hz * (1 << order) / fs); return wet[i] - clean[i]; };
            const double level = at (400.0);
            double worst = 0;
            for (double hz = 80.0; hz < 10000.0; hz *= 1.06)
                worst = std::max (worst, std::abs (at (hz) - level));
            std::printf ("  quiet playing at %2.0f: %+5.1f dB louder; tone %+.1f at 100 Hz, %+.1f at 1k, %+.1f at 3k, %+.1f at 8k%s%s\n", knob * 10.0, level, at (100) - level, at (1000) - level,
                         at (3000) - level, at (8000) - level, knob <= 0.5 ? "  " : "", knob <= 0.5 ? verdict (worst < 0.5) : "");
        }

        // 3. The harmonics, at the level it's made for.
        constexpr int order = 15, bin = 150; // 219.7 Hz
        for (int knob : { 1, 2, 3, 4, 5, 6, 8, 10 })
        {
            auto driven = flat;
            driven.drive = knob / 10.0;
            const auto h = harmonicsOf (throughEngine (bare, driven, sine (bin * fs / (1 << order), -15.0, fs, 3 << order), fs), bin, order, fs);
            std::printf ("  220 Hz at %2d: %6.1f%%  2nd %+4.0f  3rd %+4.0f  4th %+4.0f  5th %+4.0f  6th %+4.0f  7th %+4.0f dB\n", knob, h.total, h.db[1], h.db[2], h.db[3], h.db[4], h.db[5], h.db[6]);
        }

        // 4. Aliasing: what isn't a harmonic of a high note, with everything up. 5 kHz is two octaves above the guitar's
        // highest note, so nothing that high ever arrives this loud: it's only there to catch something going badly wrong.
        for (double hz : { 1000.0, 2500.0, 5000.0 })
        {
            const int b = (int) std::lround (hz * (1 << order) / fs) | 1;
            auto driven = s;
            driven.drive = 1.0;
            const auto h = harmonicsOf (throughEngine (amp, driven, sine (b * fs / (1 << order), -12.0, fs, 3 << order), fs), b, order, fs);
            std::printf ("  aliasing at 10, %4.0f Hz: %.0f dB  %s\n", hz, h.others, verdict (h.others < (hz > 3000.0 ? -45.0 : -55.0)));
        }

        // 5. Loudness across the knob, from quiet playing to hot: on average over the ways to play, and how far apart those
        // are. Then 6. at other sample rates.
        double worstRate = 0;
        const auto ways = waysToPlay (fs);
        std::vector<double> furthest (ways.size(), 0.0);
        for (double playingDb : { -9.0, 0.0, 3.0, 9.0, 15.0 }) // from the typical level, a DI that peaks at about -12 dBFS
        {
            double worst = 0;
            std::vector<std::vector<float>> dry;
            std::vector<double> clean;
            auto driven = s;
            for (const auto& way : ways)
            {
                dry.push_back (scaled (way.audio, typicalPlayingDb + playingDb - playingDbOf (way.audio, fs)));
                clean.push_back (loudnessDb (throughEngine (amp, s, dry.back(), fs)));
            }
            driven.playingDb = typicalPlayingDb + playingDb;
            // Halfway between the places on the knob that the table has, where it's furthest off. So are most of the playing levels.
            for (double knob : std::abs (playingDb) < 0.1 ? std::vector<double> { 0.1, 0.35, 0.75, 1.75, 2.75, 3.75, 5.5, 7.5, 9.5 } : std::vector<double> { 0.1, 0.35, 0.75, 2.25, 4.5, 8.5 })
            {
                driven.drive = knob / 10.0;
                double average = 0;
                for (size_t w = 0; w < ways.size(); ++w)
                {
                    const double change = loudnessDb (throughEngine (amp, driven, dry[w], fs)) - clean[w];
                    average += ways[w].share * change;
                    if (std::abs (change) > std::abs (furthest[w]))
                        furthest[w] = change;
                }
                worst = std::max (worst, std::abs (average));
            }
            std::printf ("  loudness from 0 to 10, playing %+3.0f dB from typical: within %.1f dB  %s\n", playingDb, worst, verdict (worst < 1.0));
        }
        std::printf ("  furthest from it:");
        for (size_t w = 0; w < ways.size(); ++w)
            std::printf ("%s %s %+.1f", w > 0 ? "," : "", ways[w].name, furthest[w]);
        std::printf (" dB\n");
        for (double rate : { 44100.0, 96000.0 })
        {
            auto driven = flat;
            driven.drive = 0.7;
            const double base = rate / (1 << order); // the same bin, so nearly the same note
            const int b48 = 150, bRate = (int) std::lround (150 * (fs / (1 << order)) / base);
            const auto a = harmonicsOf (throughEngine (bare, driven, sine (b48 * fs / (1 << order), -15.0, fs, 3 << order), fs), b48, order, fs);
            const auto c = harmonicsOf (throughEngine (bare, driven, sine (bRate * base, -15.0, rate, 6 << order), rate), bRate, order, rate);
            for (size_t k = 1; k < 5; ++k)
                if (a.db[k] > -50.0)
                    worstRate = std::max (worstRate, std::abs (a.db[k] - c.db[k]));
        }
        std::printf ("  44.1 and 96 kHz: harmonics within %.1f dB of 48 kHz's  %s\n", worstRate, verdict (worstRate < 1.5));

        // 7. Clicks, with a sine too quiet to distort: moving the knob, and on and off.
        for (bool toggling : { false, true })
        {
            auto x = sine (220.0, -70.0, fs, 48000 * 4);
            auto driven = flat;
            driven.drive = 0.0;
            AmpEngine engine;
            engine.prepare (bare, fs, 1, driven);
            for (size_t start = 0; start < x.size(); start += 480)
            {
                driven.drive = toggling ? ((start / 12000) % 2 == 0 ? 0.0 : 0.4) : 0.05 + 0.4 * double ((start / 9600) % 2);
                float* chans[] = { x.data() + start };
                engine.process (chans, 1, 480, driven);
            }
            double peak = 0, jump = 0;
            for (size_t i = 9600; i + 2 < x.size(); ++i)
            {
                peak = std::max (peak, std::abs (double (x[i])));
                jump = std::max (jump, std::abs (double (x[i + 2]) - 2.0 * x[i + 1] + x[i]));
            }
            const double ratio = jump / (peak * juce::square (juce::MathConstants<double>::twoPi * 220.0 / fs));
            std::printf ("  clicks, %s: worst jump %.2fx the sine's own  %s\n", toggling ? "0 to 4 and back" : "0.5 to 4.5     ", ratio, verdict (ratio < 2.0));
        }

        // 8. Pushed far too hard, then silence. And the block size makes no difference.
        {
            auto driven = s;
            driven.drive = 1.0;
            driven.sensitivityDb = 24.0;
            std::vector<float> x (48000 * 3, 0.0f);
            juce::Random rng (5);
            for (size_t i = 0; i < 48000; ++i)
                x[i] = 2.0f * rng.nextFloat() - 1.0f;
            const auto out = throughEngine (amp, driven, x, fs);
            float peak = 0, after = 0;
            bool finite = true;
            for (size_t i = 0; i < out.size(); ++i)
            {
                finite = finite && std::isfinite (out[i]);
                (i < 96000 ? peak : after) = std::max (i < 96000 ? peak : after, std::abs (out[i]));
            }
            std::printf ("  full-scale noise, sensitivity +24: peak %.0f dBFS, then %.0f dB in silence  %s\n", juce::Decibels::gainToDecibels (peak), juce::Decibels::gainToDecibels (after, -200.0f),
                         verdict (finite && peak < 8.0f && after < 1.0e-4f));
            driven.sensitivityDb = 0.0;
            const auto one = throughEngine (amp, driven, guitar, fs, 480), two = throughEngine (amp, driven, guitar, fs, 37);
            double different = 0;
            for (size_t i = 0; i < one.size(); ++i)
                different = std::max (different, std::abs (double (one[i]) - double (two[i])));
            std::printf ("  blocks of 480 and of 37: %.0f dB apart  %s\n", juce::Decibels::gainToDecibels (different, -200.0), verdict (different < 1.0e-5));
        }

        auto driven = s;
        driven.drive = 0.7;
        const auto begin = juce::Time::getMillisecondCounterHiRes();
        throughEngine (amp, driven, guitar, fs);
        std::printf ("  CPU: %.2f%% of one core\n", (juce::Time::getMillisecondCounterHiRes() - begin) / (10.0 * double (guitar.size()) / fs));
    }
    // 9. Changing inputs, turning the tone controls end to end, and Artifacts, while it's distorting. A click would stand out
    // from the steepest corner that the settled sound has at any of the settings in between.
    {
        auto steepest = [] (const std::vector<float>& x, size_t from)
        {
            double worst = 0;
            for (size_t i = from; i + 2 < x.size(); ++i)
                worst = std::max (worst, std::abs (double (x[i + 2]) - 2.0 * x[i + 1] + x[i]));
            return worst;
        };
        auto start = defaultSettings (amp);
        start.vibrato.mode = VibratoMode::off;
        start.drive = 0.7;
        const auto note = sine (220.0, -15.0, fs, 48000 * 2);
        std::vector<AmpSettings> stops;
        for (size_t c = 0; c < amp.channels.size(); ++c)
            for (double knob : { 0.0, 0.5, 1.0 })
            {
                auto s = start;
                s.channel = (int) c;
                for (size_t k = 0; k < toneKnobCount (amp.toneCircuit); ++k)
                    s.tone[k] = knob;
                stops.push_back (s);
            }
        double settled = 0;
        for (const auto& s : stops)
            settled = std::max (settled, steepest (throughEngine (amp, s, note, fs), 24000));
        for (bool inputsOnly : { true, false })
        {
            if (inputsOnly && amp.channels.size() < 2)
                continue;
            auto x = sine (220.0, -15.0, fs, 48000 * 4);
            AmpEngine engine;
            engine.prepare (amp, fs, 1, start);
            for (size_t at = 0; at < x.size(); at += 480)
            {
                auto s = inputsOnly ? start : stops[(at / 12000) % 3];
                if (inputsOnly)
                    s.channel = (int) ((at / 12000) % amp.channels.size());
                s.artifacts = inputsOnly ? 0.0 : (at / 24000) % 2 == 0 ? 0.0 : 1.0;
                float* chans[] = { x.data() + at };
                engine.process (chans, 1, 480, s);
            }
            const double ratio = steepest (x, 9600) / settled;
            std::printf ("  %s at 7: steepest corner %.2fx the settled sound's  %s\n", inputsOnly ? "changing inputs" : "tone controls and Artifacts jumping", ratio, verdict (ratio < 1.6));
        }

        // In stereo each side is what it would be on its own.
        AmpEngine engine;
        engine.prepare (amp, fs, 2, start);
        auto left = guitar, right = sine (330.0, -20.0, fs, guitar.size());
        const auto leftAlone = throughEngine (amp, start, left, fs), rightAlone = throughEngine (amp, start, right, fs);
        double different = 0;
        for (size_t at = 0; at + 480 <= left.size(); at += 480)
        {
            float* chans[] = { left.data() + at, right.data() + at };
            engine.process (chans, 2, 480, start);
        }
        for (size_t i = 0; i + 480 < left.size(); ++i)
            different = std::max ({ different, std::abs (double (left[i]) - double (leftAlone[i])), std::abs (double (right[i]) - double (rightAlone[i])) });
        std::printf ("  stereo: each side within %.0f dB of itself in mono  %s\n", juce::Decibels::gainToDecibels (different, -200.0), verdict (different < 1.0e-6));
    }

    std::printf (ok ? "ALL PASS\n" : "FAILED\n");
    return ok ? 0 : 1;
}

// ---- Vibrato channel -------------------------------------------------------------

int runVibrato (const juce::File& ampFile)
{
    const auto amp = getAmp (ampFile);
    int vibratoChannel = -1;
    for (size_t i = 0; i < amp.channels.size(); ++i)
        if (amp.channels[i].vibrato)
            vibratoChannel = (int) i;
    if (vibratoChannel < 0)
    {
        std::printf ("%s has no vibrato channel\n", amp.name.toRawUTF8());
        return 0;
    }

    bool ok = true;
    auto verdict = [&ok] (bool pass) { ok &= pass; return pass ? "PASS" : "FAIL"; };
    static constexpr double pi = juce::MathConstants<double>::pi, fs = 48000.0;
    auto response = [] (const Biquad& b, double hz)
    {
        const auto z = std::polar (1.0, -2.0 * pi * hz / fs);
        return (b.b0 + z * (b.b1 + z * b.b2)) / (1.0 + z * (b.a1 + z * b.a2));
    };
    auto db = [] (std::complex<double> h) { return 20.0 * std::log10 (std::abs (h)); };

    // 1. The circuit against values read off the published plots (Zollner, fig. 10.8.16).
    const auto lower = VibratoStage::designNetwork (0, fs), upper = VibratoStage::designNetwork (1, fs), hp = VibratoStage::designHighPass (fs);
    auto expect = [&] (const char* what, double got, double want, double tolerance)
    { std::printf ("  circuit  %-38s %7.1f (published %.1f)  %s\n", what, got, want, verdict (std::abs (got - want) <= tolerance)); };
    expect ("lower network, phase at 300 Hz", std::arg (response (lower, 300.0)) * 180.0 / pi, -90.0, 8.0);
    expect ("lower network, dB at 1040 Hz", db (response (lower, 1040.0)), -2.6, 0.3);
    expect ("upper network, phase at 1.3 kHz", std::arg (response (upper, 1300.0)) * 180.0 / pi, -90.0, 8.0);
    expect ("upper network, dB at 4700 Hz", db (response (upper, 4700.0)), -2.3, 0.3);
    expect ("equal mix, dB at 2 kHz", db (0.5 * response (lower, 2000.0) + 0.5 * response (upper, 2000.0)), -6.6, 1.0);
    expect ("high-pass, dB at 100 Hz re 1 kHz", db (response (hp, 100.0)) - db (response (hp, 1000.0)), -11.5, 1.0);
    expect ("high-pass, dB at 200 Hz re 1 kHz", db (response (hp, 200.0)) - db (response (hp, 1000.0)), -4.9, 1.0);

    auto render = [&] (double toneHz, double seconds, auto settingsAt)
    {
        std::vector<float> x ((size_t) (seconds * fs));
        for (size_t i = 0; i < x.size(); ++i)
            x[i] = float (0.1 * std::sin (2.0 * pi * toneHz * double (i) / fs));
        VibratoStage stage;
        auto [on, v] = settingsAt (0.0);
        stage.prepare (fs, 1, on, v);
        for (size_t start = 0; start < x.size(); start += 480)
        {
            auto [engaged, now] = settingsAt (double (start) / fs);
            stage.setTarget (engaged, now);
            float* chans[] = { x.data() + start };
            stage.process (chans, 1, 480);
        }
        return x;
    };

    // 2. Pitch, phase and level swing of a steady note, by mixing it down to 0 Hz. Its
    // cycles must be a whole number of samples.
    auto measure = [&] (double toneHz, VibratoSettings v)
    {
        const auto x = render (toneHz, 3.0, [v] (double) { return std::pair { true, v }; });
        std::vector<std::complex<double>> base;
        const int window = (int) std::round (2.0 * fs / toneHz); // two cycles, which removes the double frequency
        for (size_t start = 48000; start + (size_t) window < x.size(); start += 48)
        {
            std::complex<double> sum;
            for (int i = 0; i < window; ++i)
                sum += double (x[start + (size_t) i]) * std::polar (1.0, -2.0 * pi * toneHz * double (start + (size_t) i) / fs);
            base.push_back (sum);
        }
        double lo = 1e9, hi = -1e9, quiet = 1e9, loud = 0, phase = 0, phaseLo = 0, phaseHi = 0;
        for (size_t i = 0; i + 1 < base.size(); ++i)
        {
            const double hz = std::arg (base[i + 1] / base[i]) * 1000.0 / (2.0 * pi);
            phase += hz * 0.36; // degrees in 1 ms
            phaseLo = std::min (phaseLo, phase);   phaseHi = std::max (phaseHi, phase);
            lo = std::min (lo, hz);                hi = std::max (hi, hz);
            quiet = std::min (quiet, std::abs (base[i])); loud = std::max (loud, std::abs (base[i]));
        }
        return std::tuple { hi - lo, 20.0 * std::log10 (loud / quiet), phaseHi - phaseLo };
    };
    {
        const auto [swing, level, turn] = measure (2400.0, { VibratoMode::vibrato, 10.0, 1.0 });
        std::printf ("  vibrato  full depth, 10 Hz: 2.4 kHz phase moves %.0f degrees (published 110), level %.1f dB (published up to 5)  %s\n",
                     turn, level, verdict (std::abs (turn - 110.0) < 12.0 && level < 5.5));
        // The published 19 Hz takes the phase to swing as a sine, which gives rate x swing (in radians).
        std::printf ("  vibrato  so its pitch moves %.0f Hz by the published sum (19), and %.0f Hz at its exact extremes\n",
                     10.0 * turn * pi / 180.0, swing);
        const auto [still, steady, stillTurn] = measure (480.0, { VibratoMode::vibrato, 6.0, 0.0 });
        std::printf ("  vibrato  depth 0: pitch moves %.3f Hz, level %.3f dB  %s\n", still, steady, verdict (still < 0.01 && steady < 0.01 && stillTurn < 0.01));
        const auto [tremPitch, tremLevel, tremTurn] = measure (480.0, { VibratoMode::tremolo, 6.0, 0.7 });
        std::printf ("  tremolo  default depth: level moves %.1f dB (want %.1f), pitch %.2f Hz  %s\n", tremLevel, -20.0 * std::log10 (0.3), tremPitch,
                     verdict (std::abs (tremLevel + 20.0 * std::log10 (0.3)) < 0.5 && tremPitch < 1.0 && tremTurn < 2.0));
    }

    {
        const auto [vibPitch, vibLevel, vibTurn] = measure (960.0, { VibratoMode::vibrato, 6.0, 0.7 });
        const auto [tremPitch, tremLevel, tremTurn] = measure (960.0, { VibratoMode::tremolo, 6.0, 0.7 });
        const auto [pitch, level, turn] = measure (960.0, { VibratoMode::both, 6.0, 0.7 });
        std::printf ("  both     default depth: phase moves %.0f degrees (vibrato alone %.0f), level %.1f dB (tremolo alone %.1f)  %s\n", turn, vibTurn,
                     level, tremLevel, verdict (std::abs (turn - vibTurn) < 1.0 && std::abs (level - tremLevel) < vibLevel + 0.1));
        juce::ignoreUnused (vibPitch, tremPitch, tremTurn, pitch);
    }

    // 3. Other channels: not a bit changed.
    {
        const auto x = render (440.0, 1.0, [] (double) { return std::pair { false, VibratoSettings {} }; });
        bool same = true;
        for (size_t i = 0; i < x.size(); ++i)
            same = same && juce::exactlyEqual (x[i], float (0.1 * std::sin (2.0 * pi * 440.0 * double (i) / fs)));
        std::printf ("  bypass   other channels are bit-for-bit untouched  %s\n", verdict (same));
    }

    // Whole amp from here on.
    auto play = [&] (std::vector<float> x, auto settingsAt)
    {
        AmpEngine engine;
        engine.prepare (amp, fs, 1, settingsAt (0.0));
        for (size_t start = 0; start + 480 <= x.size(); start += 480)
        {
            float* chans[] = { x.data() + start };
            engine.process (chans, 1, 480, settingsAt (double (start) / fs));
        }
        return x;
    };

    // 4. Clicks: everything that can be changed, jumping while a note is held. The
    // clicks are looked for as sudden bursts far above the note.
    for (double toneHz : { 110.0, 440.0 })
    {
        auto burst = [&] (auto settingsAt)
        {
            std::vector<float> x (48000 * 8);
            for (size_t i = 0; i < x.size(); ++i)
                x[i] = float (0.1 * std::sin (2.0 * pi * toneHz * double (i) / fs));
            x = play (x, settingsAt);
            double peak = 0, worst = 0;
            for (size_t i = 4800; i + 2 < x.size(); ++i)
            {
                peak = std::max (peak, std::abs (double (x[i])));
                worst = std::max (worst, std::abs (double (x[i + 2]) - 2.0 * x[i + 1] + x[i]));
            }
            return worst / (peak * juce::square (2.0 * pi * toneHz / fs));
        };
        auto base = defaultSettings (amp);
        auto onVibrato = base;
        onVibrato.channel = vibratoChannel;
        const double channels = burst ([&] (double t) { auto s = base; s.tone[0] = 0.9; s.channel = int (t / 0.25) % (int) amp.channels.size(); return s; });
        const double modes = burst ([&] (double t) { auto s = onVibrato; s.vibrato.mode = (VibratoMode) (int (t / 0.25) % 4); return s; });
        const double knobs = burst ([&] (double t) { auto s = onVibrato; const bool up = int (t / 0.25) % 2 == 1;
                                                     s.vibrato.speedHz = up ? 12.0 : 0.5; s.vibrato.depth = up ? 1.0 : 0.0; return s; });
        std::printf ("  clicks   %3.0f Hz sine: switching channels %.2fx, effect %.2fx, speed and depth %.2fx the sine's own  %s\n",
                     toneHz, channels, modes, knobs, verdict (channels < 2.0 && modes < 2.0 && knobs < 2.0));
    }

    // 5. Treble and Bass do the same to every channel.
    for (size_t c = 1; c < amp.channels.size(); ++c)
    {
        double worst = 0, most = 0;
        for (double hz = 40.0; hz < 16000.0; hz *= 1.1)
        {
            auto change = [&] (int channel)
            {
                auto s = defaultSettings (amp);
                s.channel = channel;
                const double before = digitalMagnitudeDb (designEqCurve (amp, s, fs), hz, fs);
                s.tone[0] = 0.9;
                s.tone[1] = 0.2;
                return digitalMagnitudeDb (designEqCurve (amp, s, fs), hz, fs) - before;
            };
            most = std::max (most, std::abs (change (0)));
            worst = std::max (worst, std::abs (change ((int) c) - change (0)));
        }
        std::printf ("  tone     %-8s Treble and Bass change it by up to %.1f dB, within %.4f dB of %s  %s\n", amp.channels[c].name.toRawUTF8(), most, worst,
                     amp.channels[0].name.toRawUTF8(), verdict (most > 3.0 && worst < 0.001));
    }

    // 6. Loudness of plucked notes through each channel and effect.
    {
        std::vector<float> riff;
        for (double f0 : { 82.4, 110.0, 146.8, 196.0, 246.9, 329.6, 440.0, 659.3 })
        {
            const auto note = pluck (f0, -12.0, fs, 1.0);
            riff.insert (riff.end(), note.begin(), note.end());
        }
        auto level = [&] (AmpSettings s)
        {
            const auto y = play (riff, [s] (double) { return s; });
            double sum = 0;
            for (auto v : y) sum += double (v) * v;
            return 10.0 * std::log10 (sum / double (y.size()));
        };
        const auto main = defaultSettings (amp);
        const double reference = level (main);
        for (size_t c = 0; c < amp.channels.size(); ++c)
            for (auto [mode, name] : { std::pair { VibratoMode::off, "" }, std::pair { VibratoMode::vibrato, "Vibrato" }, std::pair { VibratoMode::tremolo, "Tremolo" },
                                       std::pair { VibratoMode::both, "Both" } })
            {
                if (mode != VibratoMode::off && ! amp.channels[c].vibrato)
                    continue;
                auto s = main;
                s.channel = (int) c;
                s.vibrato.mode = mode;
                std::printf ("  level    %-8s %-8s %+.1f dB RMS re %s\n", amp.channels[c].name.toRawUTF8(), name, level (s) - reference,
                             amp.channels[0].name.toRawUTF8());
            }
    }

    std::printf (ok ? "ALL PASS\n" : "FAILED\n");
    return ok ? 0 : 1;
}

// ---- Channels ------------------------------------------------------------------------

// For amps whose channels differ only in their voice (the AC30's are covered by runVibrato).
int runChannels (const juce::File& ampFile)
{
    const auto amp = getAmp (ampFile);
    if (amp.channels.size() < 2)
    {
        std::printf ("%s has one channel\n", amp.name.toRawUTF8());
        return 0;
    }
    bool ok = true;
    auto verdict = [&ok] (bool pass) { ok &= pass; return pass ? "PASS" : "FAIL"; };
    constexpr double fs = 48000.0;
    const auto main = defaultSettings (amp);
    auto play = [&] (std::vector<float> x, auto settingsAt)
    {
        AmpEngine engine;
        engine.prepare (amp, fs, 1, settingsAt (0.0));
        for (size_t start = 0; start + 480 <= x.size(); start += 480)
        {
            float* chans[] = { x.data() + start };
            engine.process (chans, 1, 480, settingsAt (double (start) / fs));
        }
        return x;
    };

    // Clicks: switching every 0.25 s while a note is held.
    for (double toneHz : { 110.0, 440.0 })
    {
        const double w = juce::MathConstants<double>::twoPi * toneHz / fs;
        std::vector<float> x (48000 * 8);
        for (size_t i = 0; i < x.size(); ++i)
            x[i] = float (0.1 * std::sin (w * double (i)));
        x = play (x, [&] (double t) { auto s = main; s.channel = int (t / 0.25) % (int) amp.channels.size(); return s; });
        double peak = 0, worst = 0;
        for (size_t i = 4800; i + 2 < x.size(); ++i)
        {
            peak = std::max (peak, std::abs (double (x[i])));
            worst = std::max (worst, std::abs (double (x[i + 2]) - 2.0 * x[i + 1] + x[i]));
        }
        const double ratio = worst / (peak * w * w);
        std::printf ("  clicks   %3.0f Hz sine: switching channels %.2fx the sine's own  %s\n", toneHz, ratio, verdict (ratio < 2.0));
    }

    // Each channel through the engine plays its own voice, about as loud as the first. The vibrato one also goes through the
    // vibrato's circuit, which takes away some bass whatever the effect is doing.
    std::vector<float> riff;
    for (double f0 : { 82.4, 110.0, 146.8, 196.0, 246.9, 329.6, 440.0, 659.3 })
    {
        const auto note = pluck (f0, -12.0, fs, 1.0);
        riff.insert (riff.end(), note.begin(), note.end());
    }
    double reference = 0;
    for (size_t c = 0; c < amp.channels.size(); ++c)
    {
        auto s = main;
        s.channel = (int) c;
        constexpr int order = 17;
        std::vector<float> impulse (size_t (1 << order), 0.0f);
        impulse[0] = 1.0f;
        const auto& voice = amp.voices[amp.channels[c].voice];
        auto still = s;
        still.vibrato.mode = VibratoMode::off;
        const auto circuit = VibratoStage::designHighPass (fs);
        const auto e = compareSpectrum (spectrumDb (play (impulse, [still] (double) { return still; }), order), fs, order,
                                        [&] (double hz) { return analogMagnitudeDb (voice, hz) + (amp.channels[c].vibrato ? digitalMagnitudeDb ({ circuit }, hz, fs) : 0.0); });
        double sum = 0;
        for (auto v : play (riff, [s] (double) { return s; })) sum += double (v) * v;
        const double level = 10.0 * std::log10 (sum / double (riff.size()));
        if (c == 0) reference = level;
        std::printf ("  channel  %-8s vs its voice: max %+.3f dB at %.0f Hz  %s;  level %+.1f dB RMS re %s  %s\n", amp.channels[c].name.toRawUTF8(), e.maxDb, e.atHz,
                     verdict (std::abs (e.maxDb) <= toleranceDb), level - reference, amp.channels[0].name.toRawUTF8(), verdict (std::abs (level - reference) < 2.0));
    }

    std::printf (ok ? "ALL PASS\n" : "FAILED\n");
    return ok ? 0 : 1;
}

// ---- Speakers ------------------------------------------------------------------------

int runSpeakers (const juce::File& ampFile)
{
    const auto amp = getAmp (ampFile);
    bool ok = true;
    auto verdict = [&ok] (bool pass) { ok &= pass; return pass ? "PASS" : "FAIL"; };
    if (amp.speakers.size() < 2)
    {
        std::printf ("%s has no choice of speakers\n", amp.name.toRawUTF8());
        return 0;
    }

    auto play = [] (const AmpModel& model, double fs, std::vector<float> x, auto settingsAt)
    {
        AmpEngine engine;
        engine.prepare (model, fs, 1, settingsAt (0.0));
        for (size_t start = 0; start < x.size(); start += 480)
        {
            float* chans[] = { x.data() + start };
            engine.process (chans, 1, (int) std::min<size_t> (480, x.size() - start), settingsAt (double (start) / fs));
        }
        return x;
    };
    std::vector<float> riff;
    for (double f0 : { 82.4, 110.0, 146.8, 196.0, 246.9, 329.6, 440.0, 659.3 })
    {
        const auto note = pluck (f0, -12.0, 48000.0, 1.0);
        riff.insert (riff.end(), note.begin(), note.end());
    }
    // Weighted for loudness (about the shelf of K-weighting), since that's what the speakers
    // are levelled by: one with less bass and more treble has less plain RMS for the same loudness.
    auto level = [] (const std::vector<float>& y)
    {
        constexpr double zero = 1.0 / (juce::MathConstants<double>::twoPi * 1200.0);
        Cascade weighting;
        weighting.setSections ({ matchSection ({ 0.0, zero, 1.0, 0.0, zero / 1.585, 1.0, 1500.0 }, 48000.0) }, 1.0);
        double sum = 0;
        for (auto v : y) sum += juce::square (weighting.processSample (v));
        return 10.0 * std::log10 (sum / double (y.size()));
    };

    // 1. The speaker the amp was recorded with: not a bit different from an amp without the choice.
    {
        auto without = amp;
        without.speakers.resize (1);
        const auto still = [&] (double) { return defaultSettings (amp); };
        const auto a = play (amp, 48000.0, riff, still), b = play (without, 48000.0, riff, still);
        bool same = true;
        for (size_t i = 0; i < a.size(); ++i)
            same = same && juce::exactlyEqual (a[i], b[i]);
        std::printf ("  default  %s is bit-for-bit the recorded amp  %s\n", amp.speakers[0].name.toRawUTF8(), verdict (same));
    }

    for (size_t sp = 1; sp < amp.speakers.size(); ++sp)
    {
        const auto& speaker = amp.speakers[sp];
        // 2. The sound through it against the voice plus its curve, at every rate.
        for (double fs : { 44100.0, 48000.0, 88200.0, 96000.0 })
        {
            constexpr int order = 17;
            auto s = defaultSettings (amp);
            s.speaker = (int) sp;
            std::vector<float> x (size_t (1 << order), 0.0f);
            x[0] = 1.0f;
            const auto e = compareSpectrum (spectrumDb (play (amp, fs, x, [&] (double) { return s; }), order), fs, order,
                                            [&] (double hz) { return analogMagnitudeDb (amp.mainVoice(), hz) + analogMagnitudeDb (speaker.change, hz); });
            std::printf ("  response %s %5.1f kHz: max %+.3f dB at %.0f Hz  %s\n", speaker.name.toRawUTF8(), fs / 1000.0, e.maxDb, e.atHz,
                         verdict (std::abs (e.maxDb) <= toleranceDb));
        }

        // 3. Loudness of plucked notes, on every channel.
        for (size_t c = 0; c < amp.channels.size(); ++c)
        {
            auto s = defaultSettings (amp);
            s.channel = (int) c;
            s.vibrato.mode = VibratoMode::off;
            auto swapped = s;
            swapped.speaker = (int) sp;
            const double change = level (play (amp, 48000.0, riff, [&] (double) { return swapped; })) - level (play (amp, 48000.0, riff, [&] (double) { return s; }));
            std::printf ("  level    %s on %-10s %+.2f dB loudness re %s  %s\n", speaker.name.toRawUTF8(), amp.channels[c].name.toRawUTF8(), change,
                         amp.speakers[0].name.toRawUTF8(), verdict (std::abs (change) < 1.0));
        }
    }

    // 4. Clicks when switching under a held note.
    for (double toneHz : { 110.0, 440.0, 2500.0 })
    {
        std::vector<float> x (48000 * 4);
        const double step = juce::MathConstants<double>::twoPi * toneHz / 48000.0;
        for (size_t i = 0; i < x.size(); ++i)
            x[i] = float (0.1 * std::sin (step * double (i)));
        x = play (amp, 48000.0, x, [&] (double t) { auto s = defaultSettings (amp); s.speaker = int (t / 0.25) % (int) amp.speakers.size(); return s; });
        double peak = 0, worst = 0;
        for (size_t i = 4800; i + 2 < x.size(); ++i)
        {
            peak = std::max (peak, std::abs (double (x[i])));
            worst = std::max (worst, std::abs (double (x[i + 2]) - 2.0 * x[i + 1] + x[i]));
        }
        const double ratio = worst / (peak * step * step);
        std::printf ("  clicks   switching speakers, %4.0f Hz sine: worst jump %.2fx the sine's own  %s\n", toneHz, ratio, verdict (ratio < 2.0));
    }

    std::printf (ok ? "ALL PASS\n" : "FAILED\n");
    return ok ? 0 : 1;
}

// ---- Cabinets ------------------------------------------------------------------------

int runCabinet (const juce::File& ampFile)
{
    const auto amp = getAmp (ampFile);
    if (! amp.cabinet.hasChoice)
    {
        std::printf ("%s has no choice of cabinets\n", amp.name.toRawUTF8());
        return 0;
    }
    bool ok = true;
    auto verdict = [&ok] (bool pass) { ok &= pass; return pass ? "PASS" : "FAIL"; };
    auto play = [] (const AmpModel& model, double fs, std::vector<float> x, auto settingsAt)
    {
        AmpEngine engine;
        engine.prepare (model, fs, 1, settingsAt (0.0));
        for (size_t start = 0; start < x.size(); start += 480)
        {
            float* chans[] = { x.data() + start };
            engine.process (chans, 1, (int) std::min<size_t> (480, x.size() - start), settingsAt (double (start) / fs));
        }
        return x;
    };
    const auto own = defaultSettings (amp);
    auto other = own;
    other.closedBack = ! own.closedBack;

    {
        auto without = amp;
        without.cabinet = {};
        const auto note = pluck (110.0, -12.0, 48000.0, 1.0);
        std::printf ("  default  is bit-for-bit the amp without the choice  %s\n",
                     verdict (play (amp, 48000.0, note, [&] (double) { return own; }) == play (without, 48000.0, note, [&] (double) { return own; })));
    }
    for (double fs : { 44100.0, 48000.0, 88200.0, 96000.0 })
    {
        constexpr int order = 17;
        std::vector<float> x (size_t (1 << order), 0.0f);
        x[0] = 1.0f;
        const auto e = compareSpectrum (spectrumDb (play (amp, fs, x, [&] (double) { return other; }), order), fs, order,
                                        [&] (double hz) { return analogMagnitudeDb (amp.mainVoice(), hz) + analogMagnitudeDb (amp.cabinet.change, hz); });
        std::printf ("  response %5.1f kHz: max %+.3f dB at %.0f Hz  %s\n", fs / 1000.0, e.maxDb, e.atHz, verdict (std::abs (e.maxDb) <= toleranceDb));
    }
    for (double toneHz : { 82.0, 110.0, 440.0 })
    {
        std::vector<float> x (48000 * 4);
        const double step = juce::MathConstants<double>::twoPi * toneHz / 48000.0;
        for (size_t i = 0; i < x.size(); ++i)
            x[i] = float (0.1 * std::sin (step * double (i)));
        x = play (amp, 48000.0, x, [&] (double t) { return int (t / 0.25) % 2 == 0 ? own : other; });
        double peak = 0, worst = 0;
        for (size_t i = 4800; i + 2 < x.size(); ++i)
        {
            peak = std::max (peak, std::abs (double (x[i])));
            worst = std::max (worst, std::abs (double (x[i + 2]) - 2.0 * x[i + 1] + x[i]));
        }
        const double ratio = worst / (peak * step * step);
        std::printf ("  clicks   switching cabinets, %4.0f Hz sine: worst jump %.2fx the sine's own  %s\n", toneHz, ratio, verdict (ratio < 2.0));
    }
    std::printf ("  the %s adds at", other.closedBack ? "closed 4x12" : "open back");
    for (double hz : { 50.0, 80.0, 100.0, 125.0, 160.0, 200.0, 300.0, 500.0, 1000.0, 4000.0 })
        std::printf ("  %.0f: %+.1f", hz, analogMagnitudeDb (amp.cabinet.change, hz));
    std::printf (" dB\n%s\n", ok ? "ALL PASS" : "FAILED");
    return ok ? 0 : 1;
}

// ---- Treble roll-off -----------------------------------------------------------------

int runRollOff (const juce::File& ampFile)
{
    const auto amp = getAmp (ampFile);
    static constexpr double fs = 48000.0;
    constexpr int order = 17;
    bool ok = true;
    auto verdict = [&ok] (bool pass) { ok &= pass; return pass ? "PASS" : "FAIL"; };
    auto play = [&amp] (std::vector<float> x, auto settingsAt)
    {
        AmpEngine engine;
        engine.prepare (amp, fs, 1, settingsAt (0.0));
        for (size_t start = 0; start < x.size(); start += 480)
        {
            float* chans[] = { x.data() + start };
            engine.process (chans, 1, (int) std::min<size_t> (480, x.size() - start), settingsAt (double (start) / fs));
        }
        return x;
    };

    const auto recorded = defaultSettings (amp);
    for (size_t c = 0; c < amp.channels.size(); ++c)
    {
        const auto& voice = amp.voiceOf ((int) c);
        const auto open = designVoice (withoutRollOff (withoutCuts (voice)), fs), full = designVoice (withoutCuts (voice), fs);
        for (auto [hz, slope] : { std::pair { 3000.0, recorded.highCutSlope }, std::pair { recorded.highCutHz, recorded.highCutSlope },
                                  std::pair { 14000.0, recorded.highCutSlope }, std::pair { highCutMaxHz, recorded.highCutSlope },
                                  std::pair { recorded.highCutHz, 0 } })
        {
            auto s = recorded;
            s.channel = (int) c;
            s.vibrato.mode = VibratoMode::off;
            s.highCutHz = hz;
            s.highCutSlope = slope;
            const auto curve = designEqCurve (amp, s, fs);
            // Swept there from the recorded settings, on a held silence, then measured.
            std::vector<float> x (size_t (48000 + (1 << order)), 0.0f);
            x[48000] = 1.0f;
            auto y = play (x, [&] (double t) { auto at = s; if (t < 0.1) { at.highCutHz = recorded.highCutHz; at.highCutSlope = recorded.highCutSlope; } return at; });
            y.erase (y.begin(), y.begin() + 48000);
            // Down to -60 dB: with the steepest cut the top octave is 85 dB down, where the audio's own rounding is bigger than the limit.
            const auto e = compareSpectrum (spectrumDb (y, order), fs, order, [&] (double f) { return digitalMagnitudeDb (curve, f, fs) + voice.outputGainDb; }, -60.0);
            std::printf ("  %-8s High Cut %5.0f Hz %2d dB/oct:", amp.channels[c].name.toRawUTF8(), hz, slope);
            for (double f : { 1000.0, 2500.0, 5000.0, 7000.0, 10000.0, 14000.0 })
                std::printf ("  %.1fk %+5.1f", f / 1000.0, digitalMagnitudeDb (curve, f, fs));
            std::printf ("  EQ view vs sound %+.4f dB  %s\n", e.maxDb, verdict (std::abs (e.maxDb) < 0.01));

            // At either end it's exactly the voice with, or without, its roll-off.
            const double amount = rollOffAmount (hz, slope, recorded.highCutHz);
            if (amount > 0.0 && amount < 1.0)
                continue;
            const auto* lc = findCut (amp.mainVoice(), BandType::lowCut);
            const auto* hc = findCut (amp.mainVoice(), BandType::highCut);
            const auto low = designCut (BandType::lowCut, s.lowCutHz, s.lowCutSlope, lc != nullptr ? lc->q : 1.0, fs);
            const auto high = designCut (BandType::highCut, hz, slope, hc != nullptr ? hc->q : 1.0, fs);
            double worst = 0;
            for (double f = 100.0; f < 16000.0; f *= 1.05)
                worst = std::max (worst, std::abs (digitalMagnitudeDb (curve, f, fs) - digitalMagnitudeDb (amount > 0.0 ? full : open, f, fs)
                                                   - digitalMagnitudeDb (low, f, fs) - digitalMagnitudeDb (high, f, fs)));
            if (! amp.channels[c].vibrato)
                std::printf ("           is the voice %s its roll-off, within %.4f dB  %s\n", amount > 0.0 ? "with" : "without", worst, verdict (worst < 0.001));
        }

        for (double toneHz : { 440.0, 2500.0, 7000.0 })
        {
            std::vector<float> x (48000 * 4);
            const double step = juce::MathConstants<double>::twoPi * toneHz / fs;
            for (size_t i = 0; i < x.size(); ++i)
                x[i] = float (0.1 * std::sin (step * double (i)));
            x = play (x, [&] (double t)
            {
                auto s = recorded;
                s.channel = (int) c;
                s.vibrato.mode = VibratoMode::off;
                s.highCutHz = int (t / 0.25) % 2 == 0 ? recorded.highCutHz : highCutMaxHz;
                return s;
            });
            double peak = 0, worst = 0;
            for (size_t i = 4800; i + 2 < x.size(); ++i)
            {
                peak = std::max (peak, std::abs (double (x[i])));
                worst = std::max (worst, std::abs (double (x[i + 2]) - 2.0 * x[i + 1] + x[i]));
            }
            const double ratio = worst / (peak * step * step);
            std::printf ("  clicks   %-8s High Cut jumping, %4.0f Hz sine: worst jump %.2fx the sine's own  %s\n", amp.channels[c].name.toRawUTF8(), toneHz, ratio, verdict (ratio < 2.0));
        }
    }
    std::printf (ok ? "ALL PASS\n" : "FAILED\n");
    return ok ? 0 : 1;
}

// ---- Whole signal path ---------------------------------------------------------------

int runEngine (const juce::StringArray& ampPaths)
{
    std::vector<AmpModel> amps;
    std::vector<AmpSettings> settings;
    for (const auto& p : ampPaths)
    {
        amps.push_back (getAmp (juce::File::getCurrentWorkingDirectory().getChildFile (p)));
        settings.push_back (defaultSettings (amps.back()));
    }
    bool ok = true;
    auto verdict = [&ok] (bool pass) { ok &= pass; return pass ? "PASS" : "FAIL"; };

    constexpr int order = 17, length = 1 << order;
    for (double fs : { 44100.0, 48000.0, 96000.0 })
        for (size_t a = 0; a < amps.size(); ++a)
        {
            // Start on another amp and switch, so this covers restarting too.
            AmpSelector selector;
            selector.prepare (amps, fs, 512, 1, int ((a + 1) % amps.size()), settings);
            std::vector<float> x (size_t (length + 48000), 0.0f);
            x[48000] = 1.0f;
            for (size_t start = 0; start < x.size(); start += 480)
            {
                float* chans[] = { x.data() + start };
                selector.process (chans, 1, (int) std::min<size_t> (480, x.size() - start), int (a), settings);
            }
            x.erase (x.begin(), x.begin() + 48000);
            const auto spec = spectrumDb (x, order);
            const auto e = compareSpectrum (spec, fs, order, [&] (double hz) { return analogMagnitudeDb (amps[a].mainVoice(), hz); });
            std::printf ("  defaults %-18s %5.1f kHz: whole path vs main voice max %+.3f dB  %s\n",
                         amps[a].name.toRawUTF8(), fs / 1000.0, e.maxDb, verdict (std::abs (e.maxDb) <= toleranceDb));
        }

    // The window's EQ curve against the sound itself, with every knob moved.
    for (const auto& amp : amps)
        for (size_t channel = 0; channel < amp.channels.size(); ++channel)
        {
            constexpr double fs = 48000.0;
            AmpSettings s;
            s.speaker = (int) amp.speakers.size() - 1;
            s.closedBack = ! amp.cabinet.builtClosed;
            s.channel = (int) channel;
            s.vibrato.mode = VibratoMode::off;
            s.tone = { 0.8, 0.3, 0.6, toneKnobCount (amp.toneCircuit) > 3 ? 0.7 : 0.0 };
            s.bright = s.contour = true; // ignored by amps without the switch
            s.lowCutHz = 90.0;    s.lowCutSlope = 12;
            s.highCutHz = 7000.0; s.highCutSlope = 24;
            AmpEngine engine;
            engine.prepare (amp, fs, 1, s);
            std::vector<float> x (size_t (length), 0.0f);
            x[0] = 1.0f;
            float* chans[] = { x.data() };
            engine.process (chans, 1, length, s);
            const auto curve = designEqCurve (amp, s, fs);
            const double level = amp.voiceOf ((int) channel).outputGainDb;
            const auto e = compareSpectrum (spectrumDb (x, order), fs, order, [&] (double hz) { return digitalMagnitudeDb (curve, hz, fs) + level; });
            std::printf ("  EQ view  %-18s %-7s: curve vs sound max %+.4f dB  %s\n", amp.name.toRawUTF8(), amp.channels[channel].name.toRawUTF8(),
                         e.maxDb, verdict (std::abs (e.maxDb) < 0.01));
        }

    for (auto& s : settings)
        s.artifacts = 1.0; // the harder case: each amp moves the gain differently
    for (double toneHz : { 110.0, 1000.0 })
    {
        constexpr double fs = 48000.0;
        AmpSelector selector;
        selector.prepare (amps, fs, 512, 1, 0, settings);
        std::vector<float> x (48000 * 4);
        for (size_t i = 0; i < x.size(); ++i)
            x[i] = float (0.1 * std::sin (juce::MathConstants<double>::twoPi * toneHz * double (i) / fs));
        for (size_t start = 0; start + 480 <= x.size(); start += 480)
        {
            float* chans[] = { x.data() + start };
            selector.process (chans, 1, 480, int (start / 12000) % (int) amps.size(), settings);
        }
        double peak = 0, worst = 0;
        for (size_t i = 4800; i + 2 < x.size(); ++i)
        {
            peak = std::max (peak, std::abs (double (x[i])));
            worst = std::max (worst, std::abs (double (x[i + 2]) - 2.0 * x[i + 1] + x[i]));
        }
        const double ratio = worst / (peak * juce::square (juce::MathConstants<double>::twoPi * toneHz / fs));
        std::printf ("  clicks   switching amps, %4.0f Hz sine: worst jump %.2fx the sine's own  %s\n", toneHz, ratio, verdict (ratio < 2.0));
    }

    // Master: exact level with Artifacts up (so it doesn't drive them), true silence
    // when off, and no clicks when it jumps.
    {
        constexpr double fs = 48000.0;
        auto render = [&] (auto volumeAt)
        {
            AmpEngine engine;
            auto s = settings[0];
            s.volume = volumeAt (0);
            engine.prepare (amps[0], fs, 1, s);
            std::vector<float> x (48000 * 3);
            for (size_t i = 0; i < x.size(); ++i)
                x[i] = float (0.1 * std::sin (juce::MathConstants<double>::twoPi * 110.0 * double (i) / fs));
            for (size_t start = 0; start < x.size(); start += 480)
            {
                s.volume = volumeAt (start);
                float* chans[] = { x.data() + start };
                engine.process (chans, 1, 480, s);
            }
            return x;
        };
        const auto unity = render ([] (size_t) { return 1.0; });
        const auto half = render ([] (size_t) { return 0.5; });
        const auto off = render ([] (size_t) { return 0.0; });
        const auto jumping = render ([] (size_t i) { return (i / 12000) % 2 == 0 ? 0.0 : 4.0; });
        double worstLevel = 0, peak = 0, worst = 0;
        bool silent = true;
        for (size_t i = 0; i < unity.size(); ++i)
        {
            worstLevel = std::max (worstLevel, std::abs (double (half[i]) - 0.5 * double (unity[i])));
            silent = silent && juce::exactlyEqual (off[i], 0.0f);
        }
        for (size_t i = 4800; i + 2 < jumping.size(); ++i)
        {
            peak = std::max (peak, std::abs (double (jumping[i])));
            worst = std::max (worst, std::abs (double (jumping[i + 2]) - 2.0 * jumping[i + 1] + jumping[i]));
        }
        const double ratio = worst / (peak * juce::square (juce::MathConstants<double>::twoPi * 110.0 / fs));
        std::printf ("  master   half is exactly half  %s;  off is silent  %s;  jumping off to +12 dB: %.2fx the sine's own  %s\n",
                     verdict (worstLevel < 1.0e-7), verdict (silent), ratio, verdict (ratio < 2.0));
    }

    for (size_t a = 0; a < amps.size(); ++a)
    {
        AmpSelector selector;
        selector.prepare (amps, 48000.0, 480, 1, (int) a, settings);
        std::vector<float> x (480);
        juce::Random rng (1);
        const auto begin = juce::Time::getMillisecondCounterHiRes();
        for (int block = 0; block < 1000; ++block)
        {
            for (auto& v : x) v = 0.1f * (rng.nextFloat() - 0.5f);
            float* chans[] = { x.data() };
            selector.process (chans, 1, 480, (int) a, settings);
        }
        std::printf ("  CPU      %-18s 48 kHz mono: %.2f%% of one core\n", amps[a].name.toRawUTF8(),
                     (juce::Time::getMillisecondCounterHiRes() - begin) / 100.0);
    }

    std::printf (ok ? "ALL PASS\n" : "FAILED\n");
    return ok ? 0 : 1;
}

// ---- Two-recording comparison ------------------------------------------------------

std::vector<double> readMono (const juce::File& f, double& fs)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (f));
    if (reader == nullptr)
        throw std::runtime_error ("could not read " + f.getFullPathName().toStdString());
    fs = reader->sampleRate;
    juce::AudioBuffer<float> buf ((int) reader->numChannels, (int) reader->lengthInSamples);
    reader->read (&buf, 0, buf.getNumSamples(), 0, true, true);
    std::vector<double> mono ((size_t) buf.getNumSamples(), 0.0);
    for (int ch = 0; ch < buf.getNumChannels(); ++ch)
        for (int i = 0; i < buf.getNumSamples(); ++i)
            mono[(size_t) i] += double (buf.getSample (ch, i)) / double (buf.getNumChannels());
    return mono;
}

// Plays a recording through an amp at its default settings, as the plugin would, but for Drive.
int runRender (const juce::File& ampFile, const juce::File& in, const juce::File& out, double drive)
{
    AmpModel amp;
    if (const auto r = parseAmpModel (juce::JSON::parse (ampFile), amp); r.failed())
        throw std::runtime_error (r.getErrorMessage().toStdString());
    double fs = 0;
    const auto x = readMono (in, fs);
    juce::AudioBuffer<float> buf (1, (int) x.size());
    for (size_t i = 0; i < x.size(); ++i)
        buf.setSample (0, (int) i, (float) x[i]);

    auto settings = defaultSettings (amp);
    settings.drive = drive;
    settings.playingDb = playingDbOf ({ x.begin(), x.end() }, fs); // as the plugin would once it knows the guitar
    AmpEngine engine;
    engine.prepare (amp, fs, 1, settings);
    for (int start = 0; start < buf.getNumSamples(); start += 512)
    {
        float* chans[] = { buf.getWritePointer (0, start) };
        engine.process (chans, 1, std::min (512, buf.getNumSamples() - start), settings);
    }

    out.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> stream (out.createOutputStream().release());
    auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}.withSampleRate (fs).withNumChannels (1).withBitsPerSample (32)
                                                   .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
    if (writer == nullptr || ! writer->writeFromAudioSampleBuffer (buf, 0, buf.getNumSamples()))
        throw std::runtime_error ("could not write WAV");
    std::printf ("%s: peak %.1f dBFS\n", amp.name.toRawUTF8(), juce::Decibels::gainToDecibels (buf.getMagnitude (0, buf.getNumSamples())));
    return 0;
}

// Welch-averaged power spectrum (Hann window, 50% overlap).
std::vector<double> welch (const std::vector<double>& x, int order)
{
    const int n = 1 << order;
    juce::dsp::FFT fft (order);
    std::vector<double> power ((size_t) n / 2 + 1, 0.0);
    std::vector<float> buf ((size_t) n * 2);
    int frames = 0;
    for (size_t start = 0; start + (size_t) n <= x.size(); start += (size_t) n / 2, ++frames)
    {
        std::fill (buf.begin(), buf.end(), 0.0f);
        for (int i = 0; i < n; ++i)
            buf[(size_t) i] = float (x[start + (size_t) i] * 0.5 * (1.0 - std::cos (2.0 * juce::MathConstants<double>::pi * i / n)));
        fft.performFrequencyOnlyForwardTransform (buf.data(), true);
        for (size_t i = 0; i < power.size(); ++i)
            power[i] += double (buf[i]) * double (buf[i]);
    }
    if (frames == 0)
        throw std::runtime_error ("recording too short");
    return power;
}

int runDiff (const juce::File& refFile, const juce::File& testFile)
{
    double fsRef = 0, fsTest = 0;
    const auto ref = readMono (refFile, fsRef);
    const auto test = readMono (testFile, fsTest);
    if (std::abs (fsRef - fsTest) > 0.5)
        throw std::runtime_error ("the two files have different sample rates");

    constexpr int order = 13;
    const auto pr = welch (ref, order), pt = welch (test, order);
    const double binHz = fsRef / double (1 << order);

    std::printf ("%s relative to %s (%g Hz), third-octave bands:\n",
                 testFile.getFileName().toRawUTF8(), refFile.getFileName().toRawUTF8(), fsRef);
    double sum = 0, worst = 0, worstAt = 0;
    int n = 0;
    for (double hz = 25.0; hz < 0.5 * fsRef / 1.12; hz *= std::pow (2.0, 1.0 / 3.0))
    {
        double r = 0, t = 0;
        for (size_t i = (size_t) std::ceil (hz / 1.12 / binHz); i <= (size_t) std::floor (hz * 1.12 / binHz); ++i)
        {
            r += pr[i];
            t += pt[i];
        }
        const double d = 10.0 * std::log10 (t / r);
        std::printf ("  %7.0f Hz  %+6.2f dB\n", hz, d);
        if (hz >= testLowHz && hz <= testHighHz)
        {
            sum += d * d;
            ++n;
            if (std::abs (d) > std::abs (worst)) { worst = d; worstAt = hz; }
        }
    }
    std::printf ("40 Hz-16 kHz: rms %.2f dB, max %+.2f dB at %.0f Hz\n", std::sqrt (sum / std::max (n, 1)), worst, worstAt);
    return 0;
}

// Fits a voice to an impulse bounced through the real Pro-Q preset: the
// preset's cuts stay fixed, its bells are refitted, and bells are added where
// the error is largest until the voice has MAX_BANDS bands or matches within
// 0.1 dB rms. The preset's own bands are kept as "sourceBands".
int runFitBounce (const juce::File& bounce, const juce::File& ampFile, const juce::String& key, int maxBands)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (bounce));
    if (reader == nullptr)
        throw std::runtime_error ("could not read " + bounce.getFullPathName().toStdString());
    const double fs = reader->sampleRate;
    constexpr int order = 17;
    juce::AudioBuffer<float> buf ((int) reader->numChannels, (int) std::min<juce::int64> (reader->lengthInSamples, 1 << order));
    reader->read (&buf, 0, buf.getNumSamples(), 0, true, true);
    std::vector<float> sig (buf.getReadPointer (0), buf.getReadPointer (0) + buf.getNumSamples());
    const auto peak = std::max_element (sig.begin(), sig.end(), [] (float x, float y) { return std::abs (x) < std::abs (y); });
    sig.erase (sig.begin(), sig.begin() + std::max<long> (0, long (peak - sig.begin()) - 64));
    const auto spec = spectrumDb (sig, order);
    const double binHz = fs / double (1 << order);

    auto amp = loadJson (ampFile);
    auto voiceVar = amp["voices"][juce::Identifier (key)];
    const bool hasSource = voiceVar.hasProperty ("sourceBands");
    const auto preset = getVoice (amp, key, hasSource ? "sourceBands" : "bands");

    Fitter fitter;
    fitter.outputGainDb = preset.outputGainDb;
    fitter.gainPenalty = 0.6; // keeps every bell moderate (about +-8 dB) so the digital filters stay accurate
    for (int i = 0; i < 360; ++i)
        fitter.freqs.push_back (30.0 * std::pow (std::min (20000.0, 0.45 * fs) / 30.0, i / 359.0));
    for (auto hz : fitter.freqs)
        fitter.target.push_back (spec[(size_t) std::lround (hz / binHz)]);

    std::vector<Band> bells;
    for (const auto& b : preset.bands)
        (b.type == BandType::bell ? bells : fitter.fixed).push_back (b);

    // Error over the test range only (40 Hz-16 kHz), without the gain penalty.
    auto responseErrors = [&] (const std::vector<double>& p)
    {
        const auto all = fitter.residuals (p);
        std::vector<std::pair<double, double>> out; // (Hz, error)
        for (size_t i = 0; i < fitter.freqs.size(); ++i)
            if (fitter.freqs[i] >= testLowHz && fitter.freqs[i] <= testHighHz)
                out.push_back ({ fitter.freqs[i], all[i] });
        return out;
    };
    auto rmsOf = [&] (const std::vector<double>& p)
    {
        double sum = 0;
        const auto e = responseErrors (p);
        for (auto& [hz, err] : e) sum += err * err;
        return std::sqrt (sum / double (e.size()));
    };
    auto p = Fitter::pack (bells);
    std::printf ("%s/%s vs %s\n  preset bands as read: rms error %.3f dB\n", amp["name"].toString().toRawUTF8(),
                 key.toRawUTF8(), bounce.getFileName().toRawUTF8(), rmsOf (p));
    fitter.fit (p, 300);
    std::printf ("  %d bells refitted:     rms error %.3f dB\n", int (p.size() / 3), rmsOf (p));

    while (int (fitter.fixed.size() + p.size() / 3) < maxBands && rmsOf (p) > 0.1)
    {
        // New bell where the model is furthest from the bounce.
        const auto e = responseErrors (p);
        auto worst = *std::max_element (e.begin(), e.end(), [] (auto& x, auto& y) { return std::abs (x.second) < std::abs (y.second); });
        p.insert (p.end(), { std::log (worst.first), -worst.second, std::log (2.0) });
        fitter.fit (p, 300);
        std::printf ("  added bell near %5.0f Hz: rms error %.3f dB\n", worst.first, rmsOf (p));
    }

    auto fitted = Fitter::unpack (p);
    std::sort (fitted.begin(), fitted.end(), [] (const Band& x, const Band& y) { return x.freqHz < y.freqHz; });
    std::vector<Band> result = fitter.fixed;
    result.insert (result.end(), fitted.begin(), fitted.end());

    const auto e = responseErrors (Fitter::pack (fitted));
    auto worst = *std::max_element (e.begin(), e.end(), [] (auto& x, auto& y) { return std::abs (x.second) < std::abs (y.second); });
    std::printf ("result: %d bands, rms %.3f dB, max %+.3f dB at %.0f Hz (40 Hz-16 kHz)\n", int (result.size()),
                 rmsOf (Fitter::pack (fitted)), worst.second, worst.first);

    auto* obj = voiceVar.getDynamicObject();
    if (! hasSource)
        obj->setProperty ("sourceBands", obj->getProperty ("bands"));
    obj->setProperty ("bands", bandsToVar (result));
    obj->setProperty ("note", "bells fitted to an impulse bounced through the Pro-Q preset (" + bounce.getFileName()
                                  + ") by AmpTool fitbounce; sourceBands are the preset's bands as read");
    ampFile.replaceWithText (juce::JSON::toString (amp) + "\n");
    return 0;
}

int runSections (const juce::File& ampFile, const juce::String& key, double fs)
{
    const auto v = getVoice (loadJson (ampFile), key);
    for (const auto& s : analogSections (v))
    {
        const auto d = matchSection (s, fs);
        double worst = 0, at = 0;
        for (double hz = 40; hz < 16000; hz *= 1.01)
        {
            const double a = 10 * std::log10 (std::norm (analogResponse (s, hz)));
            const double g = digitalMagnitudeDb ({ d }, hz, fs);
            if (! (std::abs (g - a) <= std::abs (worst))) { worst = g - a; at = hz; }
        }
        std::printf ("  %s fc %7.1f  b %.6g %.6g %.6g  a %.6g %.6g  worst %+.3f dB at %.0f Hz\n",
                     s.a0 <= 0.0 ? "1st" : "2nd", s.centreHz, d.b0, d.b1, d.b2, d.a1, d.a2, worst, at);
    }
    return 0;
}
} // namespace

int main (int argc, char** argv)
{
    const juce::ScopedNoDenormals noDenormals; // as in the plugin: they're very slow on Intel and AMD
    juce::StringArray args;
    for (int i = 1; i < argc; ++i)
        args.add (juce::String::fromUTF8 (argv[i]));

    auto file = [] (const juce::String& p) { return juce::File::getCurrentWorkingDirectory().getChildFile (p); };

    try
    {
        if (args[0] == "sections" && args.size() == 4) return runSections (file (args[1]), args[2], args[3].getDoubleValue());
        if (args[0] == "cuts" && args.size() == 2)    return runCuts (file (args[1]));
        if (args[0] == "tone" && args.size() == 2)    return runTone (file (args[1]));
        if (args[0] == "artifacts" && args.size() == 2) return runArtifacts (file (args[1]));
        if (args[0] == "drive" && args.size() == 2) return runDrive (file (args[1]));
        if (args[0] == "drivelevel" && args.size() == 2) return runDriveLevel (file (args[1]));
        if (args[0] == "playing" && args.size() == 1) return runPlaying();
        if (args[0] == "vibrato" && args.size() == 2) return runVibrato (file (args[1]));
        if (args[0] == "channels" && args.size() == 2) return runChannels (file (args[1]));
        if (args[0] == "cabinet" && args.size() == 2) return runCabinet (file (args[1]));
        if (args[0] == "speakers" && args.size() == 2) return runSpeakers (file (args[1]));
        if (args[0] == "rolloff" && args.size() == 2) return runRollOff (file (args[1]));
        if (args[0] == "engine" && args.size() >= 2) { args.remove (0); return runEngine (args); }
        if (args[0] == "diff" && args.size() == 3)    return runDiff (file (args[1]), file (args[2]));
        if (args[0] == "render" && (args.size() == 4 || args.size() == 5)) return runRender (file (args[1]), file (args[2]), file (args[3]), args.size() == 5 ? args[4].getDoubleValue() / 10.0 : 0.0);
        if (args[0] == "fitbounce" && args.size() == 5) return runFitBounce (file (args[1]), file (args[2]), args[3], args[4].getIntValue());
        if (args[0] == "test" && args.size() == 2)    return runTest (file (args[1]));
        if (args[0] == "reduce" && args.size() == 4)  return runReduce (file (args[1]), args[2], args[3].getIntValue());
        if (args[0] == "impulse" && args.size() == 3) return runImpulse (file (args[1]), args[2].getDoubleValue());
        if (args[0] == "compare" && args.size() == 4) return runCompare (file (args[1]), file (args[2]), args[3]);
    }
    catch (const std::exception& e)
    {
        std::fprintf (stderr, "error: %s\n", e.what());
        return 2;
    }

    std::fprintf (stderr, "usage:\n  AmpTool test AMP.json\n  AmpTool reduce AMP.json VOICE MAX_BANDS\n"
                          "  AmpTool impulse OUT.wav SAMPLE_RATE\n  AmpTool compare BOUNCE.wav AMP.json VOICE\n"
                          "  AmpTool cuts AMP.json\n  AmpTool tone AMP.json\n  AmpTool engine AMP.json [AMP.json ...]\n  AmpTool artifacts AMP.json\n  AmpTool drive AMP.json\n  AmpTool playing\n  AmpTool vibrato AMP.json\n  AmpTool channels AMP.json\n  AmpTool speakers AMP.json\n  AmpTool cabinet AMP.json\n  AmpTool diff REFERENCE.wav TEST.wav\n  AmpTool render AMP.json IN.wav OUT.wav\n  AmpTool sections AMP.json VOICE SAMPLE_RATE\n");
    return 2;
}
