#include "VoiceCurve.h"

namespace lvas
{
namespace
{
constexpr double pi = juce::MathConstants<double>::pi;

juce::String typeName (BandType t)
{
    switch (t)
    {
        case BandType::bell:    return "bell";
        case BandType::lowCut:  return "lowCut";
        case BandType::highCut: return "highCut";
    }
    return {};
}

// Butterworth sections of order n with cutoff w0 (rad/s). The resonance of a
// Pro-Q cut is applied to the highest-Q section (Pro-Q's Q 1 = no resonance).
std::vector<AnalogSection> butterworth (int order, double w0, double hz, double proQ, bool highPass)
{
    std::vector<AnalogSection> out;
    std::vector<double> qs;
    for (int k = 0; k < order / 2; ++k)
        qs.push_back (1.0 / (2.0 * std::sin ((2 * k + 1) * pi / (2.0 * order))));

    if (! qs.empty())
        *std::max_element (qs.begin(), qs.end()) *= proQ;

    for (auto q : qs)
    {
        if (highPass) out.push_back ({ 1, 0, 0, 1, w0 / q, w0 * w0, hz });
        else          out.push_back ({ 0, 0, w0 * w0, 1, w0 / q, w0 * w0, hz });
    }

    if (order % 2 == 1)
    {
        if (highPass) out.push_back ({ 0, 1, 0, 0, 1, w0, hz });
        else          out.push_back ({ 0, 0, w0, 0, 1, w0, hz });
    }
    return out;
}

// A Pro-Q 4 bell. With x = (Q / sqrt 2) (f/f0 - f0/f), N = slope / 12 and
// A = 10^(gain/40), its response is |H|^2 = (x^2N + A^2) / (x^2N + A^-2).
// Worked out from impulse bounces: it predicts them to within 0.1 dB rms, with
// nothing fitted, including a 20-bell preset that wasn't used to find it.
std::vector<AnalogSection> proQBell (const Band& b)
{
    const int order = b.slopeDbPerOct / 12;
    const double w0 = 2.0 * pi * b.freqHz;
    const double q = b.q / std::sqrt (2.0);
    const double A = std::pow (10.0, b.gainDb / 40.0);
    const double zeroRadius = std::pow (A, 1.0 / order), poleRadius = 1.0 / zeroRadius;

    std::vector<AnalogSection> out;
    if (order % 2 == 1)
        out.push_back ({ 1, w0 * zeroRadius / q, w0 * w0, 1, w0 * poleRadius / q, w0 * w0, b.freqHz });

    // Each conjugate pair of the lowpass prototype becomes two sections, one on
    // either side of the centre: the roots of s^2 - (p / q) s + 1.
    for (int k = 0; k < order / 2; ++k)
    {
        const auto direction = std::polar (1.0, pi * (0.5 + (2 * k + 1) / (2.0 * order)));
        auto split = [&] (double radius)
        {
            const auto half = direction * radius / (2.0 * q);
            const auto root = std::sqrt (half * half - 1.0);
            auto a = half + root, c = half - root;
            return std::abs (a) < std::abs (c) ? std::array { a, c } : std::array { c, a };
        };
        const auto zeros = split (zeroRadius), poles = split (poleRadius);
        for (size_t i = 0; i < 2; ++i)
            out.push_back ({ 1, -2.0 * zeros[i].real() * w0, std::norm (zeros[i]) * w0 * w0,
                             1, -2.0 * poles[i].real() * w0, std::norm (poles[i]) * w0 * w0,
                             b.freqHz * std::abs (poles[i]) });
    }
    return out;
}

double mag2 (const AnalogSection& s, double hz)
{
    return std::norm (analogResponse (s, hz));
}
} // namespace

// ---- JSON -------------------------------------------------------------------

juce::Result parseVoice (const juce::var& json, Voice& out)
{
    out = {};
    out.source = json["source"].toString();
    out.outputGainDb = static_cast<double> (json.getProperty ("outputGainDb", 0.0));

    auto* bands = json["bands"].getArray();
    if (bands == nullptr)
        return juce::Result::fail ("voice has no 'bands' array");

    for (const auto& b : *bands)
    {
        Band band;
        const auto type = b["type"].toString();
        if (type == "bell")         band.type = BandType::bell;
        else if (type == "lowCut")  band.type = BandType::lowCut;
        else if (type == "highCut") band.type = BandType::highCut;
        else return juce::Result::fail ("unsupported band type: " + type);

        band.freqHz = b["freq"];
        band.q = b.getProperty ("q", 1.0);
        band.gainDb = b.getProperty ("gain", 0.0);
        band.slopeDbPerOct = b.getProperty ("slope", band.type == BandType::bell ? 0 : 12);

        band.rollOff = b.getProperty ("rollOff", false);
        if (band.rollOff && band.type != BandType::bell)
            return juce::Result::fail ("only a bell can be marked rollOff");

        if (band.freqHz <= 0 || band.q <= 0)
            return juce::Result::fail ("band with invalid frequency or Q");
        if (band.type != BandType::bell && (band.slopeDbPerOct % 6 != 0 || band.slopeDbPerOct < 6 || band.slopeDbPerOct > 96))
            return juce::Result::fail ("cut slope must be a multiple of 6 dB/oct up to 96");

        if (band.type == BandType::bell && (band.slopeDbPerOct % 12 != 0 || band.slopeDbPerOct < 0 || band.slopeDbPerOct > 96))
            return juce::Result::fail ("bell slope must be a multiple of 12 dB/oct up to 96");

        out.bands.push_back (band);
    }
    return juce::Result::ok();
}

Voice withoutCuts (const Voice& v)
{
    Voice out = v;
    out.bands.clear();
    for (const auto& b : v.bands)
        if (b.type == BandType::bell)
            out.bands.push_back (b);
    return out;
}

Voice rollOffOf (const Voice& v, double amount)
{
    Voice out;
    for (auto b : v.bands)
        if (b.rollOff)
        {
            b.gainDb *= amount;
            out.bands.push_back (b);
        }
    return out;
}

Voice withoutRollOff (const Voice& v)
{
    Voice out = v;
    out.bands.clear();
    for (const auto& b : v.bands)
        if (! b.rollOff)
            out.bands.push_back (b);
    return out;
}

const Band* findCut (const Voice& v, BandType type)
{
    for (const auto& b : v.bands)
        if (b.type == type)
            return &b;
    return nullptr;
}

juce::var bandsToVar (const std::vector<Band>& bands)
{
    juce::Array<juce::var> arr;
    for (const auto& b : bands)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("type", typeName (b.type));
        o->setProperty ("freq", juce::roundToInt (b.freqHz * 1.0e4) / 1.0e4);
        o->setProperty ("q", juce::roundToInt (b.q * 1.0e5) / 1.0e5);
        if (b.type == BandType::bell)
            o->setProperty ("gain", juce::roundToInt (b.gainDb * 1.0e5) / 1.0e5);
        if (b.type != BandType::bell || b.slopeDbPerOct > 0)
            o->setProperty ("slope", b.slopeDbPerOct);
        if (b.rollOff)
            o->setProperty ("rollOff", true);
        arr.add (juce::var (o));
    }
    return arr;
}

