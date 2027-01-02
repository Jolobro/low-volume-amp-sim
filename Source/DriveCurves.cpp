#include "DriveCurves.h"

namespace lvas
{
namespace
{
double softplus (double x) noexcept { return x > 30.0 ? x : std::log1p (std::exp (x)); }

// ---- Tubes -------------------------------------------------------------------------

// Norman Koren's model ("Improved vacuum tube models for SPICE simulations"). 12AX7, 12AT7, 12AU7, EL34 and
// 6L6GC are his own numbers. The EL84's and 6V6's are ones in wide use, checked against the datasheets' typical
// operating points: 48 mA at 250 V and -7.3 V, and 45 mA at 250 V and -12.5 V.
struct Tube
{
    const char* name;
    double mu, ex, kg1, kp, kvb;
    bool pentode;

    // vk: voltages from the cathode. For a pentode, 'screen' does most of what the plate does in a triode.
    double current (double grid, double plate, double screen = 0.0) const noexcept
    {
        if (plate <= 0.0)
            return 0.0;
        const double drive = pentode ? screen / kp * softplus (kp * (1.0 / mu + grid / screen))
                                     : plate / kp * softplus (kp * (1.0 / mu + grid / std::sqrt (kvb + plate * plate)));
        const double amps = 2.0 * std::pow (drive, ex) / kg1;
        return pentode ? amps * std::atan (plate / kvb) : amps;
    }

    // Triodes only: the grid voltage that gives this current.
    double gridFor (double amps, double plate) const noexcept
    {
        const double z = std::pow (amps * kg1 * 0.5, 1.0 / ex) * kp / plate;
        const double y = z > 30.0 ? z : std::log (std::expm1 (z));
        return (y / kp - 1.0 / mu) * std::sqrt (kvb + plate * plate);
    }

    // The current into the grid itself, which starts just below 0 V and then behaves like a resistor.
    double gridCurrent (double grid) const noexcept
    {
        const double knee = pentode ? 0.25 : 0.12, start = pentode ? 0.3 : 0.1, ohms = pentode ? 1000.0 : 2000.0;
        return knee * softplus ((grid - start) / knee) / ohms;
    }
};

constexpr std::array<Tube, 8> tubes { {
    { "12AX7", 100.0, 1.4, 1060.0, 600.0, 300.0, false },
    { "12AT7", 60.0, 1.35, 460.0, 300.0, 300.0, false },
    { "12AU7", 21.5, 1.3, 1180.0, 84.0, 300.0, false },
    { "EL34", 11.0, 1.35, 650.0, 60.0, 24.0, true },
    { "6L6GC", 8.7, 1.35, 1460.0, 48.0, 12.0, true },
    { "5881", 8.7, 1.35, 1460.0, 48.0, 12.0, true },
    { "EL84", 21.29, 1.24, 401.7, 111.04, 17.9, true },
    { "6V6", 10.7, 1.31, 1672.0, 41.16, 12.7, true },
} };

const Tube* findTube (const juce::String& name)
{
    for (const auto& t : tubes)
        if (name == t.name)
            return &t;
    return nullptr;
}

// ---- Solving -----------------------------------------------------------------------

// Where an increasing function crosses 0, between low and high: false position, with the Illinois trick
// that keeps it from getting stuck at one end.
template <typename Function>
double findZero (Function f, double low, double high) noexcept
{
    double atLow = f (low), atHigh = f (high);
    if (atLow >= 0.0) return low;
    if (atHigh <= 0.0) return high;
    int stuck = 0;
    for (int i = 0; i < 80 && high - low > 1.0e-10 * (1.0 + std::abs (low)); ++i)
    {
        const double x = i % 8 == 7 ? 0.5 * (low + high) : low - atLow * (high - low) / (atHigh - atLow), y = f (x);
        if (std::abs (y) < 1.0e-13)
            return x;
        if (y < 0.0)
        {
            low = x; atLow = y;
            if (stuck < 0) atHigh *= 0.5;
            stuck = -1;
        }
        else
        {
            high = x; atHigh = y;
            if (stuck > 0) atLow *= 0.5;
            stuck = 1;
        }
    }
    return 0.5 * (low + high);
}

using Points = std::vector<std::pair<double, double>>;

// The grid's voltage when it's fed 'volts' through 'source' ohms.
double gridBehind (const Tube& tube, double volts, double source) noexcept
{
    if (source <= 0.0 || tube.gridCurrent (volts) * source < 1.0e-9)
        return volts;
    return findZero ([&] (double g) { return g + source * tube.gridCurrent (g) - volts; }, std::min (volts, -2.0), volts);
}

// A preamp triode, and the cathode follower wired straight to its plate if there is one.
struct Triode
{
    const Tube* tube = nullptr;
    double supply = 0, plate = 0, cathode = 0, load = 0, source = 0, follower = 0, bias = 0;
    bool bypassed = true;

