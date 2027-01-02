#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Shapes, shades and lettering that the real amps' looks (AmpLook.cpp) and the made-up ones' (Scenes.cpp) share.
namespace lookTools
{
using juce::Colour;
namespace Colours = juce::Colours;
using Rect = juce::Rectangle<float>;

inline juce::Point<float> around (float x, float y, float radius, float angle)
{
    return { x + radius * std::sin (angle), y - radius * std::cos (angle) };
}

inline juce::ColourGradient vertical (Rect r, Colour top, Colour middle, Colour bottom)
{
    juce::ColourGradient g (top, r.getX(), r.getY(), bottom, r.getX(), r.getBottom(), false);
    g.addColour (0.5, middle);
    return g;
}

inline juce::ColourGradient chrome (Rect r)
{
    return vertical (r, Colour (0xfff4f6f7), Colour (0xff8f969b), Colour (0xff4c5155));
}

// A soft round shadow.
inline void shadow (juce::Graphics& g, float x, float y, float radius, float strength)
{
    juce::ColourGradient grad (Colours::black.withAlpha (strength), x, y, Colours::transparentBlack, x + radius, y, true);
    grad.addColour (0.6, Colours::black.withAlpha (strength * 0.8f));
    g.setGradientFill (grad);
    g.fillEllipse (x - radius, y - radius, radius * 2.0f, radius * 2.0f);
}

inline void drawLamp (juce::Graphics& g, float x, float y)
{
    juce::ColourGradient glow (Colour (0xbbff3a1c), x, y, Colour (0x00ff3a1c), x + 36.0f, y, true);
    g.setGradientFill (glow);
    g.fillEllipse (x - 36.0f, y - 36.0f, 72.0f, 72.0f);
    const Rect ring (x - 14.0f, y - 14.0f, 28.0f, 28.0f);
    g.setGradientFill (chrome (ring));
    g.fillEllipse (ring);
    juce::ColourGradient jewel (Colour (0xffffd0b8), x - 2.5f, y - 3.0f, Colour (0xff7d0a03), x + 10.0f, y + 6.0f, true);
    jewel.addColour (0.4, Colour (0xffff3b22));
    g.setGradientFill (jewel);
    g.fillEllipse (ring.reduced (4.0f));
}

// ---- Lettering ----
// Windows has none of these typefaces but Georgia. There, each is replaced by the nearest
// one that comes with Windows, sized so its capitals are as tall and as wide, so everything
// still fits. Build with LVAS_WINDOWS_FONTS=1 to see it on the Mac (except the brush script).
#ifndef LVAS_WINDOWS_FONTS
 #define LVAS_WINDOWS_FONTS JUCE_WINDOWS
#endif

inline juce::Font font (const char* family, const char* style, float size, float width = 1.0f)
{
    return juce::Font (juce::FontOptions (family, style, size).withHorizontalScale (width));
}

inline juce::Font georgia (float size) { return font ("Georgia", "Bold", size); }

#if LVAS_WINDOWS_FONTS
inline juce::Font sans (float size, const char* style = "Medium")
{
    const juce::String s (style);
    if (s == "Condensed Bold")
        return font ("Arial", "Bold", size * 0.952f, 0.77f);
    return font ("Arial", s == "Medium" ? "Regular" : style, size * 0.935f);
}
inline juce::Font futura (float size, const char* style) { return font ("Trebuchet MS", juce::String (style) == "Medium" ? "Regular" : style, size * 0.935f); }
inline juce::Font copperplate (float size) { return font ("Georgia", "Bold", size * 0.895f, 1.18f); }
inline juce::Font rounded (float size)     { return font ("Arial", "Bold", size * 0.982f); }
inline juce::Font brush (float size)       { return font ("Segoe Script", "Bold", size, 0.8f); }
inline juce::Font typewriter (float size)  { return font ("Consolas", "Bold", size); }
#else
inline juce::Font sans (float size, const char* style = "Medium") { return font ("Helvetica Neue", style, size); }
inline juce::Font futura (float size, const char* style) { return font ("Futura", style, size); }
inline juce::Font copperplate (float size) { return font ("Copperplate", "Bold", size); }
inline juce::Font rounded (float size)     { return font ("Arial Rounded MT Bold", "Regular", size); }
inline juce::Font brush (float size)       { return font ("Brush Script MT", "Italic", size); }
inline juce::Font typewriter (float size)  { return font ("Menlo", "Bold", size); }
#endif

// ---- For the made-up amps' pictures ----
constexpr float lampX = 866.0f, lampY = 395.0f; // as in layout::lamp, which the pictures are drawn round

inline Rect disc (float x, float y, float radius) { return { x - radius, y - radius, radius * 2.0f, radius * 2.0f }; }

inline void frameShade (juce::Graphics& g, Rect area)
{
    g.setGradientFill ({ Colours::black.withAlpha (0.4f), area.getTopLeft(), Colours::transparentBlack, area.getTopLeft().translated (0, 22.0f), false }); // the frame's shade
    g.fillRect (area.withHeight (22.0f));
}

inline void glow (juce::Graphics& g, float x, float y, float radius, Colour colour)
{
    g.setGradientFill ({ colour, x, y, colour.withAlpha (0.0f), x + radius, y, true });
    g.fillEllipse (disc (x, y, radius));
}

// A lit line: the same one several times, from wide and faint to narrow and bright.
inline void glowingLine (juce::Graphics& g, const juce::Path& p, float width, Colour colour, Colour core)
{
    for (float spread : { 5.0f, 3.2f, 2.0f })
    {
        g.setColour (colour.withAlpha (0.13f));
        g.strokePath (p, juce::PathStrokeType (width * spread, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    g.setColour (colour);
    g.strokePath (p, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (core);
    g.strokePath (p, juce::PathStrokeType (width * 0.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

inline juce::Path arcOf (float x, float y, float radius, float from, float to)
{
    juce::Path p;
    p.addCentredArc (x, y, radius, radius, 0.0f, from, to, true);
    return p;
}

// Ground with a wavy top, filling the picture up to it.
inline void ground (juce::Graphics& g, Rect area, float height, float swell, float waves, float phase, juce::FillType fill)
{
    juce::Path p;
    p.startNewSubPath (area.getX(), area.getBottom());
    for (float x = area.getX(); x <= area.getRight() + 8.0f; x += 8.0f)
    {
        const float at = (x - area.getX()) / area.getWidth() * waves + phase;
        p.lineTo (x, area.getBottom() - height - swell * (std::sin (at) + 0.35f * std::sin (2.7f * at + 1.0f)));
    }
    p.lineTo (area.getRight() + 8.0f, area.getBottom());
    p.closeSubPath();
    g.setFillType (fill);
    g.fillPath (p);
}
} // namespace lookTools