// ---- Analog prototype -------------------------------------------------------

std::vector<AnalogSection> analogSections (const Band& b)
{
    const double w0 = 2.0 * pi * b.freqHz;

    switch (b.type)
    {
        case BandType::bell:
        {
            if (b.slopeDbPerOct > 0)
                return proQBell (b);

            // RBJ-style peaking: H(s) = (s^2 + s w0 A/Q + w0^2) / (s^2 + s w0/(A Q) + w0^2)
            const double A = std::pow (10.0, b.gainDb / 40.0);
            return { { 1, w0 * A / b.q, w0 * w0, 1, w0 / (A * b.q), w0 * w0, b.freqHz } };
        }
        case BandType::lowCut:
            return butterworth (b.slopeDbPerOct / 6, w0, b.freqHz, b.q, true);
        case BandType::highCut:
            return butterworth (b.slopeDbPerOct / 6, w0, b.freqHz, b.q, false);
    }
    return {};
}

std::vector<AnalogSection> analogSections (const Voice& v)
{
    std::vector<AnalogSection> out;
    for (const auto& b : v.bands)
        for (const auto& s : analogSections (b))
            out.push_back (s);
    return out;
}

std::complex<double> analogResponse (const AnalogSection& s, double hz)
{
    const std::complex<double> jw (0.0, 2.0 * pi * hz);
    return (s.b0 * jw * jw + s.b1 * jw + s.b2) / (s.a0 * jw * jw + s.a1 * jw + s.a2);
}

