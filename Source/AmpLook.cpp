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

// One seamless tile of pebbled black vinyl, lit from the top left.
juce::Image makeTolex()
{
    constexpr int n = 256;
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
            px.setPixelColour (x, y, Colour (v, v, (juce::uint8) (v + 3)));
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

juce::Font sans (float size, const char* style = "Medium") { return juce::Font (juce::FontOptions ("Helvetica Neue", style, size)); }
} // namespace

// ---- AmpLook ---------------------------------------------------------------------

AmpLook::AmpLook (const lvas::AmpModel& amp)
    : vox (amp.look == lvas::AmpLookType::voxPanel),
      vibrato (amp.hasVibrato()),
      toneNames (lvas::toneKnobNames (amp.toneCircuit)),
      ink (vox ? 0xfff2dfb4 : 0xffeef0f1)
{
    if (amp.channels.size() > 1)
        for (const auto& c : amp.channels)
            jackNames.insert (0, c.name); // the main channel is on the right, as on the AC30

    const auto dark = vox ? Colour (0xff2a100c) : Colour (0xff1a1b1d);
    setColour (juce::ComboBox::textColourId, ink);
    setColour (juce::Label::textColourId, ink);
    setColour (juce::Label::textWhenEditingColourId, ink);
    setColour (juce::Label::backgroundWhenEditingColourId, dark);
    setColour (juce::Label::outlineWhenEditingColourId, ink.withAlpha (0.5f));
    setColour (juce::TextEditor::highlightColourId, ink.withAlpha (0.3f));
    setColour (juce::TextEditor::highlightedTextColourId, ink);
    setColour (juce::CaretComponent::caretColourId, ink);
    setColour (juce::PopupMenu::backgroundColourId, dark);
    setColour (juce::PopupMenu::textColourId, ink);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, vox ? Colour (0xff7c2b22) : Colour (0xffb3231a));
    setColour (juce::PopupMenu::highlightedTextColourId, Colours::white);
    setColour (juce::BubbleComponent::backgroundColourId, dark);
    setColour (juce::BubbleComponent::outlineColourId, ink.withAlpha (0.5f));
    setColour (juce::TextButton::textColourOffId, ink);
    setColour (juce::TextButton::textColourOnId, ink);
    setColour (juce::TooltipWindow::textColourId, ink);
}

juce::Font AmpLook::nameFont (float size) const
{
    return vox ? juce::Font (juce::FontOptions ("Georgia", "Bold", size)) : sans (size, "Bold Italic");
}

juce::Font AmpLook::labelFont (float size) const
{
    return vox ? juce::Font (juce::FontOptions ("Georgia", "Bold", size - 1.5f)).withExtraKerningFactor (0.09f) : sans (size, "Bold");
}

juce::Font AmpLook::valueFont() const { return sans (14.0f); }

juce::ColourGradient AmpLook::trim (Rect r) const
{
    return vox ? vertical (r, Colour (0xfff0d89a), Colour (0xffb98f45), Colour (0xff7d5c25)) : chrome (r);
}

juce::ColourGradient AmpLook::panelFill (Rect r) const
{
    return vox ? vertical (r, Colour (0xff7c2b22), Colour (0xff6a2019), Colour (0xff4e1510))
               : vertical (r, Colour (0xff2b2c2f), Colour (0xff1f2022), Colour (0xff131315));
}

void AmpLook::drawLettering (juce::Graphics& g, const juce::String& text, float size, juce::Rectangle<int> area, juce::Justification just) const
{
    g.setColour (ink);
    g.setFont (labelFont (size));
    g.drawText (vox ? text.toUpperCase() : text, area, just, false);
}

void AmpLook::drawTicks (juce::Graphics& g, int x, int y, int radius, bool numbers) const
{
    const auto cx = (float) x, cy = (float) y, r = (float) radius;
    g.setColour (ink);
    for (int i = 0; i <= 10; ++i)
    {
        const float a = knobs::angle ((float) i / 10.0f);
        g.drawLine ({ around (cx, cy, r + 5.0f, a), around (cx, cy, r + (numbers ? 9.0f : 11.0f), a) }, 1.5f);
        if (numbers)
        {
            const auto p = around (cx, cy, r + 18.0f, a);
            g.setFont (sans (12.5f, "Bold"));
            g.drawText (juce::String (i), Rect (p.x - 12.0f, p.y - 8.0f, 24.0f, 16.0f), juce::Justification::centred, false);
        }
    }
}

