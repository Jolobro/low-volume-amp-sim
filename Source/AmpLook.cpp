#include "AmpLook.h"

namespace
{
using juce::Colour;
namespace Colours = juce::Colours;
using Rect = juce::Rectangle<float>;

juce::Point<float> around (float x, float y, float radius, float angle)
{
    return { x + radius * std::sin (angle), y - radius * std::cos (angle) };
}

juce::ColourGradient vertical (Rect r, Colour top, Colour middle, Colour bottom)
{
    juce::ColourGradient g (top, r.getX(), r.getY(), bottom, r.getX(), r.getBottom(), false);
    g.addColour (0.5, middle);
    return g;
}

juce::ColourGradient chrome (Rect r)
{
    return vertical (r, Colour (0xfff4f6f7), Colour (0xff8f969b), Colour (0xff4c5155));
}

// A soft round shadow.
void shadow (juce::Graphics& g, float x, float y, float radius, float strength)
{
    juce::ColourGradient grad (Colours::black.withAlpha (strength), x, y, Colours::transparentBlack, x + radius, y, true);
    grad.addColour (0.6, Colours::black.withAlpha (strength * 0.8f));
    g.setGradientFill (grad);
    g.fillEllipse (x - radius, y - radius, radius * 2.0f, radius * 2.0f);
}

// One seamless tile of pebbled vinyl, black or orange, lit from the top left.
juce::Image makeTolex (bool orange)
{
    static constexpr int n = 256; // static, for Microsoft's compiler: the lambda below uses it
    juce::Random rng (7);
    std::vector<float> h ((size_t) (n * n)), t (h.size());
    for (auto& v : h)
        v = rng.nextFloat();
    auto at = [] (const std::vector<float>& v, int x, int y) { return v[(size_t) (((y + n) % n) * n + (x + n) % n)]; };
    for (int pass = 0; pass < 3; ++pass) // blur into pebbles
    {
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x)
                t[(size_t) (y * n + x)] = (at (h, x, y) * 2.0f + at (h, x - 1, y) + at (h, x + 1, y) + at (h, x, y - 1) + at (h, x, y + 1)
                                           + at (h, x - 1, y - 1) + at (h, x + 1, y + 1)) / 8.0f;
        std::swap (h, t);
    }
    juce::Image img (juce::Image::RGB, n, n, false);
    juce::Image::BitmapData px (img, juce::Image::BitmapData::writeOnly);
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x)
        {
            const float slope = at (h, x + 1, y + 1) - at (h, x - 1, y - 1);
            const auto v = (juce::uint8) juce::jlimit (14.0f, 92.0f, 38.0f + 190.0f * slope);
            px.setPixelColour (x, y, orange ? Colour (0xffe8650f).withMultipliedBrightness (0.68f + (float) v / 118.0f) : Colour (v, v, (juce::uint8) (v + 3)));
        }
    return img;
}

void drawScrew (juce::Graphics& g, float x, float y)
{
    const Rect r (x - 5.5f, y - 5.5f, 11.0f, 11.0f);
    shadow (g, x, y + 1.0f, 8.0f, 0.6f);
    g.setGradientFill (chrome (r));
    g.fillEllipse (r);
    g.setColour (Colour (0xff333333));
    g.drawLine (x - 3.6f, y - 1.8f, x + 3.6f, y + 1.8f, 1.5f);
}

void drawLamp (juce::Graphics& g, float x, float y)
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

void drawArrow (juce::Graphics& g, float x, float y, float size, Colour colour)
{
    juce::Path p;
    p.startNewSubPath (x - size, y - size * 0.5f);
    p.lineTo (x, y + size * 0.6f);
    p.lineTo (x + size, y - size * 0.5f);
    g.setColour (colour);
    g.strokePath (p, juce::PathStrokeType (size * 0.36f));
}

// Seven-segment digits, lit red, with the unlit segments just showing.
void drawLedDigits (juce::Graphics& g, const juce::String& text, Rect area)
{
    g.setColour (Colour (0xff180504));
    g.fillRoundedRectangle (area, 2.5f);
    g.setColour (Colour (0xff3a3b3f));
    g.drawRoundedRectangle (area, 2.5f, 0.9f);

    const float h = area.getHeight() * 0.62f, w = h * 0.52f, gap = h * 0.26f, t = h * 0.13f;
    const int cells = text.removeCharacters (".").length();
    const float pointGap = gap * 0.9f; // extra room for a decimal point
    float x = area.getCentreX() - ((float) cells * (w + gap) - gap + (text.containsChar ('.') ? pointGap : 0.0f)) * 0.5f;
    const float top = area.getCentreY() - h * 0.5f;
    for (auto c = text.getCharPointer(); ! c.isEmpty();)
    {
        const auto ch = c.getAndAdvance();
        if (ch == '.')
        {
            g.setColour (Colour (0xffff3a28));
            g.fillEllipse (x + (pointGap - gap) * 0.5f - t * 0.8f, top + h - t * 1.1f, t * 1.6f, t * 1.6f);
            x += pointGap;
            continue;
        }
        // Bits: top, upper right, lower right, bottom, lower left, upper left, middle.
        constexpr int digits[] = { 0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f };
        const int lit = ch >= '0' && ch <= '9' ? digits[ch - '0'] : ch == '-' ? 0x40 : ch == 'o' ? 0x3f : ch == 'F' ? 0x71 : 0;
        const juce::Line<float> segments[] = { { x, top, x + w, top }, { x + w, top, x + w, top + h * 0.5f }, { x + w, top + h * 0.5f, x + w, top + h }, { x, top + h, x + w, top + h },
                                               { x, top + h * 0.5f, x, top + h }, { x, top, x, top + h * 0.5f }, { x, top + h * 0.5f, x + w, top + h * 0.5f } };
        for (int i = 0; i < 7; ++i)
        {
            const auto& s = segments[i];
            const float inset = t * 0.6f / s.getLength();
            g.setColour ((lit >> i & 1) != 0 ? Colour (0xffff3a28) : Colour (0xff3a0d09));
            g.drawLine ({ s.getPointAlongLineProportionally (inset), s.getPointAlongLineProportionally (1.0f - inset) }, t);
        }
        x += w + gap;
    }
}

// A dyed knob's version of one of the plain one's shades, from nearly black to white: the same light and shadow in
// another colour. A black knob is lifted a lot, or the colour would hardly show.
Colour dyed (Colour shade, Colour dye, bool blackKnob)
{
    if (dye.isTransparent())
        return shade;
    const float light = shade.getBrightness(), t = blackKnob ? 0.3f + 2.9f * light : 1.2f * light;
    const auto full = t < 1.0f ? Colours::black.interpolatedWith (dye, t) : dye.interpolatedWith (Colours::white, juce::jmin (0.75f, (t - 1.0f) * (blackKnob ? 0.5f : 2.6f)));
    return full.withAlpha (shade.getAlpha());
}

// ---- Lettering ----
// Windows has none of these typefaces but Georgia. There, each is replaced by the nearest
// one that comes with Windows, sized so its capitals are as tall and as wide, so everything
// still fits. Build with LVAS_WINDOWS_FONTS=1 to see it on the Mac (except the brush script).
#ifndef LVAS_WINDOWS_FONTS
 #define LVAS_WINDOWS_FONTS JUCE_WINDOWS
#endif

juce::Font font (const char* family, const char* style, float size, float width = 1.0f)
{
    return juce::Font (juce::FontOptions (family, style, size).withHorizontalScale (width));
}

juce::Font georgia (float size) { return font ("Georgia", "Bold", size); }

#if LVAS_WINDOWS_FONTS
juce::Font sans (float size, const char* style = "Medium")
{
    const juce::String s (style);
    if (s == "Condensed Bold")
        return font ("Arial", "Bold", size * 0.952f, 0.77f);
    return font ("Arial", s == "Medium" ? "Regular" : style, size * 0.935f);
}
juce::Font futura (float size, const char* style) { return font ("Trebuchet MS", juce::String (style) == "Medium" ? "Regular" : style, size * 0.935f); }
juce::Font copperplate (float size) { return font ("Georgia", "Bold", size * 0.895f, 1.18f); }
juce::Font rounded (float size)     { return font ("Arial", "Bold", size * 0.982f); }
juce::Font brush (float size)       { return font ("Segoe Script", "Bold", size, 0.8f); }
#else
juce::Font sans (float size, const char* style = "Medium") { return font ("Helvetica Neue", style, size); }
juce::Font futura (float size, const char* style) { return font ("Futura", style, size); }
juce::Font copperplate (float size) { return font ("Copperplate", "Bold", size); }
juce::Font rounded (float size)     { return font ("Arial Rounded MT Bold", "Regular", size); }
juce::Font brush (float size)       { return font ("Brush Script MT", "Italic", size); }
#endif
} // namespace

// ---- AmpLook ---------------------------------------------------------------------