    double idleAmps = 0, idlePlate = 0, idleCathode = 0; // found by solve()

    // Output swing against input swing: falling, since the stage inverts.
    Points solve()
    {
        // At rest. 'bias' stands in for a cathode resistor on a stage that's biased at its grid.
        idleAmps = findZero ([this] (double i) { return i - tube->current (-bias - i * cathode, supply - i * (plate + cathode)); }, 0.0, supply / (plate + cathode));
        idlePlate = supply - idleAmps * plate;
        idleCathode = idleAmps * cathode;

        const double swing = load > 0.0 ? plate * load / (plate + load) : plate;
        const double behind = plate * 62000.0 / (plate + 62000.0); // what a follower's grid is fed through
        const double followerRest = follower > 0.0 ? follow (idlePlate, behind) : 0.0;

        Points points;
        constexpr int count = 700;
        const double most = idleAmps + idlePlate / swing;
        for (int n = 1; n < count; ++n)
        {
            const double amps = most * std::pow (n / (double) count, 3.0);
            const double plateNow = idlePlate - (amps - idleAmps) * swing;
            const double cathodeNow = bypassed ? idleCathode : idleCathode + (amps - idleAmps) * cathode;
            if (plateNow - cathodeNow < 3.0)
                break;
            const double grid = tube->gridFor (amps, plateNow - cathodeNow); // from the cathode
            if (grid > 8.0)
                break;
            const double in = grid + bias + cathodeNow + source * tube->gridCurrent (grid);
            points.push_back ({ in, follower > 0.0 ? follow (plateNow, behind) - followerRest : plateNow - idlePlate });
        }
        // Cut off, more signal changes nothing.
        const auto off = points.front();
        points.push_back ({ off.first - 5.0, off.second });
        return points;
    }