void AmpLook::drawGrille (juce::Graphics& g, Rect area) const
{
    juce::Graphics::ScopedSaveState saved (g);
    g.reduceClipRegion (area.toNearestInt());

    if (vox) // brown diamonds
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

    // The speakers behind the cloth: two in the AC30, one in the Deluxe 85.
    const float cy = area.getBottom() + 6.0f, r = 168.0f;
    const auto speakers = vox ? std::vector<float> { 0.29f, 0.71f } : std::vector<float> { 0.5f };
    for (auto position : speakers)
    {
        const float cx = area.getX() + area.getWidth() * position;
        juce::ColourGradient grad (Colours::black.withAlpha (0.42f), cx, cy, Colours::transparentBlack, cx + r, cy, true);
        grad.addColour (0.72, Colours::black.withAlpha (0.36f));
        g.setGradientFill (grad);
        g.fillEllipse (cx - r, cy - r, r * 2.0f, r * 2.0f);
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
    g.setFillType (juce::FillType (makeTolex(), juce::AffineTransform::scale (0.5f)));
    g.fillRect (0, 0, layout::width, layout::height);

    // Panel, with faint horizontal brushing.
    const auto panel = layout::panel.toFloat();
    juce::DropShadow (Colours::black.withAlpha (0.7f), 10, { 0, 3 }).drawForRectangle (g, layout::panel);
    g.setGradientFill (trim (panel));
    g.fillRoundedRectangle (panel, 5.0f);
    const auto face = panel.reduced (4.0f);
    g.setGradientFill (panelFill (face));
    g.fillRoundedRectangle (face, 3.0f);
    juce::Random rng (3);
    for (float y = face.getY() + 1.0f; y < face.getBottom() - 1.0f; y += 0.5f)
    {
        g.setColour (Colours::white.withAlpha (rng.nextFloat() * (vox ? 0.045f : 0.035f)));
        const float x = face.getX() + rng.nextFloat() * face.getWidth() * 0.5f;
        g.fillRect (x, y, face.getRight() - x - rng.nextFloat() * face.getWidth() * 0.4f, 0.5f);
    }
    for (auto corner : { face.getTopLeft().translated (14, 14), face.getTopRight().translated (-14, 14),
                         face.getBottomLeft().translated (14, -14), face.getBottomRight().translated (-14, -14) })
        drawScrew (g, corner.x, corner.y);

    // Printed scales and lettering.
    auto centred = [] (int x, int y) { return juce::Rectangle<int> (x - 70, y - 11, 140, 22); };
    for (size_t i = 0; i < layout::toneX.size(); ++i)
    {
        drawTicks (g, layout::toneX[i], layout::bigY, layout::toneRadius, true);
        drawLettering (g, toneNames[i], 17.0f, centred (layout::toneX[i], layout::bigLabelY), juce::Justification::centred);
    }
    for (auto [x, text] : { std::pair { layout::artifactsX, "Artifacts" }, std::pair { layout::masterX, "Master" } })
    {
        drawTicks (g, x, layout::bigY, layout::artifactsRadius, true);
        drawLettering (g, text, 17.0f, centred (x, layout::bigLabelY), juce::Justification::centred);
    }

    for (auto meter : { layout::levelMeter, layout::gainMeter })
    {
        g.setColour (Colour (0xff0c0c0d));
        g.fillRoundedRectangle (meter.translated (0, jackNames.isEmpty() ? 0 : layout::meterShift).toFloat().expanded (4.0f), 6.0f);
    }
    for (int i = 0; i < jackNames.size(); ++i)
        drawLettering (g, jackNames[i], 14.0f, centred (layout::jackX[(size_t) i], layout::bigLabelY + 2), juce::Justification::centred);

    g.setColour (ink.withAlpha (0.3f));
    g.fillRect ((float) layout::panel.getX() + 36.0f, (float) layout::dividerY, (float) layout::panel.getWidth() - 72.0f, 1.0f);

    const auto& row = layout::smallRow (vibrato);
    for (auto [x, text] : { std::pair { row.lowCut, "Low Cut" }, std::pair { row.highCut, "High Cut" }, std::pair { row.sensitivity, "Sensitivity" },
                            std::pair { row.speed, "Speed" }, std::pair { row.depth, "Depth" } })
    {
        if (x == 0)
            continue;
        drawTicks (g, x, layout::smallY, layout::smallRadius, false);
        drawLettering (g, text, 16.0f, { x + layout::smallTextOffset, layout::smallY - 33, 150, 20 }, juce::Justification::centredLeft);
    }

    // Grille.
    const auto grille = layout::grille.toFloat();
    juce::DropShadow (Colours::black.withAlpha (0.7f), 10, { 0, 3 }).drawForRectangle (g, layout::grille);
    g.setGradientFill (trim (grille));
    g.fillRoundedRectangle (grille, 5.0f);
    drawGrille (g, grille.reduced (5.0f));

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

void AmpLook::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider&)
{
    const auto area = juce::Rectangle<int> (x, y, w, h).toFloat();
    const float cx = area.getCentreX(), cy = area.getCentreY();
    const float r = juce::jmin (area.getWidth(), area.getHeight()) / 2.6f; // leaves room for the shadow
    const float a = knobs::angle (pos);

    shadow (g, cx, cy + r * 0.13f, r * 1.25f, 0.75f);

    if (vox) // black chicken-head
    {
        const float base = r * 0.82f;
        juce::ColourGradient body (Colour (0xff55565a), cx - base * 0.35f, cy - base * 0.5f, Colour (0xff08080a), cx + base * 0.8f, cy + base, true);
        body.addColour (0.6, Colour (0xff1d1d1f));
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
        g.setGradientFill ({ Colour (0xff37373b), cx - r * 0.6f, cy - r * 0.6f, Colour (0xff151517), cx + r * 0.6f, cy + r * 0.6f, false });
        g.fillPath (head);
        g.setColour (Colour (0xff5c5d62));
        g.strokePath (head, juce::PathStrokeType (1.0f));
        g.setColour (Colour (0xfff4ead2));
        g.drawLine ({ around (cx, cy, r * 1.04f, a), around (cx, cy, r * 0.3f, a) }, r * 0.07f);
        return;
    }

    // Red, with a fluted edge.
    auto redFill = [&] (float radius)
    {
        juce::ColourGradient body (Colour (0xffff6a55), cx - radius * 0.3f, cy - radius * 0.45f, Colour (0xff78100a), cx + radius * 0.75f, cy + radius * 0.8f, true);
        body.addColour (0.5, Colour (0xffcb2318));
        g.setGradientFill (body);
        g.fillEllipse (cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);
    };
    redFill (r);
    g.setColour (Colour (0xff6d0d08));
    for (int i = 0; i < 28; ++i)
    {
        const float f = a + juce::MathConstants<float>::twoPi * ((float) i + 0.5f) / 28.0f; // turns with the knob
        g.drawLine ({ around (cx, cy, r * 0.99f, f), around (cx, cy, r * 0.85f, f) }, 1.4f);
    }
    redFill (r * 0.75f);
    g.setColour (Colour (0xff8d150d));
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
        g.setColour (hover ? Colour (0xff2a231d) : Colour (0xff17120f));
        g.fillRoundedRectangle (area.reduced (3.0f), 3.5f);
        drawArrow (g, area.getRight() - 24.0f, area.getCentreY(), area.getHeight() > 40.0f ? 6.0f : 4.5f, ink);
        return;
    }
    g.setColour (Colours::black.withAlpha (hover ? 0.55f : 0.38f));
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
    return box.getProperties()["badge"] ? nameFont ((float) box.getHeight() * 0.35f + 8.5f) : sans (13.5f);
}

void AmpLook::drawButtonBackground (juce::Graphics& g, juce::Button& button, const juce::Colour&, bool hover, bool down)
{
    const auto area = button.getLocalBounds().toFloat();
    g.setGradientFill (trim (area));
    g.fillRoundedRectangle (area, 4.0f);
    g.setColour (down ? Colour (0xff3a3129) : hover ? Colour (0xff2a231d) : Colour (0xff17120f));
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