AmpLook::AmpLook (const lvas::AmpModel& amp)
    : vox (amp.look == lvas::AmpLookType::voxPanel || amp.look == lvas::AmpLookType::voxGreyPanel),
      voxGrey (amp.look == lvas::AmpLookType::voxGreyPanel),
      mesa (amp.look == lvas::AmpLookType::mesaPanel || amp.look == lvas::AmpLookType::rackPanel),
      rack (amp.look == lvas::AmpLookType::rackPanel),
      blackface (amp.look == lvas::AmpLookType::blackPanel),
      hotRod (amp.look == lvas::AmpLookType::hotRodPanel),
      jazz (amp.look == lvas::AmpLookType::jazzPanel),
      krueger (amp.look == lvas::AmpLookType::kruegerPanel),
      hiwatt (amp.look == lvas::AmpLookType::hiwattPanel),
      orange (amp.look == lvas::AmpLookType::orangePanel),
      whitePiping (amp.look == lvas::AmpLookType::jcmPanel),
      blackCloth (amp.look == lvas::AmpLookType::goldPanel || whitePiping),
      plexi (amp.look == lvas::AmpLookType::plexiPanel || orange || blackCloth),
      bright (lvas::hasBrightSwitch (amp.toneCircuit)),
      contour (lvas::hasContourSwitch (amp.toneCircuit)),
      extraKnob (lvas::toneKnobCount (amp.toneCircuit) > 3 && ! krueger),
      small (layout::smallRow (amp)),
      depthName (amp.depthName()),
      numCones (amp.numCones),
      modelWords (juce::StringArray::fromTokens (amp.name.fromFirstOccurrenceOf (" ", false, false), false)),
      toneCount (lvas::toneKnobCount (amp.toneCircuit)),
      brightName (lvas::brightSwitchName (amp.toneCircuit)),
      toneNames (lvas::toneKnobNames (amp.toneCircuit)),
      ink (voxGrey ? 0xfff1f1ec : vox ? 0xfff2dfb4 : mesa ? 0xfff3eddc : hotRod ? 0xfff4f3ee : plexi ? 0xfff6efdc : 0xffeef0f1),
      panelInk (plexi ? Colour (0xff17130c) : ink)
{
    if (amp.channels.size() > 1)
        for (const auto& c : amp.channels)
            jackNames.insert (plexi ? -1 : 0, plexi ? "Input " + c.name : c.name); // see layout::jackPlace

    const auto dark = vox && ! voxGrey ? Colour (0xff2a100c) : Colour (0xff1a1b1d);
    setColour (juce::ComboBox::textColourId, ink);
    setColour (juce::Label::textColourId, panelInk);
    setColour (juce::Label::textWhenEditingColourId, ink);
    setColour (juce::Label::backgroundWhenEditingColourId, dark);
    setColour (juce::Label::outlineWhenEditingColourId, ink.withAlpha (0.5f));
    setColour (juce::TextEditor::highlightColourId, ink.withAlpha (0.3f));
    setColour (juce::TextEditor::highlightedTextColourId, ink);
    setColour (juce::CaretComponent::caretColourId, ink);
    setColour (juce::PopupMenu::backgroundColourId, dark);
    setColour (juce::PopupMenu::textColourId, ink);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, Colour (voxGrey ? 0xff6b7075 : vox ? 0xff7c2b22 : rack ? 0xffa3231a : mesa ? 0xffb35a10 : blackface ? 0xff5d6468 : hotRod ? 0xff7d7354 : jazz ? 0xff7d6a35 : krueger ? 0xff4d6370 : hiwatt ? 0xff5a5e62 : orange ? 0xffc4540c : plexi ? 0xff8a6a2c : 0xffb3231a));
    setColour (juce::PopupMenu::highlightedTextColourId, Colours::white);
    setColour (juce::BubbleComponent::backgroundColourId, dark);
    setColour (juce::BubbleComponent::outlineColourId, ink.withAlpha (0.5f));
    setColour (juce::TextButton::textColourOffId, ink);
    setColour (juce::TextButton::textColourOnId, ink);
    setColour (juce::TooltipWindow::textColourId, ink);
}

juce::Font AmpLook::nameFont (float size) const
{
    if (orange) // heavy, rounded capitals
        return rounded (size * 0.98f).withExtraKerningFactor (0.04f);
    if (blackface || plexi) // brush lettering, like the panel's
        return brush (size * 1.3f);
    if (mesa) // wide, engraved capitals, like the maker's plate
        return copperplate (size > 22.0f ? size * 0.96f : size * 0.82f);
    if (hotRod) // the small capitals on its badge
        return size > 22.0f ? sans (size * 1.08f, "Condensed Bold").withExtraKerningFactor (0.07f) : sans (size * 0.92f, "Condensed Bold").withExtraKerningFactor (0.02f);
    if (krueger || hiwatt) // wide, plain capitals
        return sans (size, "Bold").withExtraKerningFactor (0.06f);
    if (jazz) // the narrow capitals of its name plate
        return sans (size * 1.1f, "Condensed Bold").withExtraKerningFactor (0.02f);
    return vox ? georgia (size) : sans (size, "Bold Italic");
}

juce::Font AmpLook::labelFont (float size) const
{
    if (blackface)
        return futura (size - 1.5f, "Bold").withExtraKerningFactor (0.05f);
    if (mesa)
        return sans (size - 1.5f, "Bold").withExtraKerningFactor (0.02f);
    if (hotRod || jazz || krueger || hiwatt || plexi)
        return sans (jazz || krueger || hiwatt || plexi ? size - 1.0f : size, "Bold").withExtraKerningFactor (0.02f);
    return vox ? georgia (size - 1.5f).withExtraKerningFactor (0.09f) : sans (size, "Bold");
}

juce::Font AmpLook::valueFont (float size) const { return sans (size); }

juce::ColourGradient AmpLook::trim (Rect r) const
{
    if (blackface) // the white line round the panel
        return vertical (r, Colour (0xfff4f4f0), Colour (0xffeeeeea), Colour (0xffdededa));
    if (mesa) // grey piping
        return vertical (r, Colour (0xff85888c), Colour (0xff66696d), Colour (0xff505357));
    if (orange) // the cream edge of its panel, and dark round the cloth
        return vertical (r, Colour (0xff4a3a2a), Colour (0xff35281c), Colour (0xff251b12));
    if (blackCloth && ! whitePiping) // gold piping
        return vertical (r, Colour (0xffd9bb80), Colour (0xffb8954f), Colour (0xff8d6e35));
    if (plexi || hiwatt) // white piping
        return vertical (r, Colour (0xfff3f0e6), Colour (0xffe4e0d3), Colour (0xffc9c4b4));
    if (voxGrey) // white piping
        return vertical (r, Colour (0xfff3f1ea), Colour (0xffdcdad2), Colour (0xffb9b7af));
    return vox ? vertical (r, Colour (0xfff0d89a), Colour (0xffb98f45), Colour (0xff7d5c25)) : chrome (r);
}

juce::ColourGradient AmpLook::panelFill (Rect r) const
{
    if (blackface)
        return vertical (r, Colour (0xff1b1b1d), Colour (0xff131315), Colour (0xff0d0d0f));
    if (jazz || krueger || hiwatt)
        return vertical (r, Colour (0xff161719), Colour (0xff0f1011), Colour (0xff0b0b0c));
    if (orange) // cream
        return vertical (r, Colour (0xfff5efdf), Colour (0xffece5d1), Colour (0xffded5bd));
    if (plexi) // gold
        return vertical (r, Colour (0xffd9bb80), Colour (0xffcdac6d), Colour (0xffbb985a));
    if (hotRod)
        return vertical (r, Colour (0xff202123), Colour (0xff18191a), Colour (0xff111213));
    if (rack)
        return vertical (r, Colour (0xff1d1d1f), Colour (0xff161618), Colour (0xff101012));
    if (mesa)
        return vertical (r, Colour (0xff2a2a2e), Colour (0xff232327), Colour (0xff1b1b1e));
    if (voxGrey)
        return vertical (r, Colour (0xff777b80), Colour (0xff686c71), Colour (0xff55595d));
    return vox ? vertical (r, Colour (0xff7c2b22), Colour (0xff6a2019), Colour (0xff4e1510))
               : vertical (r, Colour (0xff2b2c2f), Colour (0xff1f2022), Colour (0xff131315));
}

void AmpLook::drawLettering (juce::Graphics& g, const juce::String& text, float size, juce::Rectangle<int> area, juce::Justification just) const
{
    g.setColour (panelInk);
    g.setFont (labelFont (size));
    g.drawText (vox || mesa || blackface || hotRod || jazz || krueger || hiwatt || plexi ? text.toUpperCase() : text, area, just, false);
}

