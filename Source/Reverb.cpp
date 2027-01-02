#include "Reverb.h"
#include <juce_dsp/juce_dsp.h>
#include <map>
#include <mutex>
#include "CutFilter.h"
#include "Vibrato.h" // softFade

namespace lvas
{
namespace
{
constexpr double pi = juce::MathConstants<double>::pi;

// The share left after going round once, for a sound to be 60 dB down after so many seconds.
double leftAfter (double ms, double seconds) noexcept { return std::pow (10.0, -0.003 * ms / seconds); }

void append (std::vector<Biquad>& to, const std::vector<Biquad>& more) { to.insert (to.end(), more.begin(), more.end()); }

// ---- Springs -----------------------------------------------------------------------

// A spring tank, after Valimaki, Parker and Abel's parametric model (JAES 58, 2010). A sound runs down each spring and
// back, over and over. High notes travel slower than low ones, so each time a pick attack comes round it's more of a
// chirp: the "drip". Long chains of all-pass filters do that. They work up to the frequency that's slowest, about
// 4 kHz, which is as far as a spring goes, so all this runs at a quarter of the rate (at 44.1 and 48 kHz).
class Springs final : public ReverbTank
{
public:
    Springs (const ReverbModel& m, double sampleRate)
        : thin (juce::jmax (1, juce::roundToInt (sampleRate / 11500.0))), count (juce::jmin (m.delaysMs.size(), maxSprings))
    {
        const double rate = sampleRate / thin;
        std::vector<Biquad> in, out;
        for (int i = 0; i < 2; ++i) // two capacitors, on the way in and on the way back
            append (in, designCut (BandType::lowCut, m.bassHz, 6, 1.0, sampleRate));
        append (in, designCut (BandType::highCut, m.topHz, 48, 1.0, sampleRate));
        append (out, designCut (BandType::highCut, m.topHz, 72, 1.0, sampleRate));
        for (size_t t = 0; t < 2; ++t)
        {
            before[t].setSections (in, 1.0);
            after[t].setSections (out, 1.0);
        }

        for (size_t lane = 0; lane < 2 * maxSprings; ++lane)
        {
            const size_t spring = lane % maxSprings, side = lane / maxSprings;
            if (spring >= count)
                continue;
            // For stereo, the other side's tank is another of the same make: no two springs are quite alike.
            constexpr std::array<std::array<double, maxSprings>, 2> length { { { 1.0, 1.0, 1.0 }, { 1.043, 0.962, 1.021 } } };
            constexpr std::array<double, maxSprings> slowest { 1.05, 1.0, 1.1 };
            const double ms = m.delaysMs[spring] * length[side][spring];

            // Each filter turns a tone by half a cycle at the slowest frequency, where it holds it back the most.
            const double half = std::tan (pi * m.topHz * slowest[spring] / rate);
            inner[lane] = (float) ((1.0 - 1.0 / (half * half)) / (1.0 + 1.0 / (half * half)));
            const double lowest = double (stages) * (1.0 + (1.0 - inner[lane]) / (1.0 + inner[lane])) * (1.0 - bend) / (1.0 + bend); // samples, for low notes
            delay[lane] = (size_t) juce::jlimit (1.0, double (lineLength / 2 - 1), std::round (0.001 * ms * rate - lowest));
            left[lane] = (float) -leftAfter (2.0 * ms, m.seconds);
            gain[lane] = (float) ((spring % 2 == 0 ? 1.0 : -1.0) * scale * std::sqrt ((1.0 - left[lane] * left[lane]) / (double) count));
        }
        line.assign (lineLength, {});
        clear();
    }

    void clear() noexcept override
    {
        for (auto* filters : { &before, &after })
            for (auto& f : *filters)
                f.reset();
        for (auto* chain : { &there, &back })
            chain->fill ({});
        std::fill (line.begin(), line.end(), Lanes {});
        damped.fill (0.0f);
        position = 0;
        turn = 0;
    }

