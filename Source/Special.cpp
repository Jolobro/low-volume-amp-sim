#include "Special.h"
#include <cmath>
#include <juce_audio_basics/juce_audio_basics.h>

namespace lvas
{
namespace
{
constexpr double pi = juce::MathConstants<double>::pi;
using Stereo = std::array<double, 2>;

double rateFor (double ms, double fs) noexcept { return 1.0 - std::exp (-1000.0 / (ms * fs)); }
double onePole (double hz, double fs) noexcept { return 1.0 - std::exp (-2.0 * pi * hz / fs); }
double decibels (double gain) noexcept { return 20.0 * std::log10 (gain + 1.0e-7); }
double gainOf (double db) noexcept { return std::exp (db * 0.11512925464970229); }

// The level of something, rising and falling at different rates.
struct Follower
{
    double attack = 1.0, release = 1.0, value = 0.0;
    void prepare (double attackMs, double releaseMs, double fs) noexcept { attack = rateFor (attackMs, fs); release = rateFor (releaseMs, fs); }
    double process (double x) noexcept { return value += (x > value ? attack : release) * (x - value); }
};

// A resonant filter whose frequency can move every sample (the usual trapezoidal state-variable one).
struct Resonator
{
    double s1 = 0.0, s2 = 0.0, low = 0.0, band = 0.0; // band is 1 at its peak
    void process (double x, double g, double damping) noexcept
    {
        const double a1 = 1.0 / (1.0 + g * (g + damping)), v3 = x - s2, v1 = a1 * (s1 + g * v3), v2 = s2 + g * v1;
        s1 = 2.0 * v1 - s1;
        s2 = 2.0 * v2 - s2;
        band = damping * v1;
        low = v2;
    }
};

// How hard it's being played, from 0 for a note dying away to 1 for a hard one. A DI peaks near -12 dBFS.
double effort (double level) noexcept { return juce::jlimit (0.0, 1.0, (decibels (level) + 42.0) / 32.0); }
} // namespace

struct SpecialStage::Effect
{
    virtual ~Effect() = default;
    virtual void clear() noexcept = 0;
    // One sample. amount: the knob, 0 to 1. playing: what goes into the amp. At 0 the audio comes back as it was, near enough to fade to.
    virtual void process (double amount, double playing, Stereo& audio, int numOutputs) noexcept = 0;
};

namespace
{
using Effect = SpecialStage::Effect;

struct Gate final : Effect
{
    explicit Gate (double fs) : bass (onePole (120.0, fs)), opening (rateFor (0.6, fs)), closing (rateFor (16.0, fs)), holdSamples ((int) (0.012 * fs)) { level.prepare (0.2, 22.0, fs); }
    void clear() noexcept override { low = level.value = gain = 0.0; held = 0; open = false; }

    void process (double amount, double playing, Stereo& audio, int numOutputs) noexcept override
    {
        low += bass * (playing - low); // hum mustn't hold it open
        const double now = level.process (std::abs (playing - low)), threshold = gainOf (-74.0 + 42.0 * amount);
        if (now > threshold)
        {
            open = true;
            held = holdSamples;
        }
        else if (now < 0.5 * threshold && open && --held <= 0)
            open = false;
        gain += (open ? opening : closing) * ((open ? 1.0 : 0.0) - gain);
        const double depth = juce::jmin (1.0, 10.0 * amount), level2 = 1.0 - depth + depth * gain;
        for (int ch = 0; ch < numOutputs; ++ch)
            audio[(size_t) ch] *= level2;
    }

    const double bass, opening, closing;
    const int holdSamples;
    Follower level;
    double low = 0.0, gain = 0.0;
    int held = 0;
    bool open = false;
};

struct Squeeze final : Effect
{
    explicit Squeeze (double fs) : smooth (rateFor (1.0, fs))
    {
        level.prepare (0.3, 70.0, fs);
        down = rateFor (3.5, fs); // slow enough to let the pick through, which is the snap
        up = rateFor (110.0, fs);
    }
    void clear() noexcept override { level.value = 0.0; loud = -100.0; change = 0.0; }