void AmpLook::drawTicks (juce::Graphics& g, int x, int y, int radius, bool numbers) const
{
    const auto cx = (float) x, cy = (float) y, r = (float) radius;
    g.setColour (panelInk);
    if (blackface) // the scale is on the knob: the panel only has a pointer above it
    {
        const float top = cy - r * 1.24f, half = numbers ? 5.5f : 4.0f;
        juce::Path pointer;
        pointer.addTriangle (cx - half, top - half * 1.9f, cx + half, top - half * 1.9f, cx, top);
        g.fillPath (pointer);
        return;
    }
    if (mesa) // the real one has no scale at all, so it's kept faint
    {
        g.setColour (ink.withAlpha (0.55f));
        for (int i = 0; i <= 10; ++i)
        {
            const float a = knobs::angle ((float) i / 10.0f), from = r * 1.12f + 4.0f;
            g.drawLine ({ around (cx, cy, from, a), around (cx, cy, from + (i % 5 == 0 ? 6.0f : 3.5f), a) }, 1.3f);
        }
        return;
    }
    if (jazz) // a ring round the knob, with only 0, 5 and 10 numbered
    {
        const float ring = r * 1.16f;
        juce::Path arc;
        arc.addCentredArc (cx, cy, ring, ring, 0.0f, knobs::angle (0.0f), knobs::angle (1.0f), true);
        g.strokePath (arc, juce::PathStrokeType (1.2f));
        for (int i = 0; i <= 10; ++i)
        {
            const float a = knobs::angle ((float) i / 10.0f);
            g.drawLine ({ around (cx, cy, ring, a), around (cx, cy, ring + (i % 5 == 0 ? 6.5f : 4.0f), a) }, 1.4f);
            if (! numbers || i % 5 != 0)
                continue;
            const auto p = around (cx, cy, ring + 15.0f, a);
            g.setFont (sans (13.0f, "Bold"));
            g.drawText (juce::String (i), Rect (p.x - 12.0f, p.y - 8.0f, 24.0f, 16.0f), juce::Justification::centred, false);
        }
        return;
    }
    for (int i = 0; i <= 10; i += plexi && numbers ? 2 : 1) // the Marshall has the even ones
    {
        const float a = knobs::angle ((float) i / 10.0f);
        if ((! hotRod && ! plexi) || ! numbers) // these have only the numbers
            g.drawLine ({ around (cx, cy, r + 5.0f, a), around (cx, cy, r + (numbers ? 9.0f : 11.0f), a) }, 1.5f);
        if (numbers)
        {
            const auto p = around (cx, cy, r + 16.0f, a);
            g.setFont (hotRod ? sans (15.0f, "Condensed Bold") : sans (12.0f, "Bold"));
            g.drawText (juce::String (i), Rect (p.x - 12.0f, p.y - 8.0f, 24.0f, 16.0f), juce::Justification::centred, false);
        }
    }
}

void AmpLook::drawGrille (juce::Graphics& g, Rect area) const
{
    juce::Graphics::ScopedSaveState saved (g);
    g.reduceClipRegion (area.toNearestInt());

    if (voxGrey) // black, crossed by thin threads: white one way, red and green the other
    {
        g.fillAll (Colour (0xff131416));
        juce::Random rng (9);
        for (float y = area.getY(); y < area.getBottom(); y += 2.0f) // its weave
        {
            g.setColour (Colours::white.withAlpha (0.015f + 0.02f * rng.nextFloat()));
            g.fillRect (area.getX(), y, area.getWidth(), 1.0f);
        }
        constexpr float w = 26.0f, h = 36.0f;
        const float drop = area.getHeight(), run = drop * w / h;
        int i = 0;
        for (float x = area.getX() - run - w; x < area.getRight() + run + w; x += w, ++i)
        {
            g.setColour (Colour (i % 2 == 0 ? 0xffb0564e : 0xff5b9a78));
            g.drawLine (x, area.getY(), x + run, area.getBottom(), 1.1f);
            g.setColour (Colour (0xffc9c9c4));
            g.drawLine (x, area.getY(), x - run, area.getBottom(), 1.1f);
        }
    }
    else if (vox) // brown diamonds
    {
        g.fillAll (Colour (0xff3f271a));
        constexpr float w = 26.0f, h = 36.0f;
        for (float y = area.getY() - h; y < area.getBottom() + h; y += h)
            for (float x = area.getX() - w; x < area.getRight() + w; x += w)
            {
                auto diamond = [&] (float scale)
                {
                    juce::Path p;
                    const float cx = x + w * 0.5f, cy = y + h * 0.5f;
                    p.addQuadrilateral (cx - w * 0.5f * scale, cy, cx, cy - h * 0.5f * scale, cx + w * 0.5f * scale, cy, cx, cy + h * 0.5f * scale);
                    return p;
                };
                g.setColour (Colour (0xff4d3020));
                g.fillPath (diamond (1.0f));
                g.setColour (Colour (0xffb08a5a));
                g.strokePath (diamond (1.0f), juce::PathStrokeType (0.9f));
                g.setColour (Colour (0xff2a1810));
                g.fillPath (diamond (0.39f));
                g.setColour (Colour (0xff8a6840));
                g.strokePath (diamond (0.39f), juce::PathStrokeType (0.8f));
            }
    }
    else if (mesa) // black, in a coarse basket weave
    {
        g.fillAll (Colour (0xff0d0d10));
        int row = 0;
        for (float y = area.getY(); y < area.getBottom(); y += 4.0f, ++row)
            for (float x = area.getX() - (row % 2 == 0 ? 0.0f : 4.0f); x < area.getRight(); x += 8.0f)
            {
                g.setColour (Colour (0xff2c2c33)); // a thread going over, left to right
                g.fillRoundedRectangle (x + 0.5f, y + 0.8f, 5.4f, 2.3f, 1.0f);
                g.setColour (Colour (0xff3b3b43));
                g.fillRect (x + 1.2f, y + 1.0f, 3.8f, 0.7f);
                g.setColour (Colour (0xff1d1d22)); // and one going down between them
                g.fillRect (x + 6.3f, y, 1.2f, 4.0f);
            }
    }
    else if (blackface || hotRod) // silver cloth: light ribs, with pairs of dark threads showing between them
    {
        // The Hot Rod's is the same cloth, aged.
        const Colour base (hotRod ? 0xff8d8467 : 0xff9b9c98), rib (hotRod ? 0xffd2c9a6 : 0xffc3c4bf), thread (hotRod ? 0xff3d382b : 0xff3b3c3b),
                     gap (hotRod ? 0xff6f674e : 0xff777874), glint (hotRod ? 0xfffff8e0 : 0xffffffff);
        g.fillAll (base);
        juce::Random rng (5);
        for (float y = area.getY(); y < area.getBottom(); y += 5.0f)
        {
            g.setColour (rib);
            g.fillRect (area.getX(), y, area.getWidth(), 1.7f);
            for (float x = area.getX(); x < area.getRight(); x += 10.0f)
            {
                g.setColour (thread);
                g.fillRect (x + 1.0f, y + 2.2f, 7.0f, 0.9f);
                g.fillRect (x + 1.0f, y + 3.7f, 7.0f, 0.8f);
                g.setColour (gap); // the gap between groups
                g.fillRect (x + 8.7f, y, 0.8f, 5.0f);
                if (rng.nextFloat() < 0.5f) // the metallic thread catching the light
                {
                    g.setColour (glint.withAlpha (0.35f + 0.6f * rng.nextFloat()));
                    g.fillRect (x + 1.0f + 5.0f * rng.nextFloat(), y + 0.3f, 2.6f, 1.0f);
                }
            }
        }
    }
    else if (orange) // brown basket weave, with a pale fleck
    {
        g.fillAll (Colour (0xff2c2219));
        juce::Random rng (11);
        constexpr float cell = 7.0f;
        int row = 0;
        for (float y = area.getY(); y < area.getBottom(); y += cell, ++row)
        {
            int col = row;
            for (float x = area.getX(); x < area.getRight(); x += cell, ++col)
                for (int thread = 0; thread < 3; ++thread)
                {
                    const float along = 0.6f + (float) thread * 2.1f, level = 0.75f + 0.25f * rng.nextFloat();
                    g.setColour (Colour (thread == 1 ? 0xffb09468 : 0xff7a5f42).withMultipliedBrightness (level));
                    if (col % 2 == 0)
                        g.fillRect (x + 0.3f, y + along, cell - 0.6f, 1.4f);
                    else
                        g.fillRect (x + along, y + 0.3f, 1.4f, cell - 0.6f);
                }
        }
    }
    else if (hiwatt) // salt and pepper: grey and white flecks on black
    {
        g.fillAll (Colour (0xff1c1d1f));
        juce::Random rng (13);
        for (float y = area.getY(); y < area.getBottom(); y += 2.0f)
            for (float x = area.getX(); x < area.getRight(); x += 2.5f)
            {
                const float v = rng.nextFloat();
                g.setColour (Colour (v > 0.8f ? 0xffd3d5d5 : v > 0.42f ? 0xff85888a : 0xff34363a).withAlpha (0.55f + 0.4f * rng.nextFloat()));
                g.fillRect (x, y + 0.2f, 2.1f, 1.4f);
            }
    }
    else if (blackCloth) // fine and nearly plain
    {
        g.fillAll (Colour (0xff101011));
        juce::Random rng (15);
        int row = 0;
        for (float y = area.getY(); y < area.getBottom(); y += 2.5f, ++row)
            for (float x = area.getX() - (row % 2 == 0 ? 0.0f : 1.5f); x < area.getRight(); x += 3.0f)
            {
                g.setColour (Colours::white.withAlpha (0.07f + 0.08f * rng.nextFloat()));
                g.fillRect (x, y, 1.9f, 1.1f);
            }
    }
    else if (plexi) // black and white: rows of short pale threads with dark lines between them
    {
        g.fillAll (Colour (0xff23241f));
        juce::Random rng (7);
        int row = 0;
        for (float y = area.getY(); y < area.getBottom(); y += 4.5f, ++row)
        {
            const float level = 0.62f + 0.16f * rng.nextFloat(); // the rows aren't all alike
            for (float x = area.getX() - (row % 2 == 0 ? 0.0f : 2.0f); x < area.getRight(); x += 4.0f)
            {
                g.setColour (Colour (0xffd9d8cc).withAlpha (level + 0.12f * rng.nextFloat()));
                g.fillRect (x + 0.4f, y + 0.6f, 2.7f, 1.7f);
                g.setColour (Colour (0xff8e8e84).withAlpha (0.55f));
                g.fillRect (x + 2.4f, y + 2.9f, 1.3f, 0.9f);
            }
        }
    }
    else if (jazz) // black, with a grid of white threads
    {
        g.fillAll (Colour (0xff151516));
        juce::Random rng (9);
        constexpr float cell = 9.0f;
        for (float y = area.getY(); y < area.getBottom(); y += 1.5f) // the black cloth's own texture
            for (float x = area.getX(); x < area.getRight(); x += 3.0f)
            {
                g.setColour (Colours::white.withAlpha (0.07f * rng.nextFloat()));
                g.fillRect (x, y, 1.6f, 0.8f);
            }
        for (float x = area.getX() + 4.0f; x < area.getRight(); x += cell)
            for (float y = area.getY(); y < area.getBottom(); y += 3.0f) // twisted, so it's uneven along its length
            {
                g.setColour (Colour (0xffd9dbd9).withAlpha (0.45f + 0.3f * rng.nextFloat()));
                g.fillRect (x, y, 1.0f, 3.0f);
            }
        for (float y = area.getY() + 4.0f; y < area.getBottom(); y += cell)
            for (float x = area.getX(); x < area.getRight(); x += 3.0f)
            {
                g.setColour (Colour (0xffd9dbd9).withAlpha (0.45f + 0.3f * rng.nextFloat()));
                g.fillRect (x, y, 3.0f, 1.0f);
            }
    }
    else // silver and black weave
    {
        g.fillAll (Colour (0xff3a3d40));
        g.setColour (Colour (0xff8d9296));
        for (float y = area.getY(); y < area.getBottom(); y += 4.0f)
            g.fillRect (area.getX(), y + 1.2f, area.getWidth(), 1.5f);
        g.setColour (Colour (0xff17181a));
        for (float x = area.getX(); x < area.getRight(); x += 4.0f)
            g.fillRect (x + 1.2f, area.getY(), 1.7f, area.getHeight());
        g.setColour (Colour (0xffc9ced1));
        int row = 0;
        for (float y = area.getY(); y < area.getBottom(); y += 4.0f, ++row)
            for (float x = area.getX() + (row % 2 == 0 ? 0.0f : 4.0f); x < area.getRight(); x += 8.0f)
                g.fillRect (x + 1.0f, y + 1.2f, 2.0f, 1.5f);
    }

    // The speakers behind the cloth: one in the middle, a pair, or a row of four small ones.
    const float cy = numCones > 2 ? area.getCentreY() + 14.0f : area.getBottom() + 6.0f, r = numCones > 2 ? 108.0f : 168.0f;
    const auto speakers = numCones > 2 ? std::vector<float> { 0.125f, 0.375f, 0.625f, 0.875f } : numCones > 1 ? std::vector<float> { 0.29f, 0.71f } : std::vector<float> { 0.5f };
    for (auto position : speakers)
    {
        const float cx = area.getX() + area.getWidth() * position;
        juce::ColourGradient grad (Colours::black.withAlpha (blackface || hotRod ? 0.16f : 0.42f), cx, cy, Colours::transparentBlack, cx + r, cy, true);
        grad.addColour (0.72, Colours::black.withAlpha (blackface || hotRod ? 0.13f : 0.36f));
        g.setGradientFill (grad);
        g.fillEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f);
        if (jazz) // the silver caps in the middle show through
        {
            constexpr float cap = 52.0f;
            juce::ColourGradient shine (Colours::white.withAlpha (0.26f), cx, cy, Colours::transparentWhite, cx + cap, cy, true);
            shine.addColour (0.75, Colours::white.withAlpha (0.17f));
            g.setGradientFill (shine);
            g.fillEllipse (cx - cap, cy - cap, cap * 2.0f, cap * 2.0f);
        }
    }

    // Shade cast by the frame.
    auto shade = [&] (Rect strip, juce::Point<float> from, juce::Point<float> to, float alpha)
    {
        g.setGradientFill ({ Colours::black.withAlpha (alpha), from, Colours::transparentBlack, to, false });
        g.fillRect (strip);
    };
    shade (area.withHeight (34.0f), area.getTopLeft(), area.getTopLeft().translated (0, 34.0f), 0.6f);
    shade (area.withTop (area.getBottom() - 20.0f), area.getBottomLeft(), area.getBottomLeft().translated (0, -20.0f), 0.35f);
    shade (area.withWidth (34.0f), area.getTopLeft(), area.getTopLeft().translated (34.0f, 0), 0.4f);
    shade (area.withLeft (area.getRight() - 34.0f), area.getTopRight(), area.getTopRight().translated (-34.0f, 0), 0.4f);
}