double analogMagnitudeDb (const std::vector<AnalogSection>& sections, double outputGainDb, double hz)
{
    double db = outputGainDb;
    for (const auto& s : sections)
        db += 10.0 * std::log10 (std::max (mag2 (s, hz), 1.0e-30));
    return db;
}

double analogMagnitudeDb (const Voice& v, double hz)
{
    return analogMagnitudeDb (analogSections (v), v.outputGainDb, hz);
}

// ---- Matched digital design --------------------------------------------------

namespace
{
// |H(w)|^2 of a digital section written as  B0 phi0 + B1 phi1 + B2 phi2  over the
// same expression for the denominator, with phi1 = sin^2(w/2), phi0 = 1 - phi1,
// phi2 = 4 phi0 phi1 (Vicanek, "Matched Second Order Digital Filters").
struct Phis { double p0, p1, p2; };

Phis phisAt (double hz, double fs)
{
    const double p1 = juce::square (std::sin (pi * hz / fs));
    return { 1.0 - p1, p1, 4.0 * (1.0 - p1) * p1 };
}

// Solve a small dense system in place (Gaussian elimination, partial pivoting).
template <size_t N>
bool solve (std::array<std::array<double, N>, N> M, std::array<double, N> r, std::array<double, N>& x)
{
    for (size_t c = 0; c < N; ++c)
    {
        size_t piv = c;
        for (size_t k = c + 1; k < N; ++k)
            if (std::abs (M[k][c]) > std::abs (M[piv][c])) piv = k;
        if (M[piv][c] == 0.0) return false;
        std::swap (M[c], M[piv]);
        std::swap (r[c], r[piv]);
        for (size_t k = c + 1; k < N; ++k)
        {
            const double f = M[k][c] / M[c][c];
            for (size_t j = c; j < N; ++j) M[k][j] -= f * M[c][j];
            r[k] -= f * r[c];
        }
    }
    for (size_t c = N; c-- > 0;)
    {
        double v = r[c];
        for (size_t j = c + 1; j < N; ++j) v -= M[c][j] * x[j];
        x[c] = v / M[c][c];
    }
    return std::isfinite (x[0]);
}

// |H|^2 at w^2, without complex arithmetic.
double mag2AtW2 (const AnalogSection& s, double w2) noexcept
{
    const double nr = s.b2 - s.b0 * w2, dr = s.a2 - s.a0 * w2;
    return (nr * nr + s.b1 * s.b1 * w2) / (dr * dr + s.a1 * s.a1 * w2);
}
} // namespace

void SectionMatcher::prepare (double sampleRate, int numPoints)
{
    fs = sampleRate;
    const double top = std::min (20000.0, 0.49 * fs);
    points.resize ((size_t) numPoints);
    for (int i = 0; i < numPoints; ++i)
    {
        const double hz = 20.0 * std::pow (top / 20.0, i / double (numPoints - 1));
        const auto ph = phisAt (hz, fs);
        points[(size_t) i] = { juce::square (2.0 * pi * hz), { ph.p0, ph.p1, ph.p2 } };
    }
}