    static double change0 (double db, double amount) noexcept // what it does to a steady level
    {
        constexpr double knee = 5.0;
        const double over = db + 26.0 + 22.0 * amount, slope = 1.0 - 1.0 / (1.0 + 7.0 * amount);
        return -slope * (over > 40.0 * knee ? over : knee * std::log1p (std::exp (over / knee)));
    }

    void process (double amount, double playing, Stereo& audio, int numOutputs) noexcept override
    {
        loud += smooth * (decibels (level.process (std::abs (playing))) - loud);
        const double want = change0 (loud, amount);
        change += (want < change ? down : up) * (want - change);
        // About as loud as without it. From silence it mustn't be wide open, or every note would begin with a bang.
        const double gain = gainOf (juce::jmin (change - change0 (-22.0, amount), 9.0 * juce::jmin (1.0, 2.0 * amount)));
        for (int ch = 0; ch < numOutputs; ++ch)
            audio[(size_t) ch] *= gain;
    }

    const double smooth;
    Follower level;
    double down = 1.0, up = 1.0, loud = -100.0, change = 0.0;
};

struct Wah final : Effect
{
    explicit Wah (double fs) : step (pi / fs), top (0.45 * fs) { level.prepare (5.0, 85.0, fs); calm = rateFor (6.0, fs); }
    void clear() noexcept override { level.value = open = 0.0; filters = sides = {}; }

    void process (double amount, double playing, Stereo& audio, int numOutputs) noexcept override
    {
        open += calm * (effort (level.process (std::abs (playing))) - open);
        const double g = std::tan (step * juce::jmin (top, 330.0 * std::exp2 (2.9 * open)));
        const double wet = std::sin (0.5 * pi * amount), dry = std::cos (0.5 * pi * amount);
        for (size_t ch = 0; ch < (size_t) numOutputs; ++ch)
        {
            auto& f = filters[ch];
            f.process (audio[ch], g, 0.24);
            sides[ch].process (f.band, g, 1.1); // steeper sides, or the fundamental would drown it
            audio[ch] = dry * audio[ch] + wet * 4.6 * sides[ch].band;
        }
    }

    const double step, top;
    double calm = 1.0, open = 0.0;
    Follower level;
    std::array<Resonator, 2> filters, sides;
};

struct Ring final : Effect
{
    explicit Ring (double fs) : rate (1.0 / fs) { level.prepare (8.0, 160.0, fs); }
    void clear() noexcept override { level.value = phase = orbit = 0.0; }

    void process (double amount, double playing, Stereo& audio, int numOutputs) noexcept override
    {
        orbit += 0.11 * rate;
        orbit -= std::floor (orbit);
        phase += rate * 190.0 * std::exp2 (1.5 * std::sin (2.0 * pi * orbit) + 0.6 * effort (level.process (std::abs (playing))));
        phase -= std::floor (phase);
        const double wet = std::sqrt (2.0) * std::sin (0.47 * pi * amount), dry = std::cos (0.47 * pi * amount);
        for (size_t ch = 0; ch < (size_t) numOutputs; ++ch) // a quarter turn apart, which puts it all round the head
            audio[ch] *= dry + wet * std::sin (2.0 * pi * (phase + 0.25 * (double) ch));
    }

    const double rate;
    double phase = 0.0, orbit = 0.0;
    Follower level;
};

struct Dropouts final : Effect
{
    explicit Dropouts (double sampleRate) : fs (sampleRate), edge (rateFor (0.8, sampleRate))
    {
        for (auto& l : lines)
            l.assign ((size_t) juce::nextPowerOfTwo ((int) (0.12 * fs)), 0.0);
        clear();
    }
    void clear() noexcept override
    {
        for (auto& l : lines)
            std::fill (l.begin(), l.end(), 0.0);
        rng.setSeed (1977);
        position = 0;
        left = at = loop = 0;
        sticking = false;
        gain = 1.0;
        wait = 0.35;
    }

