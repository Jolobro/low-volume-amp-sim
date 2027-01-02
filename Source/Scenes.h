#pragma once

#include <array>
#include <juce_gui_basics/juce_gui_basics.h>
#include "AmpModel.h"

// The knobs' sweep, shared with the printed scales.
namespace knobs
{
constexpr float sweep = juce::degreesToRadians (140.0f);
inline float angle (float proportion) { return sweep * (2.0f * proportion - 1.0f); }
} // namespace knobs

enum class KnobColour { plain, drive, artifacts };

// How a made-up amp looks. There's no real one to copy, so each has colours and knobs of its own, and a picture where the
// others have a grille cloth. The picture's light is the amp's pilot light.
struct Scene
{
    using Colour = juce::Colour;
    Colour covering;
    Colour ink, panelInk;                         // on the menus and screens, and on the panel
    Colour box, boxHover, boxDown, panelBox;      // the menus and buttons. panelBox: the small ones on the panel
    Colour highlight, curve, screen;              // a menu's chosen row, the EQ curve, and what's behind that
    std::array<Colour, 3> trim, panel;            // top, middle and bottom
    juce::Font (*nameFont) (float);
    juce::Font (*labelFont) (float);
    void (*drawPicture) (juce::Graphics&, juce::Rectangle<float>);
    void (*drawDivider) (juce::Graphics&, juce::Rectangle<float>); // across the panel. Only for show
    void (*drawKnob) (juce::Graphics&, float x, float y, float r, float angle, KnobColour);
    void (*drawLamp) (juce::Graphics&, float x, float y);
};

// Null for the real amps.
const Scene* sceneFor (lvas::AmpLookType) noexcept;

// In GenreScenes.cpp and WeirdScenes.cpp. The rest are in Scenes.cpp.
const Scene& substationScene() noexcept;
const Scene& rollerRinkScene() noexcept;
const Scene& henHouseScene() noexcept;
const Scene& seanceScene() noexcept;
const Scene& satelliteScene() noexcept;
const Scene& insertCoinScene() noexcept;
