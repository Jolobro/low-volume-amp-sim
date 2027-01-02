#include "Scenes.h"
#include "LookTools.h"
#include <cstring>
#include <map>

// The made-up amps for no kind of music in particular.
namespace
{
using namespace lookTools;
constexpr float twoPi = juce::MathConstants<float>::twoPi;

// ---- Whispering Parlour ------------------------------------------------------------------

// A crystal ball in a brass ring, with something moving in it.
void crystalKnob (juce::Graphics& g, float cx, float cy, float r, float a, KnobColour role)
{
    const Colour mist (role == KnobColour::drive ? 0xffff5a3c : role == KnobColour::artifacts ? 0xff4f95ff : 0xffb98cff);
    const float ring = r * 0.97f, ball = r * 0.79f;
    shadow (g, cx, cy + r * 0.1f, ring * 1.15f, 0.75f);
    g.setGradientFill (vertical (disc (cx, cy, ring), Colour (0xfff3d68c), Colour (0xffa87a32), Colour (0xff543611)));
    g.fillEllipse (disc (cx, cy, ring));
    for (int i = 0; i < 20; ++i) // beading
    {
        const auto p = around (cx, cy, (ring + ball) * 0.5f, a + twoPi * (float) i / 20.0f);
        g.setColour (Colour (0xff4a2f0e));
        g.fillEllipse (disc (p.x + 0.3f, p.y + 0.4f, r * 0.058f));
        g.setColour (Colour (0xffffe9b4));
        g.fillEllipse (disc (p.x, p.y, r * 0.04f));
    }
    g.setColour (Colour (0xff2a1506));
    g.fillEllipse (disc (cx, cy, ball + r * 0.03f));
    juce::ColourGradient glass (mist.darker (0.9f), cx, cy + ball * 0.25f, Colour (0xff120618), cx, cy + ball * 1.15f, true);
    g.setGradientFill (glass);
    g.fillEllipse (disc (cx, cy, ball));
    {
        juce::Graphics::ScopedSaveState saved (g);
        juce::Path inside;
        inside.addEllipse (disc (cx, cy, ball));
        g.reduceClipRegion (inside);
        for (int i = 0; i < 5; ++i) // it swirls as it's turned
        {
            const auto p = around (cx, cy, ball * (0.34f + 0.06f * (float) i), a * 1.6f + 1.35f * (float) i);
            glow (g, p.x, p.y, ball * 0.56f, mist.brighter (0.3f).withAlpha (0.36f));
        }
    }
    juce::Path pointer;
    pointer.startNewSubPath (around (cx, cy, ball * 0.9f, a));
    pointer.lineTo (around (cx, cy, ball * 0.3f, a));
    glowingLine (g, pointer, r * 0.085f, mist.brighter (0.5f), Colours::white);
    g.setColour (Colours::white.withAlpha (0.55f));
    g.fillEllipse (cx - ball * 0.56f, cy - ball * 0.68f, ball * 0.4f, ball * 0.25f);
    g.setColour (Colours::white.withAlpha (0.18f));
    g.strokePath (arcOf (cx, cy, ball * 0.88f, 2.2f, 3.6f), juce::PathStrokeType (r * 0.05f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

// A spirit board's letters, with the pointer resting on one.
void spiritBoard (juce::Graphics& g, Rect bar)
{
    juce::ColourGradient wood (Colour (0xff8a5a2c), bar.getX(), 0.0f, Colour (0xff8a5a2c), bar.getRight(), 0.0f, false);
    wood.addColour (0.5, Colour (0xffd9ab62));
    g.setGradientFill (wood);
    g.fillRoundedRectangle (bar, 4.0f);
    juce::Random rng (13);
    for (int i = 0; i < 60; ++i) // grain
    {
        g.setColour (Colour (0xff4a2a10).withAlpha (0.06f + 0.14f * rng.nextFloat()));
        g.fillRect (bar.getX() + bar.getWidth() * 0.8f * rng.nextFloat(), bar.getY() + 1.0f + (bar.getHeight() - 2.0f) * rng.nextFloat(), 60.0f + 180.0f * rng.nextFloat(), 0.6f);
    }
    g.setColour (Colour (0xff2c1608));
    g.drawRoundedRectangle (bar.reduced (1.5f), 3.0f, 0.9f);
    g.setFont (georgia (15.0f));
    g.drawText ("YES", bar.withWidth (64.0f), juce::Justification::centred, false);
    g.drawText ("NO", bar.withLeft (bar.getRight() - 60.0f), juce::Justification::centred, false);
    const float from = bar.getX() + 84.0f, step = (bar.getWidth() - 164.0f) / 25.0f;
    const int chosen = 18;
    for (int i = 0; i < 26; ++i)
        g.drawText (juce::String::charToString ((juce::juce_wchar) ('A' + i)), Rect (from + step * (float) i - 10.0f, bar.getY(), 20.0f, bar.getHeight()), juce::Justification::centred, false);

    const float x = from + step * (float) chosen, y = bar.getCentreY();
    juce::Path heart; // the planchette, pointing up, with a window in it
    heart.startNewSubPath (x, y - 17.0f);
    heart.cubicTo (x + 9.0f, y - 7.0f, x + 24.0f, y - 2.0f, x + 20.0f, y + 9.0f);
    heart.cubicTo (x + 16.0f, y + 17.0f, x + 5.0f, y + 14.0f, x, y + 10.5f);
    heart.cubicTo (x - 5.0f, y + 14.0f, x - 16.0f, y + 17.0f, x - 20.0f, y + 9.0f);
    heart.cubicTo (x - 24.0f, y - 2.0f, x - 9.0f, y - 7.0f, x, y - 17.0f);
    heart.closeSubPath();
    heart.addEllipse (disc (x, y, 8.6f));
    heart.setUsingNonZeroWinding (false);
    g.setColour (Colours::black.withAlpha (0.4f));
    g.fillPath (heart, juce::AffineTransform::translation (1.5f, 2.5f));
    g.setGradientFill ({ Colour (0xfff6ead0), x, y - 17.0f, Colour (0xffbfa77c), x, y + 15.0f, false });
    g.fillPath (heart);
    g.setColour (Colour (0xff5a3a18));
    g.strokePath (heart, juce::PathStrokeType (0.9f));
}

void ghost (juce::Graphics& g, float x, float y, float size, float lean, float strength)
{
    juce::Path p; // a veil, trailing off to one side
    p.startNewSubPath (x - 0.42f * size, y + 0.1f * size);
    p.cubicTo (x - 0.46f * size, y - 0.62f * size, x + 0.46f * size, y - 0.62f * size, x + 0.42f * size, y + 0.1f * size);
    p.cubicTo (x + 0.66f * size, y + 0.16f * size, x + 0.7f * size, y + 0.42f * size, x + 0.5f * size, y + 0.5f * size);
    p.cubicTo (x + (0.44f + 0.3f * lean) * size, y + 0.9f * size, x + (0.2f + 0.7f * lean) * size, y + 1.2f * size, x + 0.95f * lean * size, y + 1.6f * size);
    p.cubicTo (x + (-0.2f + 0.5f * lean) * size, y + 1.2f * size, x + (-0.5f + 0.2f * lean) * size, y + 0.95f * size, x - 0.5f * size, y + 0.5f * size);
    p.cubicTo (x - 0.7f * size, y + 0.42f * size, x - 0.66f * size, y + 0.16f * size, x - 0.42f * size, y + 0.1f * size);
    p.closeSubPath();
    glow (g, x, y + 0.2f * size, 1.7f * size, Colour (0xffb7ffe9).withAlpha (0.2f * strength));
    g.setGradientFill ({ Colour (0xffe6fff6).withAlpha (0.82f * strength), x, y - 0.45f * size, Colour (0xff9fe8d4).withAlpha (0.0f), x + 0.8f * lean * size, y + 1.45f * size, false });
    g.fillPath (p);
    g.setColour (Colour (0xff1a0a18).withAlpha (0.8f * strength));
    for (float side : { -0.15f, 0.15f })
        g.fillEllipse (x + side * size - 0.07f * size, y - 0.24f * size, 0.14f * size, 0.2f * size);
    g.fillEllipse (x - 0.085f * size, y + 0.03f * size, 0.17f * size, 0.27f * size); // singing
}

// Three knocks for yes. The pilot light is the candle.
void parlour (juce::Graphics& g, Rect area)
{
    g.setGradientFill (vertical (area, Colour (0xff2b0d1c), Colour (0xff3d1224), Colour (0xff260a16)));
    g.fillRect (area);
    g.setColour (Colour (0xff6b2538).withAlpha (0.32f)); // the wallpaper
    for (int row = 0; row < 6; ++row)
        for (float x = area.getX() + (row % 2 == 0 ? 0.0f : 19.0f); x < area.getRight(); x += 38.0f)
        {
            const float y = area.getY() + 10.0f + 30.0f * (float) row;
            juce::Path motif;
            motif.startNewSubPath (x, y - 10.0f);
            motif.cubicTo (x + 9.0f, y - 3.0f, x + 7.0f, y + 6.0f, x, y + 9.0f);
            motif.cubicTo (x - 7.0f, y + 6.0f, x - 9.0f, y - 3.0f, x, y - 10.0f);
            motif.addEllipse (disc (x + 11.0f, y + 5.0f, 2.2f));
            motif.addEllipse (disc (x - 11.0f, y + 5.0f, 2.2f));
            motif.addEllipse (disc (x, y + 13.0f, 1.8f));
            g.fillPath (motif);
        }
    glow (g, lampX, lampY, 300.0f, Colour (0xffffa03c).withAlpha (0.42f));

    // A window, and the moon.
    const Rect window (372.0f, 446.0f, 74.0f, 92.0f);
    juce::Path pane;
    pane.startNewSubPath (window.getX(), window.getBottom());
    pane.lineTo (window.getX(), window.getY() + 22.0f);
    pane.quadraticTo (window.getX() + 4.0f, window.getY(), window.getCentreX(), window.getY() - 7.0f);
    pane.quadraticTo (window.getRight() - 4.0f, window.getY(), window.getRight(), window.getY() + 22.0f);
    pane.lineTo (window.getRight(), window.getBottom());
    pane.closeSubPath();
    {
        juce::Graphics::ScopedSaveState saved (g);
        g.reduceClipRegion (pane);
        g.setGradientFill ({ Colour (0xff1d2f5a), 0.0f, window.getY(), Colour (0xff4d6a9a), 0.0f, window.getBottom(), false });
        g.fillRect (window.expanded (10.0f));
        glow (g, 426.0f, 470.0f, 46.0f, Colour (0xfff2f0d0).withAlpha (0.6f));
        g.setColour (Colour (0xfff7f2d4));
        g.fillEllipse (disc (426.0f, 470.0f, 11.0f));
        g.setColour (Colour (0xff10162c));
        juce::Path branch;
        branch.startNewSubPath (366.0f, 530.0f);
        branch.quadraticTo (392.0f, 512.0f, 404.0f, 478.0f);
        branch.startNewSubPath (388.0f, 513.0f);
        branch.quadraticTo (408.0f, 506.0f, 424.0f, 492.0f);
        branch.startNewSubPath (399.0f, 493.0f);
        branch.lineTo (390.0f, 474.0f);
        branch.startNewSubPath (412.0f, 502.0f);
        branch.lineTo (428.0f, 504.0f);
        g.strokePath (branch, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    g.setColour (Colour (0xff6e4420));
    g.strokePath (pane, juce::PathStrokeType (4.0f));
    g.fillRect (window.getCentreX() - 1.3f, window.getY() - 6.0f, 2.6f, window.getHeight() + 6.0f);
    g.fillRect (window.getX(), window.getCentreY() - 1.0f, window.getWidth(), 2.6f);

    // Somebody's great-aunt. Her eyes follow you.
    const Rect frame (214.0f, 450.0f, 74.0f, 88.0f);
    g.setColour (Colours::black.withAlpha (0.35f));
    g.fillEllipse (frame.translated (3.0f, 4.0f));
    g.setGradientFill (vertical (frame, Colour (0xfff0cf80), Colour (0xffa47730), Colour (0xff5a3a12)));
    g.fillEllipse (frame);
    const auto canvas = frame.reduced (7.0f);
    {
        juce::Graphics::ScopedSaveState saved (g);
        juce::Path oval;
        oval.addEllipse (canvas);
        g.setGradientFill (vertical (canvas, Colour (0xff3c3a2c), Colour (0xff2a291f), Colour (0xff15140e)));
        g.fillEllipse (canvas);
        g.reduceClipRegion (oval);
        const float x = canvas.getCentreX(), y = canvas.getCentreY();
        g.setColour (Colour (0xff100d12));
        g.fillEllipse (x - 27.0f, y + 14.0f, 54.0f, 50.0f); // her dress
        g.fillEllipse (x - 14.5f, y - 25.0f, 29.0f, 31.0f); // her hair, and the bun on top
        g.fillEllipse (x - 8.0f, y - 34.0f, 16.0f, 14.0f);
        g.setColour (Colour (0xffc9ab8a));
        g.fillEllipse (x - 10.5f, y - 18.0f, 21.0f, 29.0f);
        g.fillRect (x - 4.0f, y + 8.0f, 8.0f, 9.0f);
        g.setColour (Colour (0xffe9e2d0));
        g.fillEllipse (x - 8.0f, y + 13.0f, 16.0f, 5.0f);
        for (float side : { -4.6f, 4.6f })
        {
            glow (g, x + side, y - 5.0f, 7.0f, Colour (0xff8dffd0).withAlpha (0.85f));
            g.setColour (Colour (0xffeafff6));
            g.fillEllipse (x + side - 2.2f, y - 6.4f, 4.4f, 2.9f);
        }
        g.setColour (Colour (0xff6a3a2c));
        g.fillRect (x - 3.6f, y + 4.0f, 7.2f, 1.2f);
    }

    // Curtains.
    auto curtain = [&] (float edge, float inner, float way)
    {
        for (int i = 0; i < 7; ++i)
        {
            const float from = juce::jmap ((float) i, 0.0f, 7.0f, edge, inner), to = juce::jmap ((float) i + 1.0f, 0.0f, 7.0f, edge, inner);
            juce::Path fold;
            fold.startNewSubPath (from, area.getY());
            fold.lineTo (to, area.getY());
            fold.cubicTo (to, area.getY() + 80.0f, to - way * 9.0f * (float) i * 0.6f, area.getY() + 120.0f, to - way * 5.0f * (float) i, area.getBottom());
            fold.lineTo (from - way * 5.0f * (float) i, area.getBottom());
            fold.closeSubPath();
            g.setGradientFill ({ Colour (0xff8a1f33), from, 0.0f, Colour (0xff380a17), to, 0.0f, false });
            g.fillPath (fold);
        }
    };
    curtain (area.getX(), area.getX() + 118.0f, 1.0f);

    ghost (g, 536.0f, 478.0f, 38.0f, 0.9f, 0.75f);
    ghost (g, 636.0f, 470.0f, 50.0f, 1.05f, 1.0f);
    ghost (g, 742.0f, 452.0f, 34.0f, -0.35f, 0.85f);

    // The table, under a cloth.
    juce::Path cloth;
    cloth.startNewSubPath (612.0f, area.getBottom());
    cloth.cubicTo (616.0f, 550.0f, 622.0f, 538.0f, 640.0f, 531.0f);
    cloth.lineTo (962.0f, 531.0f);
    cloth.cubicTo (972.0f, 538.0f, 976.0f, 552.0f, 980.0f, area.getBottom());
    cloth.closeSubPath();
    g.setGradientFill ({ Colour (0xff6a1b3c), 866.0f, 528.0f, Colour (0xff22081a), 640.0f, 580.0f, true });
    g.fillPath (cloth);
    g.setGradientFill ({ Colour (0xffb04a5c), lampX, 530.0f, Colour (0xff4a1530), lampX - 250.0f, 530.0f, true });
    g.fillEllipse (628.0f, 522.0f, 346.0f, 20.0f);
    g.setColour (Colour (0xffd9a85c).withAlpha (0.7f));
    for (float x = 628.0f; x < 972.0f; x += 9.0f) // its fringe
        g.drawLine (x, 561.0f, x, 570.0f, 1.1f);
    g.fillRect (622.0f, 559.0f, 352.0f, 2.0f);

    // The ball they came out of.
    const float bx = 712.0f, by = 505.0f;
    g.setGradientFill (vertical ({ bx - 18.0f, by + 16.0f, 36.0f, 13.0f }, Colour (0xfff0cf80), Colour (0xffa47730), Colour (0xff5a3a12)));
    g.fillRoundedRectangle (bx - 17.0f, by + 16.0f, 34.0f, 12.0f, 5.0f);
    glow (g, bx, by, 62.0f, Colour (0xffb7ffe9).withAlpha (0.5f));
    juce::ColourGradient orb (Colour (0xffe9fff8), bx - 7.0f, by - 9.0f, Colour (0xff2b4a5c), bx + 18.0f, by + 20.0f, true);
    orb.addColour (0.5, Colour (0xff86cfc4));
    g.setGradientFill (orb);
    g.fillEllipse (disc (bx, by, 21.0f));
    g.setColour (Colours::white.withAlpha (0.8f));
    g.fillEllipse (bx - 12.0f, by - 14.0f, 9.0f, 6.0f);

    // A teacup that nobody's holding.
    {
        juce::Graphics::ScopedSaveState saved (g);
        g.addTransform (juce::AffineTransform::rotation (-0.3f, 800.0f, 486.0f));
        juce::Path cup;
        cup.startNewSubPath (788.0f, 479.0f);
        cup.cubicTo (789.0f, 495.0f, 811.0f, 495.0f, 812.0f, 479.0f);
        cup.closeSubPath();
        g.setColour (Colour (0xfff4ead8));
        g.fillPath (cup);
        g.drawEllipse (810.0f, 481.0f, 8.0f, 7.0f, 1.8f);
        g.fillEllipse (784.0f, 495.0f, 32.0f, 5.0f);
        g.setColour (Colour (0xffc2506a));
        g.fillRect (789.5f, 483.0f, 21.5f, 1.4f);
    }

    // The candle.
    const Rect wax (lampX - 9.0f, lampY + 15.0f, 18.0f, 96.0f);
    g.setGradientFill ({ Colour (0xfffff0c8), lampX, wax.getY(), Colour (0xffb98f5c), lampX, wax.getBottom(), false });
    g.fillRoundedRectangle (wax, 2.5f);
    for (auto [x, length, width] : { std::array<float, 3> { -6.5f, 34.0f, 5.0f }, { -1.5f, 20.0f, 4.0f }, { 6.0f, 48.0f, 4.6f } }) // drips
        g.fillRoundedRectangle (lampX + x - width * 0.5f, wax.getY(), width, length, width * 0.5f);
    g.setColour (Colour (0xff2a1408));
    g.fillRect (lampX - 0.8f, lampY + 8.0f, 1.6f, 8.0f);
    for (auto [w, h, y] : { std::array<float, 3> { 34.0f, 6.0f, 503.0f }, { 10.0f, 14.0f, 508.0f }, { 52.0f, 8.0f, 521.0f } })
    {
        const Rect part (lampX - w * 0.5f, y, w, h);
        g.setGradientFill ({ Colour (0xfff6da92), part.getX(), 0.0f, Colour (0xff6e4818), part.getRight(), 0.0f, false });
        g.fillRoundedRectangle (part, 2.5f);
    }
    frameShade (g, area);
}

void flame (juce::Graphics& g, float x, float y)
{
    glow (g, x, y, 82.0f, Colour (0xffffa63c).withAlpha (0.65f));
    auto tongue = [&] (float size, juce::FillType fill)
    {
        juce::Path p;
        p.startNewSubPath (x + 1.5f * size, y + 1.0f - 17.0f * size);
        p.cubicTo (x + 3.0f * size, y - 7.0f * size, x + 9.0f * size, y - 1.0f * size, x + 7.0f * size, y + 5.0f * size);
        p.cubicTo (x + 5.0f * size, y + 12.0f * size, x - 5.0f * size, y + 12.0f * size, x - 7.0f * size, y + 5.0f * size);
        p.cubicTo (x - 9.0f * size, y - 2.0f * size, x - 1.0f * size, y - 6.0f * size, x + 1.5f * size, y + 1.0f - 17.0f * size);
        p.closeSubPath();
        g.setFillType (fill);
        g.fillPath (p);
    };
    tongue (1.15f, juce::ColourGradient (Colour (0xffff9a24), x, y - 16.0f, Colour (0xffff5a12), x, y + 12.0f, false));
    tongue (0.82f, juce::ColourGradient (Colour (0xffffd65a), x, y - 12.0f, Colour (0xffffb02e), x, y + 9.0f, false));
    tongue (0.48f, Colour (0xfffffbe6));
}

// ---- Derelict Satellite --------------------------------------------------------------

// A knurled knob in a ring of lights.
void consoleKnob (juce::Graphics& g, float cx, float cy, float r, float a, KnobColour role)
{
    const Colour lit (role == KnobColour::drive ? 0xffff3b26 : role == KnobColour::artifacts ? 0xff2f8dff : 0xff19c98a);
    constexpr int lights = 15;
    for (int i = 0; i < lights; ++i)
    {
        const float at = knobs::angle ((float) i / (float) (lights - 1));
        const auto p = around (cx, cy, r * 0.94f, at);
        const float size = r * 0.066f;
        if (at <= a + 0.02f && a > knobs::angle (0.0f) + 0.01f)
        {
            glow (g, p.x, p.y, size * 3.0f, lit.withAlpha (0.5f));
            g.setColour (lit);
            g.fillEllipse (disc (p.x, p.y, size));
            g.setColour (Colours::white.withAlpha (0.65f));
            g.fillEllipse (disc (p.x - size * 0.2f, p.y - size * 0.25f, size * 0.38f));
        }
        else
        {
            g.setColour (Colour (0xff8e979f));
            g.fillEllipse (disc (p.x, p.y, size));
        }
    }

    const float cap = r * 0.76f;
    shadow (g, cx, cy + r * 0.1f, cap * 1.18f, 0.6f);
    const Colour body (role == KnobColour::drive ? 0xff8f2014 : role == KnobColour::artifacts ? 0xff1c4c94 : 0xff2b3037);
    juce::Path knurled;
    constexpr int teeth = 30;
    for (int i = 0; i < teeth * 2; ++i)
    {
        const auto p = around (cx, cy, cap * (i % 2 == 0 ? 1.0f : 0.93f), a + twoPi * ((float) i + 0.5f) / (float) (teeth * 2));
        i == 0 ? knurled.startNewSubPath (p) : knurled.lineTo (p);
    }
    knurled.closeSubPath();
    g.setGradientFill ({ body.brighter (0.5f), cx, cy - cap, body.darker (0.9f), cx, cy + cap, false });
    g.fillPath (knurled);
    const auto top = disc (cx, cy, cap * 0.78f);
    juce::ColourGradient turned (body.brighter (0.7f), cx - cap * 0.5f, cy - cap * 0.5f, body.darker (0.5f), cx + cap * 0.5f, cy + cap * 0.6f, false);
    g.setGradientFill (turned);
    g.fillEllipse (top);
    g.setColour (Colours::white.withAlpha (0.08f));
    for (float size = 0.2f; size < 0.75f; size += 0.11f)
        g.drawEllipse (disc (cx, cy, cap * size), 0.6f);
    juce::Path pointer;
    pointer.startNewSubPath (around (cx, cy, cap * 0.92f, a));
    pointer.lineTo (around (cx, cy, cap * 0.34f, a));
    g.setColour (Colour (0xfff7fafc));
    g.strokePath (pointer, juce::PathStrokeType (r * 0.11f));
}

// The last of its signal.
void failingTrace (juce::Graphics& g, Rect bar)
{
    g.setGradientFill (vertical (bar, Colour (0xff04140f), Colour (0xff08231a), Colour (0xff04140f)));
    g.fillRoundedRectangle (bar, 4.0f);
    juce::Graphics::ScopedSaveState saved (g);
    juce::Path inside;
    inside.addRoundedRectangle (bar, 4.0f);
    g.reduceClipRegion (inside);
    g.setColour (Colour (0xff2c7a5c).withAlpha (0.4f));
    for (float x = bar.getX() + 12.0f; x < bar.getRight(); x += 24.0f)
        g.fillRect (x, bar.getY(), 0.7f, bar.getHeight());
    g.fillRect (bar.getX(), bar.getCentreY() - 0.3f, bar.getWidth(), 0.7f);

    juce::Random rng (19);
    juce::Path trace, noise;
    bool drawing = false;
    float hold = 0.0f, until = 0.0f;
    int state = 0; // a wave, a stuck value, or nothing
    for (float x = bar.getX(); x <= bar.getRight(); x += 1.0f)
    {
        const float along = (x - bar.getX()) / bar.getWidth();
        if (x >= until)
        {
            const float luck = rng.nextFloat();
            state = luck > 0.25f + 0.75f * along ? 0 : luck > 0.3f * along ? 1 : 2; // it gets worse
            until = x + (state == 0 ? 50.0f + 130.0f * (1.0f - along) : 7.0f + 26.0f * rng.nextFloat());
            hold = 15.0f * (rng.nextFloat() - 0.5f);
        }
        const float wave = 7.5f * std::sin (x * 0.16f) * (0.55f + 0.45f * std::sin (x * 0.017f));
        const float y = bar.getCentreY() + (state == 0 ? wave : hold);
        if (state == 2)
        {
            drawing = false;
            if (rng.nextFloat() < 0.5f)
                noise.addRectangle (x, bar.getY() + 2.0f + (bar.getHeight() - 5.0f) * rng.nextFloat(), 1.2f, 1.2f);
            continue;
        }
        drawing ? trace.lineTo (x, y) : trace.startNewSubPath (x, y);
        drawing = true;
    }
    g.setColour (Colour (0xff4fe0a4).withAlpha (0.7f));
    g.fillPath (noise);
    glowingLine (g, trace, 1.5f, Colour (0xff2fe39b), Colour (0xffe2fff2));
}

// What's left of it, going round for ever. The pilot light is its beacon.
void orbit (juce::Graphics& g, Rect area)
{
    g.setGradientFill (vertical (area, Colour (0xff04050c), Colour (0xff080b1a), Colour (0xff0c1428)));
    g.fillRect (area);
    juce::Random rng (61);
    for (int i = 0; i < 26; ++i) // the Milky Way, more or less
    {
        const float t = rng.nextFloat(), x = area.getX() + 260.0f + 700.0f * t, y = 560.0f - 190.0f * t + 46.0f * (rng.nextFloat() - 0.5f);
        glow (g, x, y, 34.0f + 46.0f * rng.nextFloat(), Colour (i % 3 == 0 ? 0xff7a5aa8 : 0xff3f5a9a).withAlpha (0.1f));
    }
    for (int i = 0; i < 210; ++i)
    {
        const float x = area.getX() + area.getWidth() * rng.nextFloat(), y = area.getY() + area.getHeight() * rng.nextFloat(), size = 0.5f + 1.3f * rng.nextFloat() * rng.nextFloat();
        g.setColour (Colour (i % 9 == 0 ? 0xffffd9b0 : i % 7 == 0 ? 0xffb9d0ff : 0xffffffff).withAlpha (0.3f + 0.65f * rng.nextFloat()));
        g.fillEllipse (disc (x, y, size * 0.5f + 0.25f));
    }

    // The Earth, from above the night side.
    const float ex = 300.0f, ey = 1164.0f, er = 690.0f;
    for (auto [more, strength] : { std::pair { 26.0f, 0.1f }, std::pair { 15.0f, 0.18f }, std::pair { 7.0f, 0.34f }, std::pair { 2.5f, 0.7f } })
    {
        g.setColour (Colour (0xff58b4ff).withAlpha (strength));
        g.fillEllipse (disc (ex, ey, er + more));
    }
    {
        juce::Graphics::ScopedSaveState saved (g);
        juce::Path globe;
        globe.addEllipse (disc (ex, ey, er));
        g.reduceClipRegion (globe);
        g.setGradientFill ({ Colour (0xff2f86c8), ex - 60.0f, ey - er, Colour (0xff071a38), ex + 40.0f, ey - er + 104.0f, false });
        g.fillRect (area);
        juce::Random land (23);
        for (auto [angle, width] : { std::pair { -0.27f, 0.085f }, std::pair { -0.1f, 0.05f }, std::pair { 0.1f, 0.12f }, std::pair { 0.36f, 0.07f } }) // some continents
        {
            juce::Path p;
            constexpr int points = 26;
            for (int i = 0; i < points; ++i)
            {
                const float turn = twoPi * (float) i / (float) points, rough = 0.72f + 0.5f * land.nextFloat();
                const float a = angle + width * rough * std::cos (turn), depth = 46.0f + 34.0f * rough * std::sin (turn);
                const auto q = around (ex, ey, er - depth, a);
                i == 0 ? p.startNewSubPath (q) : p.lineTo (q);
            }
            p.closeSubPath();
            g.setColour (Colour (0xff2f6b4a).withAlpha (0.75f));
            g.fillPath (p.createPathWithRoundedCorners (7.0f));
            for (int i = 0; i < 26; ++i) // and their cities
            {
                const auto q = around (ex, ey, er - 30.0f - 48.0f * land.nextFloat(), angle + width * 1.5f * (land.nextFloat() - 0.5f));
                g.setColour (Colour (0xffffd37a).withAlpha (0.35f + 0.55f * land.nextFloat()));
                g.fillEllipse (disc (q.x, q.y, 0.5f + 0.6f * land.nextFloat()));
            }
        }
        for (int i = 0; i < 80; ++i) // cloud
        {
            const float a = -0.52f + 1.05f * land.nextFloat(), length = 0.015f + 0.09f * land.nextFloat() * land.nextFloat();
            g.setColour (Colours::white.withAlpha (0.08f + 0.16f * land.nextFloat()));
            g.strokePath (arcOf (ex, ey, er - 8.0f - 66.0f * land.nextFloat(), a, a + length), juce::PathStrokeType (0.7f + 1.9f * land.nextFloat(), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        g.setColour (Colour (0xffbfe6ff).withAlpha (0.8f));
        g.drawEllipse (disc (ex, ey, er - 0.5f), 1.4f);
    }
    g.setColour (Colour (0xffd9d6cc)); // the Moon
    g.fillEllipse (disc (724.0f, 408.0f, 13.0f));
    g.setColour (Colour (0xffa9a69c));
    for (auto [x, y, r] : { std::array<float, 3> { 720.0f, 404.0f, 3.0f }, { 728.0f, 411.0f, 2.3f }, { 722.0f, 414.0f, 1.6f } })
        g.fillEllipse (disc (x, y, r));
    g.setColour (Colour (0xff060813).withAlpha (0.72f));
    juce::Path night;
    night.addEllipse (disc (724.0f, 408.0f, 13.4f));
    night.addEllipse (disc (716.5f, 404.5f, 13.4f));
    night.setUsingNonZeroWinding (false);
    {
        juce::Graphics::ScopedSaveState saved (g);
        juce::Path moon;
        moon.addEllipse (disc (724.0f, 408.0f, 13.0f));
        g.reduceClipRegion (moon);
        g.fillPath (night);
    }

    auto panel = [&] (Rect r, int across, bool broken, int seed) // solar cells
    {
        juce::Random cells (seed);
        g.setColour (Colour (0xffc8cdd2));
        g.fillRect (r.expanded (1.2f));
        const float w = r.getWidth() / (float) across, h = r.getHeight() / 3.0f;
        for (int i = 0; i < across; ++i)
            for (int j = 0; j < 3; ++j)
            {
                const Rect cell = Rect (r.getX() + w * (float) i, r.getY() + h * (float) j, w, h).reduced (0.6f);
                const bool gone = broken && cells.nextFloat() < 0.24f;
                g.setColour (gone ? Colour (0xff0a0e1c) : Colour (0xff1f3f8f).interpolatedWith (Colour (0xff5f8fe0), 0.65f * cells.nextFloat()));
                g.fillRect (cell);
            }
    };
    {
        juce::Graphics::ScopedSaveState saved (g);
        g.addTransform (juce::AffineTransform::rotation (-0.24f, lampX, 490.0f));
        g.setColour (Colour (0xffaab2b9)); // the arms
        g.fillRect (lampX - 92.0f, 488.0f, 184.0f, 3.0f);
        panel ({ lampX - 128.0f, 470.0f, 88.0f, 38.0f }, 8, true, 5);
        panel ({ lampX + 40.0f, 470.0f, 32.0f, 38.0f }, 3, true, 9); // snapped off short
        juce::Path torn;
        torn.startNewSubPath (lampX + 72.0f, 468.0f);
        for (auto [x, y] : { std::pair { 78.0f, 474.0f }, std::pair { 71.0f, 481.0f }, std::pair { 80.0f, 488.0f }, std::pair { 72.0f, 496.0f }, std::pair { 79.0f, 503.0f }, std::pair { 72.0f, 510.0f } })
            torn.lineTo (lampX + x, y);
        g.setColour (Colour (0xffc8cdd2));
        g.strokePath (torn, juce::PathStrokeType (1.3f));

        const Rect hull (lampX - 26.0f, 458.0f, 52.0f, 64.0f); // wrapped in gold foil
        g.setGradientFill ({ Colour (0xffffdf8a), hull.getX(), hull.getY(), Colour (0xff7a4d14), hull.getRight(), hull.getBottom(), false });
        g.fillRoundedRectangle (hull, 4.0f);
        juce::Random foil (44);
        for (int i = 0; i < 46; ++i)
        {
            const float x = hull.getX() + 2.0f + 42.0f * foil.nextFloat(), y = hull.getY() + 2.0f + 54.0f * foil.nextFloat();
            juce::Path crease;
            crease.addTriangle (x, y, x + 2.0f + 8.0f * foil.nextFloat(), y + 6.0f * foil.nextFloat(), x + 6.0f * foil.nextFloat(), y + 3.0f + 6.0f * foil.nextFloat());
            g.setColour ((i % 2 == 0 ? Colour (0xfffff3c0) : Colour (0xff5a3408)).withAlpha (0.1f + 0.24f * foil.nextFloat()));
            g.fillPath (crease);
        }
        g.setColour (Colour (0xff12151f)); // a hole in it
        juce::Path hole;
        hole.addStar ({ lampX + 9.0f, 503.0f }, 7, 4.5f, 10.0f, 0.3f);
        g.fillPath (hole);
        g.setColour (Colour (0xffdfe4e8));
        g.fillRoundedRectangle (lampX - 20.0f, 466.0f, 20.0f, 12.0f, 1.5f);
        g.setColour (Colour (0xff2a3038));
        for (int i = 0; i < 3; ++i)
            g.fillRect (lampX - 17.0f, 468.5f + 3.0f * (float) i, 14.0f - 3.0f * (float) i, 1.3f);

        juce::Path dish; // listening to nobody
        dish.startNewSubPath (lampX - 24.0f, 530.0f);
        dish.quadraticTo (lampX, 556.0f, lampX + 24.0f, 530.0f);
        dish.quadraticTo (lampX, 540.0f, lampX - 24.0f, 530.0f);
        g.setColour (Colour (0xff8d969e));
        g.fillRect (lampX - 2.0f, 520.0f, 4.0f, 18.0f);
        g.setGradientFill ({ Colour (0xfff3f6f8), lampX - 24.0f, 0.0f, Colour (0xff7c868f), lampX + 24.0f, 0.0f, false });
        g.fillPath (dish);
        g.fillEllipse (lampX - 24.0f, 526.0f, 48.0f, 8.5f);
        g.setColour (Colour (0xffc2c9cf));
        g.drawLine (lampX, 531.0f, lampX - 3.0f, 517.0f, 1.0f);
    }
    g.setColour (Colour (0xffc2c9cf)); // the mast
    juce::Path mast;
    mast.startNewSubPath (lampX - 9.0f, 460.0f);
    mast.lineTo (lampX, lampY + 8.0f);
    g.strokePath (mast, juce::PathStrokeType (2.0f));
    for (float y : { 424.0f, 440.0f })
        g.drawLine (lampX - 11.0f, y + 2.0f, lampX + 5.0f, y - 2.0f, 1.0f);

    juce::Random bits (35);
    for (int i = 0; i < 24; ++i) // what came off it
    {
        const float x = 590.0f + 380.0f * bits.nextFloat(), y = 430.0f + 120.0f * bits.nextFloat(), size = 1.4f + 4.4f * bits.nextFloat() * bits.nextFloat();
        juce::Path piece;
        piece.addQuadrilateral (-size, -size * 0.6f, size * 0.7f, -size, size, size * 0.5f, -size * 0.4f, size);
        piece.applyTransform (juce::AffineTransform::rotation (twoPi * bits.nextFloat()).translated (x, y));
        g.setColour (Colour (i % 3 == 0 ? 0xffe2b45a : i % 3 == 1 ? 0xff4f7fd0 : 0xffb9c1c8).withAlpha (0.85f));
        g.fillPath (piece);
    }
    frameShade (g, area);
}

void beacon (juce::Graphics& g, float x, float y)
{
    for (auto [r, strength] : { std::pair { 24.0f, 0.5f }, std::pair { 36.0f, 0.32f }, std::pair { 48.0f, 0.18f } }) // still calling
        for (float way : { -1.5708f, 1.5708f })
        {
            g.setColour (Colour (0xffff7a5c).withAlpha (strength));
            g.strokePath (arcOf (x, y, r, way - 0.5f, way + 0.5f), juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    glow (g, x, y, 42.0f, Colour (0xffff3a22).withAlpha (0.8f));
    juce::ColourGradient bulb (Colour (0xffffe4d8), x - 2.0f, y - 2.5f, Colour (0xffb51208), x + 8.0f, y + 6.0f, true);
    bulb.addColour (0.4, Colour (0xffff4a30));
    g.setGradientFill (bulb);
    g.fillEllipse (disc (x, y, 9.0f));
}

// ---- Insert Coin ---------------------------------------------------------------------

// Pictures a cell at a time. Anything that isn't in the list of colours is left out.
struct Ink { char letter; juce::uint32 colour; };

void sprite (juce::Graphics& g, float x, float y, float cell, std::initializer_list<const char*> rows, std::initializer_list<Ink> inks, bool flip = false)
{
    for (const auto* row : rows)
    {
        const int length = (int) std::strlen (row);
        for (int i = 0; i < length; ++i)
            for (const auto& ink : inks)
                if (ink.letter == row[flip ? length - 1 - i : i])
                {
                    g.setColour (Colour (ink.colour));
                    g.fillRect (x + cell * (float) i, y, cell, cell);
                }
        y += cell;
    }
}

// Letters three cells wide and five tall, each row in three bits.
float pixelText (juce::Graphics& g, const juce::String& text, float x, float y, float cell)
{
    static const std::map<char, std::array<int, 5>> letters {
        { '0', { 7, 5, 5, 5, 7 } }, { '1', { 2, 6, 2, 2, 7 } }, { '2', { 7, 1, 7, 4, 7 } }, { '3', { 7, 1, 7, 1, 7 } }, { '4', { 5, 5, 7, 1, 1 } }, { '5', { 7, 4, 7, 1, 7 } },
        { '6', { 7, 4, 7, 5, 7 } }, { '7', { 7, 1, 1, 2, 2 } }, { '8', { 7, 5, 7, 5, 7 } }, { '9', { 7, 5, 7, 1, 7 } }, { 'A', { 2, 5, 7, 5, 5 } }, { 'C', { 7, 4, 4, 4, 7 } },
        { 'D', { 6, 5, 5, 5, 6 } }, { 'E', { 7, 4, 6, 4, 7 } }, { 'G', { 7, 4, 5, 5, 7 } }, { 'H', { 5, 5, 7, 5, 5 } }, { 'I', { 7, 2, 2, 2, 7 } }, { 'P', { 7, 5, 7, 4, 4 } },
        { 'R', { 7, 5, 6, 5, 5 } }, { 'S', { 7, 4, 7, 1, 7 } }, { 'T', { 7, 2, 2, 2, 2 } }, { 'U', { 5, 5, 5, 5, 7 } }, { 'V', { 5, 5, 5, 5, 2 } }, { 'L', { 4, 4, 4, 4, 7 } }, { 'X', { 5, 5, 2, 5, 5 } },
        { 'O', { 7, 5, 5, 5, 7 } }, { 'W', { 5, 5, 5, 7, 5 } } };
    for (auto c : text)
    {
        if (const auto found = letters.find ((char) c); found != letters.end())
            for (int row = 0; row < 5; ++row)
                for (int column = 0; column < 3; ++column)
                    if ((found->second[(size_t) row] >> (2 - column) & 1) != 0)
                        g.fillRect (x + cell * (float) column, y + cell * (float) row, cell, cell);
        x += cell * 4.0f;
    }
    return x;
}

// Round, as far as sixteen cells across allow.
void pixelKnob (juce::Graphics& g, float cx, float cy, float r, float a, KnobColour role)
{
    const Colour body (role == KnobColour::drive ? 0xffd8362a : role == KnobColour::artifacts ? 0xff2f62d8 : 0xff4b4668);
    const Colour lit (role == KnobColour::drive ? 0xffff7a3c : role == KnobColour::artifacts ? 0xff4fb0ff : 0xff37d67a);
    constexpr int half = 10;
    const float cell = r / (float) half;
    const float px = std::sin (a), py = -std::cos (a);
    for (int row = -half; row < half; ++row)
        for (int column = -half; column < half; ++column)
        {
            const float x = (float) column + 0.5f, y = (float) row + 0.5f, d = std::sqrt (x * x + y * y);
            if (d > 10.0f)
                continue;
            Colour c;
            if (d > 8.35f) // the ring
            {
                const float at = std::atan2 (x, -y);
                if (std::abs (at) > knobs::sweep + 0.06f)
                    continue;
                c = at <= a + 0.02f && a > knobs::angle (0.0f) + 0.01f ? lit : Colour (0xff8f8b80);
            }
            else if (d > 7.35f)
                c = Colour (0xff17151f);
            else
            {
                const float light = -(x + 1.4f * y) / 9.0f; // three shades, as the machine had
                c = light > 0.42f ? body.brighter (0.55f) : light < -0.5f ? body.darker (0.6f) : body;
                const float along = x * px + y * py, off = std::abs (x * py - y * px);
                if (along > 1.6f && off < 0.95f)
                    c = Colour (0xfffdf6e0);
            }
            g.setColour (c);
            g.fillRect (cx + cell * (float) column, cy + cell * (float) row, cell + 0.15f, cell + 0.15f);
        }
}

void scoreBar (juce::Graphics& g, Rect bar)
{
    g.setColour (Colour (0xff100e1c));
    g.fillRect (bar);
    g.setColour (Colour (0xff37345a));
    g.drawRect (bar, 2.0f);
    const float cell = 2.0f, y = bar.getCentreY() - 2.5f * cell;
    g.setColour (Colour (0xffff5a5a));
    float x = pixelText (g, "1UP ", bar.getX() + 18.0f, y, cell);
    g.setColour (Colours::white);
    pixelText (g, "082400", x, y, cell);
    g.setColour (Colour (0xffffd23c));
    x = pixelText (g, "HI ", bar.getX() + 180.0f, y, cell);
    g.setColour (Colours::white);
    pixelText (g, "999990", x, y, cell);
    g.setColour (Colour (0xff4fd8ff));
    pixelText (g, "LEVEL 8", bar.getX() + 338.0f, y, cell);
    for (int i = 0; i < 5; ++i) // lives
        sprite (g, bar.getX() + 448.0f + 22.0f * (float) i, bar.getCentreY() - 7.0f, 2.0f, { ".RR.RR.", "RWRRRRR", "RRRRRRR", "RRRRRRR", ".RRRRR.", "..RRR..", "...R..." },
                i < 3 ? std::initializer_list<Ink> { { 'R', 0xffff3b52 }, { 'W', 0xffffffff } } : std::initializer_list<Ink> { { 'R', 0xff3b3656 }, { 'W', 0xff3b3656 } });
    g.setColour (Colour (0xffff9a3c));
    pixelText (g, "POWER", bar.getX() + 584.0f, y, cell);
    for (int i = 0; i < 22; ++i)
    {
        g.setColour (i < 15 ? Colour (i < 5 ? 0xffff4a3c : i < 10 ? 0xffffc83c : 0xff4fe07a) : Colour (0xff2c2944));
        g.fillRect (bar.getX() + 650.0f + 11.0f * (float) i, bar.getCentreY() - 5.0f, 9.0f, 10.0f);
    }
}

// The last level. The pilot light is a coin.
void lastLevel (juce::Graphics& g, Rect area)
{
    constexpr float cell = 5.0f;
    constexpr std::array<juce::uint32, 9> sky { 0xff141034, 0xff1c1445, 0xff2a1a58, 0xff3f2069, 0xff5c2777, 0xff84307d, 0xffb03f78, 0xffdc5a6a, 0xffff8658 };
    const int across = (int) (area.getWidth() / cell), down = (int) (area.getHeight() / cell) + 1;
    juce::Random rng (8);
    for (int row = 0; row < down; ++row) // bands, with the edge of each one dithered
    {
        const float at = (float) row * (float) sky.size() / 37.0f;
        const auto band = (size_t) juce::jmin ((int) at, (int) sky.size() - 1);
        const bool edge = at - std::floor (at) > 0.72f && band + 1 < sky.size();
        for (int column = 0; column < across; ++column)
        {
            g.setColour (Colour (sky[edge && (row + column) % 2 == 0 ? band + 1 : band]));
            g.fillRect (area.getX() + cell * (float) column, area.getY() + cell * (float) row, cell, cell);
        }
    }
    for (int i = 0; i < 60; ++i)
    {
        g.setColour (Colour (i % 4 == 0 ? 0xffffe9a0 : 0xffe9e4ff).withAlpha (0.45f + 0.55f * rng.nextFloat()));
        const float size = i % 6 == 0 ? 2.5f : 1.5f;
        g.fillRect (area.getX() + 2.5f * (float) rng.nextInt (380), area.getY() + 2.5f * (float) rng.nextInt (46), size, size);
    }
    auto at = [&] (float column, float row) { return juce::Point<float> (area.getX() + cell * column, area.getY() + cell * row); };
    auto block = [&] (float column, float row, float w, float h, juce::uint32 colour) { const auto p = at (column, row); g.setColour (Colour (colour)); g.fillRect (p.x, p.y, w * cell, h * cell); };

    for (int i = 0; i < 27; ++i) // a town on the skyline
    {
        const float w = 5.0f + (float) rng.nextInt (4), h = 6.0f + (float) rng.nextInt (11), x = 7.1f * (float) i;
        block (x, 36.0f - h, w, h + 1.0f, i % 2 == 0 ? 0xff2b1a52 : 0xff35205f);
        for (float wy = 37.5f - h; wy < 34.0f; wy += 2.0f)
            for (float wx = x + 1.0f; wx < x + w - 1.0f; wx += 2.0f)
                if (rng.nextFloat() < 0.42f)
                    block (wx, wy, 1.0f, 1.0f, 0xffffc85a);
    }

    // The ground.
    block (0.0f, 36.0f, 190.0f, 1.0f, 0xff7ee05a);
    block (0.0f, 37.0f, 190.0f, 1.0f, 0xff3f9f3c);
    for (int row = 0; row < 3; ++row)
        for (int i = -1; i < 48; ++i)
        {
            const float x = 4.0f * (float) i + (row % 2 == 0 ? 0.0f : 2.0f);
            block (juce::jmax (0.0f, x), 38.0f + (float) row, x < 0.0f ? 2.0f : 4.0f, 1.0f, 0xff7a3a2c);
            const auto p = at (x, 38.0f + (float) row);
            g.setColour (Colour (0xffb5603c));
            g.fillRect (p.x + 1.0f, p.y + 0.8f, 4.0f * cell - 2.0f, cell - 1.8f);
        }

    // Somewhere to jump to, and stairs up to the coin.
    for (auto [x, y, n] : { std::array<float, 3> { 57.0f, 27.0f, 4.0f }, { 84.0f, 24.0f, 3.0f } })
        for (int i = 0; i < (int) n; ++i)
        {
            const float bx = x + 4.0f * (float) i;
            block (bx, y, 4.0f, 3.0f, 0xff5a2f9a);
            block (bx, y, 4.0f, 0.5f, 0xffb58cff);
            block (bx, y, 0.5f, 3.0f, 0xff8f63e0);
            block (bx + 3.5f, y, 0.5f, 3.0f, 0xff351a66);
            block (bx, y + 2.5f, 4.0f, 0.5f, 0xff351a66);
        }
    for (int i = 0; i < 5; ++i)
        for (int j = 0; j <= i; ++j)
        {
            const float bx = 146.0f + 4.0f * (float) i, by = 33.0f - 3.0f * (float) j;
            block (bx, by, 4.0f, 3.0f, 0xff2f7a8a);
            block (bx, by, 4.0f, 0.5f, 0xff8ff0e8);
            block (bx, by, 0.5f, 3.0f, 0xff58b8bc);
            block (bx + 3.5f, by, 0.5f, 3.0f, 0xff174552);
            block (bx, by + 2.5f, 4.0f, 0.5f, 0xff174552);
        }

    // The hero, whose guitar is the weapon.
    const auto hero = at (26.0f, 36.0f);
    sprite (g, hero.x, hero.y - 16.0f * 4.0f, 4.0f,
            { ".....HHHH.......", "....HHHHHH......", "....HHSSSH......", "....HSKSKS......", "....HSSSSS......", ".....SSSS.......", "....BBBBB.....N.", "...BBBBBBB...NN.",
              "...BSBBBGGGNNN..", "...SSRRRGGSS....", "...RRRRRRG......", "...RRWRRR.......", "....RRRR........", "....JJ.JJ.......", "....JJ.JJJ......", "...YYY..YYY....." },
            { { 'H', 0xffff5a9a }, { 'S', 0xffffcf9f }, { 'K', 0xff1a1030 }, { 'B', 0xff2fc4b8 }, { 'R', 0xffe23b2c }, { 'W', 0xfffff2d8 }, { 'G', 0xffc98a3c }, { 'N', 0xffe9b45a }, { 'J', 0xff3f62c8 }, { 'Y', 0xfffdf6e0 } });
    for (auto [x, y, colour] : { std::tuple { 46.0f, 29.0f, 0xff6ff0ffu }, std::tuple { 64.0f, 31.0f, 0xffffe85au }, std::tuple { 84.0f, 29.0f, 0xffff8ad0u } }) // notes, on their way
        sprite (g, at (x, y).x, at (x, y).y, 2.5f, { "..NNNN", "..N..N", "..N..N", "NNN.NN", "NNN.NN", ".N...." }, { { 'N', colour } });

    const std::initializer_list<const char*> blob { "....AAAAAA....", "..AAAAAAAAAA..", ".AAAAAAAAAAAA.", ".AWWKAAAAWWKA.", ".AWWKAAAAWWKA.", "AAAAAAAAAAAAAA", "AADDDDDDDDDDAA", "AADTDDTDDTDDAA", "AAADDDDDDDDAAA",
                                                  "AAAAAAAAAAAAAA", "AA.AAA..AAA.AA", "A...A....A...A" };
    sprite (g, at (104.0f, 36.0f).x, at (104.0f, 36.0f).y - 48.0f, 4.0f, blob, { { 'A', 0xff37c878 }, { 'W', 0xffffffff }, { 'K', 0xff12301f }, { 'D', 0xff0f3a24 }, { 'T', 0xffffffff } });
    const std::initializer_list<const char*> bat { "P..........P", "PP..P..P..PP", "PPP.PPPP.PPP", "PPPPRPPRPPPP", ".PPPPPPPPPP.", "...PWPPWP...", "....PPPP....", ".....PP....." };
    sprite (g, at (88.0f, 15.0f).x, at (88.0f, 15.0f).y + 2.5f, 3.0f, bat, { { 'P', 0xffb06cff }, { 'R', 0xffffe04a }, { 'W', 0xffffffff } });
    sprite (g, at (121.0f, 18.0f).x, at (121.0f, 18.0f).y, 3.0f, bat, { { 'P', 0xffff6c8a }, { 'R', 0xffffe04a }, { 'W', 0xffffffff } });
    sprite (g, at (130.0f, 36.0f).x, at (130.0f, 36.0f).y - 44.0f, 4.0f, { "..OOOOOO..", ".OOOOOOOO.", "OOKOOOOKOO", "OKWKOOKWKO", "OOKOOOOKOO", "OOOOOOOOOO", "OOMMMMMMOO", "OOMTMTMMOO", ".OOOOOOOO.", "..OO..OO..", ".OOO..OOO." },
            { { 'O', 0xffff8a2c }, { 'K', 0xff3a1408 }, { 'W', 0xffffffff }, { 'M', 0xff5a1a08 }, { 'T', 0xffffffff } });
    g.setColour (Colours::black.withAlpha (0.1f)); // the lines of the tube
    for (float y = area.getY(); y < area.getBottom(); y += 2.5f)
        g.fillRect (area.getX(), y, area.getWidth(), 1.0f);
    frameShade (g, area);
}

void coin (juce::Graphics& g, float x, float y)
{
    glow (g, x, y, 52.0f, Colour (0xffffd23c).withAlpha (0.55f));
    sprite (g, x - 15.0f, y - 18.0f, 3.0f, { "...KKKK...", "..KYYYYK..", ".KYWYYYOK.", "KYWYOOYYOK", "KYWYOYYYOK", "KYYYOYYYOK", "KYYYOYYYOK", "KYYYOOYYOK", "KYYYYYYYOK", ".KYYYYYOK.", "..KOOOOK..", "...KKKK..." },
            { { 'K', 0xff6a3a08 }, { 'Y', 0xffffd23c }, { 'W', 0xfffffbe0 }, { 'O', 0xffe08a14 } });
}

juce::Font plainGeorgia (float size) { return georgia (size * 0.97f); }
juce::Font console (float size) { return sans (size * 0.97f, "Bold").withExtraKerningFactor (0.06f); }
juce::Font terminal (float size) { return typewriter (size * 0.98f); }
using C = juce::Colour;
} // namespace

const Scene& seanceScene() noexcept
{
    static const Scene scene { C (0xff3a1538), C (0xfff6e4ba), C (0xfff0dbab),
                               C (0xff1e0712), C (0xff471329), C (0xff6a1e3c), C (0xff1c0610),
                               C (0xff8a3f9a), C (0xffcf9dff), C (0xff170510),
                               { C (0xfff0d28c), C (0xffa87a34), C (0xff5a3a12) }, { C (0xff5a1c2c), C (0xff431221), C (0xff2c0a15) },
                               plainGeorgia, plainGeorgia, parlour, spiritBoard, crystalKnob, flame };
    return scene;
}

const Scene& satelliteScene() noexcept
{
    static const Scene scene { C (0xffb5852c), C (0xffe9f3f5), C (0xff232b35),
                               C (0xff0c1420), C (0xff1e3045), C (0xff2f4a68), C (0xff1b232d),
                               C (0xff1b7f63), C (0xff4fe8ac), C (0xff050b12),
                               { C (0xfff4f7f9), C (0xffb5bdc4), C (0xff747d86) }, { C (0xffe9ecef), C (0xffdadfe3), C (0xffc3cad0) }, // white, as they're painted
                               console, console, orbit, failingTrace, consoleKnob, beacon };
    return scene;
}

const Scene& insertCoinScene() noexcept
{
    static const Scene scene { C (0xff3a3558), C (0xfffdf6e0), C (0xff26223a),
                               C (0xff171428), C (0xff332c5c), C (0xff4c4288), C (0xff26223a),
                               C (0xffd8362a), C (0xff4fe07a), C (0xff0e0c1a),
                               { C (0xff6a658a), C (0xff454066), C (0xff26223a) }, { C (0xffd3cfc2), C (0xffc8c4b6), C (0xffb5b1a2) }, // grey, as they all were
                               terminal, terminal, lastLevel, scoreBar, pixelKnob, coin };
    return scene;
}
