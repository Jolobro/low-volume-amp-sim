#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "AmpModel.h"

// How each amp looks: everything is drawn in code, so it stays sharp at any
// screen scale. The background (covering, panel, lettering, grille) is drawn once
// into an image; knobs, switch, menus and meters are drawn live on top.

// Where things sit in the window, in points. Shared by the background's lettering
// and the controls themselves.
namespace layout
{
constexpr int width = 1000, height = 600;
inline const juce::Rectangle<int> panel { 20, 20, 960, 330 };
inline const juce::Rectangle<int> grille { 20, 366, 960, 214 };
inline const juce::Rectangle<int> badge { 48, 390, 290, 50 };
inline const juce::Point<int> lamp { 866, 395 };
inline const juce::Rectangle<int> eqButton { 892, 381, 70, 28 };
// With the EQ showing, the badge shrinks into a strip above the curve.
inline const juce::Rectangle<int> smallBadge { 38, 380, 210, 30 };
inline const juce::Rectangle<int> eqView { 25, 371, 950, 204 };

// Large knobs: three tone controls, then Artifacts and Master.
constexpr int bigY = 122;
constexpr std::array<int, 3> toneX { 98, 224, 350 };
constexpr int toneRadius = 36, artifactsX = 486, artifactsRadius = 40, masterX = 622;
constexpr int bigLabelY = 207;
inline const juce::Rectangle<int> levelMeter { 708, 80, 118, 84 }, gainMeter { 842, 80, 118, 84 };

// Small knobs, with their text to the right.
constexpr int dividerY = 234, smallY = 290, smallRadius = 23;
constexpr int lowCutX = 92, highCutX = 322, sensitivityX = 552;
constexpr int smallTextOffset = 46;
inline const juce::Point<int> voiceSwitch { 802, 290 };
} // namespace layout

class AmpLook final : public juce::LookAndFeel_V4
{
public:
    explicit AmpLook (const lvas::AmpModel&);

    const juce::Image& getBackground (float scale);
    juce::Colour getInk() const noexcept { return ink; }
    juce::Colour getCurveColour() const noexcept { return juce::Colour (vox ? 0xfff0bb55 : 0xffff5440); }
    juce::Colour getScreenColour() const noexcept { return juce::Colour (vox ? 0xff1a0f0b : 0xff101113); }

    // A small label's font, for the value boxes.
    juce::Font valueFont() const;

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int, int, int, int, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool hover, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int) override;
    juce::Font getSliderPopupFont (juce::Slider&) override;

    // The Amp menu is drawn as a badge; every other menu as a small box.
    static void makeBadge (juce::ComboBox& box) { box.getProperties().set ("badge", true); }

private:
    void drawBackground (juce::Graphics&) const;
    void drawGrille (juce::Graphics&, juce::Rectangle<float>) const;
    void drawTicks (juce::Graphics&, int x, int y, int radius, bool numbers) const;
    void drawLettering (juce::Graphics&, const juce::String&, float size, juce::Rectangle<int>, juce::Justification) const;
    juce::Font nameFont (float size) const;
    juce::Font labelFont (float size) const;
    juce::ColourGradient trim (juce::Rectangle<float>) const;
    juce::ColourGradient panelFill (juce::Rectangle<float>) const;

    bool vox;
    std::array<const char*, lvas::numToneKnobs> toneNames;
    juce::Colour ink;
    juce::Image background;
    float backgroundScale = 0.0f;
};

// The knobs' sweep, shared with the printed scales.
namespace knobs
{
constexpr float sweep = juce::degreesToRadians (140.0f);
inline float angle (float proportion) { return sweep * (2.0f * proportion - 1.0f); }
} // namespace knobs

// A needle meter.
class NeedleMeter final : public juce::Component
{
public:
    // marks: text and where it sits along the scale, 0 to 1, with its value.
    struct Mark { juce::String text; float db, position; };
    NeedleMeter (juce::String title, std::vector<Mark>, bool redEnd);

    void setValue (float db); // moves the needle part of the way there
    void paint (juce::Graphics&) override;

private:
    juce::String title;
    std::vector<Mark> marks;
    bool redEnd;
    float needle;
};

// A two-way toggle: up is on.
class ToggleSwitch final : public juce::Button
{
public:
    ToggleSwitch() : juce::Button ("Voice") { setClickingTogglesState (true); }
    void paintButton (juce::Graphics&, bool, bool) override;
};
