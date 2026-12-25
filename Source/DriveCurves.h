#pragma once

#include <juce_core/juce_core.h>
#include <array>
#include <vector>

// How each kind of circuit stage bends a signal, worked out from its parts: the tube's published
// curves with its load line and bias, clipping diodes, starved transistors, and whole power amps
// with their feedback. Every stage becomes a lookup curve, so running it costs the same whatever it is.
//
// Units: volts, amps and ohms.
namespace lvas
{
// A smooth function on an even grid, with straight lines beyond its ends.
class Curve
{
public:
    // Points in any order. 0 lands exactly on the grid.
    static Curve through (std::vector<std::pair<double, double>> points, double low, double high, int numCells = 1024);

    double operator() (double x) const noexcept
    {
        const double p = (x - low) * perUnit;
        if (! (p > 0.0))
            return firstValue + (x - low) * firstSlope;
        if (p >= (double) cells.size())
            return lastValue + (x - high) * lastSlope;
        const auto i = (size_t) p;
        const double t = p - (double) i;
        const auto& c = cells[i];
        return c[0] + t * (c[1] + t * (c[2] + t * c[3]));
    }

    // The area under it from 0 to x. The average of the curve between two samples, from the difference of two of these,
    // is what keeps hard clipping from aliasing: it leaves out most of what a sampled corner would fold back down.
    double area (double x) const noexcept
    {
        const double p = (x - low) * perUnit;
        if (! (p > 0.0))
            return firstArea + (x - low) * (firstValue + 0.5 * (x - low) * firstSlope);
        if (p >= (double) cells.size())
            return lastArea + (x - high) * (lastValue + 0.5 * (x - high) * lastSlope);
        const auto i = (size_t) p;
        const double t = p - (double) i;
        const auto& c = cells[i];
        return areas[i] + width * t * (c[0] + t * (c[1] / 2.0 + t * (c[2] / 3.0 + t * c[3] / 4.0)));
    }

    double slopeAt (double x) const noexcept;
    void scale (double by) noexcept;
    bool isEmpty() const noexcept { return cells.empty(); }
    double getLow() const noexcept { return low; }
    double getHigh() const noexcept { return high; }

private:
    void findAreas();

    double low = 0, high = 0, perUnit = 0, width = 0;
    double firstValue = 0, firstSlope = 0, lastValue = 0, lastSlope = 0, firstArea = 0, lastArea = 0;
    std::vector<std::array<double, 4>> cells;
    std::vector<double> areas; // up to the start of each cell
};

// One stage that distorts. Its output is gain x shape (input): shape has a slope of 1 at rest, so a
// quiet signal only sees the gain.
struct StageCurves
{
    double gain = 1.0;
    Curve shape;
    Curve loaded;                  // the shape with the power supply pulled down, for power amps. Empty if it doesn't move.
    double fullOutput = 1.0;       // the shape's largest output, for judging how hard the supply is working
    double attackMs = 30.0, releaseMs = 120.0; // how quickly it's pulled down, and recovers
    Curve gridCurrent;             // amps that the signal loses into the grid. Empty if there's nothing to charge.
    double couplingFarads = 0.0, leakOhms = 0.0; // what that current charges, and how it drains away
};

// Reads one stage or power amp from an amp's JSON file. See Tools/derive_drive.py for what each field is.
juce::Result solveStage (const juce::var& json, StageCurves& out);

// For the checks in AmpTool: what the last solve found, as "name value" pairs worth comparing with the drawing.
juce::String describeStage (const juce::var& json);
} // namespace lvas