// Least-squares fit of the numerator's B coefficients so that the digital
// magnitude follows the analog one (relative error) from 20 Hz to 20 kHz or
// just below Nyquist. Points where the section is more than 60 dB down are
// ignored. 'basis' holds which B terms are free (B0 is fixed at 0 for a zero
// at DC); A is the denominator in the same form. Returns false if the system is
// singular.
template <size_t N>
bool SectionMatcher::fitNumerator (const AnalogSection& s, const std::array<int, N>& basis,
                                   const std::array<double, 3>& A, std::array<double, 3>& B) const noexcept
{
    double peak2 = 0.0;
    for (const auto& pt : points)
        peak2 = std::max (peak2, mag2AtW2 (s, pt.w2));

    std::array<std::array<double, N>, N> M {};
    std::array<double, N> r {}, x {};
    for (const auto& pt : points)
    {
        const double target = mag2AtW2 (s, pt.w2);
        if (target < 1.0e-6 * peak2)
            continue;
        const double w = 1.0 / (target * (A[0] * pt.phi[0] + A[1] * pt.phi[1] + A[2] * pt.phi[2])); // relative error
        for (size_t a = 0; a < N; ++a)
        {
            const double wa = w * pt.phi[basis[a]];
            r[a] += wa;
            for (size_t b = 0; b < N; ++b)
                M[a][b] += wa * w * pt.phi[basis[b]];
        }
    }
    if (! solve (M, r, x))
        return false;
    B = { 0.0, 0.0, 0.0 };
    for (size_t a = 0; a < N; ++a)
        B[size_t (basis[a])] = x[a];
    return true;
}

Biquad matchSection (const AnalogSection& s, double fs)
{
    SectionMatcher m;
    m.prepare (fs);
    return m.match (s);
}

Biquad SectionMatcher::match (const AnalogSection& s) const noexcept
{
    const double T = 1.0 / fs;
    const double nyquist = 0.5 * fs;
    const bool zeroAtDc = s.b2 == 0.0;
    Biquad d;

    if (s.a0 == 0.0)
    {
        // First order: pole by impulse invariance. |B(w)|^2 = C0 phi0 + C1 phi1
        // with C0 = (b0 + b1)^2 and C1 = (b0 - b1)^2.
        const double wc = s.a2 / s.a1;
        const double p = std::exp (-wc * T);
        d.a1 = -p;
        const std::array<double, 3> A { juce::square (1.0 - p), juce::square (1.0 + p), 0.0 };

        std::array<double, 3> B {};
        bool ok = zeroAtDc ? fitNumerator<1> (s, { 1 }, A, B)
                           : fitNumerator<2> (s, { 0, 1 }, A, B);
        if (! ok || B[0] < 0.0 || B[1] < 0.0)
            B = { mag2 (s, 0.0) * juce::square (1.0 - p), mag2 (s, nyquist) * juce::square (1.0 + p), 0.0 };

        const double sum = std::sqrt (B[0]), diff = std::sqrt (B[1]);
        d.b0 = 0.5 * (sum + diff);
        d.b1 = 0.5 * (sum - diff);
        return d;
    }

    // Second order poles by impulse invariance.
    const double w0 = std::sqrt (s.a2 / s.a0);
    const double zeta = (s.a1 / s.a0) / (2.0 * w0);
    if (zeta < 1.0)
    {
        const double r = std::exp (-zeta * w0 * T);
        d.a1 = -2.0 * r * std::cos (w0 * T * std::sqrt (1.0 - zeta * zeta));
        d.a2 = r * r;
    }
    else
    {
        const double root = w0 * std::sqrt (zeta * zeta - 1.0);
        const double z1 = std::exp ((-zeta * w0 + root) * T);
        const double z2 = std::exp ((-zeta * w0 - root) * T);
        d.a1 = -(z1 + z2);
        d.a2 = z1 * z2;
    }

    const double A0 = juce::square (1.0 + d.a1 + d.a2);
    const double A1 = juce::square (1.0 - d.a1 + d.a2);
    const double A2 = -4.0 * d.a2;
    auto denom2 = [=] (const Phis& ph) { return A0 * ph.p0 + A1 * ph.p1 + A2 * ph.p2; };

    auto realizable = [] (const std::array<double, 3>& B)
    {
        const double W = 0.5 * (std::sqrt (B[0]) + std::sqrt (B[1]));
        return B[0] >= 0.0 && B[1] >= 0.0 && W * W + B[2] >= 0.0;
    };

    std::array<double, 3> B {};
    bool ok = zeroAtDc ? fitNumerator<2> (s, { 1, 2 }, { A0, A1, A2 }, B)
                       : fitNumerator<3> (s, { 0, 1, 2 }, { A0, A1, A2 }, B);

    if (! ok || ! realizable (B))
    {
        // Fallback: match exactly at DC, Nyquist and the centre frequency.
        const double fm = juce::jlimit (1.0, 0.45 * fs, s.centreHz);
        const auto ph = phisAt (fm, fs);
        B[0] = mag2 (s, 0.0) * A0;
        B[1] = mag2 (s, nyquist) * A1;
        B[2] = (mag2 (s, fm) * denom2 (ph) - B[0] * ph.p0 - B[1] * ph.p1) / ph.p2;
    }

    const double sqB0 = std::sqrt (std::max (B[0], 0.0));
    const double sqB1 = std::sqrt (std::max (B[1], 0.0));
    const double W = 0.5 * (sqB0 + sqB1);
    d.b0 = 0.5 * (W + std::sqrt (std::max (W * W + B[2], 0.0)));
    d.b1 = 0.5 * (sqB0 - sqB1);
    d.b2 = d.b0 != 0.0 ? -B[2] / (4.0 * d.b0) : 0.0;
    return d;
}

