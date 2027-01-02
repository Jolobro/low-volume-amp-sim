#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "AmpModel.h"
#include "Scenes.h"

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
inline const juce::Rectangle<int> smallBadge { 38, 380, 190, 30 };
inline const juce::Rectangle<int> eqView { 25, 371, 950, 204 };
// The speaker menu, beside the badge.
inline const juce::Rectangle<int> speakers { 350, 400, 310, 30 }, smallSpeakers { 234, 380, 230, 30 };
inline const juce::Rectangle<int> cabinet { 670, 400, 176, 30 }; // beside that, with the grille showing

// Large knobs: two or three tone controls, then Drive, Artifacts and Master.
constexpr int bigY = 122;
constexpr std::array<int, 3> threeToneX { 88, 197, 306 };
constexpr std::array<int, 2> twoToneX { 126, 268 };
// A fourth is a small one elsewhere, except on the GK, whose four are a size smaller and in a row.
constexpr std::array<int, 4> rowToneX { 80, 156, 232, 308 };
constexpr size_t bigToneKnobs (size_t knobCount, bool inRow) { return inRow || knobCount < 3 ? knobCount : 3; }
constexpr int toneX (size_t knobCount, size_t i, bool inRow) { return inRow ? rowToneX[i] : knobCount == 1 ? threeToneX[1] : knobCount == 2 ? twoToneX[i] : threeToneX[i]; }
constexpr int toneRadius = 31, rowToneRadius = 25, driveX = 415, artifactsX = 523, artifactsRadius = 31, masterX = 632;
constexpr int bigLabelY = 207;
inline const juce::Rectangle<int> levelMeter { 708, 80, 118, 84 }, gainMeter { 842, 80, 118, 84 };
// With several channels, the meters move up to make room for the input jacks.
constexpr int meterShift = -30;
constexpr std::array<int, 3> threeJackX { 743, 826, 917 };
constexpr std::array<int, 2> twoJackX { 838, 920 }; // beside the logo, so the pilot light moves to the grille
// The main channel is on the right, as on the AC30, but on the left on the Marshall.
constexpr size_t jackPlace (size_t count, size_t channel, bool mainOnLeft) { return mainOnLeft ? channel : count - 1 - channel; }
constexpr int jackX (size_t count, size_t i) { return count == 2 ? twoJackX[i] : threeJackX[i]; } // left to right
constexpr int jackY = 178, jackRadius = 15;
// A Bright switch goes there too, on an amp without the jacks.
constexpr int brightX (bool withExtraKnob) { return withExtraKnob ? 744 : 834; }
constexpr int contourX = 757, brightBesideContourX = 846;
// Or a fourth tone control, which a Bright switch makes room for. With two jacks it's to their left.
constexpr int extraKnobX (bool withJacks) { return withJacks ? 744 : 834; }
constexpr int extraKnobY = 174, extraKnobRadius = 18;
// On the black Fenders and the Mesa, the amp's printed logo and the pilot light sit either side of it. The
// Hot Rod has the light only.
inline const juce::Rectangle<int> logo { 688, 142, 112, 84 };
inline const juce::Point<int> panelLamp { 920, 180 };

// Small knobs, with their text to the right.
constexpr int dividerY = 234, smallY = 290, smallRadius = 23;
constexpr int smallTextOffset = 46, menuWidth = 98;
struct SmallRow { int lowCut, highCut, sensitivity, reverb, speed, depth, radius = smallRadius, textOffset = smallTextOffset, cutMenu = menuWidth, reverbMenu = menuWidth, speedMenu = menuWidth; }; // 0 if it isn't there
constexpr SmallRow threeSmall { 145, 445, 745, 0, 0, 0 }, fourSmall { 94, 328, 562, 780, 0, 0 }, fiveSmall { 74, 258, 442, 0, 632, 816 };
// Six only fit a size smaller. The chorus has a menu under Speed, and the tremolos have a longer name for Depth.
constexpr SmallRow sixWithChorus { 62, 219, 376, 526, 676, 858, 20, 40, 90, 78, 110 }, sixWithTremolo { 62, 222, 382, 536, 690, 822, 20, 40, 90, 80 };
// The special effects go where Speed and Depth do. One on its own needs less room.
constexpr SmallRow oneSpecial { 94, 328, 562, 0, 780, 0 }, oneSpecialWithReverb { 74, 258, 442, 632, 816, 0 };
inline const SmallRow& smallRow (const lvas::AmpModel& amp)
{
    if (! amp.specials.empty())
        return amp.specials.size() == 1 ? (amp.reverb ? oneSpecialWithReverb : oneSpecial) : amp.reverb ? sixWithTremolo : fiveSmall;
    return amp.reverb ? amp.chorus ? sixWithChorus : amp.hasSpeedAndDepth() ? sixWithTremolo : fourSmall : amp.hasSpeedAndDepth() ? fiveSmall : threeSmall;
}
} // namespace layout

