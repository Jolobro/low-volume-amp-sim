#pragma once

#include <juce_core/juce_core.h>
#include <complex>
#include <vector>

// Voice curves: an amp's speaker + mic + room voice, rebuilt from Pro-Q band
// values as a cascade of minimum-phase IIR sections.
//
// Each Pro-Q band is first written as an analog prototype (the "ideal" curve),
// then each 1st/2nd-order analog section is turned into a digital one with a
// magnitude-matched design (Vicanek-style): poles by impulse invariance, zeros
// chosen so the digital magnitude equals the analog one at DC, Nyquist and the
// section's centre frequency. Unlike a bilinear transform this does not
// "cramp" the response near Nyquist.
namespace lvas
{
enum class BandType { bell, lowCut, highCut };

struct Band
{
    BandType type = BandType::bell;
    double freqHz = 1000.0;
    double gainDb = 0.0;   // bells only
    double q = 1.0;        // Pro-Q's displayed Q
    // Cuts: 6, 12, 18 ... 96. Bells: 0 is a standard (RBJ) bell; 12, 24, 36 ...
    // is a Pro-Q 4 bell of that slope, flat-topped above 12.
    int slopeDbPerOct = 12;
    bool rollOff = false; // bells only: part of the treble roll-off, which High Cut opens
};

struct Voice
{
    juce::String source;
    double outputGainDb = 0.0;
    std::vector<Band> bands;
};

juce::Result parseVoice (const juce::var& json, Voice& out);

// The voice without its low and high cuts (those are the plugin's adjustable
// Low Cut / High Cut controls), and the voice's own cut of a given type.
Voice withoutCuts (const Voice&);
const Band* findCut (const Voice&, BandType type);

// A voice's bells marked as treble roll-off, with this much of their gain (0 to 1),
// and the voice without them.
Voice rollOffOf (const Voice&, double amount);
Voice withoutRollOff (const Voice&);
juce::var bandsToVar (const std::vector<Band>&);

// ---- Analog prototype -------------------------------------------------------

// H(s) = (b0 s^2 + b1 s + b2) / (a0 s^2 + a1 s + a2), s in rad/s.
// A first-order section has a0 == b0 == 0.
struct AnalogSection
{
    double b0, b1, b2, a0, a1, a2;
    double centreHz; // where the middle match point goes
};

std::vector<AnalogSection> analogSections (const Band&);
std::vector<AnalogSection> analogSections (const Voice&);
std::complex<double> analogResponse (const AnalogSection&, double hz);
double analogMagnitudeDb (const std::vector<AnalogSection>&, double outputGainDb, double hz);
double analogMagnitudeDb (const Voice&, double hz);

// ---- Digital ----------------------------------------------------------------

// y = b0 x + b1 x[-1] + b2 x[-2] - a1 y[-1] - a2 y[-2]
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
};

// Designs sections for one sample rate. The frequency grid is worked out once in
// prepare(), so match() is quick and allocation-free: fine on the audio thread.
class SectionMatcher
{
public:
    void prepare (double sampleRate, int numPoints = 256);
    Biquad match (const AnalogSection&) const noexcept;

private:
    struct Point { double w2, phi[3]; }; // (rad/s)^2 and the fit's basis values

    template <size_t N>
    bool fitNumerator (const AnalogSection&, const std::array<int, N>& basis,
                       const std::array<double, 3>& A, std::array<double, 3>& B) const noexcept;

    double fs = 48000.0;
    std::vector<Point> points;
};

Biquad matchSection (const AnalogSection&, double sampleRate);
std::vector<Biquad> designVoice (const Voice&, double sampleRate);
double digitalMagnitudeDb (const std::vector<Biquad>&, double hz, double sampleRate);

// A mono cascade of biquads (transposed direct form II, double precision).
class Cascade
{
public:
    void setSections (std::vector<Biquad> sections, double linearGain);

    // Glides the coefficients linearly to new values over the next
    // numSamples samples, keeping the filter state, for smooth sweeps.
    // The number of sections must not change.
    void rampTo (const std::vector<Biquad>& newSections, int numSamples) noexcept;
    size_t numSections() const noexcept { return sections.size(); }
    void reset() noexcept;

    double processSample (double x) noexcept
    {
        if (rampRemaining > 0)
            stepRamp();

        for (size_t i = 0; i < sections.size(); ++i)
        {
            const auto& c = sections[i];
            auto& s = state[i];
            const double y = c.b0 * x + s[0];
            s[0] = c.b1 * x - c.a1 * y + s[1];
            s[1] = c.b2 * x - c.a2 * y;
            x = y;
        }
        return x * gain;
    }

private:
    void stepRamp() noexcept;

    std::vector<Biquad> sections, rampTarget, rampStep;
    int rampRemaining = 0;
    std::vector<std::array<double, 2>> state;
    double gain = 1.0;
};
} // namespace lvas