std::vector<Biquad> designVoice (const Voice& v, double fs)
{
    SectionMatcher matcher;
    matcher.prepare (fs);
    std::vector<Biquad> out;
    for (const auto& s : analogSections (v))
        out.push_back (matcher.match (s));
    return out;
}

double digitalMagnitudeDb (const std::vector<Biquad>& sections, double hz, double fs)
{
    const auto z1 = std::polar (1.0, -2.0 * pi * hz / fs);
    const auto z2 = z1 * z1;
    double db = 0.0;
    for (const auto& c : sections)
    {
        const auto h = (c.b0 + c.b1 * z1 + c.b2 * z2) / (1.0 + c.a1 * z1 + c.a2 * z2);
        db += 10.0 * std::log10 (std::max (std::norm (h), 1.0e-30));
    }
    return db;
}

// ---- Cascade -------------------------------------------------------------------

void Cascade::setSections (std::vector<Biquad> newSections, double linearGain)
{
    sections = std::move (newSections);
    state.assign (sections.size(), { 0.0, 0.0 });
    rampTarget = sections;
    rampStep.assign (sections.size(), {});
    rampRemaining = 0;
    gain = linearGain;
}

void Cascade::rampTo (const std::vector<Biquad>& newSections, int numSamples) noexcept
{
    jassert (newSections.size() == sections.size());
    if (newSections.size() != sections.size())
        return;

    std::copy (newSections.begin(), newSections.end(), rampTarget.begin());
    const double n = juce::jmax (1, numSamples);
    for (size_t i = 0; i < sections.size(); ++i)
    {
        const auto& a = sections[i];
        const auto& b = rampTarget[i];
        rampStep[i] = { (b.b0 - a.b0) / n, (b.b1 - a.b1) / n, (b.b2 - a.b2) / n, (b.a1 - a.a1) / n, (b.a2 - a.a2) / n };
    }
    rampRemaining = juce::jmax (1, numSamples);
}

void Cascade::stepRamp() noexcept
{
    if (--rampRemaining == 0)
    {
        std::copy (rampTarget.begin(), rampTarget.end(), sections.begin());
        return;
    }
    for (size_t i = 0; i < sections.size(); ++i)
    {
        auto& c = sections[i];
        const auto& d = rampStep[i];
        c.b0 += d.b0; c.b1 += d.b1; c.b2 += d.b2; c.a1 += d.a1; c.a2 += d.a2;
    }
}

void Cascade::reset() noexcept
{
    for (auto& s : state)
        s = { 0.0, 0.0 };
}
} // namespace lvas