    void process (const std::array<double, 2>& sent, std::array<double, 2>& heard, bool stereo) noexcept override
    {
        const size_t tanks = stereo ? 2 : 1;
        std::array<double, 2> in {}, out {};
        for (size_t t = 0; t < tanks; ++t)
            in[t] = before[t].processSample (sent[t]);
        if (++turn == thin)
        {
            turn = 0;
            step (in, out, stereo);
        }
        for (size_t t = 0; t < tanks; ++t)
            heard[t] = after[t].processSample (thin * out[t]);
    }

private:
    // Up to three springs a tank and two tanks, side by side so that the processor can run them together.
    static constexpr size_t maxSprings = 3, lanes = 8, stages = 80, lineLength = 1024;
    static constexpr float bend = 0.62f;
    static constexpr double scale = 1.8; // about as loud as what goes in, though it loses the top and bottom
    using Lanes = std::array<float, lanes>;
    struct Stage { Lanes last, held; };
    using Chain = std::array<Stage, stages>;

    template <size_t used>
    void run (Chain& chain, Lanes& x) const noexcept
    {
        for (auto& s : chain)
            for (size_t i = 0; i < used; ++i)
            {
                const float late = inner[i] * s.last[i] + s.held[i]; // by one sample and a bit
                const float v = x[i] - bend * late;
                s.held[i] = s.last[i] - inner[i] * late;
                s.last[i] = v;
                x[i] = bend * v + late;
            }
    }

    void step (const std::array<double, 2>& in, std::array<double, 2>& out, bool stereo) noexcept
    {
        Lanes x {};
        auto at = [this] (size_t ago) -> const Lanes& { return line[(position - ago) & (lineLength - 1)]; };
        for (size_t i = 0; i < lanes; ++i)
            x[i] = at (2 * delay[i] - 1)[i]; // there and back
        for (size_t i = 0; i < lanes; ++i) // a little treble is lost each time
            x[i] = damped[i] += 0.9f * (x[i] - damped[i]);
        stereo ? run<lanes> (back, x) : run<4> (back, x);
        for (size_t i = 0; i < lanes; ++i)
            x[i] = x[i] * left[i] + (i < maxSprings ? (float) in[0] : i < 2 * maxSprings ? (float) in[1] : 0.0f);
        stereo ? run<lanes> (there, x) : run<4> (there, x);

        ++position;
        line[position & (lineLength - 1)] = x;
        for (size_t t = 0; t < (stereo ? 2u : 1u); ++t)
            for (size_t spring = 0; spring < count; ++spring)
            {
                const size_t i = t * maxSprings + spring;
                out[t] += double (at (delay[i])[i] * gain[i]);
            }
    }

    const int thin;
    const size_t count;
    std::array<Cascade, 2> before, after; // for each tank
    Chain there, back;
    std::vector<Lanes> line;
    Lanes inner {}, left {}, gain {}, damped {};
    std::array<size_t, lanes> delay { 1, 1, 1, 1, 1, 1, 1, 1 };
    size_t position = 0;
    int turn = 0;
};

// ---- Hall --------------------------------------------------------------------------

// A digital hall: eight echoes of different lengths, each fed by all the others. Some short ones first blur the attack.
class Hall final : public ReverbTank
{
public:
    Hall (const ReverbModel& m, double sampleRate) : rate (sampleRate), scale (0.26 * std::sqrt (2.2 / m.seconds)) // a longer one piles up more
    {
        std::vector<Biquad> in;
        append (in, designCut (BandType::lowCut, m.bassHz, 12, 1.0, sampleRate));
        append (in, designCut (BandType::highCut, m.topHz, 12, 1.0, sampleRate));
        for (auto& f : before)
            f.setSections (in, 1.0);
        for (size_t i = 0; i < size; ++i)
        {
            constexpr std::array<double, size> ms { 31.7, 37.9, 41.3, 47.9, 53.3, 59.9, 66.1, 73.7 };
            length[i] = 0.001 * ms[i] * rate;
            left[i] = leftAfter (ms[i], m.seconds);
            lines[i].assign ((size_t) juce::nextPowerOfTwo ((int) length[i] + (int) (0.001 * rate) + 4), 0.0);
        }
        for (size_t side = 0; side < 2; ++side)
            for (size_t i = 0; i < blurs; ++i)
            {
                constexpr std::array<std::array<double, blurs>, 2> ms { { { 13.1, 8.3, 5.3, 3.1 }, { 12.1, 8.9, 5.9, 2.9 } } };
                blur[side][i].assign ((size_t) juce::roundToInt (0.001 * ms[side][i] * rate), 0.0);
            }
        treble = 1.0 - std::exp (-2.0 * pi * m.topHz / rate);
        clear();
    }

