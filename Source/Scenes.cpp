#include "Scenes.h"
#include "LookTools.h"

namespace
{
using namespace lookTools;

// ---- Skywave Receiver ----------------------------------------------------------------

// The Skywave pedal's: dark teal, in a ring that's coloured in as far as the knob is turned.
void skyKnob (juce::Graphics& g, float cx, float cy, float r, float a, KnobColour role)
{
    auto disc = [&] (float radius) { return Rect (cx - radius, cy - radius, radius * 2.0f, radius * 2.0f); };
    const Colour lit = role == KnobColour::artifacts ? Colour (0xff2b7cf0) : Colour (0xffff5a36);
    const float ring = r * 0.93f, width = r * 0.13f;
    auto arc = [&] (float to, Colour colour)
    {
        juce::Path p;
        p.addCentredArc (cx, cy, ring, ring, 0.0f, knobs::angle (0.0f), to, true);
        g.setColour (colour);
        g.strokePath (p, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
    };
    arc (knobs::angle (1.0f), Colour (0xff86ad9f));
    if (a > knobs::angle (0.0f) + 0.01f)
        arc (a, lit);

    const float cap = r * 0.77f;
    shadow (g, cx, cy + r * 0.08f, cap * 1.18f, 0.5f);
    // Drive's and Artifacts' caps have a colour of their own, as on the other amps.
    const Colour body = role == KnobColour::drive ? Colour (0xffd63f22) : role == KnobColour::artifacts ? Colour (0xff1f5fc0) : Colour (0xff1f4a55);
    g.setGradientFill ({ body.brighter (0.12f), cx, cy - cap, body.darker (0.45f), cx, cy + cap, false });
    g.fillEllipse (disc (cap));
    g.setColour (body.darker (0.9f));
    g.drawEllipse (disc (cap - r * 0.05f), r * 0.1f);

    juce::Path pointer;
    pointer.startNewSubPath (around (cx, cy, cap * 0.8f, a));
    pointer.lineTo (around (cx, cy, cap * 0.4f, a));
    g.setColour (Colour (0xfffdf6e4));
    g.strokePath (pointer, juce::PathStrokeType (r * 0.13f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

// An old radio's dial, in place of the line across the other panels. Only for show.
void tuningDial (juce::Graphics& g, Rect dial)
{
    juce::ColourGradient glow (Colour (0xff33291f), dial.getX(), 0.0f, Colour (0xff33291f), dial.getRight(), 0.0f, false);
    glow.addColour (0.5, Colour (0xff7a5424));
    g.setGradientFill (glow);
    g.fillRoundedRectangle (dial, 4.0f);
    constexpr int marks = 80;
    for (int i = 0; i <= marks; ++i)
    {
        const float x = juce::jmap ((float) i, 0.0f, (float) marks, dial.getX() + 14.0f, dial.getRight() - 14.0f), height = i % 10 == 0 ? 15.0f : i % 5 == 0 ? 10.0f : 6.0f;
        g.setColour (Colour (0xffffe3ae).withAlpha (i % 10 == 0 ? 0.95f : 0.55f));
        g.fillRect (x - 0.6f, dial.getBottom() - 3.0f - height, 1.2f, height);
    }
    g.setColour (Colour (0xffff5a36));
    g.fillRect (dial.getCentreX() - 1.25f, dial.getY() + 1.5f, 2.5f, dial.getHeight() - 3.0f);
    g.setColour (Colours::black.withAlpha (0.45f));
    g.drawRoundedRectangle (dial.reduced (0.5f), 4.0f, 1.0f);
}

// What the pedal has on its screen, where the other amps have a cloth: the northern lights over some hills, a hut with its
// light on, and a mast. The pilot light is the one on top of it.
void nightSky (juce::Graphics& g, Rect area)
{
    g.setGradientFill (vertical (area, Colour (0xff0a2530), Colour (0xff10424b), Colour (0xff3f9480)));
    g.fillRect (area);

    juce::Random rng (21);
    for (int i = 0; i < 90; ++i) // stars
    {
        const float x = area.getX() + area.getWidth() * rng.nextFloat(), y = area.getY() + area.getHeight() * 0.6f * rng.nextFloat(), size = 0.8f + 1.1f * rng.nextFloat();
        g.setColour (Colour (0xfff6efdc).withAlpha (0.25f + 0.5f * rng.nextFloat()));
        g.fillEllipse (x, y, size, size);
    }

    // The lights: curtains that are brightest at their lower edge.
    for (float x = area.getX(); x < area.getRight(); x += 5.0f)
    {
        const float at = (x - area.getX()) / area.getWidth(), wave = std::sin (at * 9.0f) + 0.6f * std::sin (at * 23.0f + 1.0f);
        const float bottom = area.getBottom() - 34.0f, height = 92.0f + 26.0f * wave + 14.0f * rng.nextFloat();
        const float strength = juce::jlimit (0.05f, 0.5f, 0.24f + 0.12f * wave + 0.1f * (rng.nextFloat() - 0.5f));
        juce::ColourGradient curtain (Colour (0xff4d7fa8).withAlpha (0.0f), x, bottom - height, Colour (0xff9af0c8).withAlpha (strength), x, bottom, false);
        curtain.addColour (0.45, Colour (0xff57b7a4).withAlpha (strength * 0.45f));
        g.setGradientFill (curtain);
        g.fillRect (x, bottom - height, 5.0f, height);
    }

    // Hills, from far to near.
    auto hill = [&] (float height, float swell, float waves, float phase, Colour colour)
    {
        juce::Path p;
        p.startNewSubPath (area.getX(), area.getBottom());
        for (float x = area.getX(); x <= area.getRight() + 8.0f; x += 8.0f)
            p.lineTo (x, area.getBottom() - height - swell * std::sin ((x - area.getX()) / area.getWidth() * waves + phase));
        p.lineTo (area.getRight() + 8.0f, area.getBottom());
        p.closeSubPath();
        g.setColour (colour);
        g.fillPath (p);
    };
    hill (40.0f, 13.0f, 7.0f, 0.4f, Colour (0xff2b6a62));
    hill (28.0f, 9.0f, 9.0f, 2.6f, Colour (0xff174850));
    hill (13.0f, 4.0f, 5.0f, 1.0f, Colour (0xff0b2831));

    const Colour dark (0xff071d25);
    const float ground = area.getBottom() - 12.0f, hut = area.getX() + 152.0f;
    juce::Path roof;
    roof.addTriangle (hut - 22.0f, ground - 17.0f, hut, ground - 32.0f, hut + 22.0f, ground - 17.0f);
    g.setColour (dark);
    g.fillPath (roof);
    g.fillRect (hut - 17.0f, ground - 18.0f, 34.0f, 20.0f);
    g.fillRect (hut + 9.0f, ground - 46.0f, 1.5f, 24.0f); // its aerial
    g.fillRect (hut + 4.5f, ground - 42.0f, 10.5f, 1.5f);
    g.setColour (Colour (0xffffcf8a));
    g.fillRect (hut - 4.0f, ground - 13.0f, 8.0f, 8.0f);

    const float x = lampX, top = lampY + 12.0f, foot = area.getBottom() - 10.0f;
    auto half = [&] (float y) { return juce::jmap (y, top, foot, 3.0f, 17.0f); };
    g.setColour (dark);
    for (float side : { -1.0f, 1.0f })
        g.drawLine (x + side * half (top), top, x + side * half (foot), foot, 2.2f);
    constexpr int bays = 9;
    for (int i = 0; i < bays; ++i)
    {
        const float a = juce::jmap ((float) i, 0.0f, (float) bays, top, foot), b = juce::jmap ((float) i + 1.0f, 0.0f, (float) bays, top, foot);
        g.drawLine (x - half (a), a, x + half (b), b, 1.1f);
        g.drawLine (x + half (a), a, x - half (b), b, 1.1f);
        g.drawLine (x - half (b), b, x + half (b), b, 1.1f);
    }

    frameShade (g, area);
}

// ---- Hadal Lantern -------------------------------------------------------------------

// A brass porthole. What's behind the glass is the pointer, which glows.
void portholeKnob (juce::Graphics& g, float cx, float cy, float r, float a, KnobColour role)
{
    const Colour lit (role == KnobColour::drive ? 0xffff6a48 : role == KnobColour::artifacts ? 0xff5fa4ff : 0xff86f5e2);
    const float outer = r * 0.98f, glass = r * 0.68f;
    shadow (g, cx, cy + r * 0.1f, outer * 1.16f, 0.7f);
    g.setGradientFill (vertical (disc (cx, cy, outer), Colour (0xffeed194), Colour (0xffad8343), Colour (0xff5d3f19)));
    g.fillEllipse (disc (cx, cy, outer));
    g.setColour (Colour (0xff3c2810));
    g.drawEllipse (disc (cx, cy, outer - 0.5f), 1.0f);
    for (int i = 0; i < 8; ++i) // bolts, which turn with it
    {
        const auto p = around (cx, cy, (outer + glass) * 0.5f, a + juce::MathConstants<float>::pi * ((float) i + 0.5f) * 0.25f);
        const float size = r * 0.065f;
        g.setColour (Colour (0xff4a3212));
        g.fillEllipse (disc (p.x + 0.3f, p.y + 0.5f, size * 1.25f));
        g.setColour (Colour (0xfff5dfae));
        g.fillEllipse (disc (p.x, p.y, size));
    }
    g.setColour (Colour (0xff2c1d0b));
    g.fillEllipse (disc (cx, cy, glass + r * 0.05f));
    juce::ColourGradient water (Colour (0xff14505f).interpolatedWith (lit, role == KnobColour::plain ? 0.05f : 0.42f), cx, cy - glass * 0.3f, Colour (0xff021019), cx, cy + glass, true);
    g.setGradientFill (water);
    g.fillEllipse (disc (cx, cy, glass));

    juce::Path pointer;
    pointer.startNewSubPath (around (cx, cy, glass * 0.84f, a));
    pointer.lineTo (around (cx, cy, glass * 0.28f, a));
    glowingLine (g, pointer, r * 0.1f, lit, Colours::white);
    const auto shine = arcOf (cx, cy, glass * 0.82f, -1.25f, -0.35f); // on the glass
    g.setColour (Colours::white.withAlpha (0.2f));
    g.strokePath (shine, juce::PathStrokeType (r * 0.07f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

// How deep it is, from the surface to the bottom of the deepest trench.
void depthGauge (juce::Graphics& g, Rect bar)
{
    juce::ColourGradient water (Colour (0xff63cfd6), bar.getX(), 0.0f, Colour (0xff01060c), bar.getRight(), 0.0f, false);
    water.addColour (0.06, Colour (0xff2793ad));
    water.addColour (0.2, Colour (0xff0f5570));
    water.addColour (0.45, Colour (0xff072c42));
    g.setGradientFill (water);
    g.fillRoundedRectangle (bar, 4.0f);
    constexpr int marks = 55; // 200 m each
    auto place = [&] (float km) { return juce::jmap (km, 0.0f, 11.0f, bar.getX() + 14.0f, bar.getRight() - 14.0f); };
    g.setFont (sans (10.5f, "Bold"));
    for (int i = 0; i <= marks; ++i)
    {
        const float x = place ((float) i * 0.2f), height = i % 5 == 0 ? 8.0f : 4.5f;
        const Colour ink = i < 4 ? Colour (0xff06212e) : Colour (0xffc9f3ea);
        g.setColour (ink.withAlpha (i % 5 == 0 ? 0.95f : 0.5f));
        g.fillRect (x - 0.6f, bar.getBottom() - 2.0f - height, 1.2f, height);
        if (i % 5 == 0 && i > 0 && i < marks)
            g.drawText (juce::String (i / 5) + " km", Rect (x - 24.0f, bar.getY() + 1.5f, 48.0f, 11.0f), juce::Justification::centred, false);
    }
    const float here = place (9.4f);
    juce::Path needle;
    needle.addTriangle (here - 5.0f, bar.getY() + 1.0f, here + 5.0f, bar.getY() + 1.0f, here, bar.getY() + 9.0f);
    needle.addRectangle (here - 0.9f, bar.getY() + 6.0f, 1.8f, bar.getHeight() - 8.0f);
    g.setColour (Colour (0xffffb14a));
    g.fillPath (needle);
    g.setColour (Colours::black.withAlpha (0.5f));
    g.drawRoundedRectangle (bar.reduced (0.5f), 4.0f, 1.0f);
}

void jellyfish (juce::Graphics& g, float x, float y, float size, Colour colour, juce::Random& rng)
{
    glow (g, x, y, size * 2.6f, colour.withAlpha (0.2f));
    for (int i = 0; i < 7; ++i) // trailing arms
    {
        const float from = x + size * 0.24f * ((float) i - 3.0f), length = size * (1.5f + 1.3f * rng.nextFloat()), sway = size * (0.5f * rng.nextFloat() - 0.25f);
        juce::Path arm;
        arm.startNewSubPath (from, y + size * 0.1f);
        arm.cubicTo (from + sway, y + length * 0.35f, from - sway * 1.6f, y + length * 0.7f, from + sway, y + length);
        g.setGradientFill ({ colour.withAlpha (0.65f), from, y, colour.withAlpha (0.0f), from, y + length, false });
        g.strokePath (arm, juce::PathStrokeType (i % 2 == 0 ? 1.0f : 1.7f));
    }
    juce::Path bell;
    bell.startNewSubPath (x - size, y + size * 0.16f);
    bell.cubicTo (x - size, y - size * 1.1f, x + size, y - size * 1.1f, x + size, y + size * 0.16f);
    for (int i = 0; i < 4; ++i) // its scalloped hem
    {
        const float to = x + size - size * 0.5f * (float) (i + 1);
        bell.quadraticTo (to + size * 0.25f, y - size * 0.1f, to, y + size * 0.16f);
    }
    bell.closeSubPath();
    g.setGradientFill ({ colour.brighter (0.6f).withAlpha (0.75f), x, y - size * 0.8f, colour.withAlpha (0.22f), x, y + size * 0.2f, false });
    g.fillPath (bell);
    g.setColour (colour.brighter (0.8f).withAlpha (0.6f));
    g.strokePath (bell, juce::PathStrokeType (0.8f));
}

// The bottom of a trench. An anglerfish hangs there, seen only by its own lure, and a little submarine has come to look.
void trench (juce::Graphics& g, Rect area)
{
    g.setGradientFill (vertical (area, Colour (0xff06303f), Colour (0xff031b28), Colour (0xff010a12)));
    g.fillRect (area);
    glow (g, lampX, lampY, 330.0f, Colour (0xff2fb8ac).withAlpha (0.42f));

    juce::Random rng (11);
    ground (g, area, 44.0f, 15.0f, 11.0f, 0.3f, Colour (0xff052431));
    for (int i = 0; i < 170; ++i) // marine snow, brighter near the light
    {
        const float x = area.getX() + area.getWidth() * rng.nextFloat(), y = area.getY() + area.getHeight() * rng.nextFloat(), size = 0.6f + 1.5f * rng.nextFloat();
        const float near = juce::jmax (0.0f, 1.0f - std::hypot (x - lampX, y - lampY) / 360.0f);
        g.setColour (Colour (0xffc4f4ea).withAlpha (0.07f + 0.2f * rng.nextFloat() + 0.4f * near * near));
        g.fillEllipse (x, y, size, size);
    }
    jellyfish (g, 560.0f, 482.0f, 17.0f, Colour (0xffb487f0), rng);
    jellyfish (g, 642.0f, 515.0f, 10.0f, Colour (0xff6fb6f2), rng);
    jellyfish (g, 432.0f, 508.0f, 8.0f, Colour (0xffee86b8), rng);
    ground (g, area, 21.0f, 9.0f, 8.0f, 2.0f, Colour (0xff021520));

    // The submarine and its beam.
    const float sx = 142.0f, sy = 505.0f;
    juce::Path beam;
    beam.startNewSubPath (sx + 30.0f, sy + 4.0f);
    beam.lineTo (sx + 235.0f, sy - 20.0f);
    beam.lineTo (sx + 235.0f, sy + 52.0f);
    beam.closeSubPath();
    g.setGradientFill ({ Colour (0xffffe6a6).withAlpha (0.42f), sx + 30.0f, sy, Colour (0xffffe6a6).withAlpha (0.0f), sx + 218.0f, sy + 8.0f, false });
    g.fillPath (beam);
    const Colour hull (0xffd99a2e);
    g.setColour (hull.darker (0.9f));
    g.fillRect (sx - 9.0f, sy - 21.0f, 17.0f, 9.0f); // its tower
    g.fillRect (sx - 2.0f, sy - 29.0f, 1.8f, 10.0f);
    g.fillRect (sx - 2.0f, sy - 29.0f, 7.0f, 1.8f);
    juce::Path tail;
    tail.addTriangle (sx - 24.0f, sy, sx - 43.0f, sy - 10.0f, sx - 43.0f, sy + 10.0f);
    g.fillPath (tail);
    g.setGradientFill (vertical ({ sx - 32.0f, sy - 14.0f, 64.0f, 28.0f }, hull, hull.darker (0.7f), hull.darker (2.4f)));
    g.fillEllipse (sx - 32.0f, sy - 14.0f, 64.0f, 28.0f);
    for (float x : { -13.0f, 1.0f, 15.0f })
    {
        glow (g, sx + x, sy - 1.0f, 8.0f, Colour (0xffffe2a0).withAlpha (0.5f));
        g.setColour (Colour (0xfffff0c4));
        g.fillEllipse (disc (sx + x, sy - 1.0f, 3.3f));
    }

    // The fish, lit from the lure.
    auto lit = [] (Colour near, Colour far) { juce::ColourGradient c (near, lampX - 12.0f, lampY + 20.0f, far, lampX + 20.0f, lampY + 185.0f, true); return c; };
    juce::Path fins;
    for (float x : { 874.0f, 887.0f, 900.0f, 912.0f }) // spines along its back
        fins.addTriangle (x, 470.0f, x + 12.0f, 474.0f, x + 15.0f, 445.0f + (x - 874.0f) * 0.45f);
    fins.startNewSubPath (928.0f, 494.0f);
    fins.cubicTo (940.0f, 480.0f, 950.0f, 470.0f, 966.0f, 466.0f);
    fins.cubicTo (956.0f, 488.0f, 957.0f, 520.0f, 968.0f, 546.0f);
    fins.cubicTo (950.0f, 540.0f, 940.0f, 530.0f, 926.0f, 520.0f);
    fins.closeSubPath();
    g.setGradientFill (lit (Colour (0xff3d8f90), Colour (0xff0a3440)));
    g.fillPath (fins);

    juce::Path mouth; // the dark inside, behind the teeth
    mouth.startNewSubPath (796.0f, 492.0f);
    mouth.quadraticTo (836.0f, 498.0f, 858.0f, 522.0f);
    mouth.quadraticTo (820.0f, 548.0f, 784.0f, 526.0f);
    mouth.closeSubPath();
    g.setColour (Colour (0xff01080d));
    g.fillPath (mouth);

    juce::Path body;
    body.startNewSubPath (794.0f, 494.0f);
    body.cubicTo (800.0f, 462.0f, 838.0f, 446.0f, 876.0f, 460.0f);
    body.cubicTo (904.0f, 469.0f, 920.0f, 482.0f, 934.0f, 496.0f);
    body.quadraticTo (940.0f, 507.0f, 932.0f, 518.0f);
    body.cubicTo (918.0f, 550.0f, 884.0f, 568.0f, 846.0f, 565.0f);
    body.cubicTo (808.0f, 562.0f, 784.0f, 546.0f, 778.0f, 518.0f);
    body.quadraticTo (812.0f, 546.0f, 856.0f, 524.0f);
    body.quadraticTo (836.0f, 499.0f, 794.0f, 494.0f);
    body.closeSubPath();
    g.setGradientFill (lit (Colour (0xff3c8c8c), Colour (0xff052430)));
    g.fillPath (body);
    {
        juce::Graphics::ScopedSaveState saved (g);
        g.reduceClipRegion (body);
        for (int i = 0; i < 70; ++i) // mottled skin
        {
            const float x = 785.0f + 150.0f * rng.nextFloat(), y = 455.0f + 110.0f * rng.nextFloat();
            g.setColour ((i % 3 == 0 ? Colour (0xff8fe6d4) : Colour (0xff021822)).withAlpha (0.13f));
            g.fillEllipse (disc (x, y, 1.0f + 2.6f * rng.nextFloat()));
        }
    }
    g.setGradientFill (lit (Colour (0xffb6fff0), Colour (0x0086f5e2)));
    g.strokePath (body, juce::PathStrokeType (1.3f));

    juce::Path teeth;
    for (auto [x, y, length] : { std::array<float, 3> { 801.0f, 495.0f, 17.0f }, { 811.0f, 496.5f, 24.0f }, { 821.0f, 499.5f, 15.0f }, { 830.0f, 503.0f, 19.0f }, { 840.0f, 509.0f, 10.0f } })
        teeth.addTriangle (x - 2.6f, y, x + 2.6f, y + 1.0f, x - 2.0f, y + length);
    for (auto [x, y, length] : { std::array<float, 3> { 785.0f, 525.0f, 21.0f }, { 795.0f, 531.0f, 27.0f }, { 806.0f, 535.0f, 19.0f }, { 817.0f, 536.5f, 24.0f }, { 829.0f, 535.0f, 15.0f }, { 840.0f, 531.5f, 11.0f } })
        teeth.addTriangle (x - 2.7f, y, x + 2.7f, y + 1.5f, x + 1.5f, y - length);
    g.setColour (Colour (0xffe4fff6).withAlpha (0.92f));
    g.fillPath (teeth);

    juce::Path fin;
    fin.startNewSubPath (882.0f, 520.0f);
    fin.cubicTo (898.0f, 514.0f, 912.0f, 520.0f, 918.0f, 534.0f);
    fin.cubicTo (904.0f, 534.0f, 892.0f, 538.0f, 884.0f, 532.0f);
    fin.closeSubPath();
    g.setColour (Colour (0xff3f9492).withAlpha (0.75f));
    g.fillPath (fin);
    g.setColour (Colour (0xff01080d));
    g.fillEllipse (disc (842.0f, 480.0f, 7.5f));
    g.setColour (Colour (0xffeafff8));
    g.fillEllipse (disc (841.0f, 479.5f, 5.0f));
    g.setColour (Colour (0xff04161f));
    g.fillEllipse (disc (842.0f, 477.5f, 2.2f));

    juce::Path stalk; // the rod that the lure hangs from
    stalk.startNewSubPath (860.0f, 456.0f);
    stalk.cubicTo (846.0f, 436.0f, 838.0f, 408.0f, 852.0f, 398.0f);
    stalk.quadraticTo (858.0f, 394.0f, lampX, lampY);
    g.setColour (Colour (0xff4fa8a2));
    g.strokePath (stalk, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    frameShade (g, area);
}

void lure (juce::Graphics& g, float x, float y)
{
    glow (g, x, y, 62.0f, Colour (0xff7df7e0).withAlpha (0.6f));
    glow (g, x, y, 26.0f, Colour (0xffd8fff4).withAlpha (0.85f));
    juce::ColourGradient bulb (Colours::white, x - 2.0f, y - 2.5f, Colour (0xff3cc9b6), x + 9.0f, y + 7.0f, true);
    bulb.addColour (0.45, Colour (0xffc9fff0));
    g.setGradientFill (bulb);
    g.fillEllipse (disc (x, y, 9.5f));
}

// ---- Caldera Forge -------------------------------------------------------------------

// The colour of hot iron, from cold at 0 to white at 1.
Colour heat (float t)
{
    juce::ColourGradient c (Colour (0xff3d1512), 0.0f, 0.0f, Colour (0xfffff4c8), 1.0f, 0.0f, false);
    c.addColour (0.2, Colour (0xff8c1d10));
    c.addColour (0.45, Colour (0xffe2401a));
    c.addColour (0.7, Colour (0xffff8e24));
    c.addColour (0.88, Colour (0xffffcf52));
    return c.getColourAtPosition (juce::jlimit (0.0f, 1.0f, t));
}

// A twelve-sided iron cap in a ring that gets hotter as it's turned up.
void ironKnob (juce::Graphics& g, float cx, float cy, float r, float a, KnobColour role)
{
    const float turned = (a / knobs::sweep + 1.0f) * 0.5f, ring = r * 0.93f, width = r * 0.14f;
    g.setColour (Colour (0xff121113));
    g.strokePath (arcOf (cx, cy, ring, knobs::angle (0.0f), knobs::angle (1.0f)), juce::PathStrokeType (width));
    if (turned > 0.005f)
    {
        g.setColour (heat (turned).withAlpha (0.16f));
        for (float spread : { 2.0f, 3.0f })
            g.strokePath (arcOf (cx, cy, ring, knobs::angle (0.0f), a), juce::PathStrokeType (width * spread));
        constexpr int pieces = 48;
        for (int i = 0; i < pieces; ++i)
        {
            const float from = (float) i / pieces, to = juce::jmin (turned, (float) (i + 1) / pieces + 0.004f);
            if (from >= turned)
                break;
            g.setColour (heat (0.16f + 0.84f * from));
            g.strokePath (arcOf (cx, cy, ring, knobs::angle (from), knobs::angle (to)), juce::PathStrokeType (width));
        }
    }

    const float cap = r * 0.8f;
    shadow (g, cx, cy + r * 0.1f, cap * 1.16f, 0.75f);
    // Drive's is red hot, and Artifacts' is blued steel.
    const Colour iron (role == KnobColour::drive ? 0xffb5321a : role == KnobColour::artifacts ? 0xff2b5fa8 : 0xff4e4b4f);
    constexpr int sides = 12;
    for (int i = 0; i < sides; ++i) // each side catches the light from above differently
    {
        const float from = a + juce::MathConstants<float>::twoPi * ((float) i - 0.5f) / sides, to = from + juce::MathConstants<float>::twoPi / sides;
        juce::Path side;
        side.startNewSubPath (around (cx, cy, cap, from));
        side.lineTo (around (cx, cy, cap, to));
        side.lineTo (around (cx, cy, cap * 0.74f, to));
        side.lineTo (around (cx, cy, cap * 0.74f, from));
        side.closeSubPath();
        const float light = std::cos ((from + to) * 0.5f + 0.5f);
        const auto shade = light > 0.0f ? iron.interpolatedWith (Colours::white, 0.34f * light) : iron.interpolatedWith (Colours::black, -0.72f * light);
        g.setColour (shade);
        g.fillPath (side);
        g.strokePath (side, juce::PathStrokeType (0.5f));
    }
    juce::ColourGradient top (iron.brighter (0.16f), cx - cap * 0.3f, cy - cap * 0.4f, iron.darker (0.75f), cx + cap * 0.5f, cy + cap * 0.7f, true);
    g.setGradientFill (top);
    g.fillEllipse (disc (cx, cy, cap * 0.755f));

    juce::Path pointer;
    pointer.startNewSubPath (around (cx, cy, cap * 0.9f, a));
    pointer.lineTo (around (cx, cy, cap * 0.34f, a));
    glowingLine (g, pointer, r * 0.11f, heat (0.72f), heat (1.0f));
}

// A crack in the panel, with lava in it.
void lavaCrack (juce::Graphics& g, Rect bar)
{
    g.setGradientFill (vertical (bar, Colour (0xff0b0909), Colour (0xff1c0d0a), Colour (0xff0b0909)));
    g.fillRoundedRectangle (bar, 4.0f);
    juce::Random rng (5);
    juce::Path crack, branches;
    const float middle = bar.getCentreY();
    float x = bar.getX() + 10.0f, y = middle;
    crack.startNewSubPath (x, y);
    while (x < bar.getRight() - 34.0f)
    {
        x += 7.0f + 13.0f * rng.nextFloat();
        y = middle + 9.0f * (rng.nextFloat() - 0.5f);
        crack.lineTo (x, y);
        if (rng.nextFloat() < 0.42f)
        {
            const float way = rng.nextBool() ? 1.0f : -1.0f;
            branches.startNewSubPath (x, y);
            branches.lineTo (x + 5.0f + 6.0f * rng.nextFloat(), middle + way * (5.0f + 2.0f * rng.nextFloat()));
            branches.lineTo (x + 13.0f + 8.0f * rng.nextFloat(), middle + way * 9.0f);
        }
    }
    crack.lineTo (bar.getRight() - 10.0f, middle);
    juce::Graphics::ScopedSaveState saved (g);
    juce::Path inside;
    inside.addRoundedRectangle (bar, 4.0f);
    g.reduceClipRegion (inside);
    glowingLine (g, branches, 1.2f, Colour (0xffd8401a), Colour (0xffff9a34));
    glowingLine (g, crack, 3.2f, Colour (0xffff6a1c), Colour (0xffffe08a));
    g.setColour (Colours::black.withAlpha (0.6f));
    g.drawRoundedRectangle (bar.reduced (0.5f), 4.0f, 1.0f);
}

// A volcano at night, whose crater is the pilot light. Its lava runs down to a smithy.
void volcano (juce::Graphics& g, Rect area)
{
    g.setGradientFill (vertical (area, Colour (0xff150b12), Colour (0xff3b1318), Colour (0xff9c3a16)));
    g.fillRect (area);
    glow (g, lampX, lampY + 10.0f, 380.0f, Colour (0xffff5a1c).withAlpha (0.5f));

    juce::Random rng (29);
    for (int i = 0; i < 46; ++i) // ash, blown to the left and lit from below
    {
        const float along = rng.nextFloat(), x = lampX - 20.0f - 640.0f * along, y = area.getY() + 6.0f + 50.0f * rng.nextFloat() * (0.4f + along), size = 26.0f + 62.0f * rng.nextFloat() * (0.3f + along);
        g.setGradientFill ({ Colour (0xff1a0d12).withAlpha (0.3f), x, y, Colour (0xff1a0d12).withAlpha (0.0f), x + size, y, true });
        g.fillEllipse (disc (x, y, size));
        glow (g, x + 6.0f, y + size * 0.45f, size * 0.55f, Colour (0xffd2461c).withAlpha (0.07f * (1.3f - along)));
    }

    ground (g, area, 52.0f, 17.0f, 13.0f, 1.0f, Colour (0xff43161a));
    ground (g, area, 36.0f, 12.0f, 10.0f, 4.0f, Colour (0xff2b1015));

    const float rim = lampY + 13.0f, foot = area.getBottom();
    juce::Path mountain;
    mountain.startNewSubPath (lampX - 330.0f, foot);
    mountain.cubicTo (lampX - 170.0f, foot - 22.0f, lampX - 72.0f, rim + 78.0f, lampX - 21.0f, rim);
    mountain.lineTo (lampX - 9.0f, rim + 5.0f);
    mountain.lineTo (lampX + 6.0f, rim + 2.0f);
    mountain.lineTo (lampX + 20.0f, rim + 1.0f);
    mountain.cubicTo (lampX + 48.0f, rim + 50.0f, lampX + 84.0f, rim + 92.0f, area.getRight() + 4.0f, rim + 112.0f);
    mountain.lineTo (area.getRight() + 4.0f, foot);
    mountain.closeSubPath();
    g.setGradientFill ({ Colour (0xff5b2420), lampX, rim, Colour (0xff120a0d), lampX - 30.0f, rim + 140.0f, true });
    g.fillPath (mountain);
    {
        juce::Graphics::ScopedSaveState saved (g);
        g.reduceClipRegion (mountain);
        for (int i = 0; i < 46; ++i) // gullies
        {
            const float way = rng.nextFloat() * 2.0f - 1.0f, start = rim + 4.0f + 60.0f * rng.nextFloat(), length = 30.0f + 70.0f * rng.nextFloat(), x = lampX + way * (16.0f + (start - rim) * 0.9f);
            juce::Path gully;
            gully.startNewSubPath (x, start);
            gully.quadraticTo (x + way * length * 0.35f, start + length * 0.6f, x + way * length * 0.95f, start + length);
            g.setColour ((i % 2 == 0 ? Colour (0xff060305) : Colour (0xff8c3a26)).withAlpha (i % 2 == 0 ? 0.45f : 0.16f));
            g.strokePath (gully, juce::PathStrokeType (1.0f + 1.4f * rng.nextFloat()));
        }
    }

    auto flow = [] (std::initializer_list<juce::Point<float>> points)
    {
        juce::Path p;
        const auto* at = points.begin();
        p.startNewSubPath (*at++);
        for (; at + 2 < points.end() + 1 && at + 1 < points.end(); at += 2)
            p.quadraticTo (at[0], at[1]);
        return p;
    };
    const Colour lava (0xffff5a18), hottest (0xffffd873);
    glowingLine (g, flow ({ { lampX + 6.0f, rim + 3.0f }, { lampX + 9.0f, rim + 28.0f }, { lampX + 27.0f, rim + 50.0f }, { lampX + 38.0f, rim + 66.0f }, { lampX + 34.0f, rim + 92.0f } }), 2.6f, lava, hottest);
    glowingLine (g, flow ({ { lampX - 30.0f, rim + 62.0f }, { lampX - 52.0f, rim + 84.0f }, { lampX - 92.0f, rim + 100.0f } }), 2.0f, lava, hottest);
    auto river = flow ({ { lampX - 6.0f, rim + 4.0f }, { lampX - 4.0f, rim + 34.0f }, { lampX - 26.0f, rim + 56.0f }, { lampX - 46.0f, rim + 82.0f }, { lampX - 42.0f, rim + 108.0f },
            { lampX - 40.0f, rim + 134.0f }, { lampX - 120.0f, rim + 138.0f } });

    // The plain in front, and the river across it.
    ground (g, area, 17.0f, 5.0f, 7.0f, 0.5f, juce::ColourGradient (Colour (0xff0d0709), 0.0f, 0.0f, Colour (0xff1c0c0d), area.getRight(), 0.0f, false));
    river.cubicTo (lampX - 200.0f, rim + 142.0f, lampX - 250.0f, rim + 158.0f, lampX - 360.0f, rim + 154.0f);
    river.cubicTo (lampX - 470.0f, rim + 150.0f, lampX - 540.0f, rim + 163.0f, lampX - 636.0f, rim + 156.0f);
    glowingLine (g, river, 4.4f, lava, hottest);

    // The smithy: its door, its chimney and the anvil outside.
    const Colour dark (0xff080406);
    const float hx = 168.0f, hy = rim + 156.0f;
    glow (g, hx + 8.0f, hy - 14.0f, 74.0f, Colour (0xffff7a28).withAlpha (0.42f));
    g.setColour (dark);
    g.fillRect (hx - 30.0f, hy - 27.0f, 56.0f, 30.0f);
    juce::Path roof;
    roof.addQuadrilateral (hx - 38.0f, hy - 25.0f, hx - 21.0f, hy - 47.0f, hx + 17.0f, hy - 47.0f, hx + 34.0f, hy - 25.0f);
    g.fillPath (roof);
    g.fillRect (hx - 22.0f, hy - 68.0f, 12.0f, 28.0f);
    g.fillRect (hx - 24.0f, hy - 70.0f, 16.0f, 4.0f);
    g.setGradientFill ({ Colour (0xffffe08a), hx + 9.0f, hy - 4.0f, Colour (0xffff6a1c), hx + 9.0f, hy - 20.0f, false });
    g.fillRoundedRectangle (hx + 1.0f, hy - 20.0f, 16.0f, 23.0f, 5.0f);
    juce::Path anvil;
    anvil.addQuadrilateral (hx + 41.0f, hy - 11.0f, hx + 66.0f, hy - 11.0f, hx + 60.0f, hy - 6.0f, hx + 49.0f, hy - 6.0f);
    anvil.addRectangle (hx + 52.0f, hy - 7.0f, 7.0f, 6.0f);
    anvil.addRectangle (hx + 48.0f, hy - 2.0f, 15.0f, 5.0f);
    g.setColour (dark);
    g.fillPath (anvil);

    for (int i = 0; i < 110; ++i) // embers, from the crater and, a few, from the chimney
    {
        const bool smithy = i % 7 == 0;
        const float far = rng.nextFloat() * rng.nextFloat(), x = smithy ? hx - 16.0f - 42.0f * far + 14.0f * rng.nextFloat() : lampX + 40.0f - 560.0f * far * rng.nextFloat() - 60.0f * rng.nextFloat();
        const float y = smithy ? hy - 72.0f - 34.0f * far : area.getY() + 6.0f + 130.0f * rng.nextFloat();
        const float size = 0.5f + 1.1f * rng.nextFloat();
        g.setColour (heat (0.5f + 0.45f * rng.nextFloat()).withAlpha (0.4f + 0.55f * rng.nextFloat()));
        g.fillEllipse (disc (x, y, size));
    }
    frameShade (g, area);
}

void crater (juce::Graphics& g, float x, float y)
{
    glow (g, x, y + 4.0f, 70.0f, Colour (0xffff6a1e).withAlpha (0.7f));
    juce::ColourGradient melt (Colour (0xfffffbe4), x, y + 2.0f, Colour (0xffd63a10), x + 14.0f, y + 2.0f, true);
    melt.addColour (0.35, Colour (0xffffdc70));
    melt.addColour (0.7, Colour (0xffff8422));
    g.setGradientFill (melt);
    g.fillEllipse (disc (x, y, 13.0f));
}

// ---- Vacancy Motel -------------------------------------------------------------------

// A scalloped cap like a hubcap's, in a neon tube that's lit as far as the knob is turned.
void neonKnob (juce::Graphics& g, float cx, float cy, float r, float a, KnobColour role)
{
    const Colour neon (role == KnobColour::drive ? 0xffff5a2c : role == KnobColour::artifacts ? 0xff2f8cff : 0xffff3d8b);
    const float ring = r * 0.95f, width = r * 0.1f;
    g.setColour (Colour (0xffc9ab9c)); // the tube, unlit
    g.strokePath (arcOf (cx, cy, ring, knobs::angle (0.0f), knobs::angle (1.0f)), juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    if (a > knobs::angle (0.0f) + 0.01f)
        glowingLine (g, arcOf (cx, cy, ring, knobs::angle (0.0f), a), width, neon, Colour (0xffffe3ee));

    const float cap = r * 0.8f;
    shadow (g, cx, cy + r * 0.1f, cap * 1.14f, 0.5f);
    const Colour enamel (role == KnobColour::drive ? 0xffd8402a : role == KnobColour::artifacts ? 0xff2763bd : 0xff1f8f92);
    juce::Path edge;
    constexpr int steps = 180;
    for (int i = 0; i < steps; ++i)
    {
        const float turn = juce::MathConstants<float>::twoPi * (float) i / steps;
        const auto p = around (cx, cy, cap * (0.965f + 0.035f * std::cos (12.0f * turn)), a + turn);
        i == 0 ? edge.startNewSubPath (p) : edge.lineTo (p);
    }
    edge.closeSubPath();
    g.setGradientFill ({ enamel.brighter (0.45f), cx, cy - cap, enamel.darker (0.8f), cx, cy + cap, false });
    g.fillPath (edge);
    g.setColour (enamel.darker (1.4f));
    g.strokePath (edge, juce::PathStrokeType (1.0f));
    const auto chromed = disc (cx, cy, cap * 0.5f);
    g.setGradientFill (chrome (chromed));
    g.fillEllipse (chromed);
    juce::ColourGradient dome (enamel.brighter (0.35f), cx - cap * 0.12f, cy - cap * 0.18f, enamel.darker (0.45f), cx + cap * 0.3f, cy + cap * 0.35f, true);
    g.setGradientFill (dome);
    g.fillEllipse (disc (cx, cy, cap * 0.4f));

    juce::Path pointer;
    pointer.startNewSubPath (around (cx, cy, cap * 0.86f, a));
    pointer.lineTo (around (cx, cy, cap * 0.3f, a));
    g.setColour (enamel.darker (1.6f).withAlpha (0.6f));
    g.strokePath (pointer, juce::PathStrokeType (r * 0.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (Colour (0xfffff8e8));
    g.strokePath (pointer, juce::PathStrokeType (r * 0.12f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

// The road there, from above the verge, with one car on it.
void highway (juce::Graphics& g, Rect bar)
{
    g.setGradientFill (vertical (bar, Colour (0xff43383f), Colour (0xff352c34), Colour (0xff2a2229)));
    g.fillRoundedRectangle (bar, 4.0f);
    g.setColour (Colour (0xfff6ead0).withAlpha (0.75f));
    g.fillRect (bar.getX() + 6.0f, bar.getY() + 3.0f, bar.getWidth() - 12.0f, 1.1f);
    g.fillRect (bar.getX() + 6.0f, bar.getBottom() - 4.1f, bar.getWidth() - 12.0f, 1.1f);
    g.setColour (Colour (0xffffc23c));
    for (float x = bar.getX() + 14.0f; x < bar.getRight() - 20.0f; x += 30.0f)
        g.fillRect (x, bar.getCentreY() - 1.0f, 17.0f, 2.0f);

    const float x = bar.getX() + bar.getWidth() * 0.7f, y = bar.getCentreY() + 5.6f; // wheels on the near side
    juce::Path beams;
    beams.startNewSubPath (x + 24.0f, y - 6.0f);
    beams.lineTo (x + 104.0f, y - 12.0f);
    beams.lineTo (x + 104.0f, y + 3.0f);
    beams.closeSubPath();
    g.setGradientFill ({ Colour (0xfffff0b8).withAlpha (0.65f), x + 24.0f, y, Colour (0xfffff0b8).withAlpha (0.0f), x + 104.0f, y, false });
    g.fillPath (beams);
    juce::Path car; // fins at the back
    car.startNewSubPath (x - 27.0f, y - 11.0f);
    car.lineTo (x - 15.0f, y - 9.0f);
    car.quadraticTo (x - 10.0f, y - 15.5f, x - 3.0f, y - 15.5f);
    car.lineTo (x + 4.0f, y - 15.5f);
    car.quadraticTo (x + 8.0f, y - 14.0f, x + 11.0f, y - 9.0f);
    car.quadraticTo (x + 23.0f, y - 8.5f, x + 25.0f, y - 5.0f);
    car.lineTo (x + 25.0f, y - 1.5f);
    car.lineTo (x - 26.0f, y - 1.5f);
    car.closeSubPath();
    g.setColour (Colour (0xffff6f91));
    g.fillPath (car);
    juce::Path glass;
    glass.addQuadrilateral (x - 12.0f, y - 9.3f, x - 7.0f, y - 14.0f, x + 3.0f, y - 14.0f, x + 7.6f, y - 9.3f);
    g.setColour (Colour (0xff23323f));
    g.fillPath (glass);
    g.setColour (Colour (0xfffdf4e2));
    g.fillRect (x - 26.0f, y - 5.4f, 50.0f, 1.1f);
    glow (g, x - 27.0f, y - 7.0f, 7.0f, Colour (0xffff2a2a).withAlpha (0.9f));
    for (float wheel : { -16.0f, 15.0f })
    {
        g.setColour (Colour (0xff141014));
        g.fillEllipse (disc (x + wheel, y - 1.0f, 3.9f));
        g.setColour (Colour (0xffeceae4));
        g.fillEllipse (disc (x + wheel, y - 1.0f, 1.8f));
    }
}

void cactus (juce::Graphics& g, float x, float foot, float height)
{
    const juce::PathStrokeType stem (height * 0.17f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), arm (height * 0.12f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    juce::Path p, arms;
    p.startNewSubPath (x, foot);
    p.lineTo (x, foot - height);
    for (auto [way, from, up] : { std::array<float, 3> { -1.0f, 0.38f, 0.74f }, { 1.0f, 0.5f, 0.88f } })
    {
        arms.startNewSubPath (x, foot - height * from);
        arms.lineTo (x + way * height * 0.24f, foot - height * from);
        arms.lineTo (x + way * height * 0.24f, foot - height * up);
    }
    g.strokePath (p, stem);
    g.strokePath (arms, arm);
}

// Dusk in the desert, by a motel with rooms free.
void motel (juce::Graphics& g, Rect area)
{
    juce::ColourGradient dusk (Colour (0xff231848), 0.0f, area.getY(), Colour (0xffffc06a), 0.0f, area.getBottom() - 20.0f, false);
    dusk.addColour (0.3, Colour (0xff5b2668));
    dusk.addColour (0.58, Colour (0xffc2476f));
    dusk.addColour (0.8, Colour (0xfff9835a));
    g.setGradientFill (dusk);
    g.fillRect (area);

    juce::Random rng (17);
    for (int i = 0; i < 70; ++i)
    {
        const float x = area.getX() + area.getWidth() * rng.nextFloat(), y = area.getY() + 76.0f * rng.nextFloat() * rng.nextFloat() + 2.0f, size = 0.7f + 1.1f * rng.nextFloat();
        g.setColour (Colour (0xfffff3dc).withAlpha (0.3f + 0.5f * rng.nextFloat()));
        g.fillEllipse (x, y, size, size);
    }

    const float horizon = area.getBottom() - 26.0f, sunX = 420.0f, sunY = horizon - 26.0f, sunR = 52.0f;
    glow (g, sunX, sunY, 190.0f, Colour (0xffffd07a).withAlpha (0.55f));
    {
        juce::Graphics::ScopedSaveState saved (g);
        for (int i = 0; i < 6; ++i) // bands of haze across it, thicker lower down
        {
            const float y = sunY - 12.0f + 11.0f * (float) i;
            g.excludeClipRegion (Rect (sunX - 60.0f, y, 120.0f, 1.0f + 1.0f * (float) i).toNearestInt());
        }
        g.setGradientFill ({ Colour (0xfffff0a8), sunX, sunY - sunR, Colour (0xffff5d73), sunX, sunY + sunR * 0.7f, false });
        g.fillEllipse (disc (sunX, sunY, sunR));
    }

    auto mesa = [&] (float x, float width, float height, Colour colour)
    {
        juce::Path p;
        p.startNewSubPath (x - width * 0.5f - height * 0.9f, horizon + 4.0f);
        p.lineTo (x - width * 0.5f - height * 0.22f, horizon - height * 0.48f);
        p.lineTo (x - width * 0.5f, horizon - height);
        p.lineTo (x - width * 0.12f, horizon - height * 0.96f);
        p.lineTo (x - width * 0.08f, horizon - height * 1.05f);
        p.lineTo (x + width * 0.5f, horizon - height);
        p.lineTo (x + width * 0.5f + height * 0.2f, horizon - height * 0.5f);
        p.lineTo (x + width * 0.5f + height * 0.95f, horizon + 4.0f);
        p.closeSubPath();
        g.setGradientFill ({ colour, 0.0f, horizon - height, colour.interpolatedWith (Colour (0xffffa066), 0.35f), 0.0f, horizon + 4.0f, false });
        g.fillPath (p);
    };
    mesa (250.0f, 120.0f, 50.0f, Colour (0xff8f3a68));
    mesa (610.0f, 84.0f, 42.0f, Colour (0xff943d68));
    mesa (965.0f, 130.0f, 58.0f, Colour (0xff8a3867));
    mesa (110.0f, 90.0f, 72.0f, Colour (0xff5f2655));
    mesa (722.0f, 46.0f, 64.0f, Colour (0xff682a58));

    const Colour dark (0xff1d0d28);
    ground (g, area, 25.0f, 2.5f, 9.0f, 0.0f, juce::ColourGradient (Colour (0xff4a1d45), 0.0f, horizon, dark, 0.0f, area.getBottom(), false));

    g.setColour (dark); // telephone poles, going away
    std::array<juce::Point<float>, 5> tops;
    for (size_t i = 0; i < tops.size(); ++i)
    {
        const float t = std::pow (0.66f, (float) i), x = 418.0f - 402.0f * t, height = 92.0f * t, foot = horizon + 20.0f * t;
        tops[i] = { x, foot - height };
        g.fillRect (x - 1.6f * t, foot - height, 3.2f * t, height);
        g.fillRect (x - 13.0f * t, foot - height + 7.0f * t, 26.0f * t, 2.2f * t);
    }
    for (size_t i = 0; i + 1 < tops.size(); ++i)
        for (float side : { -1.0f, 1.0f })
        {
            const float a = std::pow (0.66f, (float) i), b = a * 0.66f;
            const juce::Point<float> from (tops[i].x + side * 12.0f * a, tops[i].y + 7.0f * a), to (tops[i + 1].x + side * 12.0f * b, tops[i + 1].y + 7.0f * b);
            juce::Path wire;
            wire.startNewSubPath (from);
            wire.quadraticTo ((from + to) * 0.5f + juce::Point<float> (0.0f, 15.0f * a), to);
            g.strokePath (wire, juce::PathStrokeType (0.9f));
        }
    cactus (g, 532.0f, horizon + 12.0f, 46.0f);
    cactus (g, 480.0f, horizon + 4.0f, 22.0f);
    cactus (g, 952.0f, horizon + 15.0f, 52.0f);

    // The motel: a long roof over a row of doors and windows, one of them taken.
    const float left = 592.0f, right = 800.0f, foot = horizon + 13.0f, eaves = foot - 32.0f;
    g.setColour (Colour (0xff3a1a40));
    g.fillRect (left + 6.0f, eaves, right - left - 12.0f, foot - eaves);
    for (int i = 0; i < 5; ++i)
    {
        const float x = left + 15.0f + 38.0f * (float) i;
        const bool lights = i != 2;
        g.setColour (i % 2 == 0 ? Colour (0xff27a3a0) : Colour (0xffe8567c));
        g.fillRect (x, foot - 23.0f, 9.5f, 23.0f);
        if (lights)
            glow (g, x + 19.5f, foot - 16.0f, 22.0f, Colour (0xffffc768).withAlpha (0.45f));
        g.setColour (lights ? Colour (0xffffdb8c) : Colour (0xff22102c));
        g.fillRect (x + 13.0f, foot - 22.0f, 13.0f, 11.0f);
        g.setColour (Colour (0xff3a1a40));
        g.fillRect (x + 19.0f, foot - 22.0f, 1.0f, 11.0f);
    }
    g.setColour (dark);
    juce::Path roof;
    roof.addQuadrilateral (left - 8.0f, eaves + 2.0f, left + 2.0f, eaves - 8.0f, right + 8.0f, eaves - 8.0f, right + 2.0f, eaves + 2.0f);
    g.fillPath (roof);
    juce::Path tube;
    tube.startNewSubPath (left - 4.0f, eaves + 0.5f);
    tube.lineTo (right, eaves + 0.5f);
    glowingLine (g, tube, 1.5f, Colour (0xff3fe0d0), Colour (0xffe6fffb));

    // Its sign, up to the star on top, which is the pilot light.
    g.setColour (dark);
    g.fillRect (lampX - 21.0f, lampY + 20.0f, 5.0f, foot - lampY - 18.0f);
    g.fillRect (lampX + 16.0f, lampY + 20.0f, 5.0f, foot - lampY - 18.0f);
    g.fillRect (lampX - 1.5f, lampY, 3.0f, 26.0f);
    glow (g, lampX, lampY + 50.0f, 125.0f, Colour (0xffff3d8b).withAlpha (0.3f));
    const Rect board (lampX - 66.0f, lampY + 25.0f, 132.0f, 48.0f), box (lampX - 46.0f, lampY + 80.0f, 92.0f, 23.0f);
    juce::Path arrow; // sweeps round the board and points at the doors
    arrow.startNewSubPath (board.getRight() - 6.0f, board.getY() - 7.0f);
    arrow.cubicTo (board.getRight() + 34.0f, board.getY() + 4.0f, board.getRight() + 26.0f, box.getBottom() + 22.0f, board.getCentreX(), box.getBottom() + 17.0f);
    arrow.lineTo (board.getX() + 12.0f, box.getBottom() + 13.0f);
    juce::Path head;
    head.startNewSubPath (board.getX() + 23.0f, box.getBottom() + 4.0f);
    head.lineTo (board.getX() + 10.0f, box.getBottom() + 13.0f);
    head.lineTo (board.getX() + 22.0f, box.getBottom() + 23.0f);
    for (const auto* p : { &arrow, &head })
    {
        g.setColour (dark);
        g.strokePath (*p, juce::PathStrokeType (8.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    for (const auto* p : { &arrow, &head })
        glowingLine (g, *p, 2.2f, Colour (0xffffa92e), Colour (0xfffff3c4));

    for (const auto& r : { board, box })
    {
        g.setGradientFill (vertical (r, Colour (0xff33174a), Colour (0xff27103a), Colour (0xff1b0a2a)));
        g.fillRoundedRectangle (r, 7.0f);
    }
    juce::Path frame;
    frame.addRoundedRectangle (board.reduced (3.5f), 5.0f);
    glowingLine (g, frame, 1.3f, Colour (0xff3fe0d0), Colour (0xffe6fffb));
    auto neon = [&] (const juce::String& text, const juce::Font& font, Rect r, float width, Colour colour)
    {
        juce::GlyphArrangement glyphs;
        glyphs.addFittedText (font, text, r.getX(), r.getY(), r.getWidth(), r.getHeight(), juce::Justification::centred, 1);
        juce::Path p;
        glyphs.createPath (p);
        for (float spread : { 6.0f, 3.5f })
        {
            g.setColour (colour.withAlpha (0.2f));
            g.strokePath (p, juce::PathStrokeType (width * spread, juce::PathStrokeType::curved));
        }
        g.setColour (colour);
        g.strokePath (p, juce::PathStrokeType (width, juce::PathStrokeType::curved));
        g.setColour (colour.interpolatedWith (Colours::white, 0.8f));
        g.fillPath (p);
    };
    neon ("MOTEL", futura (33.0f, "Medium").withExtraKerningFactor (0.05f), board, 1.4f, Colour (0xffff3d8b));
    neon ("VACANCY", futura (15.0f, "Medium").withExtraKerningFactor (0.1f), box, 0.8f, Colour (0xff48e88a));
    frameShade (g, area);
}

void starLight (juce::Graphics& g, float x, float y)
{
    glow (g, x, y, 48.0f, Colour (0xffffb43a).withAlpha (0.6f));
    juce::Path star;
    star.addStar ({ x, y }, 8, 7.0f, 19.0f, 0.0f);
    g.setGradientFill (chrome (disc (x, y, 18.0f)));
    g.fillPath (star);
    g.setColour (Colour (0xff3a1a40).withAlpha (0.6f));
    g.strokePath (star, juce::PathStrokeType (0.8f));
    juce::ColourGradient bulb (Colour (0xfffffbe2), x - 1.5f, y - 2.0f, Colour (0xffef6a12), x + 8.0f, y + 5.0f, true);
    bulb.addColour (0.5, Colour (0xffffcf52));
    g.setGradientFill (bulb);
    g.fillEllipse (disc (x, y, 7.5f));
}

// ---- All of them ---------------------------------------------------------------------

juce::Font plainFutura (float size) { return futura (size, "Medium"); }
juce::Font wideFutura (float size) { return futura (size, "Medium").withExtraKerningFactor (0.05f); }
juce::Font engraved (float size) { return copperplate (size); }
juce::Font signwriting (float size) { return brush (size * 1.6f); }
juce::Font signLabels (float size) { return rounded (size * 0.94f); }
} // namespace

const Scene* sceneFor (lvas::AmpLookType type) noexcept
{
    using C = juce::Colour;
    static const Scene skywave { C (0xff1c4a52), C (0xfff6efdc), C (0xff12343d),
                                 C (0xff0e2a33), C (0xff1d4a54), C (0xff2a5f6a), C (0xff12343d),
                                 C (0xffc8472e), C (0xff8fe0c0), C (0xff0a222b),
                                 { C (0xffeaf6ef), C (0xffb4d2c6), C (0xff7fa79b) }, { C (0xffe6f3ec), C (0xffdaece3), C (0xffcbe1d7) }, // pale mint
                                 plainFutura, plainFutura, nightSky, tuningDial, skyKnob, drawLamp };
    static const Scene hadal { C (0xff12303d), C (0xffe2f6ef), C (0xffd8f0ea),
                               C (0xff041c28), C (0xff0d3a4a), C (0xff175265), C (0xff04202d),
                               C (0xff1c7f86), C (0xff86f5e2), C (0xff031520),
                               { C (0xffecd093), C (0xffb0864a), C (0xff65461f) }, { C (0xff1d5869), C (0xff113c4c), C (0xff082431) }, // darker with depth
                               wideFutura, wideFutura, trench, depthGauge, portholeKnob, lure };
    static const Scene caldera { C (0xff33292a), C (0xfffbe6cb), C (0xfff3dcc0),
                                 C (0xff170e0f), C (0xff3b1c16), C (0xff5c2818), C (0xff120c0d),
                                 C (0xffb83c16), C (0xffff8a2e), C (0xff140b0c),
                                 { C (0xff8f837d), C (0xff514846), C (0xff272121) }, { C (0xff454347), C (0xff343236), C (0xff232125) }, // iron
                                 engraved, engraved, volcano, lavaCrack, ironKnob, crater };
    static const Scene vacancy { C (0xff2b8586), C (0xfffff0d8), C (0xff4a1f45),
                                 C (0xff27103a), C (0xff482058), C (0xff63306f), C (0xff3a1a48),
                                 C (0xffd6366f), C (0xffff6fa5), C (0xff1e0d2c),
                                 { C (0xfffafaf7), C (0xffc3c6c9), C (0xff85898f) }, { C (0xfffcf3df), C (0xfff6e7cb), C (0xffead5b2) }, // cream
                                 signwriting, signLabels, motel, highway, neonKnob, starLight };
    switch (type)
    {
        case lvas::AmpLookType::skywavePanel:    return &skywave;
        case lvas::AmpLookType::hadalPanel:      return &hadal;
        case lvas::AmpLookType::calderaPanel:    return &caldera;
        case lvas::AmpLookType::vacancyPanel:    return &vacancy;
        case lvas::AmpLookType::substationPanel: return &substationScene();
        case lvas::AmpLookType::rollerrinkPanel: return &rollerRinkScene();
        case lvas::AmpLookType::henhousePanel:   return &henHouseScene();
        case lvas::AmpLookType::seancePanel:     return &seanceScene();
        case lvas::AmpLookType::satellitePanel:  return &satelliteScene();
        case lvas::AmpLookType::insertcoinPanel: return &insertCoinScene();
        // The real amps.
        case lvas::AmpLookType::voxPanel:    case lvas::AmpLookType::voxGreyPanel: case lvas::AmpLookType::fenderPanel: case lvas::AmpLookType::blackPanel:
        case lvas::AmpLookType::mesaPanel:   case lvas::AmpLookType::hotRodPanel:  case lvas::AmpLookType::rackPanel:   case lvas::AmpLookType::jazzPanel:
        case lvas::AmpLookType::plexiPanel:  case lvas::AmpLookType::goldPanel:    case lvas::AmpLookType::jcmPanel:    case lvas::AmpLookType::hiwattPanel:
        case lvas::AmpLookType::orangePanel: case lvas::AmpLookType::kruegerPanel: break;
    }
    return nullptr;
}