    // The follower's output for the voltage that the plate before it would have on its own. Its grid conducts on
    // loud peaks, or even at rest, and squashes them.
    double follow (double volts, double behind) const noexcept
    {
        auto gridAt = [&] (double out) { return gridBehind (*tube, volts - out, behind); };
        return findZero ([&] (double out)
                         {
                             const double g = gridAt (out);
                             return out / follower - tube->current (g, supply - out) - tube->gridCurrent (g);
                         }, 0.0, supply - 0.01);
    }
};

StageCurves finish (Points points, double low, double high)
{
    StageCurves out;
    out.shape = Curve::through (std::move (points), low, high);
    out.gain = out.shape.slopeAt (0.0);
    out.shape.scale (1.0 / out.gain);
    return out;
}

// Clipping that's hard but not perfectly so. 'sharpness' is how square the corner is.
double limit (double x, double top, double sharpness) noexcept
{
    return x / std::pow (1.0 + std::pow (std::abs (x) / top, sharpness), 1.0 / sharpness);
}

double number (const juce::var& json, const char* key, double fallback = 0.0) { return json.getProperty (key, fallback); }

bool readTriode (const juce::var& json, Triode& t)
{
    t.tube = findTube (json["tube"].toString());
    t.supply = number (json, "supply");
    t.plate = 1000.0 * number (json, "plate");
    t.cathode = 1000.0 * number (json, "cathode");
    t.load = 1000.0 * number (json, "load");
    t.source = 1000.0 * number (json, "source");
    t.follower = 1000.0 * number (json, "follower");
    t.bias = number (json, "bias");
    t.bypassed = json.getProperty ("bypassed", true);
    return t.tube != nullptr && ! t.tube->pentode && t.supply > 0.0 && t.plate > 0.0 && (t.cathode > 0.0 || t.bias > 0.0);
}

StageCurves solveTriode (const juce::var& json, Triode& t)
{
    const auto points = t.solve();
    const double off = points.back().first + 5.0; // where it cuts off
    auto out = finish (points, std::max (1.6 * off, -40.0), std::clamp (points[points.size() - 2].first, 2.0, 24.0));

    if (const double farads = 1.0e-9 * number (json, "couplingNf"); farads > 0.0)
    {
        // The grid current against the signal, so that it can charge the capacitor that feeds the grid.
        Points current;
        for (double v = -4.0; v <= 60.0; v += 0.05)
        {
            const double cathodeRest = t.idleCathode + t.bias; // where it is on average
            current.push_back ({ v, t.tube->gridCurrent (gridBehind (*t.tube, v - cathodeRest, t.source)) });
        }
        out.gridCurrent = Curve::through (std::move (current), -4.0, 60.0);
        out.couplingFarads = farads;
        out.leakOhms = 1000.0 * number (json, "leak", 1000.0);
    }
    return out;
}

// ---- Power amps --------------------------------------------------------------------

// The stage that splits the signal in two, one half for each side of the output stage. Gives the difference
// between the two outputs for an input.
struct Inverter
{
    enum { longTail, paraphase, cathodyne } type = longTail;
    Triode triode;
    double current = 0, idle = 0, top = 0;

    bool read (const juce::var& json)
    {
        const auto kind = json["type"].toString();
        type = kind == "paraphase" ? paraphase : kind == "cathodyne" ? cathodyne : longTail;
        if (type != longTail)
        {
            top = number (json, "top", 1000.0);
            return readTriode (json, triode);
        }
        triode.tube = findTube (json["tube"].toString());
        triode.plate = 1000.0 * number (json, "plate");
        triode.load = 1000.0 * number (json, "load");
        current = 0.001 * number (json, "milliamps");
        idle = number (json, "idle");
        return triode.tube != nullptr && triode.plate > 0.0 && triode.load > 0.0 && current > 0.0 && idle > 0.0;
    }

    // From fully one way to fully the other.
    Points solve()
    {
        Points points;
        if (type == longTail)
        {
            // Two triodes share one steady current, so what one gains the other loses.
            const double swing = triode.plate * triode.load / (triode.plate + triode.load);
            constexpr int count = 160;
            for (int n = -count; n <= count; ++n)
            {
                const double share = 0.5 + 0.5 * std::sin (0.5 * juce::MathConstants<double>::pi * n / (count + 0.5));
                const double one = current * share, other = current - one;
                // A plate can't fall below a few volts: from there on, its grid has to be driven very hard.
                const double plateOne = std::max (6.0, idle - (one - 0.5 * current) * swing), plateOther = std::max (6.0, idle - (other - 0.5 * current) * swing);
                points.push_back ({ triode.tube->gridFor (one, plateOne) - triode.tube->gridFor (other, plateOther), plateOther - plateOne });
            }
            return points;
        }
        const auto one = triode.solve();
        const double low = one.back().first;
        double high = low;
        for (const auto& p : one)
            high = std::max (high, p.first);
        const auto curve = Curve::through (one, low, high);
        const double reach = type == paraphase ? std::max (high, -low) : high;
        constexpr int count = 160;
        for (int n = -count; n <= count; ++n)
        {
            const double v = reach * std::copysign (std::pow (std::abs (n) / (double) count, 1.5), n);
            points.push_back ({ v, type == paraphase ? curve (-v) - curve (v) : -2.0 * limit (curve (std::max (v, low)), top, 6.0) });
        }
        return points;
    }
};

struct PushPull
{
    const Tube* tube = nullptr;
    double pairs = 1, supply = 0, screen = 0, bias = 0, load = 0, speaker = 0, source = 0;