    void clear() noexcept override
    {
        for (auto& f : before)
            f.reset();
        for (auto& l : lines)
            std::fill (l.begin(), l.end(), 0.0);
        for (auto& side : blur)
            for (auto& l : side)
                std::fill (l.begin(), l.end(), 0.0);
        damped.fill (0.0);
        position = 0;
        phase = 0.0;
    }

    void process (const std::array<double, 2>& sent, std::array<double, 2>& heard, bool stereo) noexcept override
    {
        std::array<double, 2> in {};
        for (size_t side = 0; side < 2; ++side)
        {
            double x = before[side].processSample (sent[stereo ? side : 0]);
            for (auto& l : blur[side])
            {
                auto& held = l[position % l.size()];
                const double late = held;
                held = x + 0.6 * late;
                x = late - 0.6 * held;
            }
            in[side] = x;
        }

        // Two of the echoes drift by a fraction of a millisecond, so that no note rings.
        phase += 0.7 / rate;
        phase -= std::floor (phase);
        const double drift = 0.0003 * rate * std::sin (2.0 * pi * phase);

        std::array<double, size> y;
        double sum = 0.0;
        for (size_t i = 0; i < size; ++i)
        {
            const auto& l = lines[i];
            const double late = length[i] + (i == 2 ? drift : i == 5 ? -drift : 0.0), whole = std::floor (late), part = late - whole;
            const auto at = [&] (size_t ago) { return l[(position - ago) & (l.size() - 1)]; };
            damped[i] += treble * (at ((size_t) whole) * (1.0 - part) + at ((size_t) whole + 1) * part - damped[i]);
            y[i] = left[i] * damped[i];
            sum += y[i];
        }
        for (size_t i = 0; i < size; ++i)
            lines[i][position & (lines[i].size() - 1)] = y[i] - 2.0 / double (size) * sum + in[i % 2];
        ++position;

        heard[0] = y[0] + y[1] - y[2] - y[3] + y[4] + y[5] - y[6] - y[7];
        heard[1] = y[0] - y[1] + y[2] - y[3] - y[4] + y[5] - y[6] + y[7];
        for (auto& h : heard)
            h *= scale;
    }

private:
    static constexpr size_t size = 8, blurs = 4;
    double rate, scale, treble = 1.0, phase = 0.0; // scale: about as loud as what goes in
    std::array<Cascade, 2> before;
    std::array<std::array<std::vector<double>, blurs>, 2> blur;
    std::array<std::vector<double>, size> lines;
    std::array<double, size> length {}, left {}, damped {};
    size_t position = 0;
};

// ---- Room --------------------------------------------------------------------------

// The room from the Skywave pedal's web page and video: noise that gets duller and dies away, after a gap. The page makes
// it from a row of "random" numbers that always comes out the same, so this is that very room, echo for echo.
//
// It's run as it is, by convolution: too long to do sample by sample, so in blocks, with Fourier transforms. That makes it
// a block late, which is hidden in the gap: the room starts that much earlier to make up for it.
struct RoomSpectra
{
    using Bins = std::vector<std::complex<float>>;
    int order = 0;             // each transform is two blocks long
    size_t block = 0, count = 0;
    std::array<Bins, 2> sides; // left and right: 'count' pieces of block + 1 frequencies

