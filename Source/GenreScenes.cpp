#include "Scenes.h"
#include "LookTools.h"

// The made-up amps for one kind of music: metal, funk and country.
namespace
{
using namespace lookTools;
constexpr float twoPi = juce::MathConstants<float>::twoPi;

// A spark from one place to another.
juce::Path spark (juce::Point<float> from, juce::Point<float> to, int corners, float wildness, juce::Random& rng)
{
    juce::Path p;
    p.startNewSubPath (from);
    const auto along = to - from;
    const juce::Point<float> across (-along.y, along.x);
    for (int i = 1; i < corners; ++i)
        p.lineTo (from + along * ((float) i / (float) corners) + across * (wildness * (rng.nextFloat() - 0.5f)));
    p.lineTo (to);
    return p;
}

// ---- Substation 8 --------------------------------------------------------------------

// A glazed insulator from above, with a spark across it for a pointer.
void insulatorKnob (juce::Graphics& g, float cx, float cy, float r, float a, KnobColour role)
{
    const Colour lit (role == KnobColour::drive ? 0xffff6038 : role == KnobColour::artifacts ? 0xff4f9dff : 0xffb7a2ff);
    const Colour glaze (role == KnobColour::drive ? 0xff8e2f1e : role == KnobColour::artifacts ? 0xff254f8e : 0xff5b3526);
    shadow (g, cx, cy + r * 0.1f, r * 1.14f, 0.75f);
    for (float size : { 0.98f, 0.79f, 0.6f }) // its skirts, one above another
    {
        const float s = r * size;
        g.setColour (Colours::black.withAlpha (0.45f));
        g.fillEllipse (disc (cx, cy + r * 0.05f, s));
        juce::ColourGradient shine (glaze.brighter (1.1f), cx - s * 0.45f, cy - s * 0.65f, glaze.darker (1.3f), cx + s * 0.6f, cy + s * 0.85f, true);
        shine.addColour (0.3, glaze.brighter (0.25f));
        g.setGradientFill (shine);
        g.fillEllipse (disc (cx, cy, s * 0.985f));
        g.setColour (Colours::white.withAlpha (0.28f));
        g.strokePath (arcOf (cx, cy, s * 0.9f, -1.3f, -0.2f), juce::PathStrokeType (r * 0.035f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    const auto cap = disc (cx, cy, r * 0.26f);
    g.setGradientFill (chrome (cap));
    g.fillEllipse (cap);
    juce::Random rng (4);
    glowingLine (g, spark (around (cx, cy, r * 0.14f, a), around (cx, cy, r * 0.96f, a), 5, 0.26f, rng), r * 0.085f, lit, Colours::white);
}

void hazardStripes (juce::Graphics& g, Rect bar)
{
    juce::Graphics::ScopedSaveState saved (g);
    juce::Path inside;
    inside.addRoundedRectangle (bar, 3.0f);
    g.reduceClipRegion (inside);
    g.setColour (Colour (0xffe9b41c));
    g.fillRect (bar);
    juce::Path stripes;
    const float h = bar.getHeight();
    for (float x = bar.getX() - h; x < bar.getRight() + h; x += 32.0f)
        stripes.addQuadrilateral (x, bar.getBottom(), x + 16.0f, bar.getBottom(), x + 16.0f + h, bar.getY(), x + h, bar.getY());
    g.setColour (Colour (0xff17181b));
    g.fillPath (stripes);
    juce::Random rng (8);
    for (int i = 0; i < 90; ++i) // worn
    {
        g.setColour (Colour (0xff6a7076).withAlpha (0.25f + 0.4f * rng.nextFloat()));
        g.fillEllipse (bar.getX() + bar.getWidth() * rng.nextFloat(), bar.getY() + h * rng.nextFloat(), 1.0f + 3.5f * rng.nextFloat(), 0.8f + 1.4f * rng.nextFloat());
    }
    const auto plate = bar.withSizeKeepingCentre (268.0f, h);
    g.setColour (Colour (0xff17181b));
    g.fillRect (plate);
    g.setColour (Colour (0xfff6c52e));
    g.setFont (sans (15.0f, "Condensed Bold").withExtraKerningFactor (0.14f));
    g.drawText ("DANGER  80 000 VOLTS", plate, juce::Justification::centred, false);
    g.setGradientFill (vertical (bar, Colours::white.withAlpha (0.16f), Colours::transparentBlack, Colours::black.withAlpha (0.35f)));
    g.fillRect (bar);
}

juce::Path pylon (float x, float foot, float height, juce::Array<juce::Point<float>>& ends)
{
    juce::Path p;
    auto half = [&] (float t) { return height * (t < 0.55f ? 0.145f - 0.19f * t : 0.0405f - 0.045f * (t - 0.55f)); }; // t: 0 at the foot, 1 at the top
    auto at = [&] (float t, float side) { return juce::Point<float> (x + side * half (t), foot - height * t); };
    for (float side : { -1.0f, 1.0f })
    {
        p.startNewSubPath (at (0.0f, side));
        p.lineTo (at (0.55f, side));
        p.lineTo (at (1.0f, side));
        float t = 0.0f;
        for (float next : { 0.2f, 0.36f, 0.47f, 0.55f, 0.64f, 0.73f, 0.82f, 0.91f }) // the lattice
        {
            p.startNewSubPath (at (t, side));
            p.lineTo (at (next, -side));
            t = next;
        }
    }
    for (auto [t, reach] : { std::pair { 0.66f, 0.2f }, std::pair { 0.8f, 0.25f }, std::pair { 0.94f, 0.17f } })
        for (float side : { -1.0f, 1.0f })
        {
            const juce::Point<float> end (x + side * height * reach, foot - height * t);
            p.startNewSubPath (at (t + 0.045f, side));
            p.lineTo (end);
            p.lineTo (at (t, side));
            p.startNewSubPath (end);
            p.lineTo (end.translated (0.0f, height * 0.05f));
            ends.add (end.translated (0.0f, height * 0.05f));
        }
    return p;
}

// A storm over a substation. The pilot light is what's jumping off the tallest insulator.
void substation (juce::Graphics& g, Rect area)
{
    juce::ColourGradient sky (Colour (0xff0a0d1c), 0.0f, area.getY(), Colour (0xff77719f), 0.0f, area.getBottom() - 16.0f, false);
    sky.addColour (0.45, Colour (0xff252a4c));
    g.setGradientFill (sky);
    g.fillRect (area);
    const float horizon = area.getBottom() - 24.0f;
    glow (g, 515.0f, 470.0f, 250.0f, Colour (0xffb9a8ff).withAlpha (0.5f));

    juce::Random rng (31);
    for (int i = 0; i < 70; ++i) // the cloud, lit from inside near the lightning
    {
        const float x = area.getX() + area.getWidth() * rng.nextFloat(), y = area.getY() + 58.0f * rng.nextFloat() * rng.nextFloat(), size = 34.0f + 52.0f * rng.nextFloat();
        const float near = juce::jmax (0.0f, 1.0f - std::abs (x - 515.0f) / 220.0f);
        glow (g, x, y, size, Colour (0xff0d1022).interpolatedWith (Colour (0xff8d83c8), 0.55f * near).withAlpha (0.42f));
    }

    juce::Random jag (12);
    const juce::Point<float> strike (515.0f, area.getY()), fork (532.0f, 452.0f);
    glowingLine (g, spark (strike, fork, 7, 0.3f, jag), 2.6f, Colour (0xffb7a2ff), Colours::white);
    glowingLine (g, spark (fork, { 497.0f, horizon }, 8, 0.28f, jag), 2.2f, Colour (0xffb7a2ff), Colours::white);
    glowingLine (g, spark (fork, { 602.0f, 502.0f }, 6, 0.3f, jag), 1.1f, Colour (0xffa08cf0), Colour (0xfff0eaff));
    glowingLine (g, spark ({ 512.0f, 492.0f }, { 446.0f, 528.0f }, 5, 0.3f, jag), 0.9f, Colour (0xffa08cf0), Colour (0xfff0eaff));

    const Colour dark (0xff090b15);
    ground (g, area, 26.0f, 3.0f, 9.0f, 0.5f, Colour (0xff171a2e));
    std::vector<juce::Array<juce::Point<float>>> ends;
    for (auto [x, height] : { std::pair { 118.0f, 168.0f }, std::pair { 308.0f, 104.0f }, std::pair { 414.0f, 64.0f }, std::pair { 476.0f, 40.0f } })
    {
        ends.emplace_back();
        const auto tower = pylon (x, horizon + 0.07f * height, height, ends.back());
        g.setColour (dark);
        g.strokePath (tower, juce::PathStrokeType (juce::jmax (0.7f, height * 0.0125f)));
    }
    g.setColour (dark.withAlpha (0.9f));
    auto wire = [&] (juce::Point<float> from, juce::Point<float> to, float sag)
    {
        juce::Path p;
        p.startNewSubPath (from);
        p.quadraticTo ((from + to) * 0.5f + juce::Point<float> (0.0f, sag), to);
        g.strokePath (p, juce::PathStrokeType (0.8f));
    };
    for (size_t t = 0; t + 1 < ends.size(); ++t)
        for (int i = 0; i < ends[t].size(); ++i)
            wire (ends[t][i], ends[t + 1][i], 26.0f / (float) (t + 1));
    for (const auto& end : ends[0])
        wire ({ area.getX() - 10.0f, end.y - 26.0f }, end, 14.0f);

    // The transformer: fins, a tank, and three insulators on top.
    const Rect tank (792.0f, 500.0f, 148.0f, 58.0f);
    glow (g, lampX, lampY + 20.0f, 170.0f, Colour (0xff9d86ff).withAlpha (0.45f));
    for (int i = 0; i < 9; ++i)
        for (float x : { tank.getX() - 36.0f + 4.0f * (float) i, tank.getRight() + 2.0f + 4.0f * (float) i })
        {
            g.setGradientFill ({ Colour (0xff6b6f92), x, 0.0f, Colour (0xff1d2034), x + 3.0f, 0.0f, false });
            g.fillRect (x, tank.getY() + 9.0f, 2.8f, tank.getHeight() - 16.0f);
        }
    g.setGradientFill (vertical (tank, Colour (0xff7d80a8), Colour (0xff3b3f5c), Colour (0xff181a2b)));
    g.fillRoundedRectangle (tank, 3.0f);
    g.setColour (Colour (0xffa9a6d6));
    g.fillRect (tank.getX() - 3.0f, tank.getY() - 2.0f, tank.getWidth() + 6.0f, 4.0f);
    g.setColour (dark);
    g.fillRect (tank.getX() - 40.0f, tank.getBottom(), tank.getWidth() + 80.0f, 20.0f);

    auto insulator = [&] (float x, float top, float width)
    {
        const float foot = tank.getY() - 2.0f;
        g.setColour (Colour (0xff3a2018));
        g.fillRect (x - width * 0.16f, top, width * 0.32f, foot - top);
        for (float y = top + 6.0f; y < foot - 2.0f; y += 7.0f)
        {
            const float half = width * 0.5f * juce::jmap (y, top, foot, 0.68f, 1.0f);
            g.setGradientFill ({ Colour (0xffc98a6a), x - half, 0.0f, Colour (0xff3f2016), x + half, 0.0f, false });
            g.fillRoundedRectangle (x - half, y, half * 2.0f, 4.4f, 2.2f);
        }
        const Rect cap (x - 4.0f, top - 5.0f, 8.0f, 9.0f);
        g.setGradientFill (chrome (cap));
        g.fillRoundedRectangle (cap, 2.0f);
    };
    insulator (815.0f, 446.0f, 24.0f);
    insulator (917.0f, 446.0f, 24.0f);
    insulator (lampX, lampY + 17.0f, 30.0f);
    juce::Random leap (77);
    for (float x : { 815.0f, 917.0f })
    {
        glowingLine (g, spark ({ lampX, lampY + 4.0f }, { x, 440.0f }, 7, 0.34f, leap), 1.7f, Colour (0xff9d86ff), Colours::white);
        glowingLine (g, spark ({ lampX, lampY + 6.0f }, { x, 442.0f }, 6, 0.42f, leap), 0.8f, Colour (0xff8a74f0), Colour (0xffe8e0ff));
    }
    juce::Path sign, bolt; // the warning on the tank
    sign.addTriangle (lampX, 510.0f, lampX - 19.0f, 543.0f, lampX + 19.0f, 543.0f);
    g.setColour (Colour (0xfff4c22b));
    g.fillPath (sign.createPathWithRoundedCorners (3.0f));
    bolt.startNewSubPath (lampX + 3.0f, 518.0f);
    bolt.lineTo (lampX - 5.0f, 531.0f);
    bolt.lineTo (lampX - 0.5f, 531.0f);
    bolt.lineTo (lampX - 3.0f, 541.0f);
    bolt.lineTo (lampX + 5.5f, 527.5f);
    bolt.lineTo (lampX + 1.0f, 527.5f);
    bolt.closeSubPath();
    g.setColour (dark);
    g.fillPath (bolt);

    // The fence, with its barbed wire, and the rain.
    const float rail = area.getBottom() - 30.0f;
    g.setColour (Colour (0xff04050b));
    for (float x = 556.0f; x < 772.0f; x += 36.0f)
        g.fillRect (x, rail - 6.0f, 2.4f, 40.0f);
    g.fillRect (556.0f, rail, 216.0f, 1.6f);
    for (float x = 556.0f; x < 766.0f; x += 7.0f)
    {
        g.drawLine (x, rail, x + 15.0f, area.getBottom(), 0.6f);
        g.drawLine (x + 15.0f, rail, x, area.getBottom(), 0.6f);
    }
    for (float x = 560.0f; x < 772.0f; x += 9.0f)
        g.drawEllipse (x - 5.0f, rail - 10.0f, 10.0f, 8.0f, 0.7f);
    for (int i = 0; i < 240; ++i)
    {
        const float x = area.getX() + (area.getWidth() + 30.0f) * rng.nextFloat(), y = area.getY() + area.getHeight() * rng.nextFloat(), length = 7.0f + 13.0f * rng.nextFloat();
        g.setColour (Colour (0xffd5d6ff).withAlpha (0.06f + 0.16f * rng.nextFloat()));
        g.drawLine (x, y, x - length * 0.28f, y + length, 0.7f);
    }
    frameShade (g, area);
}

void discharge (juce::Graphics& g, float x, float y)
{
    glow (g, x, y, 62.0f, Colour (0xffa68fff).withAlpha (0.75f));
    juce::Random rng (3);
    for (int i = 0; i < 9; ++i)
        glowingLine (g, spark ({ x, y }, around (x, y, 15.0f + 10.0f * rng.nextFloat(), twoPi * ((float) i + 0.6f * rng.nextFloat()) / 9.0f), 4, 0.5f, rng), 0.8f, Colour (0xffb7a2ff), Colours::white);
    juce::ColourGradient ball (Colours::white, x, y, Colour (0xff8f74ff), x + 9.5f, y, true);
    ball.addColour (0.5, Colour (0xffe9e1ff));
    g.setGradientFill (ball);
    g.fillEllipse (disc (x, y, 9.0f));
}

// ---- Roller Rink ---------------------------------------------------------------------

constexpr std::array<juce::uint32, 5> rainbow { 0xffd9412b, 0xffef7d22, 0xfff7b733, 0xff3fa796, 0xff2b6c9a };

// A skate's wheel: see-through urethane round a bearing.
void wheelKnob (juce::Graphics& g, float cx, float cy, float r, float a, KnobColour role)
{
    const Colour tyre (role == KnobColour::drive ? 0xffe2342a : role == KnobColour::artifacts ? 0xff2f74dd : 0xfff59a1f);
    const float outer = r * 0.97f;
    shadow (g, cx, cy + r * 0.1f, outer * 1.14f, 0.7f);
    juce::ColourGradient body (tyre.brighter (0.5f), cx - outer * 0.35f, cy - outer * 0.55f, tyre.darker (0.9f), cx + outer * 0.6f, cy + outer * 0.9f, true);
    body.addColour (0.45, tyre);
    g.setGradientFill (body);
    g.fillEllipse (disc (cx, cy, outer));
    g.setColour (tyre.darker (1.3f));
    g.drawEllipse (disc (cx, cy, outer - 0.6f), 1.1f);
    g.setColour (tyre.brighter (0.9f).withAlpha (0.45f)); // the moulded edge, and the light in it
    g.drawEllipse (disc (cx, cy, outer * 0.88f), r * 0.03f);
    g.strokePath (arcOf (cx, cy, outer * 0.78f, 1.9f, 3.9f), juce::PathStrokeType (r * 0.1f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (Colours::white.withAlpha (0.6f));
    g.strokePath (arcOf (cx, cy, outer * 0.8f, -1.1f, -0.45f), juce::PathStrokeType (r * 0.07f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    const float hub = r * 0.54f;
    g.setGradientFill (vertical (disc (cx, cy, hub), Colour (0xfffffaf0), Colour (0xfff1e6d2), Colour (0xffb9a98e)));
    g.fillEllipse (disc (cx, cy, hub));
    g.setColour (Colour (0xff5d4a36));
    g.drawEllipse (disc (cx, cy, hub), 0.9f);
    const float race = r * 0.37f;
    g.setGradientFill (chrome (disc (cx, cy, race)));
    g.fillEllipse (disc (cx, cy, race));
    g.setColour (Colour (0xff2a2b2e));
    g.fillEllipse (disc (cx, cy, race * 0.8f));
    for (int i = 0; i < 8; ++i) // the balls
    {
        const auto p = around (cx, cy, race * 0.62f, a + twoPi * (float) i / 8.0f);
        g.setGradientFill (chrome (disc (p.x, p.y, race * 0.19f)));
        g.fillEllipse (disc (p.x, p.y, race * 0.19f));
    }
    g.setGradientFill (chrome (disc (cx, cy, race * 0.42f)));
    g.fillEllipse (disc (cx, cy, race * 0.42f));

    juce::Path pointer;
    pointer.startNewSubPath (around (cx, cy, outer * 0.94f, a));
    pointer.lineTo (around (cx, cy, hub * 1.02f, a));
    g.setColour (tyre.darker (1.6f).withAlpha (0.6f));
    g.strokePath (pointer, juce::PathStrokeType (r * 0.19f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (Colour (0xfffffaea));
    g.strokePath (pointer, juce::PathStrokeType (r * 0.115f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void rainbowStripe (juce::Graphics& g, Rect bar)
{
    g.setColour (Colour (0xfff6e7c8));
    g.fillRect (bar);
    const float each = (bar.getHeight() - 4.0f) / (float) rainbow.size();
    for (size_t i = 0; i < rainbow.size(); ++i)
    {
        g.setColour (Colour (rainbow[i]));
        g.fillRect (bar.getX(), bar.getY() + 2.0f + each * (float) i, bar.getWidth(), each - 0.8f);
    }
}

// Somebody skating, seen from the side. Everything's in units of their height.
void skater (juce::Graphics& g, float x, float foot, float height, bool toTheLeft, Colour skin, Colour top, Colour trousers, int hair)
{
    const auto place = juce::AffineTransform::scale (toTheLeft ? -height : height, height).translated (x, foot);
    auto fill = [&] (juce::Path p, Colour c) { p.applyTransform (place); g.setColour (c); g.fillPath (p); };
    auto limb = [&] (std::initializer_list<juce::Point<float>> points, float width, Colour c)
    {
        juce::Path p;
        for (const auto* q = points.begin(); q != points.end(); ++q)
            q == points.begin() ? p.startNewSubPath (*q) : p.lineTo (*q);
        juce::Path wide;
        juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded).createStrokedPath (wide, p);
        fill (wide, c);
    };
    auto flare = [&] (juce::Point<float> hip, juce::Point<float> knee, juce::Point<float> ankle) // wide below the knee
    {
        limb ({ hip, knee }, 0.088f, trousers);
        const auto down = (ankle - knee) / ankle.getDistanceFrom (knee);
        const juce::Point<float> across (-down.y, down.x);
        juce::Path p;
        p.startNewSubPath (knee + across * 0.044f);
        p.lineTo (ankle + across * 0.092f);
        p.lineTo (ankle - across * 0.092f);
        p.lineTo (knee - across * 0.044f);
        p.closeSubPath();
        fill (p, trousers);
    };
    auto skate = [&] (juce::Point<float> ankle, float turn)
    {
        juce::Path boot, wheels;
        boot.addRoundedRectangle (-0.05f, -0.015f, 0.135f, 0.05f, 0.02f);
        wheels.addEllipse (-0.045f, 0.035f, 0.045f, 0.045f);
        wheels.addEllipse (0.04f, 0.035f, 0.045f, 0.045f);
        const auto set = juce::AffineTransform::rotation (turn).translated (ankle);
        boot.applyTransform (set);
        wheels.applyTransform (set);
        fill (boot, Colour (0xfffff2dd));
        fill (wheels, Colour (0xffef7d22));
    };
    limb ({ { 0.02f, -0.74f }, { -0.14f, -0.66f }, { -0.25f, -0.73f } }, 0.05f, top.darker (0.5f)); // the far arm
    skate ({ -0.33f, -0.17f }, 0.65f);
    flare ({ 0.0f, -0.48f }, { -0.14f, -0.31f }, { -0.31f, -0.2f });
    skate ({ 0.04f, -0.08f }, 0.0f);
    flare ({ 0.0f, -0.48f }, { 0.08f, -0.29f }, { 0.04f, -0.1f });
    limb ({ { 0.03f, -0.75f }, { 0.0f, -0.5f } }, 0.135f, top);
    limb ({ { 0.05f, -0.76f }, { 0.17f, -0.69f }, { 0.27f, -0.8f } }, 0.05f, top.brighter (0.15f));
    limb ({ { 0.27f, -0.8f }, { 0.285f, -0.815f } }, 0.045f, skin);
    juce::Path head, locks;
    head.addEllipse (0.0f, -0.955f, 0.115f, 0.135f);
    if (hair == 0) // an afro
        locks.addEllipse (-0.075f, -1.05f, 0.22f, 0.21f);
    else // long, and flying behind
    {
        locks.startNewSubPath (0.1f, -0.95f);
        locks.cubicTo (0.05f, -1.02f, -0.04f, -0.99f, -0.03f, -0.9f);
        locks.cubicTo (-0.08f, -0.82f, -0.16f, -0.85f, -0.23f, -0.78f);
        locks.cubicTo (-0.16f, -0.74f, -0.03f, -0.74f, 0.03f, -0.86f);
        locks.closeSubPath();
    }
    fill (locks, Colour (0xff2a1420));
    fill (head, skin);
    juce::Path fringe;
    fringe.addPieSegment (-0.005f, -0.96f, 0.125f, 0.13f, -1.9f, 0.9f, 0.35f);
    fill (fringe, Colour (0xff2a1420));
}

// Saturday night. The pilot light is the mirror ball.
void rink (juce::Graphics& g, Rect area)
{
    g.setGradientFill (vertical (area, Colour (0xff230a33), Colour (0xff4a1550), Colour (0xff7a2556)));
    g.fillRect (area);

    // The stripes painted on the wall, sweeping up towards the ball.
    for (size_t i = 0; i < rainbow.size(); ++i)
    {
        const float d = 12.0f * (float) i;
        juce::Path p;
        p.startNewSubPath (area.getX() - 10.0f, 452.0f + d);
        p.lineTo (330.0f, 452.0f + d);
        p.cubicTo (470.0f - 0.35f * d, 452.0f + d, 500.0f - 0.3f * d, 486.0f + d, 640.0f, 486.0f + d * 0.98f);
        p.lineTo (985.0f, 486.0f + d * 0.98f);
        g.setColour (Colour (rainbow[i]).interpolatedWith (Colour (0xff3a1146), 0.3f));
        g.strokePath (p, juce::PathStrokeType (10.0f));
    }

    const float floor = 524.0f;
    g.setColour (Colour (0xff2b0d30));
    g.fillRect (area.getX(), floor - 7.0f, area.getWidth(), 8.0f);
    g.setGradientFill ({ Colour (0xff8a3f2b), 0.0f, floor, Colour (0xffd98a45), 0.0f, area.getBottom(), false });
    g.fillRect (area.withTop (floor));
    g.setColour (Colour (0xff5d2420).withAlpha (0.55f)); // the boards
    for (int i = -26; i <= 26; ++i)
        g.drawLine (500.0f + 21.0f * (float) i, floor, 500.0f + 62.0f * (float) i, area.getBottom(), 0.9f);

    juce::Random rng (54);
    constexpr std::array<juce::uint32, 5> lights { 0xffff5fa8, 0xffffd24a, 0xff5fe0d0, 0xffff8a3c, 0xffb48bff };
    for (int i = 0; i < 11; ++i) // beams from the ball
    {
        const float a = juce::jmap ((float) i, 0.0f, 10.0f, -2.95f, 2.75f) + 0.12f * rng.nextFloat(), half = 0.035f + 0.02f * rng.nextFloat(), length = 560.0f;
        if (std::abs (a) < 1.2f)
            continue; // up through the ceiling
        const auto from = juce::Point<float> (lampX, lampY), left = around (lampX, lampY, length, a - half), right = around (lampX, lampY, length, a + half);
        juce::Path beam;
        beam.addTriangle (from, left, right);
        const Colour c (lights[(size_t) i % lights.size()]);
        g.setGradientFill ({ c.withAlpha (0.4f), lampX, lampY, c.withAlpha (0.0f), lampX + length * 0.9f, lampY, true });
        g.fillPath (beam);
    }
    for (int i = 0; i < 90; ++i) // and its spots, drawn out along the floor
    {
        const float x = area.getX() + area.getWidth() * rng.nextFloat(), y = 384.0f + 188.0f * rng.nextFloat();
        const bool down = y > floor;
        const float size = 2.0f + 2.6f * rng.nextFloat(), wide = down ? 2.6f : 1.0f + 0.5f * std::abs (x - lampX) / 800.0f;
        const Colour c (lights[(size_t) rng.nextInt ((int) lights.size())]);
        g.setColour (c.interpolatedWith (Colours::white, 0.5f).withAlpha (0.35f + 0.5f * rng.nextFloat()));
        g.fillEllipse (x - size * wide * 0.5f, y - size * 0.5f, size * wide, size);
    }

    for (auto [x, foot, height] : { std::array<float, 3> { 232.0f, 562.0f, 112.0f }, { 365.0f, 549.0f, 88.0f }, { 566.0f, 568.0f, 118.0f }, { 716.0f, 551.0f, 92.0f } }) // what they stand on
    {
        g.setGradientFill ({ Colours::black.withAlpha (0.4f), x, foot, Colours::transparentBlack, x + height * 0.3f, foot, true });
        g.fillEllipse (x - height * 0.3f, foot - 4.0f, height * 0.6f, 8.0f);
    }
    skater (g, 365.0f, 549.0f, 88.0f, false, Colour (0xffe0a580), Colour (0xff3fa796), Colour (0xfff6e7c8), 1);
    skater (g, 716.0f, 551.0f, 92.0f, true, Colour (0xffb5764e), Colour (0xffd9412b), Colour (0xff2b6c9a), 0);
    skater (g, 232.0f, 562.0f, 112.0f, false, Colour (0xff7a452c), Colour (0xfff7b733), Colour (0xff8a2f6b), 0);
    skater (g, 566.0f, 568.0f, 118.0f, true, Colour (0xff9c5f3e), Colour (0xffff8fb4), Colour (0xff3b2a7a), 1);
    frameShade (g, area);
}

void mirrorBall (juce::Graphics& g, float x, float y)
{
    constexpr float r = 20.0f;
    glow (g, x, y, 78.0f, Colour (0xffffe6f6).withAlpha (0.5f));
    g.setColour (Colour (0xffd8c8d8));
    g.fillRect (x - 0.7f, y - 30.0f, 1.4f, 12.0f);
    g.setColour (Colour (0xff2a2733));
    g.fillEllipse (disc (x, y, r));
    juce::Graphics::ScopedSaveState saved (g);
    juce::Path ball;
    ball.addEllipse (disc (x, y, r));
    g.reduceClipRegion (ball);
    juce::Random rng (6);
    constexpr int rows = 9;
    for (int row = 0; row < rows; ++row) // tiles, closer together round the edge
    {
        const float up = juce::MathConstants<float>::pi * ((float) row / rows - 0.5f), down = juce::MathConstants<float>::pi * ((float) (row + 1) / rows - 0.5f);
        const float wide = std::cos ((up + down) * 0.5f);
        for (int i = 0; i < 9; ++i)
        {
            const float from = -1.5708f + juce::MathConstants<float>::pi * (float) i / 9.0f, to = from + juce::MathConstants<float>::pi / 9.0f;
            const Rect tile = Rect::leftTopRightBottom (x + r * wide * std::sin (from), y + r * std::sin (up), x + r * wide * std::sin (to), y + r * std::sin (down)).reduced (0.45f);
            const float lit = juce::jlimit (0.0f, 1.0f, 0.55f - 0.35f * std::sin (up) - 0.3f * std::sin (from) + 0.7f * (rng.nextFloat() - 0.5f));
            g.setColour (Colour (0xff4f4a63).interpolatedWith (Colour (0xffffffff), lit));
            g.fillRect (tile);
        }
    }
    for (auto p : { juce::Point<float> (x - 6.0f, y - 8.0f), juce::Point<float> (x + 7.0f, y + 3.0f) }) // glints
    {
        juce::Path star;
        star.addStar (p, 4, 1.1f, 8.0f);
        g.setColour (Colours::white);
        g.fillPath (star);
    }
}

// ---- Hen House -----------------------------------------------------------------------

// An egg in a frying pan.
void eggKnob (juce::Graphics& g, float cx, float cy, float r, float a, KnobColour role)
{
    const Colour yolk (role == KnobColour::drive ? 0xffe23b22 : role == KnobColour::artifacts ? 0xff3f83e6 : 0xffffb31a);
    const float pan = r * 0.98f;
    shadow (g, cx, cy + r * 0.1f, pan * 1.14f, 0.55f);
    g.setGradientFill (vertical (disc (cx, cy, pan), Colour (0xff4a4a4d), Colour (0xff29292b), Colour (0xff121213)));
    g.fillEllipse (disc (cx, cy, pan));
    g.setGradientFill (vertical (disc (cx, cy, pan * 0.91f), Colour (0xff161617), Colour (0xff232325), Colour (0xff39393c)));
    g.fillEllipse (disc (cx, cy, pan * 0.91f));

    juce::Path white;
    constexpr int steps = 72;
    auto edge = [&] (float turn) { return r * (0.755f + 0.05f * std::sin (3.0f * turn + 0.7f) + 0.035f * std::sin (5.0f * turn + 2.0f)); };
    for (int i = 0; i < steps; ++i)
    {
        const float turn = twoPi * (float) i / steps;
        const auto p = around (cx, cy, edge (turn), a + turn);
        i == 0 ? white.startNewSubPath (p) : white.lineTo (p);
    }
    white.closeSubPath();
    g.setColour (Colour (0xffd9a04e)); // crisp at the edge
    g.fillPath (white, juce::AffineTransform::translation (0.0f, r * 0.03f));
    juce::ColourGradient set (Colours::white, cx - r * 0.2f, cy - r * 0.3f, Colour (0xffe4ded0), cx + r * 0.6f, cy + r * 0.7f, true);
    g.setGradientFill (set);
    g.fillPath (white);
    g.setColour (Colour (0xffe9cf9d));
    g.strokePath (white, juce::PathStrokeType (r * 0.03f));

    juce::Path pointer;
    pointer.startNewSubPath (around (cx, cy, r * 0.4f, a));
    pointer.lineTo (around (cx, cy, r * 0.82f, a));
    g.setColour (Colour (0xff6a2418));
    g.strokePath (pointer, juce::PathStrokeType (r * 0.12f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    const float dome = r * 0.4f;
    g.setColour (Colours::black.withAlpha (0.14f));
    g.fillEllipse (disc (cx, cy + r * 0.04f, dome * 1.08f));
    juce::ColourGradient body (yolk.brighter (0.55f), cx - dome * 0.35f, cy - dome * 0.45f, yolk.darker (0.35f), cx + dome * 0.6f, cy + dome * 0.8f, true);
    body.addColour (0.5, yolk);
    g.setGradientFill (body);
    g.fillEllipse (disc (cx, cy, dome));
    g.setColour (Colours::white.withAlpha (0.75f));
    g.fillEllipse (cx - dome * 0.56f, cy - dome * 0.62f, dome * 0.42f, dome * 0.28f);
}

void gingham (juce::Graphics& g, Rect bar)
{
    g.setColour (Colour (0xfffdf8ee));
    g.fillRect (bar);
    juce::Graphics::ScopedSaveState saved (g);
    g.reduceClipRegion (bar.toNearestInt());
    g.setColour (Colour (0xffc2321f).withAlpha (0.5f));
    constexpr float check = 6.0f;
    for (float x = bar.getX(); x < bar.getRight(); x += check * 2.0f)
        g.fillRect (x, bar.getY(), check, bar.getHeight());
    for (float y = bar.getY(); y < bar.getBottom(); y += check * 2.0f)
        g.fillRect (bar.getX(), y, bar.getWidth(), check);
    g.setColour (Colour (0xff7a2a1c).withAlpha (0.6f));
    g.drawRect (bar, 1.0f);
}

void hen (juce::Graphics& g, float x, float foot, float size, bool toTheLeft, bool pecking, Colour feathers)
{
    const auto place = juce::AffineTransform::scale (toTheLeft ? -size : size, size).translated (x, foot);
    auto fill = [&] (juce::Path p, Colour c) { p.applyTransform (place); g.setColour (c); g.fillPath (p); };
    juce::Path legs, body, wing, comb, beak, wattle, eye;
    legs.addRectangle (-0.08f, -0.26f, 0.035f, 0.26f);
    legs.addRectangle (0.07f, -0.26f, 0.035f, 0.26f);
    legs.addRectangle (-0.08f, -0.03f, 0.1f, 0.03f);
    legs.addRectangle (0.07f, -0.03f, 0.1f, 0.03f);
    fill (legs, Colour (0xffe09a2c));
    const juce::Point<float> head = pecking ? juce::Point<float> (0.55f, -0.24f) : juce::Point<float> (0.36f, -0.86f);
    body.startNewSubPath (-0.5f, -0.82f); // from the tail, under, and up to the head
    body.cubicTo (-0.52f, -0.5f, -0.36f, -0.2f, 0.02f, -0.2f);
    if (pecking)
    {
        body.cubicTo (0.28f, -0.2f, 0.4f, -0.3f, 0.5f, -0.16f);
        body.cubicTo (0.66f, -0.14f, 0.68f, -0.34f, 0.54f, -0.36f);
        body.cubicTo (0.42f, -0.56f, 0.2f, -0.62f, -0.06f, -0.56f);
    }
    else
    {
        body.cubicTo (0.3f, -0.2f, 0.46f, -0.44f, 0.46f, -0.8f);
        body.cubicTo (0.47f, -0.98f, 0.27f, -0.99f, 0.25f, -0.84f);
        body.cubicTo (0.22f, -0.64f, 0.08f, -0.56f, -0.08f, -0.56f);
    }
    body.cubicTo (-0.24f, -0.56f, -0.34f, -0.68f, -0.5f, -0.82f);
    body.closeSubPath();
    fill (body, feathers);
    wing.startNewSubPath (-0.3f, -0.5f);
    wing.cubicTo (-0.1f, -0.56f, 0.14f, -0.5f, 0.18f, -0.4f);
    wing.cubicTo (0.06f, -0.26f, -0.16f, -0.28f, -0.3f, -0.5f);
    fill (wing, feathers.darker (0.22f));
    for (float d : { -0.07f, 0.0f, 0.07f })
        comb.addEllipse (head.x + d - 0.045f, head.y - 0.16f - (std::abs (d) < 0.01f ? 0.02f : 0.0f), 0.09f, 0.1f);
    beak.addTriangle (head.x + 0.08f, head.y - 0.05f, head.x + 0.08f, head.y + 0.05f, head.x + 0.22f, head.y + (pecking ? 0.08f : 0.0f));
    wattle.addEllipse (head.x + 0.04f, head.y + 0.05f, 0.07f, 0.11f);
    eye.addEllipse (head.x - 0.005f, head.y - 0.05f, 0.045f, 0.045f);
    fill (comb, Colour (0xffd2301f));
    fill (wattle, Colour (0xffd2301f));
    fill (beak, Colour (0xfff0a52e));
    fill (eye, Colour (0xff2a1510));
}

void rooster (juce::Graphics& g, float x, float foot, float size)
{
    const auto place = juce::AffineTransform::scale (-size, size).translated (x, foot); // facing left
    auto fill = [&] (juce::Path p, Colour c) { p.applyTransform (place); g.setColour (c); g.fillPath (p); };
    constexpr std::array<juce::uint32, 5> plumes { 0xff14423f, 0xff1f6b62, 0xff12303a, 0xff2b8a76, 0xff184f4c };
    for (size_t i = 0; i < plumes.size(); ++i) // the tail, a plume at a time
    {
        const float t = (float) i / 4.0f;
        juce::Path p;
        p.startNewSubPath (-0.2f, -0.52f);
        p.cubicTo (-0.34f - 0.1f * t, -0.95f + 0.16f * t, -0.56f - 0.1f * t, -1.02f + 0.3f * t, -0.72f - 0.02f * t, -0.62f + 0.34f * t);
        p.cubicTo (-0.56f, -0.84f + 0.3f * t, -0.42f, -0.78f + 0.26f * t, -0.2f, -0.38f);
        p.closeSubPath();
        fill (p, Colour (plumes[i]));
    }
    juce::Path legs, body, cape, comb, beak, wattle, eye, wing;
    for (float lx : { -0.05f, 0.09f })
    {
        legs.addRectangle (lx, -0.24f, 0.035f, 0.24f);
        legs.addRectangle (lx - 0.05f, -0.03f, 0.15f, 0.03f);
    }
    fill (legs, Colour (0xffe09a2c));
    body.startNewSubPath (-0.26f, -0.56f);
    body.cubicTo (-0.28f, -0.28f, -0.08f, -0.18f, 0.06f, -0.2f);
    body.cubicTo (0.32f, -0.22f, 0.4f, -0.48f, 0.38f, -0.74f);
    body.cubicTo (0.2f, -0.6f, 0.0f, -0.52f, -0.26f, -0.56f);
    body.closeSubPath();
    fill (body, Colour (0xff8e2f1a));
    wing.startNewSubPath (-0.2f, -0.48f);
    wing.cubicTo (-0.02f, -0.5f, 0.14f, -0.48f, 0.18f, -0.4f);
    wing.cubicTo (0.08f, -0.26f, -0.1f, -0.28f, -0.2f, -0.48f);
    fill (wing, Colour (0xff1f6b62));
    cape.startNewSubPath (0.02f, -0.5f); // neck feathers, up to a head thrown back to crow
    cape.cubicTo (0.16f, -0.66f, 0.18f, -0.92f, 0.3f, -1.06f);
    cape.cubicTo (0.4f, -1.12f, 0.48f, -1.02f, 0.44f, -0.92f);
    cape.cubicTo (0.48f, -0.76f, 0.46f, -0.58f, 0.36f, -0.46f);
    for (int i = 0; i < 5; ++i)
        cape.lineTo (0.36f - 0.07f * (float) i - 0.03f, (i % 2 == 0 ? -0.4f : -0.47f));
    cape.closeSubPath();
    fill (cape, Colour (0xffe8912a));
    comb.startNewSubPath (0.27f, -1.0f);
    for (auto [px, py] : { std::pair { 0.2f, -1.12f }, std::pair { 0.27f, -1.1f }, std::pair { 0.26f, -1.24f }, std::pair { 0.34f, -1.15f }, std::pair { 0.38f, -1.27f }, std::pair { 0.42f, -1.1f } })
        comb.lineTo (px, py);
    comb.closeSubPath();
    fill (comb, Colour (0xffd2301f));
    beak.addTriangle (0.43f, -1.07f, 0.46f, -1.0f, 0.62f, -1.15f); // open
    beak.addTriangle (0.45f, -1.0f, 0.44f, -0.94f, 0.6f, -1.0f);
    fill (beak, Colour (0xfff6b73c));
    wattle.addEllipse (0.4f, -0.94f, 0.09f, 0.17f);
    fill (wattle, Colour (0xffd2301f));
    eye.addEllipse (0.34f, -1.05f, 0.05f, 0.05f);
    fill (eye, Colour (0xff2a1510));
}

// First light on a farm. The pilot light is the sun.
void farm (juce::Graphics& g, Rect area)
{
    g.setGradientFill (vertical (area, Colour (0xff7cc6dd), Colour (0xffc9e6d2), Colour (0xffffdf9e)));
    g.fillRect (area);
    for (int i = 0; i < 28; i += 2) // its rays, right across the sky
    {
        const float from = twoPi * ((float) i + 0.45f) / 28.0f, to = twoPi * ((float) i + 1.45f) / 28.0f;
        juce::Path ray;
        ray.addTriangle ({ lampX, lampY }, around (lampX, lampY, 1100.0f, from), around (lampX, lampY, 1100.0f, to));
        g.setGradientFill ({ Colour (0xfffff0b4).withAlpha (0.75f), lampX, lampY, Colour (0xfffff0b4).withAlpha (0.12f), lampX + 800.0f, lampY, true });
        g.fillPath (ray);
    }
    auto cloud = [&] (float x, float y, float size)
    {
        g.setColour (Colours::white.withAlpha (0.85f));
        for (auto [dx, dy, r] : { std::array<float, 3> { 0.0f, 0.0f, 1.0f }, { -1.1f, 0.3f, 0.7f }, { 1.05f, 0.25f, 0.78f }, { 1.9f, 0.5f, 0.45f }, { -1.9f, 0.55f, 0.4f } })
            g.fillEllipse (disc (x + dx * size, y + dy * size, r * size));
        g.fillRoundedRectangle (x - 2.2f * size, y + 0.35f * size, 4.5f * size, 0.62f * size, 0.3f * size);
    };
    cloud (736.0f, 424.0f, 9.0f);
    cloud (452.0f, 456.0f, 11.0f);
    cloud (280.0f, 452.0f, 7.0f);

    ground (g, area, 62.0f, 15.0f, 8.0f, 0.6f, Colour (0xff9fc86a));
    ground (g, area, 44.0f, 12.0f, 7.0f, 3.2f, Colour (0xff7db350));
    {
        juce::Graphics::ScopedSaveState saved (g); // rows in the far field
        g.setColour (Colour (0xff5f9440).withAlpha (0.45f));
        for (int i = 0; i < 16; ++i)
            g.drawLine (348.0f + 9.0f * (float) i, 533.0f, 290.0f + 20.0f * (float) i, 566.0f, 1.1f);
    }

    // The barn and its silo.
    const float bx = 640.0f, foot = 556.0f;
    const Rect silo (bx + 62.0f, 462.0f, 30.0f, foot - 462.0f);
    g.setGradientFill ({ Colour (0xffe9ecec), silo.getX(), 0.0f, Colour (0xff8b979b), silo.getRight(), 0.0f, false });
    g.fillRect (silo);
    juce::Path dome;
    dome.addPieSegment (silo.getX() - 1.0f, silo.getY() - 16.0f, 32.0f, 32.0f, -1.5708f, 1.5708f, 0.0f);
    g.setColour (Colour (0xffb8433a));
    g.fillPath (dome);
    g.setColour (Colour (0xff6c787c).withAlpha (0.6f));
    for (float y = silo.getY() + 10.0f; y < foot; y += 12.0f)
        g.fillRect (silo.getX(), y, silo.getWidth(), 1.0f);
    juce::Path front, roof;
    front.startNewSubPath (bx - 52.0f, foot);
    for (auto [px, py] : { std::pair { -52.0f, 502.0f }, std::pair { -36.0f, 474.0f }, std::pair { 0.0f, 455.0f }, std::pair { 36.0f, 474.0f }, std::pair { 52.0f, 502.0f }, std::pair { 52.0f, foot } })
        front.lineTo (bx + px, py);
    front.closeSubPath();
    g.setGradientFill ({ Colour (0xffc9402c), bx, 460.0f, Colour (0xff97281b), bx, foot, false });
    g.fillPath (front);
    g.setColour (Colour (0xff7c1f15).withAlpha (0.5f));
    for (float x = bx - 48.0f; x < bx + 52.0f; x += 8.0f)
        g.fillRect (x, 503.0f, 0.9f, foot - 503.0f);
    roof.startNewSubPath (bx - 57.0f, 505.0f);
    for (auto [px, py] : { std::pair { -38.0f, 472.0f }, std::pair { 0.0f, 452.0f }, std::pair { 38.0f, 472.0f }, std::pair { 57.0f, 505.0f } })
        roof.lineTo (bx + px, py);
    g.setColour (Colour (0xff4b2f2a));
    g.strokePath (roof, juce::PathStrokeType (5.0f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
    g.setColour (Colour (0xfffdf6e6));
    const Rect door (bx - 21.0f, 517.0f, 42.0f, foot - 517.0f), loft (bx - 9.0f, 478.0f, 18.0f, 17.0f);
    g.drawRect (door, 2.2f);
    g.drawLine ({ door.getTopLeft(), door.getBottomRight() }, 2.0f);
    g.drawLine ({ door.getTopRight(), door.getBottomLeft() }, 2.0f);
    g.fillRect (loft);
    g.setColour (Colour (0xff43201a));
    g.fillRect (loft.reduced (2.2f));

    ground (g, area, 20.0f, 4.0f, 9.0f, 1.0f, juce::ColourGradient (Colour (0xff5d9a3c), 0.0f, 545.0f, Colour (0xff3f7a2c), 0.0f, area.getBottom(), false));

    // The hen house: on legs, with a ramp up to its door.
    const Rect coop (72.0f, 484.0f, 104.0f, 50.0f);
    g.setColour (Colour (0xff6b4a2c));
    for (float x : { coop.getX() + 6.0f, coop.getRight() - 11.0f })
        g.fillRect (x, coop.getBottom(), 5.0f, 26.0f);
    g.setGradientFill (vertical (coop, Colour (0xffe9c27a), Colour (0xffdcae60), Colour (0xffc08f45)));
    g.fillRect (coop);
    g.setColour (Colour (0xff9a6c30).withAlpha (0.6f));
    for (float y = coop.getY() + 10.0f; y < coop.getBottom(); y += 10.0f)
        g.fillRect (coop.getX(), y, coop.getWidth(), 1.0f);
    juce::Path thatch;
    thatch.addQuadrilateral (coop.getX() - 11.0f, coop.getY() + 4.0f, coop.getX() + 10.0f, coop.getY() - 24.0f, coop.getRight() - 10.0f, coop.getY() - 24.0f, coop.getRight() + 11.0f, coop.getY() + 4.0f);
    g.setGradientFill ({ Colour (0xffb8433a), 0.0f, coop.getY() - 24.0f, Colour (0xff8a2b22), 0.0f, coop.getY() + 4.0f, false });
    g.fillPath (thatch);
    g.setColour (Colour (0xff3a2415));
    g.fillRoundedRectangle (coop.getRight() - 40.0f, coop.getBottom() - 32.0f, 24.0f, 32.0f, 11.0f);
    g.fillEllipse (disc (coop.getX() + 26.0f, coop.getCentreY(), 9.0f));
    hen (g, coop.getX() + 24.0f, coop.getCentreY() + 9.0f, 15.0f, false, false, Colour (0xfffdf3e2));
    juce::Path ramp;
    ramp.addQuadrilateral (coop.getRight() - 40.0f, coop.getBottom(), coop.getRight() - 16.0f, coop.getBottom(), coop.getRight() + 44.0f, 566.0f, coop.getRight() + 26.0f, 566.0f);
    g.setColour (Colour (0xffb98a4c));
    g.fillPath (ramp);
    g.setColour (Colour (0xff7d5a2c));
    for (int i = 1; i < 6; ++i)
    {
        const float t = (float) i / 6.0f, y = juce::jmap (t, coop.getBottom(), 566.0f);
        g.drawLine (juce::jmap (t, coop.getRight() - 40.0f, coop.getRight() + 26.0f), y, juce::jmap (t, coop.getRight() - 16.0f, coop.getRight() + 44.0f), y, 1.4f);
    }

    hen (g, 272.0f, 566.0f, 42.0f, false, true, Colour (0xfffdf3e2));
    hen (g, 372.0f, 558.0f, 36.0f, true, false, Colour (0xffb5602c));
    hen (g, 468.0f, 569.0f, 46.0f, false, false, Colour (0xff5b3a2c));
    hen (g, 556.0f, 562.0f, 38.0f, true, true, Colour (0xffe6a24a));
    juce::ColourGradient sheen (Colour (0xffffffff), 0.0f, 560.0f, Colour (0xffe6d3b4), 0.0f, 574.0f, false);
    for (auto [x, y] : { std::pair { 404.0f, 566.0f }, std::pair { 411.0f, 569.0f }, std::pair { 419.0f, 566.5f } }) // somebody's been busy
    {
        g.setGradientFill (sheen);
        g.fillEllipse (x - 3.6f, y - 4.6f, 7.2f, 9.2f);
    }

    // The fence, and who sits on it.
    const float rail = 528.0f;
    for (float y : { rail, rail + 20.0f })
    {
        g.setGradientFill ({ Colour (0xfffdf8ea), 0.0f, y, Colour (0xffd2c6ac), 0.0f, y + 7.0f, false });
        g.fillRect (752.0f, y, 230.0f, 7.0f);
    }
    for (float x = 762.0f; x < 980.0f; x += 52.0f)
    {
        juce::Path post;
        post.startNewSubPath (x - 5.5f, area.getBottom());
        post.lineTo (x - 5.5f, rail - 7.0f);
        post.lineTo (x, rail - 13.0f);
        post.lineTo (x + 5.5f, rail - 7.0f);
        post.lineTo (x + 5.5f, area.getBottom());
        post.closeSubPath();
        g.setGradientFill ({ Colours::white, x - 5.5f, 0.0f, Colour (0xffcbbfa4), x + 5.5f, 0.0f, false });
        g.fillPath (post);
    }
    rooster (g, lampX + 5.0f, rail - 9.0f, 82.0f);
    frameShade (g, area);
}

void sunrise (juce::Graphics& g, float x, float y)
{
    glow (g, x, y, 58.0f, Colour (0xfffff2b0).withAlpha (0.9f));
    juce::ColourGradient sun (Colour (0xfffffbe0), x - 4.0f, y - 5.0f, Colour (0xffffa31f), x + 17.0f, y + 12.0f, true);
    sun.addColour (0.55, Colour (0xffffd44a));
    g.setGradientFill (sun);
    g.fillEllipse (disc (x, y, 18.0f));
}

juce::Font stencilled (float size) { return sans (size * 1.08f, "Condensed Bold").withExtraKerningFactor (0.06f); }
juce::Font rounder (float size) { return rounded (size); }
juce::Font farmhouse (float size) { return georgia (size * 0.96f); }
using C = juce::Colour;
} // namespace

const Scene& substationScene() noexcept
{
    static const Scene scene { C (0xff2e333c), C (0xfff3f1ff), C (0xfff4f5f7),
                               C (0xff12141f), C (0xff2c2f4c), C (0xff43477a), C (0xff191b24),
                               C (0xff6a55c8), C (0xffb7a2ff), C (0xff0d0f1a),
                               { C (0xffb4b9c0), C (0xff767c84), C (0xff3b4047) }, { C (0xff6d737a), C (0xff5b6168), C (0xff474c53) }, // concrete
                               stencilled, stencilled, substation, hazardStripes, insulatorKnob, discharge };
    return scene;
}

const Scene& rollerRinkScene() noexcept
{
    static const Scene scene { C (0xff6b2d57), C (0xfffff0d6), C (0xfffbe6c2),
                               C (0xff2c0e34), C (0xff571c58), C (0xff7a2a70), C (0xff341019),
                               C (0xffd8561f), C (0xffffc14a), C (0xff1f0928),
                               { C (0xfff9e9c6), C (0xffd9a85c), C (0xff8a5524) }, { C (0xff7e4022), C (0xff6a331c), C (0xff512414) }, // brown, as everything was
                               rounder, rounder, rink, rainbowStripe, wheelKnob, mirrorBall };
    return scene;
}

const Scene& henHouseScene() noexcept
{
    static const Scene scene { C (0xff9c3524), C (0xfffff6e2), C (0xff6a2418),
                               C (0xff5a1f15), C (0xff8a3323), C (0xffa94632), C (0xff6a2418),
                               C (0xffd0862a), C (0xffffc94a), C (0xff2c120c),
                               { C (0xfffffdf6), C (0xffe3d8bf), C (0xffb5a584) }, { C (0xfffcf8ee), C (0xfff4ecda), C (0xffe6dabf) }, // whitewash
                               farmhouse, farmhouse, farm, gingham, eggKnob, sunrise };
    return scene;
}
