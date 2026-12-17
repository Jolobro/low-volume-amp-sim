#include "EqView.h"
#include "AmpLook.h"

namespace
{
constexpr float lowestHz = 20.0f, highestHz = 20000.0f;

juce::String hzText (float hz)
{
    return hz < 1000.0f ? juce::String (juce::roundToInt (hz)) + " Hz" : juce::String (hz / 1000.0f, 2) + " kHz";
}
} // namespace

EqView::EqView()
{
    setOpaque (true);
    setTitle ("EQ curve");

    for (auto db : scaleChoices)
        scaleMenu.addItem (juce::String (db) + " dB / line", db); // item IDs are the dB values
    scaleMenu.setTitle ("EQ scale");
    scaleMenu.setSelectedId (scale, juce::dontSendNotification);
    scaleMenu.setBounds (740, 11, 115, 26); // left of the Grille button
    scaleMenu.onChange = [this]
    {
        setScale (scaleMenu.getSelectedId());
        if (onScaleChosen != nullptr)
            onScaleChosen (scale);
    };
    addAndMakeVisible (scaleMenu);
}

void EqView::setScale (int dbPerLine)
{
    if (std::find (scaleChoices.begin(), scaleChoices.end(), dbPerLine) == scaleChoices.end())
        dbPerLine = defaultScale;
    if (dbPerLine == scale)
        return;
    scale = dbPerLine;
    scaleMenu.setSelectedId (scale, juce::dontSendNotification);
    chooseRange();
    repaint();
}

void EqView::chooseRange()
{
    // One line above 0 dB and two below, plus room for bigger boosts in half lines.
    const auto line = (float) scale;
    const float peak = curve.empty() ? 0.0f : *std::max_element (curve.begin(), curve.end());
    targetTopDb = juce::jmax (line, 0.5f * line * std::ceil ((peak + line / 12.0f) / (0.5f * line)));
    targetBottomDb = -2.0f * line;
}

juce::Rectangle<float> EqView::plotArea() const
{
    return getLocalBounds().toFloat().withTrimmedLeft (38.0f).withTrimmedRight (14.0f).withTrimmedTop (46.0f).withTrimmedBottom (20.0f);
}

float EqView::hzAt (float x) const
{
    const auto plot = plotArea();
    return lowestHz * std::pow (highestHz / lowestHz, (x - plot.getX()) / plot.getWidth());
}

float EqView::xAt (float hz) const
{
    const auto plot = plotArea();
    return plot.getX() + plot.getWidth() * std::log (hz / lowestHz) / std::log (highestHz / lowestHz);
}

float EqView::yAt (float db) const
{
    const auto plot = plotArea();
    return juce::jmap (db, topDb, bottomDb, plot.getY(), plot.getBottom());
}

EqView::Curve EqView::computeCurve (const std::vector<lvas::Biquad>& sections, double fs) const
{
    const auto plot = plotArea();
    Curve c ((size_t) juce::roundToInt (plot.getWidth()) + 1);
    for (size_t i = 0; i < c.size(); ++i)
    {
        const double hz = juce::jmin ((double) hzAt (plot.getX() + (float) i), 0.499 * fs);
        c[i] = (float) lvas::digitalMagnitudeDb (sections, hz, fs);
    }
    return c;
}

juce::Path EqView::pathOf (const Curve& c) const
{
    const auto plot = plotArea();
    juce::Path p;
    for (size_t i = 0; i < c.size(); ++i)
    {
        // Far below the plot it's off screen anyway.
        const juce::Point<float> at (plot.getX() + (float) i, yAt (juce::jmax (c[i], bottomDb - 20.0f)));
        if (i == 0) p.startNewSubPath (at);
        else        p.lineTo (at);
    }
    return p;
}