    RoomSpectra (double startMs, double fs)
    {
        const auto echoes = make (startMs);
        const size_t gap = (size_t) (0.001 * startMs * fs) - 32; // less what resampling can put ahead of the first echo
        block = 64;
        order = 7;
        while (2 * block <= gap)
        {
            block *= 2;
            ++order;
        }
        juce::dsp::FFT fft (order);
        std::vector<float> piece (4 * block);
        for (size_t side = 0; side < 2; ++side)
        {
            const auto h = resampled (echoes[side], fs);
            count = (h.size() - 1) / block; // the first block is the gap
            for (size_t k = 0; k < count; ++k)
            {
                std::fill (piece.begin(), piece.end(), 0.0f);
                const auto from = (k + 1) * block;
                std::copy (h.begin() + (std::ptrdiff_t) from, h.begin() + (std::ptrdiff_t) std::min (from + block, h.size()), piece.begin());
                fft.performRealOnlyForwardTransform (piece.data(), true);
                for (size_t i = 0; i <= block; ++i)
                    sides[side].emplace_back (piece[2 * i], piece[2 * i + 1]);
            }
        }
    }

    // The same for every instance at one sample rate, so it's only worked out once.
    static std::shared_ptr<const RoomSpectra> get (double startMs, double fs)
    {
        static std::mutex lock;
        static std::map<std::pair<double, double>, std::weak_ptr<const RoomSpectra>> known;
        const std::lock_guard<std::mutex> guard (lock);
        auto& slot = known[{ startMs, fs }];
        auto found = slot.lock();
        if (found == nullptr)
            slot = found = std::make_shared<const RoomSpectra> (startMs, fs);
        return found;
    }

private:
    static constexpr double madeAt = 44100.0;

    // As on the page, except for the last factor.
    static std::array<std::vector<double>, 2> make (double startMs)
    {
        const auto length = (size_t) std::lround (2.2 * madeAt);
        std::array<std::vector<double>, 2> h;
        juce::int64 seed = 7;
        double sum = 0.0;
        for (auto& side : h) // the right goes on with the numbers where the left stopped
        {
            double low = 0.0;
            for (size_t i = 0; i < length; ++i)
            {
                const double t = (double) i / madeAt;
                seed = seed * 16807 % 2147483647;
                low += ((double) seed / 1073741823.5 - 1.0 - low) * (0.55 * std::exp (-1.6 * t) + 0.06);
                side.push_back (t < 0.001 * startMs ? 0.0 : low * std::exp (-3.6 * t));
                sum += juce::square (side.back());
            }
        }
        // The page's own level, and then about as loud as what goes in.
        const double scale = 1.5526 * 0.00125 / std::sqrt (sum / (2.0 * (double) length));
        for (auto& side : h)
            for (auto& v : side)
                v *= scale;
        return h;
    }

    static std::vector<double> resampled (const std::vector<double>& h, double fs)
    {
        if (juce::exactlyEqual (fs, madeAt))
            return h;
        constexpr int reach = 24; // echoes either side
        const double step = madeAt / fs, top = std::min (1.0, 1.0 / step);
        std::vector<double> out ((size_t) ((double) h.size() / step));
        for (size_t n = 0; n < out.size(); ++n)
        {
            const double at = (double) n * step;
            const int first = juce::jmax (0, (int) std::ceil (at - reach / top)), last = juce::jmin ((int) h.size() - 1, (int) (at + reach / top));
            double sum = 0.0;
            for (int i = first; i <= last; ++i)
            {
                const double x = pi * top * (at - i), w = x / reach;
                sum += h[(size_t) i] * (std::abs (x) < 1.0e-9 ? 1.0 : std::sin (x) / x) * (0.42 + 0.5 * std::cos (w) + 0.08 * std::cos (2.0 * w));
            }
            out[n] = step * top * sum;
        }
        return out;
    }
};

class Room final : public ReverbTank
{
public:
    Room (const ReverbModel& m, double sampleRate)
        : room (RoomSpectra::get (m.startMs, sampleRate)), fft (room->order), size (room->block)
    {
        for (size_t side = 0; side < 2; ++side)
        {
            in[side].assign (2 * size, 0.0f);
            out[side].assign (size, 0.0f);
            heardSpectra[side].assign (room->count * (size + 1), {});
        }
        work.assign (4 * size, 0.0f);
        clear();
    }