class AmpLook final : public juce::LookAndFeel_V4
{
public:
    explicit AmpLook (const lvas::AmpModel&);

    const juce::Image& getBackground (float scale);
    juce::Colour getInk() const noexcept { return ink; }
    juce::Colour getCurveColour() const noexcept { return scene != nullptr ? scene->curve : juce::Colour (voxGrey ? 0xffdfe3e6 : vox ? 0xfff0bb55 : rack ? 0xffff4a38 : mesa ? 0xffff9a3c : hotRod ? 0xfff2d48c : jazz ? 0xffe0bc5c : krueger ? 0xff9fd0e8 : hiwatt ? 0xffe8ecee : orange ? 0xffff8a2a : plexi ? 0xffffc95e : 0xffff5440); }
    // Whether something sits below the meters, so they have to move up.
    bool raisesMeters() const noexcept { return blackface || hotRod || blackCloth || ! jackNames.isEmpty() || bright || extraKnob; }
    juce::Colour getScreenColour() const noexcept { return scene != nullptr ? scene->screen : juce::Colour (vox && ! voxGrey ? 0xff1a0f0b : 0xff101113); }

    // A small label's font, for the value boxes.
    juce::Font valueFont (float size = 14.0f) const;

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int, int, int, int, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::PopupMenu::Options getOptionsForComboBoxPopupMenu (juce::ComboBox&, juce::Label&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool hover, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int) override;
    juce::Font getSliderPopupFont (juce::Slider&) override;

    // The menus on the grille are drawn as badges; every other menu as a small box.
    static void makeBadge (juce::ComboBox& box) { box.getProperties().set ("badge", true); }

    // Drive's knob is red and Artifacts' blue, in whatever shape the amp's own knobs have.
    using KnobColour = ::KnobColour;
    static void setKnobColour (juce::Slider& knob, KnobColour c) { knob.getProperties().set ("knobColour", (int) c); }

private:
    void drawBackground (juce::Graphics&) const;
    void drawGrille (juce::Graphics&, juce::Rectangle<float>) const;
    void drawTicks (juce::Graphics&, int x, int y, int radius, bool numbers) const;
    void drawLettering (juce::Graphics&, const juce::String&, float size, juce::Rectangle<int>, juce::Justification) const;
    juce::Font nameFont (float size) const;
    juce::Font labelFont (float size) const;
    juce::ColourGradient trim (juce::Rectangle<float>) const;
    juce::ColourGradient panelFill (juce::Rectangle<float>) const;

    // dye: transparent for a plain knob.
    void drawKnobCap (juce::Graphics&, float x, float y, float r, float angle, bool numbers, juce::Colour dye) const;
    void drawRackKnob (juce::Graphics&, float x, float y, float r, float angle, const juce::String& readout, juce::Colour dye) const;
    void drawJazzKnob (juce::Graphics&, float x, float y, float r, float angle, juce::Colour dye) const;
    void drawLogo (juce::Graphics&) const;

    bool vox, voxGrey, mesa, rack, blackface, // the rack shares much of the Mesa's style, so it sets 'mesa' too
         hotRod, jazz, krueger, hiwatt,
         orange, whitePiping, blackCloth, plexi, // the Orange and the 1980s and 1990s Marshalls share the plexi's light panel, so they set 'plexi' too
         bright, contour, extraKnob;
    const Scene* scene; // a made-up amp's whole look, or null
    layout::SmallRow small;
    juce::String reverbName, speedName, depthName;
    int numCones;
    juce::StringArray modelWords; // the name without the maker's
    size_t toneCount;
    const char* brightName;
    juce::StringArray jackNames; // left to right; empty for a single input
    std::array<const char*, lvas::numToneKnobs> toneNames;
    juce::Colour ink, panelInk; // on the dark menus and screens, and on the panel
    juce::Image background;
    float backgroundScale = 0.0f;
};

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

// The Bright switch: a black slide switch in a white frame, as on the Twin, up for on. The printed label below
// it is part of the button.
class ToggleSwitch final : public juce::Button
{
public:
    explicit ToggleSwitch (const juce::String& name);
    void placeAt (int x) { setBounds (x - 41, layout::jackY - centreY, 82, 66); }
    void paintButton (juce::Graphics&, bool hover, bool) override;

private:
    static constexpr int centreY = 24;
};

// An input jack. The selected one has the guitar's plug in it. The printed label
// below it is part of the button.
class InputJack final : public juce::Button
{
public:
    explicit InputJack (const juce::String& channel);
    void placeAt (int x) { setBounds (x - 41, layout::jackY - centreY, 82, 66); }
    void paintButton (juce::Graphics&, bool hover, bool) override;

private:
    static constexpr int centreY = 24;
};