void AmpLook::drawBackground (juce::Graphics& g) const
{
    g.setFillType (juce::FillType (makeTolex (orange), juce::AffineTransform::scale (0.5f)));
    g.fillRect (0, 0, layout::width, layout::height);

    // Panel, with faint horizontal brushing.
    const auto panel = layout::panel.toFloat();
    juce::DropShadow (Colours::black.withAlpha (0.7f), 10, { 0, 3 }).drawForRectangle (g, layout::panel);
    if (hotRod || plexi) // just an edge: the real panel is set into the covering
        g.setColour (Colour (orange ? 0xff3a2a18 : plexi ? 0xff5e4a25 : 0xff3c3d40));
    else
        g.setGradientFill (trim (panel));
    g.fillRoundedRectangle (panel, 5.0f);
    const auto face = panel.reduced (blackface ? 3.0f : mesa ? 2.0f : hotRod || plexi ? 1.0f : 4.0f);
    g.setGradientFill (panelFill (face));
    g.fillRoundedRectangle (face, 3.0f);
    juce::Random rng (3);
    for (float y = face.getY() + 1.0f; y < face.getBottom() - 1.0f; y += 0.5f)
    {
        g.setColour (Colours::white.withAlpha (rng.nextFloat() * (vox ? 0.045f : 0.035f)));
        const float x = face.getX() + rng.nextFloat() * face.getWidth() * 0.5f;
        g.fillRect (x, y, face.getRight() - x - rng.nextFloat() * face.getWidth() * 0.4f, 0.5f);
    }
    if (jazz) // slate green behind the tone controls, as on the real one, and gold behind Drive, Artifacts and Master instead of its chorus
    {
        const float top = face.getY() + 8.0f, height = (float) layout::dividerY - top - 8.0f;
        const float left = face.getX() + 8.0f, middle = (float) (layout::toneX (toneCount, toneCount - 1, false) + layout::driveX) * 0.5f, right = (float) layout::levelMeter.getX() - 14.0f;
        const Rect slate (left, top, middle - left - 2.0f, height), gold (middle + 2.0f, top, right - middle - 2.0f, height);
        g.setGradientFill (vertical (slate, Colour (0xff3a4a4a), Colour (0xff334242), Colour (0xff2b3838)));
        g.fillRect (slate);
        g.setGradientFill (vertical (gold, Colour (0xff85713c), Colour (0xff786535), Colour (0xff67562b)));
        g.fillRect (gold);
        g.setColour (ink.withAlpha (0.8f)); // lines between the knobs
        for (size_t i = 0; i + 1 < layout::bigToneKnobs (toneCount, krueger); ++i)
            g.fillRect ((float) (layout::toneX (toneCount, i, false) + layout::toneX (toneCount, i + 1, false)) * 0.5f - 0.6f, top + 10.0f, 1.2f, height - 20.0f);
        for (auto [a, b] : { std::pair { layout::driveX, layout::artifactsX }, std::pair { layout::artifactsX, layout::masterX } })
            g.fillRect ((float) (a + b) * 0.5f - 0.6f, top + 10.0f, 1.2f, height - 20.0f);
    }
    if (krueger) // the grey strip its controls are on
    {
        const Rect strip (face.getX() + 8.0f, face.getY() + 8.0f, face.getWidth() - 16.0f, (float) layout::dividerY - face.getY() - 16.0f);
        g.setGradientFill (vertical (strip, Colour (0xff737b80), Colour (0xff666e73), Colour (0xff596065)));
        g.fillRoundedRectangle (strip, 3.0f);

        // The bracket over the tone controls.
        const float left = strip.getX() + 6.0f, right = (float) layout::toneX (toneCount, toneCount - 1, true) + 43.0f, y = strip.getY() + 16.0f;
        const Rect title ((left + right) * 0.5f - 82.0f, y - 8.0f, 164.0f, 16.0f);
        g.setColour (ink);
        for (auto [from, to] : { std::pair { left, title.getX() }, std::pair { title.getRight(), right } })
            g.fillRect (from, y - 0.6f, to - from, 1.2f);
        for (float x : { left, right - 1.2f })
            g.fillRect (x, y, 1.2f, strip.getBottom() - y - 8.0f);
        g.setFont (sans (12.0f, "Bold").withExtraKerningFactor (0.03f));
        g.drawText ("ACTIVE EQUALIZATION", title, juce::Justification::centred, false);
    }
    if (rack || (! blackface && ! mesa && ! hotRod && ! jazz && ! krueger && ! hiwatt && ! plexi)) // the others have none showing
    for (auto corner : { face.getTopLeft().translated (14, 14), face.getTopRight().translated (-14, 14),
                         face.getBottomLeft().translated (14, -14), face.getBottomRight().translated (-14, -14) })
        drawScrew (g, corner.x, corner.y);

    // Printed scales and lettering.
    auto centred = [] (int x, int y) { return juce::Rectangle<int> (x - 70, y - 11, 140, 22); };
    for (size_t i = 0; i < layout::bigToneKnobs (toneCount, krueger); ++i)
    {
        const int x = layout::toneX (toneCount, i, krueger);
        if (krueger) // no numbers, but the frequency each one works at
        {
            drawTicks (g, x, layout::bigY, layout::rowToneRadius, false);
            drawLettering (g, toneNames[i], 15.0f, centred (x, layout::bigLabelY - 25), juce::Justification::centred);
            g.setFont (sans (13.0f, "Bold"));
            const char* frequencies[] = { "4 kHz", "1 kHz", "250 Hz", "60 Hz" };
            g.drawText (frequencies[i], centred (x, layout::bigLabelY - 4), juce::Justification::centred, false);
            continue;
        }
        drawTicks (g, x, layout::bigY, layout::toneRadius, true);
        drawLettering (g, toneNames[i], 17.0f, centred (x, layout::bigLabelY), juce::Justification::centred);
    }
    for (auto [x, text] : { std::pair { layout::driveX, "Drive" }, std::pair { layout::artifactsX, "Artifacts" }, std::pair { layout::masterX, "Master" } })
    {
        drawTicks (g, x, layout::bigY, layout::artifactsRadius, true);
        drawLettering (g, text, 17.0f, centred (x, layout::bigLabelY), juce::Justification::centred);
    }

    for (auto meter : { layout::levelMeter, layout::gainMeter })
    {
        g.setColour (Colour (0xff0c0c0d));
        g.fillRoundedRectangle (meter.translated (0, raisesMeters() ? layout::meterShift : 0).toFloat().expanded (4.0f), 6.0f);
    }
    for (int i = 0; i < jackNames.size(); ++i)
        drawLettering (g, jackNames[i], 14.0f, centred (layout::jackX ((size_t) jackNames.size(), (size_t) i), layout::bigLabelY + 2), juce::Justification::centred);

    if (bright)
        drawLettering (g, brightName, 14.0f, centred (contour ? layout::brightBesideContourX : layout::brightX (extraKnob), layout::bigLabelY + 2), juce::Justification::centred);
    if (contour)
        drawLettering (g, "Contour", 14.0f, centred (layout::contourX, layout::bigLabelY + 2), juce::Justification::centred);

    if (extraKnob)
    {
        const int x = layout::extraKnobX (! jackNames.isEmpty());
        drawTicks (g, x, layout::extraKnobY, layout::extraKnobRadius, false);
        drawLettering (g, toneNames[3], 14.0f, centred (x, layout::bigLabelY + (jackNames.isEmpty() ? 4 : 2)), juce::Justification::centred);
    }

    g.setColour (panelInk.withAlpha (blackface ? 0.9f : 0.3f));
    g.fillRect ((float) layout::panel.getX() + 36.0f, (float) layout::dividerY, (float) layout::panel.getWidth() - 72.0f, 1.0f);

    for (auto [x, text] : std::initializer_list<std::pair<int, juce::String>> { { small.lowCut, "Low Cut" }, { small.highCut, "High Cut" }, { small.sensitivity, "Sensitivity" },
                                                                                 { small.reverb, "Reverb" }, { small.speed, "Speed" }, { small.depth, depthName } })
    {
        if (x == 0)
            continue;
        drawTicks (g, x, layout::smallY, small.radius, false);
        drawLettering (g, text, small.radius < layout::smallRadius ? 14.5f : 16.0f, { x + small.textOffset, layout::smallY - 33, 150, 20 }, juce::Justification::centredLeft);
    }

    // Grille.
    const auto grille = layout::grille.toFloat();
    juce::DropShadow (Colours::black.withAlpha (0.7f), 10, { 0, 3 }).drawForRectangle (g, layout::grille);
    if (blackface || hotRod) // the cloth just tucks in behind the covering
        g.setColour (Colour (0xff0a0a0b));
    else
        g.setGradientFill (trim (grille));
    g.fillRoundedRectangle (grille, 5.0f);
    if (mesa) // thin piping, then a dark gap
    {
        g.setColour (Colour (0xff0a0a0b));
        g.fillRoundedRectangle (grille.reduced (2.5f), 3.0f);
    }
    drawGrille (g, grille.reduced (5.0f)); // just what the EQ view covers

    if (blackface || mesa || hotRod || jazz || krueger || hiwatt || plexi)
    {
        if (! hotRod && ! krueger && ! hiwatt && ! plexi) // other controls are in its place
            drawLogo (g);
        if (jackNames.isEmpty()) // otherwise the jacks are in its place
        {
            drawLamp (g, (float) layout::panelLamp.x, (float) layout::panelLamp.y);
            return;
        }
    }
    // Kept inside the frame, so no glow shows around the EQ view.
    juce::Graphics::ScopedSaveState saved (g);
    g.reduceClipRegion (layout::eqView);
    drawLamp (g, (float) layout::lamp.x, (float) layout::lamp.y);
}