    void clear() noexcept override
    {
        for (auto* buffers : { &in, &out })
            for (auto& b : *buffers)
                std::fill (b.begin(), b.end(), 0.0f);
        position = 0;
        newest = filled = 0; // the older spectra needn't be wiped, only left out
    }

    void process (const std::array<double, 2>& sent, std::array<double, 2>& heard, bool stereo) noexcept override
    {
        for (size_t side = 0; side < (stereo ? 2u : 1u); ++side)
        {
            in[side][size + position] = (float) sent[side];
            heard[side] = out[side][position];
        }
        if (++position < size)
            return;
        position = 0;
        newest = (newest + 1) % room->count;
        filled = std::min (filled + 1, room->count);
        for (size_t side = 0; side < (stereo ? 2u : 1u); ++side)
            transform (side);
    }

private:
    // Everything that this block and the ones before it will be heard as in the next.
    void transform (size_t side) noexcept
    {
        const size_t bins = size + 1;
        std::copy (in[side].begin(), in[side].end(), work.begin());
        std::fill (work.begin() + (std::ptrdiff_t) (2 * size), work.end(), 0.0f);
        std::copy (in[side].begin() + (std::ptrdiff_t) size, in[side].end(), in[side].begin());
        fft.performRealOnlyForwardTransform (work.data(), true);
        auto* spectra = reinterpret_cast<float*> (heardSpectra[side].data());
        std::copy_n (work.begin(), 2 * bins, spectra + 2 * bins * newest);

        std::fill (work.begin(), work.end(), 0.0f);
        const auto* echoes = reinterpret_cast<const float*> (room->sides[side].data());
        for (size_t k = 0; k < filled; ++k)
        {
            const float* a = spectra + 2 * bins * ((newest + room->count - k) % room->count);
            const float* b = echoes + 2 * bins * k;
            float* sum = work.data();
            for (size_t i = 0; i < 2 * bins; i += 2)
            {
                sum[i] += a[i] * b[i] - a[i + 1] * b[i + 1];
                sum[i + 1] += a[i] * b[i + 1] + a[i + 1] * b[i];
            }
        }
        for (size_t i = 1; i < size; ++i) // the other half of the spectrum mirrors this one
        {
            work[2 * (2 * size - i)] = work[2 * i];
            work[2 * (2 * size - i) + 1] = -work[2 * i + 1];
        }
        fft.performRealOnlyInverseTransform (work.data());
        std::copy_n (work.begin() + (std::ptrdiff_t) size, size, out[side].begin());
    }

    const std::shared_ptr<const RoomSpectra> room;
    juce::dsp::FFT fft;
    const size_t size;
    std::array<std::vector<float>, 2> in, out; // in: the last block, and the one that's filling up
    std::array<std::vector<std::complex<float>>, 2> heardSpectra; // of the blocks so far, as long as the room lasts
    std::vector<float> work;
    size_t position = 0, newest = 0, filled = 0;
};

// ---- Echo --------------------------------------------------------------------------

// One echo after another, each duller and quieter, as from a tape machine. In stereo the right side's are further apart.
class Echo final : public ReverbTank
{
public:
    Echo (const ReverbModel& m, double sampleRate)
    {
        std::vector<Biquad> tape;
        append (tape, designCut (BandType::lowCut, m.bassHz, 12, 1.0, sampleRate));
        append (tape, designCut (BandType::highCut, m.topHz, 12, 1.0, sampleRate));
        for (size_t side = 0; side < 2; ++side)
        {
            const double ms = m.startMs * (side == 0 ? 1.0 : 1.31);
            lines[side].assign ((size_t) juce::roundToInt (0.001 * ms * sampleRate), 0.0);
            left[side] = leftAfter (ms, m.seconds);
            scale[side] = 1.28 * std::sqrt (1.0 - left[side] * left[side]); // about as loud as what goes in, though it loses the top and bottom
            tone[side].setSections (tape, 1.0);
        }
        clear();
    }