    // Volts at the speaker for the difference between the two grids' signals.
    double solve (double difference) const noexcept
    {
        const double push = gridBehind (*tube, 0.5 * difference - bias, source), pull = gridBehind (*tube, -0.5 * difference - bias, source);
        const double half = findZero ([&] (double v)
                                      { return v - 0.25 * load * pairs * (tube->current (push, supply - v, screen) - tube->current (pull, supply + v, screen)); },
                                      -supply, supply);
        return 2.0 * half * std::sqrt (speaker / load);
    }
};

// One tube on its own, with its cathode resistor bare.
struct SingleEnded
{
    const Tube* tube = nullptr;
    double supply = 0, screen = 0, cathode = 0, load = 0, speaker = 0, source = 0;

    double amps (double signal, double idle) const noexcept
    {
        return findZero ([&] (double i)
                         {
                             const double up = i * cathode; // the cathode's own voltage
                             const double plate = idle > 0.0 ? supply - (i - idle) * load : supply; // the transformer holds the average up
                             return i - tube->current (gridBehind (*tube, signal - up, source), plate - up, screen - up);
                         }, 0.0, 0.6);
    }
    double idle() const noexcept { return amps (0.0, 0.0); }
    double solve (double signal, double rest) const noexcept { return (amps (signal, rest) - rest) * load * std::sqrt (speaker / load); }
};

struct Solved
{
    StageCurves curves;
    juce::String notes;
};

juce::Result solvePower (const juce::var& json, Solved& out)
{
    const auto type = json["type"].toString();
    const auto loadedJson = json["loaded"];
    std::array<Points, 2> points; // at rest, and with the supply pulled down
    double reach = 0.0, watts = 0.0, open = 0.0;
    const double speaker = number (json, "speaker", 8.0), feedback = number (json, "feedback");

    for (size_t pass = 0; pass < 2; ++pass)
    {
        auto either = [&] (const char* key) { return pass == 1 ? number (loadedJson, key, number (json, key)) : number (json, key); };
        if (type == "singleEnded")
        {
            SingleEnded s;
            s.tube = findTube (json["tube"].toString());
            s.supply = either ("supply");
            s.screen = either ("screen");
            s.cathode = 1000.0 * number (json, "cathode");
            s.load = 1000.0 * number (json, "load");
            s.source = 1000.0 * number (json, "source");
            s.speaker = speaker;
            if (s.tube == nullptr || ! s.tube->pentode || s.supply <= 0.0 || s.screen <= 0.0 || s.cathode <= 0.0 || s.load <= 0.0)
                return juce::Result::fail ("single-ended power amp is missing something");
            const double rest = s.idle();
            for (int n = -300; n <= 300; ++n)
            {
                const double v = 60.0 * std::copysign (std::pow (std::abs (n) / 300.0, 1.5), n);
                points[pass].push_back ({ v, s.solve (v, rest) });
            }
            reach = 60.0;
            if (pass == 0)
                out.notes << "idle " << juce::String (1000.0 * rest, 1) << " mA; ";
            continue;
        }

        Inverter inverter;
        PushPull p;
        p.tube = findTube (json["tube"].toString());
        p.pairs = number (json, "pairs", 1.0);
        p.supply = either ("supply");
        p.screen = either ("screen");
        p.bias = either ("bias");
        p.load = 1000.0 * number (json, "load");
        p.source = 1000.0 * number (json, "source");
        p.speaker = speaker;
        if (p.tube == nullptr || ! p.tube->pentode || p.supply <= 0.0 || p.screen <= 0.0 || p.bias <= 0.0 || p.load <= 0.0 || ! inverter.read (json["inverter"]))
            return juce::Result::fail ("power amp is missing something");
        for (const auto& [in, difference] : inverter.solve())
        {
            const double volts = p.solve (difference);
            points[pass].push_back ({ in + feedback * volts, volts }); // the input that beats the feedback and gives this
            reach = std::max (reach, std::abs (points[pass].back().first));
        }
        if (pass == 0)
            out.notes << "idle " << juce::String (1000.0 * p.tube->current (-p.bias, p.supply, p.screen), 1) << " mA a tube; ";
    }
    for (const auto& p : points[1])
        watts = std::max (watts, 0.5 * p.second * p.second / speaker);

    out.curves = finish (points[0], -reach, reach);
    out.curves.loaded = Curve::through (points[1], -reach, reach);
    out.curves.loaded.scale (1.0 / out.curves.gain);
    open = out.curves.gain / std::max (1.0e-9, 1.0 - feedback * out.curves.gain);
    out.curves.fullOutput = std::max (std::abs (out.curves.shape (reach)), std::abs (out.curves.shape (-reach)));
    out.curves.attackMs = number (json, "attackMs", 30.0);
    out.curves.releaseMs = number (json, "releaseMs", 120.0);
    out.notes << juce::roundToInt (watts) << " W at clipping; gain " << juce::String (open, 1) << " without feedback, " << juce::String (out.curves.gain, 1) << " with ("
              << juce::String (20.0 * std::log10 (open / out.curves.gain), 1) << " dB)";
    return juce::Result::ok();
}

// A transistor or op-amp stage that's straight until it runs out of supply.
Solved solveRails (double gain, double top, double sharpness)
{
    Solved out;
    const double reach = 3.0 * top / gain;
    Points points;
    for (int n = -400; n <= 400; ++n)
    {
        const double v = reach * n / 400.0;
        points.push_back ({ v, limit (gain * v, top, sharpness) });
    }
    out.curves = finish (std::move (points), -reach, reach);
    out.notes << "clips at " << juce::String (top, 1) << " V";
    return out;
}

juce::Result solve (const juce::var& json, Solved& out)
{
    const auto type = json["type"].toString();
    if (type == "triode")
    {
        Triode t;
        if (! readTriode (json, t))
            return juce::Result::fail ("triode stage is missing something");
        out.curves = solveTriode (json, t);
        out.notes << "plate " << juce::roundToInt (t.idlePlate) << " V, cathode " << juce::String (t.idleCathode, 2) << " V, " << juce::String (1000.0 * t.idleAmps, 2)
                  << " mA, gain " << juce::String (out.curves.gain, 1);
        return juce::Result::ok();
    }
    if (type == "pushPull" || type == "singleEnded")
        return solvePower (json, out);
    if (type == "rails")
    {
        const double gain = number (json, "gain"), top = number (json, "top");
        if (gain <= 0.0 || top <= 0.0)
            return juce::Result::fail ("rails stage needs a gain and a top");
        out = solveRails (gain, top, number (json, "sharpness", 12.0));
        return juce::Result::ok();
    }
    if (type == "tanh")
    {
        // The hyperbolic tangent itself, which flattens out at 1. How hard it's driven is up to the level going in. With a
        // bias it rests to one side, so one half of the wave clips before the other, as in a tube.
        const double bias = number (json, "bias", 0.0), rest = std::tanh (bias);
        constexpr double reach = 9.0;
        Points points;
        for (int n = -1800; n <= 1800; ++n)
        {
            const double v = reach * n / 1800.0;
            points.push_back ({ v, std::tanh (v + bias) - rest });
        }
        out.curves = finish (std::move (points), -reach, reach);
        out.notes << (juce::approximatelyEqual (bias, 0.0) ? juce::String ("clips at 1") : "clips at " + juce::String (1.0 - rest, 2) + " and -" + juce::String (1.0 + rest, 2));
        return juce::Result::ok();
    }
    if (type == "diodes")
    {
        // An inverting op-amp stage with diodes across its feedback resistor, both ways round.
        const double in = 1000.0 * number (json, "input"), across = 1000.0 * number (json, "feedback"), volts = number (json, "volts");
        const double slope = number (json, "slope", 0.052) * number (json, "series", 1.0), total = volts * number (json, "series", 1.0);
        if (in <= 0.0 || across <= 0.0 || volts <= 0.0)
            return juce::Result::fail ("diodes stage is missing something");
        const double leak = 0.005 / std::exp (total / slope); // 'volts' is each diode's at 5 mA
        Points points;
        const double most = total + slope * 1.5;
        for (int n = -600; n <= 600; ++n)
        {
            const double v = most * std::sin (0.5 * juce::MathConstants<double>::pi * n / 600.0);
            points.push_back ({ in * (v / across + 2.0 * leak * std::sinh (v / slope)), -v });
        }
        out.curves = finish (std::move (points), -30.0, 30.0);
        out.notes << "gain " << juce::String (out.curves.gain, 1) << ", clips near " << juce::String (total - 2.0 * slope, 2) << " V";
        return juce::Result::ok();
    }
    if (type == "jfet")
    {
        // Square law, until the drain has too little voltage left. The bias is set by where the drain sits at rest.
        const double supply = number (json, "supply"), drain = 1000.0 * number (json, "drain"), idle = number (json, "idle"), pinch = number (json, "pinch");
        const double most = 0.001 * number (json, "idss");
        if (supply <= idle || idle <= 0.0 || drain <= 0.0 || pinch <= 0.0 || most <= 0.0)
            return juce::Result::fail ("jfet stage is missing something");
        const double k = most / (pinch * pinch), above = std::sqrt ((supply - idle) / drain / k); // over pinch-off, at rest
        Points points;
        for (int n = -600; n <= 600; ++n)
        {
            const double v = 1.5 * std::copysign (std::pow (std::abs (n) / 600.0, 1.7), n);
            const double over = 0.004 * softplus ((above + v) / 0.004); // a rounded cut-off
            const double volts = findZero ([&] (double d)
                                           {
                                               const double amps = d >= over ? k * over * over : k * (2.0 * over - d) * d;
                                               return d - supply + amps * drain;
                                           }, 0.0, supply);
            points.push_back ({ v, volts - idle });
        }
        out.curves = finish (std::move (points), -1.5, 1.5);
        out.notes << "gain " << juce::String (out.curves.gain, 1);
        return juce::Result::ok();
    }
    return juce::Result::fail ("unknown drive stage '" + type + "'");
}
} // namespace

// ---- Curve -------------------------------------------------------------------------

Curve Curve::through (std::vector<std::pair<double, double>> points, double from, double to, int numCells)
{
    std::sort (points.begin(), points.end());
    points.erase (std::unique (points.begin(), points.end(), [] (auto a, auto b) { return b.first - a.first < 1.0e-9; }), points.end());
    const size_t n = points.size();
    jassert (n > 3 && from < 0.0 && to > 0.0);

    // Slopes that never overshoot (Fritsch and Carlson's).
    std::vector<double> slopes (n), steps (n - 1);
    for (size_t i = 0; i + 1 < n; ++i)
        steps[i] = (points[i + 1].second - points[i].second) / (points[i + 1].first - points[i].first);
    slopes.front() = steps.front();
    slopes.back() = steps.back();
    for (size_t i = 1; i + 1 < n; ++i)
    {
        const double before = points[i].first - points[i - 1].first, after = points[i + 1].first - points[i].first;
        const double a = 2.0 * after + before, b = after + 2.0 * before;
        slopes[i] = steps[i - 1] * steps[i] > 0.0 ? (a + b) / (a / steps[i - 1] + b / steps[i]) : 0.0;
    }

    size_t at = 0;
    auto evaluate = [&] (double x)
    {
        if (x <= points.front().first)
            return std::pair { points.front().second, 0.0 };
        if (x >= points.back().first)
            return std::pair { points.back().second + (x - points.back().first) * slopes.back(), slopes.back() };
        while (at + 2 < n && points[at + 1].first < x) ++at;
        while (at > 0 && points[at].first > x) --at;
        const double h = points[at + 1].first - points[at].first, t = (x - points[at].first) / h;
        const double y0 = points[at].second, y1 = points[at + 1].second, m0 = h * slopes[at], m1 = h * slopes[at + 1];
        const double c2 = 3.0 * (y1 - y0) - 2.0 * m0 - m1, c3 = 2.0 * (y0 - y1) + m0 + m1;
        return std::pair { y0 + t * (m0 + t * (c2 + t * c3)), (m0 + t * (2.0 * c2 + t * 3.0 * c3)) / h };
    };

    Curve out;
    const double cell = (to - from) / numCells;
    const int below = juce::jlimit (1, numCells - 1, juce::roundToInt (-from / cell)); // so that 0 is on the grid
    out.low = -below * cell;
    out.high = out.low + numCells * cell;
    out.perUnit = 1.0 / cell;
    const double rest = evaluate (0.0).first;
    out.cells.resize ((size_t) numCells);
    auto left = evaluate (out.low);
    out.firstValue = left.first - rest;
    out.firstSlope = left.second;
    for (int i = 0; i < numCells; ++i)
    {
        const auto right = evaluate (i + 1 == below ? 0.0 : out.low + (i + 1) * cell);
        const double y0 = left.first - rest, y1 = right.first - rest, m0 = left.second * cell, m1 = right.second * cell;
        out.cells[(size_t) i] = { y0, m0, 3.0 * (y1 - y0) - 2.0 * m0 - m1, 2.0 * (y0 - y1) + m0 + m1 };
        left = right;
    }
    out.lastValue = left.first - rest;
    out.lastSlope = left.second;
    out.width = cell;
    out.findAreas();
    return out;
}

void Curve::findAreas()
{
    areas.resize (cells.size());
    double sum = 0.0;
    for (size_t i = 0; i < cells.size(); ++i)
    {
        const auto& c = cells[i];
        areas[i] = sum;
        sum += width * (c[0] + c[1] / 2.0 + c[2] / 3.0 + c[3] / 4.0);
    }
    const double rest = areas[std::min ((size_t) juce::roundToInt (-low * perUnit), cells.size() - 1)];
    for (auto& a : areas)
        a -= rest;
    firstArea = areas.front();
    lastArea = sum - rest;
}

double Curve::slopeAt (double x) const noexcept
{
    if (cells.empty() || x <= low) return firstSlope;
    if (x >= high) return lastSlope;
    const double p = (x - low) * perUnit;
    const auto i = std::min ((size_t) (p + 1.0e-9), cells.size() - 1);
    const double t = p - (double) i;
    const auto& c = cells[i];
    return perUnit * (c[1] + t * (2.0 * c[2] + t * 3.0 * c[3]));
}

void Curve::scale (double by) noexcept
{
    for (auto* v : { &firstValue, &firstSlope, &lastValue, &lastSlope })
        *v *= by;
    for (auto& c : cells)
        for (auto& v : c)
            v *= by;
    findAreas();
}

// ---- Reading -----------------------------------------------------------------------

juce::Result solveStage (const juce::var& json, StageCurves& out)
{
    Solved solved;
    const auto r = solve (json, solved);
    if (r.wasOk())
        out = std::move (solved.curves);
    return r;
}

juce::String describeStage (const juce::var& json)
{
    Solved solved;
    const auto r = solve (json, solved);
    return r.wasOk() ? solved.notes : r.getErrorMessage();
}
} // namespace lvas
