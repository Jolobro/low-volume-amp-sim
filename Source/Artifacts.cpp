#include "Artifacts.h"

namespace lvas
{
namespace
{
constexpr double pi = juce::MathConstants<double>::pi;

// Corner frequencies of the two allpass chains, in Hz. Their outputs stay 90
// degrees apart across the guitar's range (the well-known 12-pole design used in
// analog frequency shifters).
constexpr std::array<double, 6> realPoles      { 5.4135, 41.118, 167.3595, 671.3715, 2694.363, 11976.867 };
constexpr std::array<double, 6> imaginaryPoles { 18.786, 83.5065, 335.1345, 1344.4065, 5471.871, 41551.671 };

constexpr double lowBandHz = 180.0;

// How far up an S-curve centred on 'middle' a level is: 0 for quiet, 1 for loud.
double sCurve (double db, double middle, double width) noexcept
{
    return 1.0 / (1.0 + std::exp ((middle - db) / width));
}

double powerToDb (double p) noexcept { return 10.0 * std::log10 (p + 1.0e-12); }
double dbToGain (double db) noexcept { return std::exp (db * 0.11512925464970229); }

// max (0, x) with a rounded corner.
double softPositive (double x, double corner) noexcept { return x > 0.0 ? x * x / (x + corner) : 0.0; }
} // namespace

void ArtifactsStage::prepare (double fs, int numChannels, const ArtifactsVoicing& v, double newAmount, double sensitivityDb)
{
    sampleRate = fs;
    voicing = v;
    channels.assign ((size_t) numChannels, {});

    for (auto& ch : channels)
        for (auto [chain, poles] : { std::pair { &ch.real, &realPoles }, std::pair { &ch.imaginary, &imaginaryPoles } })
            for (size_t i = 0; i < poles->size(); ++i)
            {
                const double a = pi * (*poles)[i] / fs;
                (*chain)[i].c = (a - 1.0) / (a + 1.0);
            }

    auto times = [this] (Follower& f, double attackMs, double releaseMs)
    {
        f.attack = rate (attackMs);
        f.release = rate (releaseMs);
    };
    times (fast, 0.15, 40.0); // quick enough to catch the pick itself
    times (slow, 20.0, 60.0);
    times (low, 8.0, 100.0);
    // Two sags of different speed: a single hit recovers quickly, sustained
    // playing pulls the slow one down too and takes longer to come back.
    times (sagFast, 12.0, 70.0);
    times (sagSlow, 90.0, 380.0);
    times (bloom, 180.0, 600.0);

    lowCoeff = 1.0 - std::exp (-2.0 * pi * lowBandHz / fs);
    knobCoeff = rate (15.0);
    jumpTo (newAmount, sensitivityDb);
}

void ArtifactsStage::jumpTo (double newAmount, double sensitivityDb) noexcept
{
    amount = amountA = amountTarget = newAmount;
    sensitivity = sensitivityTarget = sensitivityDb;
    for (auto& ch : channels)
    {
        for (auto* chain : { &ch.real, &ch.imaginary })
            for (auto& a : *chain)
                a.x1 = a.y1 = 0.0;
        ch.lowAudio = ch.lowReal = ch.lowImaginary = 0.0;
    }
    for (auto* f : { &fast, &slow, &low, &sagFast, &sagSlow, &bloom })
        f->value = 0.0;
    levelDb = -120.0;
    highGainDb = lowGainDb = 0.0;
}

void ArtifactsStage::setTarget (double newAmount, double sensitivityDb) noexcept
{
    amountTarget = newAmount;
    sensitivityTarget = sensitivityDb;
}

void ArtifactsStage::process (float* const* audio, int numChannels, int numSamples, const float* const* key) noexcept
{
    numChannels = juce::jmin (numChannels, (int) channels.size());
    if (numChannels == 0)
        return;

    for (int i = 0; i < numSamples; ++i)
    {
        amountA += knobCoeff * (amountTarget - amountA);
        amount += knobCoeff * (amountA - amount);
        if (std::abs (amountTarget - amount) < 1.0e-6 && std::abs (amountTarget - amountA) < 1.0e-6)
            amount = amountA = amountTarget;
        sensitivity += knobCoeff * (sensitivityTarget - sensitivity);

        // Level of the whole signal and of its bass, as peak-amplitude power.
        double power = 0.0, lowPower = 0.0, instant = 0.0;
        for (int c = 0; c < numChannels; ++c)
        {
            auto& ch = channels[(size_t) c];
            const double x = key != nullptr ? key[c][i] : audio[c][i];
            double re = x, im = x;
            for (auto& a : ch.real)      re = a.process (re);
            for (auto& a : ch.imaginary) im = a.process (im);
            ch.lowReal += lowCoeff * (re - ch.lowReal);
            ch.lowImaginary += lowCoeff * (im - ch.lowImaginary);
            ch.lowAudio += lowCoeff * (audio[c][i] - ch.lowAudio);
            power += re * re + im * im;
            instant += x * x;
            lowPower += ch.lowReal * ch.lowReal + ch.lowImaginary * ch.lowImaginary;
        }
        power /= numChannels;
        lowPower /= numChannels;
        instant /= numChannels;

        // The phase-split pair smears an attack by a millisecond or so; the signal's own
        // square doesn't. On a steady note it never exceeds the pair's reading, so
        // it adds speed without ripple.
        const double fastDb = powerToDb (fast.process (juce::jmax (power, instant))) + sensitivity;
        const double slowDb = powerToDb (slow.process (power)) + sensitivity;
        const double lowDb = powerToDb (low.process (lowPower)) + sensitivity;
        levelDb = fastDb;

        // Sag. Tuned for a DI peaking around -12 dBFS: hard playing uses most of
        // the range, quiet playing almost none.
        const double load = sCurve (slowDb, -22.0, 5.0);
        const double sag = 0.55 * sagFast.process (load) + 0.45 * sagSlow.process (load);

        // Bloom: while the load falls away faster than its memory of it, the note is
        // lifted. Faded out near silence so it never swells noise.
        const double lift = softPositive (bloom.process (load) - load, 0.15) * sCurve (slowDb, -50.0, 3.0);

        // The bass gives way further when there is a lot of it.
        const double give = sCurve (lowDb, -24.0, 5.0);

        // The front of a hard attack: the fast level runs ahead of the slow one.
        // Beating between strings also separates them a little, hence the margin.
        const double ahead = softPositive (fastDb - slowDb - 2.0, 2.0);
        const double soften = (1.0 - std::exp (-ahead / 3.0)) * sCurve (fastDb, -26.0, 4.0);

        // Half the sag is given back as level, so turning the knob changes the feel
        // more than the loudness.
        const double high = voicing.sagDb * (0.5 - sag) + voicing.bloomDb * lift - voicing.softenDb * soften;
        highGainDb = amount * high;
        lowGainDb = amount * (high - voicing.lowGiveDb * give);

        if (juce::exactlyEqual (amount, 0.0))
            continue; // the detectors keep running, the audio is left alone

        const double gHigh = dbToGain (highGainDb), gLow = dbToGain (lowGainDb);
        for (int c = 0; c < numChannels; ++c)
            audio[c][i] = (float) (gHigh * double (audio[c][i]) + (gLow - gHigh) * channels[(size_t) c].lowAudio);
    }
}
} // namespace lvas