void EqView::update (const lvas::AmpModel& amp, const lvas::AmpSettings& s, double fs)
{
    const std::vector<double> now { (double) s.channel, s.tone[0], s.tone[1], s.tone[2], s.lowCutHz, (double) s.lowCutSlope,
                                    s.highCutHz, (double) s.highCutSlope, fs };
    if (amp.id != ampId || now != inputs)
    {
        ampId = amp.id;
        inputs = now;
        channelName = amp.channels[(size_t) s.channel].name;
        curve = computeCurve (lvas::designEqCurve (amp, s, fs), fs);

        auto asRecorded = lvas::defaultSettings (amp);
        asRecorded.channel = s.channel;
        recorded = computeCurve (lvas::designEqCurve (amp, asRecorded, fs), fs);
        moved = false;
        for (size_t i = 0; i < curve.size(); ++i)
            moved = moved || (recorded[i] > -36.0f && std::abs (curve[i] - recorded[i]) > 0.1f);

        chooseRange();
        repaint();
    }

    for (auto [value, target] : { std::pair { &topDb, targetTopDb }, std::pair { &bottomDb, targetBottomDb } })
        if (! juce::approximatelyEqual (*value, target)) // glide to the new range
        {
            *value += 0.3f * (target - *value);
            if (std::abs (target - *value) < 0.05f)
                *value = target;
            repaint();
        }
}

void EqView::updateSpectra (SignalTap& input, SignalTap& output, double sampleRate)
{
    if (spectrumHz.empty())
    {
        const auto plot = plotArea();
        for (float x = plot.getX(); x <= plot.getRight() + 0.5f; x += spectrumStep)
            spectrumHz.push_back (hzAt (x));
    }
    const bool wasVisible = spectraVisible;
    const bool in = inputSpectrum.update (input, sampleRate, spectrumHz);
    const bool out = outputSpectrum.update (output, sampleRate, spectrumHz);
    spectraVisible = in || out;
    if (spectraVisible || wasVisible)
        repaint (plotArea().getSmallestIntegerContainer());
}

void EqView::mouseMove (const juce::MouseEvent& e)
{
    const auto plot = plotArea();
    mouseX = plot.expanded (2.0f).contains (e.position) ? juce::jlimit (plot.getX(), plot.getRight(), e.position.x) : -1.0f;
    repaint();
}

void EqView::mouseExit (const juce::MouseEvent&)
{
    mouseX = -1.0f;
    repaint();
}

// On the spectra's own scale: 0 dBFS at the top and -90 at the bottom, whatever the
// curve's scale is.
void EqView::drawSpectrum (juce::Graphics& g, const SpectrumAnalyser& analyser, juce::Colour fill, juce::Colour line) const
{
    const auto plot = plotArea();
    const auto& levels = analyser.getLevels();
    juce::Path top;
    for (size_t i = 0; i < levels.size(); ++i)
    {
        const juce::Point<float> at (plot.getX() + (float) i * spectrumStep,
                                     juce::jmap (levels[i], 0.0f, SpectrumAnalyser::floorDb, plot.getY(), plot.getBottom()));
        if (i == 0) top.startNewSubPath (at);
        else        top.lineTo (at);
    }
    auto body = top;
    body.lineTo (plot.getRight() + spectrumStep, plot.getBottom() + 10.0f);
    body.lineTo (plot.getX(), plot.getBottom() + 10.0f);
    body.closeSubPath();
    g.setColour (fill);
    g.fillPath (body);
    g.setColour (line);
    g.strokePath (top, juce::PathStrokeType (1.0f));
}