    void process (double amount, double, Stereo& audio, int numOutputs) noexcept override
    {
        ++position;
        for (size_t ch = 0; ch < (size_t) numOutputs; ++ch)
            lines[ch][position & (lines[ch].size() - 1)] = audio[ch];

        if (left > 0)
            --left;
        else
        {
            sticking = false;
            wait -= (0.6 * amount + 7.0 * amount * amount) / fs; // how many a second
            if (wait <= 0.0)
            {
                wait = -std::log (1.0 - 0.999 * rng.nextDouble());
                sticking = rng.nextDouble() < 0.45;
                left = (int) (fs * (sticking ? 0.09 + 0.16 * rng.nextDouble() : 0.02 + 0.1 * rng.nextDouble()));
                loop = juce::jmax (64, (int) (fs * (0.014 + 0.04 * rng.nextDouble())));
                at = 0;
                from = position - (size_t) loop;
            }
        }
        const double fade = juce::jmin (1.0, 20.0 * amount); // near 0 there's less of it, not just fewer
        gain += edge * ((left > 0 && ! sticking ? 1.0 - fade : 1.0) - gain);
        if (! sticking)
        {
            for (size_t ch = 0; ch < (size_t) numOutputs; ++ch)
                audio[ch] *= gain;
            return;
        }
        // The last moment again and again, each time with its ends rounded off.
        const double end = juce::jmin (1.0, (double) juce::jmin (at, loop - at) / (0.001 * fs));
        for (size_t ch = 0; ch < (size_t) numOutputs; ++ch)
            audio[ch] += fade * (end * lines[ch][(from + (size_t) at) & (lines[ch].size() - 1)] - audio[ch]);
        at = (at + 1) % loop;
    }

    const double fs, edge;
    juce::Random rng { 1977 };
    std::array<std::vector<double>, 2> lines;
    size_t position = 0, from = 0;
    int left = 0, at = 0, loop = 0;
    bool sticking = false;
    double gain = 1.0, wait = 0.35;
};

struct Crush final : Effect
{
    explicit Crush (double sampleRate) : fs (sampleRate), treble (onePole (8500.0, sampleRate)) { for (auto& s : sides) s.level.prepare (0.4, 55.0, fs); }
    void clear() noexcept override
    {
        for (auto& s : sides)
            s.level.value = s.held = s.soft = s.softer = 0.0;
        turn = 1.0;
    }

    void process (double amount, double, Stereo& audio, int numOutputs) noexcept override
    {
        // The steps are in proportion to how loud the note is, so that it's as rough as it dies away as when it began.
        const double steps = 70.0 * std::pow (1.4 / 70.0, amount), mix = juce::jmin (1.0, 8.0 * amount);
        turn += 24000.0 * std::pow (3100.0 / 24000.0, amount) / fs;
        const bool next = turn >= 1.0;
        if (next)
            turn -= std::floor (turn);
        for (size_t ch = 0; ch < (size_t) numOutputs; ++ch)
        {
            auto& s = sides[ch];
            const double size = s.level.process (std::abs (audio[ch]));
            if (next)
                s.held = size > 1.0e-5 ? size * std::round (audio[ch] / size * steps) / steps : 0.0;
            s.soft += treble * (s.held - s.soft);
            s.softer += treble * (s.soft - s.softer);
            audio[ch] += mix * (s.softer - audio[ch]);
        }
    }

    struct Side { Follower level; double held = 0.0, soft = 0.0, softer = 0.0; };
    const double fs, treble;
    std::array<Side, 2> sides;
    double turn = 1.0;
};

struct Sub final : Effect
{
    explicit Sub (double fs) : top (onePole (190.0, fs)), bottom (onePole (35.0, fs)), round (onePole (1100.0, fs))
    {
        level.prepare (2.0, 40.0, fs);
        heard.prepare (4.0, 60.0, fs);
    }
    void clear() noexcept override { low1 = low2 = under = wave = level.value = heard.value = 0.0; high = false; side = 1.0; }

    void process (double amount, double playing, Stereo& audio, int numOutputs) noexcept override
    {
        // Down to about the fundamental. Each time that comes up through the middle the square turns over, so it takes two
        // cycles to come back: an octave down.
        low1 += top * (playing - low1);
        low2 += top * (low1 - low2);
        under += bottom * (low2 - under);
        const double x = low2 - under, size = level.process (std::abs (x));
        if (! high && x > 0.3 * size && size > 1.0e-5)
        {
            high = true;
            side = -side;
        }
        else if (high && x < -0.3 * size)
            high = false;
        wave += round * (side - wave);

        double loudest = 0.0;
        for (size_t ch = 0; ch < (size_t) numOutputs; ++ch)
            loudest = juce::jmax (loudest, std::abs (audio[ch]));
        const double add = 0.75 * amount * heard.process (loudest) * wave;
        for (size_t ch = 0; ch < (size_t) numOutputs; ++ch)
            audio[ch] = (1.0 - 0.3 * amount) * audio[ch] + add;
    }

