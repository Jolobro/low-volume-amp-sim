#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "AmpEngine.h"
#include "SpectrumAnalyser.h"

// The amp's EQ curve at the current knob settings, computed from the same filters
// the audio runs through. A faint second line shows the amp as recorded whenever
// the knobs have moved away from that.
class EqView final : public juce::Component
{
public:
    EqView();

    // Call regularly: it only works, and repaints, when something has changed.
    void update (const lvas::AmpModel&, const lvas::AmpSettings&, double sampleRate);

    // Call regularly too: moves the input's and output's spectra, drawn behind the
    // curve.
    void updateSpectra (SignalTap& input, SignalTap& output, double sampleRate);
    const SpectrumAnalyser& getInputSpectrum() const noexcept { return inputSpectrum; }
    const SpectrumAnalyser& getOutputSpectrum() const noexcept { return outputSpectrum; }

    // How many dB apart the numbered lines are: one of scaleChoices.
    static constexpr std::array<int, 4> scaleChoices { 6, 9, 12, 18 };
    static constexpr int defaultScale = 12;
    void setScale (int dbPerLine);
    std::function<void (int)> onScaleChosen; // the user picked one from the menu

    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

private:
    using Curve = std::vector<float>; // dB, one value per horizontal point

    juce::Rectangle<float> plotArea() const;
    float hzAt (float x) const;
    float xAt (float hz) const;
    float yAt (float db) const;
    Curve computeCurve (const std::vector<lvas::Biquad>&, double sampleRate) const;
    juce::Path pathOf (const Curve&) const;
    void chooseRange();

    // What the curves were computed from.
    juce::String ampId;
    std::vector<double> inputs;

    Curve curve, recorded;
    bool moved = false; // the knobs differ from the recorded setting
    juce::String channelName;
    static constexpr float spectrumStep = 2.0f; // points apart
    SpectrumAnalyser inputSpectrum, outputSpectrum;
    std::vector<float> spectrumHz;
    bool spectraVisible = false;
    void drawSpectrum (juce::Graphics&, const SpectrumAnalyser&, juce::Colour fill, juce::Colour line) const;

    juce::ComboBox scaleMenu;
    int scale = defaultScale;
    // The plot's range, and where it is gliding to.
    float topDb = 12.0f, bottomDb = -24.0f, targetTopDb = 12.0f, targetBottomDb = -24.0f;
    float mouseX = -1.0f;
};