void EqView::paint (juce::Graphics& g)
{
    auto* look = dynamic_cast<AmpLook*> (&getLookAndFeel());
    if (look == nullptr || curve.empty())
    {
        g.fillAll (juce::Colours::black);
        return;
    }
    const auto ink = look->getInk(), line = look->getCurveColour();
    const auto plot = plotArea();
    g.fillAll (look->getScreenColour());

    // Grid.
    g.setFont (look->valueFont().withHeight (12.0f));
    const float half = 0.5f * (float) scale;
    for (int i = (int) std::ceil (bottomDb / half - 0.01f); (float) i * half <= topDb + 0.01f; ++i) // a faint line between each numbered pair
    {
        const float y = yAt ((float) i * half);
        g.setColour (ink.withAlpha (i == 0 ? 0.4f : i % 2 == 0 ? 0.14f : 0.07f));
        g.fillRect (plot.getX(), y - 0.5f, plot.getWidth(), 1.0f);
        if (i % 2 == 0)
        {
            g.setColour (ink.withAlpha (0.65f));
            g.drawText ((i > 0 ? "+" : "") + juce::String (i / 2 * scale), juce::Rectangle<float> (0.0f, y - 8.0f, plot.getX() - 7.0f, 16.0f),
                        juce::Justification::centredRight, false);
        }
    }
    for (auto [hz, text] : { std::pair { 20.0f, "20" }, std::pair { 50.0f, "50" }, std::pair { 100.0f, "100" }, std::pair { 200.0f, "200" },
                             std::pair { 500.0f, "500" }, std::pair { 1000.0f, "1k" }, std::pair { 2000.0f, "2k" }, std::pair { 5000.0f, "5k" },
                             std::pair { 10000.0f, "10k" }, std::pair { 20000.0f, "20k" } })
    {
        const float x = xAt (hz);
        g.setColour (ink.withAlpha (0.1f));
        g.fillRect (x - 0.5f, plot.getY(), 1.0f, plot.getHeight());
        g.setColour (ink.withAlpha (0.65f));
        g.drawText (text, juce::Rectangle<float> (x - 20.0f, plot.getBottom() + 3.0f, 40.0f, 14.0f), juce::Justification::centred, false);
    }

    // Curves.
    {
        juce::Graphics::ScopedSaveState saved (g);
        g.reduceClipRegion (plot.getSmallestIntegerContainer());

        if (spectraVisible)
        {
            drawSpectrum (g, inputSpectrum, ink.withAlpha (0.13f), ink.withAlpha (0.34f));
            drawSpectrum (g, outputSpectrum, line.withAlpha (0.16f), line.withAlpha (0.6f));
        }

        const auto path = pathOf (curve);

        auto fill = path;
        fill.lineTo (plot.getRight(), plot.getBottom() + 200.0f);
        fill.lineTo (plot.getX(), plot.getBottom() + 200.0f);
        fill.closeSubPath();
        g.setGradientFill ({ line.withAlpha (spectraVisible ? 0.08f : 0.28f), 0.0f, plot.getY(), line.withAlpha (0.03f), 0.0f, plot.getBottom(), false });
        g.fillPath (fill);

        if (moved)
        {
            juce::Path dashed;
            const float dashes[] { 5.0f, 4.0f };
            juce::PathStrokeType (1.3f).createDashedStroke (dashed, pathOf (recorded), dashes, 2);
            g.setColour (ink.withAlpha (0.55f));
            g.fillPath (dashed);
        }
        g.setColour (line);
        g.strokePath (path, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved));
    }

    // Header: what the lines are, or the value under the mouse.
    const auto header = juce::Rectangle<float> (245.0f, 9.0f, 480.0f, 30.0f);
    g.setFont (look->valueFont());
    g.setColour (ink);
    if (mouseX >= 0.0f)
    {
        const auto i = (size_t) juce::jlimit (0, (int) curve.size() - 1, juce::roundToInt (mouseX - plot.getX()));
        g.setColour (ink.withAlpha (0.35f));
        g.fillRect (mouseX - 0.5f, plot.getY(), 1.0f, plot.getHeight());
        if (const float y = yAt (curve[i]); y <= plot.getBottom())
        {
            g.setColour (ink);
            g.fillEllipse (mouseX - 4.0f, juce::jmax (y, plot.getY()) - 4.0f, 8.0f, 8.0f);
        }
        g.setColour (ink);
        g.drawText (hzText (hzAt (mouseX)) + "   " + (curve[i] > 0.0f ? "+" : "") + juce::String (curve[i], 1) + " dB",
                    header, juce::Justification::centredLeft, false);
        return;
    }
    g.setColour (line);
    g.fillRect (header.getX(), header.getCentreY() - 1.0f, 22.0f, 2.2f);
    g.setColour (ink);
    g.drawText (channelName.isEmpty() ? juce::String ("EQ") : channelName + " EQ", header.withTrimmedLeft (30.0f), juce::Justification::centredLeft, false);
    for (auto [x, colour, text] : { std::tuple { 137.0f, ink.withAlpha (0.4f), "Input" }, std::tuple { 217.0f, line.withAlpha (0.6f), "Output" } })
    {
        g.setColour (colour);
        g.fillRect (header.getX() + x, header.getCentreY() - 5.0f, 12.0f, 10.0f);
        g.setColour (ink.withAlpha (0.75f));
        g.drawText (text, header.withTrimmedLeft (x + 19.0f), juce::Justification::centredLeft, false);
    }
    if (moved)
    {
        g.setColour (ink.withAlpha (0.55f));
        for (int d = 0; d < 3; ++d)
            g.fillRect (header.getX() + 310.0f + (float) d * 9.0f, header.getCentreY() - 0.7f, 5.0f, 1.4f);
        g.setColour (ink.withAlpha (0.75f));
        g.drawText ("As recorded", header.withTrimmedLeft (342.0f), juce::Justification::centredLeft, false);
    }
}