const juce::Image& AmpLook::getBackground (float scale)
{
    if (! juce::approximatelyEqual (scale, backgroundScale))
    {
        backgroundScale = scale;
        background = juce::Image (juce::Image::RGB, juce::roundToInt ((float) layout::width * scale),
                                  juce::roundToInt ((float) layout::height * scale), true);
        juce::Graphics g (background);
        g.addTransform (juce::AffineTransform::scale (scale));
        drawBackground (g);
    }
    return background;
}

// The black Fenders' and the Mesa's knobs.
void AmpLook::drawKnobCap (juce::Graphics& g, float cx, float cy, float r, float a, bool numbers, Colour dye) const
{
    auto metalOf = [dye] (juce::uint32 c) { return dyed (Colour (c), dye, false); };
    auto blackOf = [dye] (juce::uint32 c) { return dyed (Colour (c), dye, true); };
    auto disc = [&] (float radius) { return Rect (cx - radius, cy - radius, radius * 2.0f, radius * 2.0f); };

    if (mesa) // a chrome dome, with everything around it reflected in the rim
    {
        r *= 0.94f;
        shadow (g, cx + r * 0.12f, cy + r * 0.2f, r * 1.22f, 0.85f);
        g.setGradientFill ({ metalOf (0xff5d6063), cx, cy - r, metalOf (0xff2b2d2f), cx, cy + r, false });
        g.fillEllipse (disc (r));

        // The rim: dark above, where it mirrors the panel, and bright at the sides and below.
        juce::ColourGradient rim (metalOf (0xff17181a), cx, cy - r * 0.94f, metalOf (0xffb9bcc0), cx, cy + r * 0.94f, false);
        rim.addColour (0.2, metalOf (0xff3a3c40));
        rim.addColour (0.42, metalOf (0xffe9ecee));
        rim.addColour (0.62, metalOf (0xff9da0a5));
        rim.addColour (0.8, metalOf (0xfffafbfb));
        rim.addColour (0.92, metalOf (0xff6c6f73));
        g.setGradientFill (rim);
        g.fillEllipse (disc (r * 0.94f));
        juce::ColourGradient top (metalOf (0xffa9acb4), cx - r * 0.1f, cy - r * 0.16f, metalOf (0xff85888f).withAlpha (0.0f), cx + r * 0.62f, cy + r * 0.1f, true);
        top.addColour (0.72, metalOf (0xff8f929a));
        g.setGradientFill (top);
        g.fillEllipse (disc (r * 0.72f));

        // The notch. The real one is tiny: this is longer, so the setting can be read.
        juce::Path notch;
        notch.startNewSubPath (around (cx, cy, r * 0.93f, a));
        notch.lineTo (around (cx, cy, r * 0.42f, a));
        g.setColour (Colours::white.withAlpha (0.65f));
        g.strokePath (notch, juce::PathStrokeType (r * 0.17f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (Colour (0xff0c0c0e));
        g.strokePath (notch, juce::PathStrokeType (r * 0.095f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        return;
    }

    // Black, with the scale on a skirt that turns under the panel's pointer.
    const float skirt = r * 1.2f;
    shadow (g, cx, cy + r * 0.08f, r * 1.3f, 0.9f);
    juce::ColourGradient body (blackOf (0xff3a3a3d), cx - skirt * 0.4f, cy - skirt * 0.6f, blackOf (0xff0b0b0c), cx + skirt * 0.5f, cy + skirt, true);
    body.addColour (0.5, blackOf (0xff1a1a1c));
    g.setGradientFill (body);
    g.fillEllipse (disc (skirt));
    g.setColour (blackOf (0xff4a4a4e));
    g.drawEllipse (disc (skirt - 0.5f), 1.0f);

    g.setColour (ink);
    for (int i = 0; i <= 10; ++i)
    {
        const float f = a - knobs::angle ((float) i / 10.0f); // the setting is the number at the top
        if (! numbers)
        {
            g.drawLine ({ around (cx, cy, skirt * 0.94f, f), around (cx, cy, skirt * (i % 5 == 0 ? 0.72f : 0.81f), f) }, i % 5 == 0 ? 1.8f : 1.2f);
            continue;
        }
        juce::Graphics::ScopedSaveState saved (g);
        const auto p = around (cx, cy, skirt * 0.82f, f);
        g.addTransform (juce::AffineTransform::rotation (f, p.x, p.y));
        g.setFont (futura (r * 0.36f, "Medium"));
        g.drawText (juce::String (i), Rect (p.x - 12.0f, p.y - 8.0f, 24.0f, 16.0f), juce::Justification::centred, false);
    }

    const float grip = skirt * 0.6f; // fluted
    g.setColour (Colour (0xff070708));
    g.fillEllipse (disc (grip));
    for (int i = 0; i < 36; ++i)
    {
        const float f = a + juce::MathConstants<float>::twoPi * (float) i / 36.0f;
        g.setColour (Colour (0xff3c3c40).withAlpha (0.55f + 0.45f * std::cos (f + 0.6f)));
        g.drawLine ({ around (cx, cy, grip * 0.98f, f), around (cx, cy, grip * 0.72f, f) }, r * 0.035f);
    }
    const auto cap = disc (grip * 0.72f); // spun aluminium
    juce::ColourGradient metal (Colour (0xfffbfbf9), cap.getX(), cap.getY(), Colour (0xff7f8284), cap.getRight(), cap.getBottom(), false);
    metal.addColour (0.45, Colour (0xffcfd1d1));
    g.setGradientFill (metal);
    g.fillEllipse (cap);
    g.setColour (Colour (0xff5a5c5e));
    g.drawEllipse (cap, 0.8f);
    g.setColour (Colours::white.withAlpha (0.4f));
    g.drawEllipse (cap.reduced (cap.getWidth() * 0.18f), 0.7f);
}

// The TriAxis has buttons and numeric displays instead of knobs, so these are knobs with a
// display in the middle. The small ones have no room for it.
void AmpLook::drawRackKnob (juce::Graphics& g, float cx, float cy, float r, float a, const juce::String& readout, Colour dye) const
{
    auto blackOf = [dye] (juce::uint32 c) { return dyed (Colour (c), dye, true); };
    auto disc = [&] (float radius) { return Rect (cx - radius, cy - radius, radius * 2.0f, radius * 2.0f); };
    shadow (g, cx, cy + r * 0.13f, r * 1.22f, 0.85f);
    juce::ColourGradient edge (blackOf (0xff6a6c70), cx, cy - r, blackOf (0xff0a0a0b), cx, cy + r, false);
    edge.addColour (0.35, blackOf (0xff2b2c2f));
    g.setGradientFill (edge);
    g.fillEllipse (disc (r));
    g.setGradientFill ({ blackOf (0xff303135), cx - r * 0.3f, cy - r * 0.6f, blackOf (0xff141416), cx + r * 0.4f, cy + r * 0.8f, false });
    g.fillEllipse (disc (r * 0.91f));

    g.setColour (ink);
    juce::Path pointer;
    pointer.startNewSubPath (around (cx, cy, r * 0.86f, a));
    pointer.lineTo (around (cx, cy, r * (readout.isEmpty() ? 0.35f : 0.62f), a));
    g.strokePath (pointer, juce::PathStrokeType (r * 0.09f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    if (readout.isNotEmpty())
        drawLedDigits (g, readout, Rect (r * 1.2f, r * 0.58f).withCentre ({ cx, cy }));
}

// The Jazz Chorus's: black and fluted, with a cap of spun aluminium and a white pointer. The
// Marshall's have a larger cap, in gold, with a black line across its edge for a pointer. The Orange's cap is black.
void AmpLook::drawJazzKnob (juce::Graphics& g, float cx, float cy, float r, float a, Colour dye) const
{
    auto blackOf = [dye] (juce::uint32 c) { return dyed (Colour (c), dye, true); };
    auto disc = [&] (float radius) { return Rect (cx - radius, cy - radius, radius * 2.0f, radius * 2.0f); };
    shadow (g, cx, cy + r * 0.1f, r * 1.2f, 0.85f);
    juce::ColourGradient body (blackOf (0xff3b3b3e), cx - r * 0.4f, cy - r * 0.6f, blackOf (0xff070708), cx + r * 0.5f, cy + r, true);
    body.addColour (0.5, blackOf (0xff19191b));
    g.setGradientFill (body);
    g.fillEllipse (disc (r));
    for (int i = 0; i < 32; ++i)
    {
        const float f = a + juce::MathConstants<float>::twoPi * ((float) i + 0.5f) / 32.0f;
        g.setColour (blackOf (0xff4a4a4e).withAlpha (0.5f + 0.4f * std::cos (f + 0.6f)));
        g.drawLine ({ around (cx, cy, r * 0.98f, f), around (cx, cy, r * 0.8f, f) }, r * 0.04f);
    }

    const float cap = r * (plexi ? 0.7f : 0.55f);
    const Colour metal = orange ? blackOf (0xff232326) : Colour (plexi ? 0xffa87f3a : 0xff8b8f92), shine = orange ? blackOf (0xff5a5b60) : Colour (plexi ? 0xfffff0c4 : 0xfffafbfb);
    g.setColour (Colour (0xff050506));
    g.fillEllipse (disc (cap * 1.12f));
    // Turned metal shines in wedges, which stay put while the knob turns.
    constexpr int wedges = 72;
    for (int i = 0; i < wedges; ++i)
    {
        const float from = juce::MathConstants<float>::twoPi * (float) i / (float) wedges, to = juce::MathConstants<float>::twoPi * ((float) i + 1.3f) / (float) wedges;
        const float glint = std::pow (std::abs (std::cos (from + 0.75f)), 5.0f);
        g.setColour (metal.interpolatedWith (shine, glint));
        juce::Path wedge;
        wedge.addPieSegment (disc (cap), from, to, 0.0f);
        g.fillPath (wedge);
    }
    g.setColour (Colour (orange ? 0xff0c0c0e : plexi ? 0xff6e5120 : 0xff5d6063));
    g.drawEllipse (disc (cap), 0.8f);

    juce::Path line;
    line.startNewSubPath (around (cx, cy, r * (plexi ? 0.64f : 0.95f), a));
    line.lineTo (around (cx, cy, r * (plexi ? 0.2f : 0.64f), a));
    g.setColour (plexi && ! orange ? Colour (0xff17130c) : Colours::white);
    g.strokePath (line, juce::PathStrokeType (r * 0.1f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

// The model name as printed on the real panels, in their manner.
void AmpLook::drawLogo (juce::Graphics& g) const
{
    const auto area = layout::logo.toFloat();
    const float cx = area.getCentreX(), cy = area.getCentreY();
    auto script = [&] (const juce::String& text, float size, float x, float y, float degrees, float outline)
    {
        juce::GlyphArrangement glyphs;
        glyphs.addFittedText (brush (size), text, x - 100.0f, y - size * 0.5f, 200.0f, size, juce::Justification::centred, 1);
        juce::Path p;
        glyphs.createPath (p);
        p.applyTransform (juce::AffineTransform::rotation (juce::degreesToRadians (degrees), x, y));
        if (outline > 0.0f)
        {
            g.setColour (Colour (0xff232327));
            g.strokePath (p, juce::PathStrokeType (outline, juce::PathStrokeType::curved));
        }
        g.setColour (ink);
        g.fillPath (p);
        if (blackface) // the real lettering is heavier than the font
            g.strokePath (p, juce::PathStrokeType (1.1f, juce::PathStrokeType::curved));
    };

    if (blackface)
    {
        script (modelWords[0], modelWords[0].length() > 4 ? 41.0f : 46.0f, cx - 18.0f, cy - 14.0f, -7.0f, 0.0f);
        script (modelWords[1], 39.0f, cx + 4.0f, cy + 17.0f, -7.0f, 0.0f);
        return;
    }

    if (jazz)
    {
        const float height = 28.0f;
        const auto plate = area.withLeft ((float) layout::levelMeter.getX() - 2.0f); // clear of the gold
        g.setColour (ink);
        g.setFont (sans (24.0f, "Condensed Bold"));
        g.drawText ("JAZZ", plate.withY (cy - height + 3.0f).withHeight (height), juce::Justification::centred, false);
        g.drawText ("CHORUS-40", plate.withY (cy - 1.0f).withHeight (height), juce::Justification::centred, false);
        return;
    }

    if (rack) // the preamp over the power amp
    {
        g.setColour (ink);
        g.setFont (copperplate (25.0f));
        g.drawText (modelWords[0].toUpperCase(), Rect (area.getX(), cy - 27.0f, area.getWidth(), 26.0f), juce::Justification::centred, false);
        g.fillRect (cx - 46.0f, cy + 1.0f, 92.0f, 1.2f);
        g.setFont (sans (11.5f, "Bold").withExtraKerningFactor (0.06f));
        g.drawText (modelWords.size() > 1 ? modelWords[modelWords.size() - 1].toUpperCase() + " CLASSIC" : juce::String ("STRATEGY 500"), Rect (area.getX(), cy + 6.0f, area.getWidth(), 15.0f), juce::Justification::centred, false);
        return;
    }

    // Two rings and a bar of hatching, with the script across them and the model below.
    g.setColour (ink);
    const float r = 35.0f;
    g.drawEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f, 2.0f);
    g.drawEllipse (cx - r * 0.62f, cy - r * 0.62f, r * 1.24f, r * 1.24f, 1.1f);
    {
        juce::Graphics::ScopedSaveState saved (g);
        juce::Path inside;
        inside.addEllipse (cx - r * 0.62f, cy - r * 0.62f, r * 1.24f, r * 1.24f);
        g.reduceClipRegion (inside);
        for (float y = cy - r * 0.62f; y < cy + r * 0.62f; y += 3.0f)
            g.fillRect (cx - r, y, r * 2.0f, 0.8f);
    }
    g.setFont (sans (11.5f, "Bold"));
    const char* dual[] = { "D", "U", "A", "L" };
    for (int i = 0; i < 4; ++i)
    {
        const float f = ((float) i - 1.5f) * 0.38f;
        const auto p = around (cx, cy, r * 0.81f, f);
        juce::Graphics::ScopedSaveState saved (g);
        g.addTransform (juce::AffineTransform::rotation (f, p.x, p.y));
        g.drawText (dual[i], Rect (p.x - 8.0f, p.y - 7.0f, 16.0f, 14.0f), juce::Justification::centred, false);
    }
    const Rect bar (cx - 37.0f, cy + 18.0f, 74.0f, 14.0f);
    g.setColour (Colour (0xff232327));
    g.fillRoundedRectangle (bar.expanded (1.5f), 5.0f);
    g.setColour (ink);
    g.drawRoundedRectangle (bar, 4.0f, 1.2f);
    g.setFont (copperplate (9.6f));
    g.drawText ("TREM-O-VERB", bar, juce::Justification::centred, false);
    script ("Rectifier", 35.0f, cx, cy + 1.0f, -8.0f, 5.0f);
}

void AmpLook::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider& slider)
{
    const auto area = juce::Rectangle<int> (x, y, w, h).toFloat();
    const float cx = area.getCentreX(), cy = area.getCentreY();
    const float r = juce::jmin (area.getWidth(), area.getHeight()) / 2.6f; // leaves room for the shadow
    const float a = knobs::angle (pos);

    const auto role = (KnobColour) (int) slider.getProperties().getWithDefault ("knobColour", 0);
    const bool allRed = ! (vox || mesa || blackface || hotRod || jazz || krueger || hiwatt || plexi); // the Deluxe 85: Drive has to be something else
    const auto dye = role == KnobColour::drive ? Colour (allRed ? 0xffffa21c : 0xffe8261a) : role == KnobColour::artifacts ? Colour (0xff2b7cf0) : Colour();

    if (rack)
    {
        const double value = slider.getValue();
        const bool off = slider.getTextFromValue (value) == "Off"; // Master, turned right down
        drawRackKnob (g, cx, cy, r, a, r < 30.0f ? juce::String() : off ? juce::String ("oFF") : juce::String (std::abs (value) < 0.05 ? 0.0 : value, 1), dye);
        return;
    }

    if (jazz || krueger || hiwatt || plexi)
    {
        drawJazzKnob (g, cx, cy, r, a, dye);
        return;
    }

    if (blackface || mesa)
    {
        drawKnobCap (g, cx, cy, r, a, r > 30.0f, dye);
        return;
    }

    shadow (g, cx, cy + r * 0.13f, r * 1.25f, 0.75f);

    if (vox || hotRod) // chicken-head: black, or ivory on the Hot Rod
    {
        const float base = r * 0.82f;
        auto shade = [&] (juce::uint32 ivory, juce::uint32 black) { return hotRod && ! dye.isTransparent() ? dyed (Colour (ivory).withMultipliedBrightness (0.86f), dye, false) : dyed (Colour (hotRod ? ivory : black), dye, true); };
        juce::ColourGradient body (shade (0xfffdf8e6, 0xff55565a), cx - base * 0.35f, cy - base * 0.5f, shade (0xff8c8468, 0xff08080a), cx + base * 0.8f, cy + base, true);
        body.addColour (0.6, shade (0xffe3dabb, 0xff1d1d1f));
        g.setGradientFill (body);
        g.fillEllipse (cx - base, cy - base, base * 2.0f, base * 2.0f);

        juce::Path head;
        head.startNewSubPath (0.0f, -r * 1.12f);
        head.lineTo (r * 0.3f, -r * 0.35f);
        head.quadraticTo (r * 0.46f, 0.0f, r * 0.38f, r * 0.5f);
        head.quadraticTo (0.0f, r * 0.98f, -r * 0.38f, r * 0.5f);
        head.quadraticTo (-r * 0.46f, 0.0f, -r * 0.3f, -r * 0.35f);
        head.closeSubPath();
        head.applyTransform (juce::AffineTransform::rotation (a).translated (cx, cy));
        g.setGradientFill ({ shade (0xfffffcef, 0xff37373b), cx - r * 0.6f, cy - r * 0.6f, shade (0xffd6ccaa, 0xff151517), cx + r * 0.6f, cy + r * 0.6f, false });
        g.fillPath (head);
        g.setColour (shade (0xffa39a7c, 0xff5c5d62));
        g.strokePath (head, juce::PathStrokeType (1.0f));
        g.setColour (hotRod && dye.isTransparent() ? Colour (0xff26241d) : Colour (0xfff4ead2));
        g.drawLine ({ around (cx, cy, r * 1.04f, a), around (cx, cy, r * 0.3f, a) }, r * 0.07f);
        return;
    }

    // Red, with a fluted edge. Dyed, the same with other colours in place of its light, middle and dark reds.
    const bool plain = dye.isTransparent();
    const Colour light = plain ? Colour (0xffff6a55) : dye.brighter (0.5f), middle = plain ? Colour (0xffcb2318) : dye.darker (0.12f), dark = plain ? Colour (0xff78100a) : dye.darker (1.3f);
    auto fill = [&] (float radius)
    {
        juce::ColourGradient body (light, cx - radius * 0.3f, cy - radius * 0.45f, dark, cx + radius * 0.75f, cy + radius * 0.8f, true);
        body.addColour (0.5, middle);
        g.setGradientFill (body);
        g.fillEllipse (cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);
    };
    fill (r);
    g.setColour (plain ? Colour (0xff6d0d08) : dark);
    for (int i = 0; i < 28; ++i)
    {
        const float f = a + juce::MathConstants<float>::twoPi * ((float) i + 0.5f) / 28.0f; // turns with the knob
        g.drawLine ({ around (cx, cy, r * 0.99f, f), around (cx, cy, r * 0.85f, f) }, 1.4f);
    }
    fill (r * 0.75f);
    g.setColour (plain ? Colour (0xff8d150d) : dark.brighter (0.2f));
    g.drawEllipse (cx - r * 0.75f, cy - r * 0.75f, r * 1.5f, r * 1.5f, 1.0f);
    juce::Path line;
    const auto from = around (cx, cy, r * 0.94f, a), to = around (cx, cy, r * 0.26f, a);
    line.startNewSubPath (from);
    line.lineTo (to);
    g.setColour (Colours::white);
    g.strokePath (line, juce::PathStrokeType (r * 0.085f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void AmpLook::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    const auto area = Rect (0, 0, (float) w, (float) h);
    const bool hover = box.isMouseOver (true);
    if (box.getProperties()["badge"])
    {
        g.setGradientFill (trim (area));
        g.fillRoundedRectangle (area, 5.0f);
        g.setColour (blackface || mesa || hotRod || jazz || krueger || hiwatt || plexi ? Colour (hover ? 0xff2c2d30 : 0xff121214) : Colour (hover ? 0xff2a231d : 0xff17120f));
        g.fillRoundedRectangle (area.reduced (3.0f), 3.5f);
        drawArrow (g, area.getRight() - 24.0f, area.getCentreY(), area.getHeight() > 40.0f ? 6.0f : 4.5f, ink);
        return;
    }
    g.setColour (Colours::black.withAlpha ((hover ? 0.55f : 0.38f) + (plexi ? 0.4f : 0.0f))); // its panel is light
    g.fillRoundedRectangle (area.reduced (0.5f), 5.0f);
    g.setColour (ink.withAlpha (0.35f));
    g.drawRoundedRectangle (area.reduced (0.5f), 5.0f, 1.0f);
    drawArrow (g, area.getRight() - 13.0f, area.getCentreY(), 4.0f, ink);
}

void AmpLook::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    const bool badge = box.getProperties()["badge"];
    label.setBounds (box.getLocalBounds().withTrimmedLeft (badge ? 12 : 4).withTrimmedRight (badge ? 38 : 22));
    label.setFont (getComboBoxFont (box));
    label.setJustificationType (juce::Justification::centred);
    label.setMinimumHorizontalScale (0.8f);
}

juce::Font AmpLook::getComboBoxFont (juce::ComboBox& box)
{
    if (box.getTitle() == "Speakers" && box.getWidth() < layout::speakers.getWidth())
        return sans (13.5f, "Bold"); // above the EQ curve: the longest name with its amp has to fit
    if (box.getProperties()["badge"] && (blackface || mesa || hotRod || jazz || krueger || hiwatt || plexi) && box.getTitle() != "Amp")
        return labelFont (hotRod ? 14.5f : 17.0f); // only the amp's name is in its lettering
    return box.getProperties()["badge"] ? nameFont ((float) box.getHeight() * 0.35f + 8.5f) : sans (13.5f);
}

// Rows are normally as tall as the box, which makes the badges' long menus scroll.
juce::PopupMenu::Options AmpLook::getOptionsForComboBoxPopupMenu (juce::ComboBox& box, juce::Label& label)
{
    return LookAndFeel_V4::getOptionsForComboBoxPopupMenu (box, label).withStandardItemHeight (juce::jmin (label.getHeight(), 24));
}

void AmpLook::drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour&, bool hover, bool down)
{
    const auto area = button.getLocalBounds().toFloat();
    g.setGradientFill (trim (area));
    g.fillRoundedRectangle (area, 4.0f);
    if (blackface || mesa || hotRod || jazz || krueger || hiwatt || plexi)
        g.setColour (Colour (down ? 0xff3b3c40 : hover ? 0xff2c2d30 : 0xff121214));
    else
        g.setColour (Colour (down ? 0xff3a3129 : hover ? 0xff2a231d : 0xff17120f));
    g.fillRoundedRectangle (area.reduced (2.0f), 2.5f);
}

juce::Font AmpLook::getTextButtonFont (juce::TextButton&, int) { return sans (13.5f, "Bold"); }

juce::Font AmpLook::getSliderPopupFont (juce::Slider&) { return sans (15.0f, "Bold"); }

// ---- NeedleMeter -------------------------------------------------------------------

NeedleMeter::NeedleMeter (juce::String t, std::vector<Mark> m, bool red)
    : title (std::move (t)), marks (std::move (m)), redEnd (red), needle (marks.front().db)
{
    setOpaque (true);
    setInterceptsMouseClicks (false, false);
}

void NeedleMeter::setValue (float db)
{
    db = juce::jlimit (marks.front().db, marks.back().db, db);
    const float next = needle + 0.45f * (db - needle);
    if (std::abs (next - needle) < 0.02f)
        return;
    needle = next;
    repaint();
}

void NeedleMeter::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();
    const Colour black (0xff2b2010);
    g.fillAll (Colour (0xff0c0c0d));
    g.setGradientFill ({ Colour (0xfffff2cf), area.getTopLeft(), Colour (0xffe2bf7a), area.getBottomLeft(), false });
    g.fillRoundedRectangle (area, 3.0f);

    const float cx = area.getCentreX(), cy = area.getHeight() * 1.2f, r = area.getHeight() * 0.86f;
    auto angle = [] (float position) { return juce::degreesToRadians (-46.0f + 92.0f * position); };
    for (int i = 0; i <= 10; ++i)
    {
        g.setColour (redEnd && i > 7 ? Colour (0xffb3201a) : black);
        const float a = angle ((float) i / 10.0f);
        g.drawLine ({ around (cx, cy, r, a), around (cx, cy, r - (i % 5 == 0 ? 10.0f : 6.0f), a) }, 1.6f);
    }
    g.setColour (black);
    g.setFont (sans (11.0f, "Bold"));
    float position = 0.0f;
    for (size_t i = 0; i < marks.size(); ++i)
    {
        const auto p = around (cx, cy, r - 19.0f, angle (marks[i].position));
        g.drawText (marks[i].text, Rect (p.x - 18.0f, p.y - 7.0f, 36.0f, 14.0f), juce::Justification::centred, false);
        if (i > 0 && needle >= marks[i - 1].db)
            position = juce::jmap (juce::jmin (needle, marks[i].db), marks[i - 1].db, marks[i].db, marks[i - 1].position, marks[i].position);
    }
    g.setFont (sans (11.5f, "Bold"));
    g.drawText (title, area.reduced (8.0f, 5.0f).withHeight (14.0f), juce::Justification::centredLeft, false);

    g.setColour (Colour (0xff111111));
    const float a = angle (position);
    g.drawLine ({ around (cx, cy, r * 0.2f, a), around (cx, cy, r + 1.0f, a) }, 1.8f);
    g.setColour (Colours::white.withAlpha (0.13f)); // glass
    g.fillRect (area.withHeight (area.getHeight() * 0.45f));
}

// ---- ToggleSwitch ----------------------------------------------------------------------

ToggleSwitch::ToggleSwitch (const juce::String& name) : juce::Button (name)
{
    setTitle (name);
    setClickingTogglesState (true);
}

void ToggleSwitch::paintButton (juce::Graphics& g, bool hover, bool)
{
    const float cx = (float) getWidth() * 0.5f, cy = (float) centreY;
    for (float y : { cy - 20.0f, cy + 20.0f }) // the screws holding it
    {
        const Rect screw (cx - 2.8f, y - 2.8f, 5.6f, 5.6f);
        g.setGradientFill (chrome (screw));
        g.fillEllipse (screw);
        g.setColour (Colour (0xff333333));
        g.drawLine (cx - 1.8f, y - 0.8f, cx + 1.8f, y + 0.8f, 0.9f);
    }
    const Rect frame (cx - 8.0f, cy - 15.0f, 16.0f, 30.0f);
    g.setColour (Colour (0xffeef0f1));
    g.drawRect (frame, 1.6f);
    g.setColour (Colour (0xff050506));
    g.fillRect (frame.reduced (2.6f));

    const auto slot = frame.reduced (3.2f);
    const auto slider = getToggleState() ? slot.withHeight (slot.getHeight() * 0.55f) : slot.withTop (slot.getBottom() - slot.getHeight() * 0.55f);
    g.setGradientFill (vertical (slider, Colour (hover ? 0xff77797e : 0xff5f6166), Colour (0xff35363a), Colour (0xff1c1c1f)));
    g.fillRect (slider);
    g.setColour (Colour (0xff0d0d0f)); // ridges
    for (float y = slider.getY() + 2.5f; y < slider.getBottom() - 1.0f; y += 2.6f)
        g.fillRect (slider.getX(), y, slider.getWidth(), 0.9f);
}

// ---- InputJack ------------------------------------------------------------------------

InputJack::InputJack (const juce::String& channel) : juce::Button (channel + " input")
{
    setTitle (channel + " input");
    setRadioGroupId (1, juce::dontSendNotification);
    setClickingTogglesState (true);
}

void InputJack::paintButton (juce::Graphics& g, bool hover, bool)
{
    const float cx = (float) getWidth() * 0.5f, cy = (float) centreY;
    const auto r = (float) layout::jackRadius;
    auto disc = [&] (float radius) { return Rect (cx - radius, cy - radius, radius * 2.0f, radius * 2.0f); };

    shadow (g, cx, cy + 2.0f, r * 1.4f, 0.7f);
    juce::Path nut;
    nut.addPolygon ({ cx, cy }, 6, r, 0.0f);
    g.setGradientFill (chrome (disc (r)));
    g.fillPath (nut);
    g.setColour (Colour (0xff3a3e41));
    g.strokePath (nut, juce::PathStrokeType (0.8f));
    g.setGradientFill (vertical (disc (r * 0.72f), Colour (0xff80878b), Colour (0xffc9ced1), Colour (0xfff1f3f4)));
    g.fillEllipse (disc (r * 0.72f));
    g.setColour (hover && ! getToggleState() ? Colour (0xff3b342c) : Colour (0xff0b0b0c));
    g.fillEllipse (disc (r * 0.5f));
    if (! getToggleState())
        return;

    // The plug, seen from its end.
    shadow (g, cx, cy + 2.0f, r * 1.1f, 0.6f);
    g.setGradientFill (vertical (disc (r * 0.86f), Colour (0xfff0d89a), Colour (0xffb98f45), Colour (0xff7d5c25)));
    g.fillEllipse (disc (r * 0.86f));
    juce::ColourGradient body (Colour (0xff5a5b60), cx - r * 0.3f, cy - r * 0.35f, Colour (0xff0c0c0e), cx + r * 0.6f, cy + r * 0.6f, true);
    g.setGradientFill (body);
    g.fillEllipse (disc (r * 0.66f));
}