    void clear() noexcept override
    {
        for (size_t side = 0; side < 2; ++side)
        {
            std::fill (lines[side].begin(), lines[side].end(), 0.0);
            tone[side].reset();
            position[side] = 0;
        }
    }

    void process (const std::array<double, 2>& sent, std::array<double, 2>& heard, bool stereo) noexcept override
    {
        for (size_t side = 0; side < (stereo ? 2u : 1u); ++side)
        {
            auto& now = lines[side][position[side]];
            const double late = now;
            now = tone[side].processSample (sent[side] + left[side] * late);
            heard[side] = scale[side] * late;
            if (++position[side] == lines[side].size())
                position[side] = 0;
        }
    }

private:
    std::array<std::vector<double>, 2> lines;
    std::array<Cascade, 2> tone;
    std::array<double, 2> left {}, scale {};
    std::array<size_t, 2> position {};
};
} // namespace

// ---- ReverbStage -------------------------------------------------------------------

void ReverbStage::prepare (const ReverbModel& m, double fs, int numOutputs, const ReverbSettings& s)
{
    if (m.isSpring())
        tank = std::make_unique<Springs> (m, fs);
    else if (m.type == ReverbModel::Type::room)
        tank = std::make_unique<Room> (m, fs);
    else if (m.type == ReverbModel::Type::echo)
        tank = std::make_unique<Echo> (m, fs);
    else
        tank = std::make_unique<Hall> (m, fs);
    full = juce::Decibels::decibelsToGain (m.fullDb);
    outputCount = numOutputs;
    level.reset (fs, 0.05);
    fade.reset (fs, 0.03);
    feed.reset (fs, 0.03);
    jumpTo (s);
}

void ReverbStage::clear() noexcept
{
    tank->clear();
    feed.setCurrentAndTargetValue (0.0);
    feed.setTargetValue (1.0);
}

void ReverbStage::jumpTo (const ReverbSettings& s) noexcept
{
    clear();
    stereo = wanted = s.stereo && outputCount > 1;
    level.setCurrentAndTargetValue (s.level);
    fade.setCurrentAndTargetValue (1.0);
    idle = s.level <= 0.0;
}

void ReverbStage::setTarget (const ReverbSettings& s) noexcept
{
    if (idle)
    {
        if (s.level > 0.0)
        {
            jumpTo ({ 0.0, s.stereo });
            idle = false;
        }
        else
            return;
    }
    level.setTargetValue (s.level);
    wanted = s.stereo && outputCount > 1;
    if (wanted != stereo)
        fade.setTargetValue (0.0);
    else
        fade.setTargetValue (1.0);
}

void ReverbStage::process (float* const* outputs, int numOutputs, int numSamples) noexcept
{
    if (idle)
        return;
    const bool two = numOutputs > 1;
    for (int i = 0; i < numSamples; ++i)
    {
        const double left = outputs[0][i], right = two ? outputs[1][i] : left;
        const double in = softFade (feed.getNextValue());
        std::array<double, 2> heard {};
        tank->process (stereo ? std::array<double, 2> { in * left, in * right } : std::array<double, 2> { 0.5 * in * (left + right), 0.0 }, heard, stereo);

        const double gain = full * level.getNextValue() * fade.getNextValue();
        outputs[0][i] = (float) (left + gain * heard[0]);
        if (two)
            outputs[1][i] = (float) (right + gain * heard[stereo ? 1 : 0]);

        if (wanted != stereo && ! fade.isSmoothing())
        {
            stereo = wanted;
            clear();
            fade.setTargetValue (1.0);
        }
    }
    idle = ! level.isSmoothing() && level.getTargetValue() <= 0.0;
}
} // namespace lvas