    const double top, bottom, round;
    Follower level, heard;
    double low1 = 0.0, low2 = 0.0, under = 0.0, wave = 0.0, side = 1.0;
    bool high = false;
};

struct Whisper final : Effect
{
    explicit Whisper (double fs) : top (onePole (5200.0, fs)), bottom (onePole (700.0, fs)) { heard.prepare (12.0, 130.0, fs); }
    void clear() noexcept override { heard.value = 0.0; low = under = {}; rng.setSeed (1848); }

    void process (double amount, double, Stereo& audio, int numOutputs) noexcept override
    {
        double loudest = 0.0;
        for (size_t ch = 0; ch < (size_t) numOutputs; ++ch)
            loudest = juce::jmax (loudest, std::abs (audio[ch]));
        const double size = heard.process (loudest), wet = 1.7 * std::sin (0.46 * pi * amount), dry = std::cos (0.46 * pi * amount);
        for (size_t ch = 0; ch < (size_t) numOutputs; ++ch)
        {
            low[ch] += top * (2.0 * rng.nextDouble() - 1.0 - low[ch]);
            under[ch] += bottom * (low[ch] - under[ch]);
            audio[ch] = dry * audio[ch] + wet * size * (low[ch] - under[ch]);
        }
    }

    const double top, bottom;
    juce::Random rng { 1848 };
    Follower heard;
    Stereo low {}, under {};
};

struct Voices final : Effect
{
    explicit Voices (double sampleRate) : fs (sampleRate) { level.prepare (12.0, 140.0, fs); calm = rateFor (45.0, fs); }
    void clear() noexcept override
    {
        level.value = open = 0.0;
        drift = 0.0;
        filters = {};
        until = 0;
        started = false;
    }

    void process (double amount, double playing, Stereo& audio, int numOutputs) noexcept override
    {
        // oo, oh, ah, eh, ee: the three resonances of a man's mouth (Peterson and Barney, 1952).
        constexpr std::array<std::array<double, 3>, 5> vowels { { { 300, 870, 2240 }, { 570, 840, 2410 }, { 730, 1090, 2440 }, { 530, 1840, 2480 }, { 270, 2290, 3010 } } };
        constexpr std::array<double, 3> damping { 0.16, 0.11, 0.09 }, loud { 1.0, 0.75, 0.45 };

        drift += 0.21 / fs;
        drift -= std::floor (drift);
        open += calm * (effort (level.process (std::abs (playing))) - open);
        if (until == 0)
        {
            // Hard notes open the mouth, and it mumbles to itself as well.
            const double place = juce::jlimit (0.0, 3.999, 2.3 * open + 1.7 * (0.5 - 0.5 * std::cos (2.0 * pi * drift)));
            const auto vowel = (size_t) place;
            for (size_t i = 0; i < 3; ++i)
            {
                const double hz = vowels[vowel][i] * std::pow (vowels[vowel + 1][i] / vowels[vowel][i], place - (double) vowel);
                const double now = std::tan (pi * hz / fs);
                turn[i] = started ? turn[i] : now;
                glide[i] = (now - turn[i]) / every;
            }
            started = true;
            until = every;
        }
        --until;
        for (size_t i = 0; i < 3; ++i)
            turn[i] += glide[i];

        const double wet = 3.4 * std::sin (0.5 * pi * amount), dry = std::cos (0.5 * pi * amount);
        for (size_t ch = 0; ch < (size_t) numOutputs; ++ch)
        {
            double said = 0.0;
            for (size_t i = 0; i < 3; ++i)
            {
                auto& f = filters[ch][i];
                f.process (audio[ch], turn[i], damping[i]);
                said += loud[i] * f.band;
            }
            audio[ch] = dry * audio[ch] + wet * said;
        }
    }

    static constexpr int every = 16; // samples between new vowels
    const double fs;
    double calm = 1.0, open = 0.0, drift = 0.0;
    Follower level;
    std::array<double, 3> turn {}, glide {};
    bool started = false;
    int until = 0;
    std::array<std::array<Resonator, 3>, 2> filters;
};

std::unique_ptr<Effect> make (SpecialType type, double fs)
{
    switch (type)
    {
        case SpecialType::gate:     return std::make_unique<Gate> (fs);
        case SpecialType::squeeze:  return std::make_unique<Squeeze> (fs);
        case SpecialType::wah:      return std::make_unique<Wah> (fs);
        case SpecialType::ring:     return std::make_unique<Ring> (fs);
        case SpecialType::dropouts: return std::make_unique<Dropouts> (fs);
        case SpecialType::crush:    return std::make_unique<Crush> (fs);
        case SpecialType::sub:      return std::make_unique<Sub> (fs);
        case SpecialType::whisper:  return std::make_unique<Whisper> (fs);
        case SpecialType::voices:   return std::make_unique<Voices> (fs);
    }
    return {};
}
} // namespace

std::optional<SpecialType> specialTypeFrom (const juce::String& name)
{
    for (auto [text, type] : { std::pair { "gate", SpecialType::gate }, std::pair { "squeeze", SpecialType::squeeze }, std::pair { "wah", SpecialType::wah },
                               std::pair { "ring", SpecialType::ring }, std::pair { "dropouts", SpecialType::dropouts }, std::pair { "crush", SpecialType::crush },
                               std::pair { "sub", SpecialType::sub }, std::pair { "whisper", SpecialType::whisper }, std::pair { "voices", SpecialType::voices } })
        if (name == text)
            return type;
    return {};
}

// ---- SpecialStage ------------------------------------------------------------------

SpecialStage::SpecialStage() = default;
SpecialStage::~SpecialStage() = default;
SpecialStage::SpecialStage (SpecialStage&&) noexcept = default;
SpecialStage& SpecialStage::operator= (SpecialStage&&) noexcept = default;

void SpecialStage::prepare (const std::vector<SpecialModel>& models, double fs, const SpecialKnobs& s, double sensitivityDb)
{
    effects.clear();
    for (const auto& m : models)
        effects.push_back (make (m.type, fs));
    knobRate = rateFor (15.0, fs);
    jumpTo (s, sensitivityDb);
}

void SpecialStage::jumpTo (const SpecialKnobs& s, double sensitivityDb) noexcept
{
    sensitivity = gainOf (sensitivityDb);
    for (size_t i = 0; i < effects.size(); ++i)
    {
        effects[i]->clear();
        knobs[i] = { s[i], s[i], s[i], s[i] <= 0.0 };
    }
}

void SpecialStage::setTarget (const SpecialKnobs& s, double sensitivityDb) noexcept
{
    sensitivity = gainOf (sensitivityDb);
    for (size_t i = 0; i < effects.size(); ++i)
    {
        auto& k = knobs[i];
        k.target = s[i];
        if (k.idle && s[i] > 0.0)
        {
            effects[i]->clear();
            k.first = k.value = 0.0;
            k.idle = false;
        }
    }
}

void SpecialStage::process (const float* playing, float* const* outputs, int numOutputs, int numSamples) noexcept
{
    numOutputs = juce::jmin (numOutputs, 2);
    for (size_t i = 0; i < effects.size(); ++i)
    {
        auto& k = knobs[i];
        if (k.idle)
            continue;
        for (int n = 0; n < numSamples; ++n)
        {
            k.first += knobRate * (k.target - k.first);
            k.value += knobRate * (k.first - k.value);
            Stereo frame {};
            for (int ch = 0; ch < numOutputs; ++ch)
                frame[(size_t) ch] = outputs[ch][n];
            effects[i]->process (k.value, sensitivity * playing[n], frame, numOutputs);
            for (int ch = 0; ch < numOutputs; ++ch)
                outputs[ch][n] = (float) frame[(size_t) ch];
        }
        if (k.target <= 0.0 && k.value < 1.0e-6)
            k.idle = true;
    }
}
} // namespace lvas
