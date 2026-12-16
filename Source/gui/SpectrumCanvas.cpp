// SPDX-License-Identifier: GPL-3.0-or-later
//
// SIGNALIZER - Copyright (C) 2026 PHITUNE
//
#include "SpectrumCanvas.h"

#include "SignalizerLookAndFeel.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace signalizer::ui
{

namespace
{
using Look = SignalizerLookAndFeel;

// Labelled main lines of the logarithmic frequency axis.
const std::array<double, 12> gridFrequencies { 10.0, 20.0, 50.0, 100.0, 200.0, 500.0,
                                               1000.0, 2000.0, 5000.0, 10000.0, 20000.0, 25000.0 };

// Unlabelled in-between steps, so the grid gets denser towards the top.
const std::array<double, 19> minorGridFrequencies { 30.0, 40.0, 60.0, 70.0, 80.0, 90.0,
                                                    300.0, 400.0, 600.0, 700.0, 800.0, 900.0,
                                                    3000.0, 4000.0, 6000.0, 7000.0, 8000.0, 9000.0,
                                                    15000.0 };

juce::String frequencyLabel (double hertz)
{
    if (hertz >= 1000.0)
        return juce::String (juce::roundToInt (hertz / 1000.0)) + "k";

    return juce::String (juce::roundToInt (hertz));
}

juce::Font gridFont()
{
    return juce::Font (juce::FontOptions().withHeight (10.5f));
}

/** Moving average with a running sum. The window is clamped at both ends. */
void boxAverage (const std::vector<float>& source, std::vector<float>& destination, int halfWidth)
{
    const auto count = (int) source.size();

    destination.resize ((size_t) count);

    double sum = 0.0;
    int from = 0;
    int to = -1;

    for (int i = 0; i < count; ++i)
    {
        const auto wantedTo = juce::jmin (count - 1, i + halfWidth);

        while (to < wantedTo)
        {
            ++to;
            sum += (double) source[(size_t) to];
        }

        while (from < i - halfWidth)
        {
            sum -= (double) source[(size_t) from];
            ++from;
        }

        destination[(size_t) i] = (float) (sum / (double) (to - from + 1));
    }
}

/** Short triangular average over the neighbouring bins, for the drawing only.

    Window leakage puts small bumps and notches next to every peak. Their shape
    depends on the phase inside the window, so they change from frame to frame and
    the curve flickers. One analysis bin of averaging removes that texture for
    every window type.

    Two box averages in a row give a triangular kernel, in linear time.
*/
void smoothCurve (std::vector<float>& values, int radius, int firstIndex, int lastIndex)
{
    if (radius < 1 || values.empty())
        return;

    const auto last = (int) values.size() - 1;

    firstIndex = juce::jlimit (0, last, firstIndex);
    lastIndex = juce::jlimit (firstIndex, last, lastIndex);

    const int count = lastIndex - firstIndex + 1;

    if (count < 3)
        return;

    const std::vector<float> source (values.begin() + firstIndex, values.begin() + lastIndex + 1);
    std::vector<float> pass, result;

    // Kernel width 2 * radius + 1, as two boxes of width radius + 1.
    const auto halfWidth = (radius + 1) / 2;

    boxAverage (source, pass, halfWidth);
    boxAverage (pass, result, halfWidth);

    std::copy (result.begin(), result.end(), values.begin() + firstIndex);
}

/** How much the average above lowers an isolated peak, per window type.
    Adding this back keeps the drawn peak on the measured level. */
float smoothingPeakCompensationDb (WindowType window)
{
    switch (window)
    {
        case WindowType::rectangular: return 3.95f;
        case WindowType::hamming:     return 1.48f;
        case WindowType::hann:        return 1.21f;
        case WindowType::blackman:    return 0.92f;
        case WindowType::lanczos:     return 1.63f;
        case WindowType::bartlett:    return 1.56f;
        case WindowType::gauss:       return 1.30f;
        case WindowType::kaiser:      return 0.99f;
    }

    return 1.21f;
}

/** "A4 +12 ct" for a frequency, relative to the tuned A4.
    octaveOffset shifts the octave number: -1 for Int. MIDI (C3), 0 for SPN (C4). */
juce::String noteReadout (double hertz, double referencePitch, int octaveOffset)
{
    if (hertz <= 0.0)
        return {};

    static const char* const noteNames[] { "C", "C#", "D", "D#", "E", "F",
                                           "F#", "G", "G#", "A", "A#", "B" };

    const auto midi = 69.0 + 12.0 * std::log2 (hertz / juce::jmax (1.0, referencePitch));
    const auto nearestNote = (int) std::lround (midi);
    const auto cents = (int) std::lround ((midi - (double) nearestNote) * 100.0);

    const auto pitchClass = ((nearestNote % 12) + 12) % 12;
    const auto octave = nearestNote / 12 - 1 + octaveOffset;

    return juce::String (noteNames[pitchClass]) + juce::String (octave)
         + (cents >= 0 ? " +" : " ") + juce::String (cents) + " ct";
}
} // namespace

//==============================================================================
SpectrumCanvas::SpectrumCanvas (SignalizerAudioProcessor& processorToUse)
    : processor (processorToUse)
{
    setOpaque (true);
}

//==============================================================================
juce::Rectangle<float> SpectrumCanvas::getPlotArea() const
{
    auto area = getLocalBounds().toFloat();

    area.removeFromLeft (44.0f);
    area.removeFromBottom (22.0f);

    // Light gray buffer right of the 25 kHz line, so the "25k" label sits
    // fully on the field and does not touch the edge.
    area.removeFromRight (14.0f);

    return area;
}

float SpectrumCanvas::getDisplayGainDb() const
{
    if (auto* value = processor.apvts.getRawParameterValue ("displayGainDb"))
        return juce::jlimit (-24.0f, 24.0f, value->load());

    return 0.0f;
}

float SpectrumCanvas::frequencyToX (double hertz, juce::Rectangle<float> plot) const
{
    const auto minFreq = juce::jmax (1.0, freqLow);
    const auto maxFreq = juce::jmax (minFreq * 1.000001, freqHigh);

    // Strict logarithmic mapping: left edge = minFreq, right edge = maxFreq.
    const auto normX = std::log10 (juce::jmax (1.0, hertz) / minFreq) / std::log10 (maxFreq / minFreq);

    return plot.getX() + (float) normX * plot.getWidth();
}

float SpectrumCanvas::dbToY (float decibels, juce::Rectangle<float> plot) const
{
    const auto span = juce::jmax (1.0f, dbTop - dbBottom);
    return plot.getY() + (dbTop - decibels) / span * plot.getHeight();
}

double SpectrumCanvas::xToFrequency (float x, juce::Rectangle<float> plot) const
{
    const auto minFreq = juce::jmax (1.0, freqLow);
    const auto maxFreq = juce::jmax (minFreq * 1.000001, freqHigh);
    const auto normX = juce::jlimit (0.0, 1.0, (double) ((x - plot.getX()) / juce::jmax (1.0f, plot.getWidth())));

    return minFreq * std::pow (maxFreq / minFreq, normX);
}

float SpectrumCanvas::yToDb (float y, juce::Rectangle<float> plot) const
{
    const auto span = juce::jmax (1.0f, dbTop - dbBottom);
    const auto normY = juce::jlimit (0.0f, 1.0f, (y - plot.getY()) / juce::jmax (1.0f, plot.getHeight()));

    return dbTop - normY * span;
}

//==============================================================================
void SpectrumCanvas::paint (juce::Graphics& g)
{
    g.fillAll (Look::analysisBackground);

    const auto plot = getPlotArea();

    drawGrid (g, plot);
    drawCompareCurves (g, plot);

    const auto& frame = processor.getSpectrumAnalyzer().getFrame();

    if (frame.hasBands())
    {
        drawBars (g, plot);
    }
    else if (frame.hasBins())
    {
        const auto fillEnabled = processor.apvts.getRawParameterValue ("fftFillEnabled")->load() > 0.5f;
        const auto opacity = processor.apvts.getRawParameterValue ("fftFillOpacity")->load();

        drawCurve (g, plot, frame.frequencyHz, frame.magnitudeDb, frame.window,
                   Look::curve, opacity, fillEnabled);
    }

    // Above the spectrum, so the guide line is never hidden by a filled curve.
    drawTargetLine (g, plot);

    drawReadout (g, plot);

    // The analysis field is its own window: one clean white line on all sides.
    g.setColour (juce::Colours::white);
    g.fillRect (0, 0, getWidth(), 1);
    g.fillRect (0, getHeight() - 1, getWidth(), 1);
    g.fillRect (0, 0, 1, getHeight());
    g.fillRect (getWidth() - 1, 0, 1, getHeight());
}

void SpectrumCanvas::drawGrid (juce::Graphics& g, juce::Rectangle<float> plot)
{
    g.setFont (gridFont());

    // Every grid line looks the same: pure white, full opacity, 1 px wide.
    const auto gridColour = juce::Colours::white;
    constexpr auto lineWidth = 1.0f;

    // The view limits come from zoom maths, so the axis ends need a tolerance.
    constexpr auto edgeTolerance = 1.00001;
    const auto onAxis = [this] (double hertz)
    {
        return hertz >= freqLow / edgeTolerance && hertz <= freqHigh * edgeTolerance;
    };

    const auto gridX = [this, plot, lineWidth] (double hertz)
    {
        return juce::jlimit (plot.getX(), plot.getRight() - lineWidth, frequencyToX (hertz, plot));
    };

    // Minor frequency lines, no labels.
    g.setColour (gridColour);

    for (const auto hertz : minorGridFrequencies)
    {
        if (! onAxis (hertz))
            continue;

        const auto x = std::round (gridX (hertz)) + 0.5f;

        g.fillRect (juce::Rectangle<float> (x - lineWidth * 0.5f, plot.getY(),
                                            lineWidth, plot.getHeight()));
    }

    // Major frequency lines with labels: 10, 20, 50 ... 25k.
    // Every label sits exactly centred under its line. The light gray buffer
    // right of 25 kHz gives the last label all the room it needs.
    for (auto index = (int) gridFrequencies.size(); --index >= 0;)
    {
        const auto hertz = gridFrequencies[(size_t) index];

        if (! onAxis (hertz))
            continue;

        const auto x = std::round (gridX (hertz)) + 0.5f;

        g.setColour (gridColour);
        g.fillRect (juce::Rectangle<float> (x - lineWidth * 0.5f, plot.getY(),
                                            lineWidth, plot.getHeight()));

        const auto label = frequencyLabel (hertz);
        const auto labelWidth = (float) juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), label) + 6.0f;
        const auto boxLeft = x - labelWidth * 0.5f;

        if (boxLeft < plot.getX() - 12.0f)
            continue;   // no room for this label, the grid line stays

        g.setColour (Look::gridText);
        g.drawText (label,
                    juce::Rectangle<float> (boxLeft, plot.getBottom() + 4.0f, labelWidth, 14.0f),
                    juce::Justification::centred, false);
    }

    // Level lines every 2 dB, every 10 dB step is stronger and labelled.
    constexpr auto stepDb = 2.0f;
    const auto firstIndex = (int) std::ceil (dbBottom / stepDb);
    const auto lastIndex = (int) std::floor (dbTop / stepDb);

    for (auto index = firstIndex; index <= lastIndex; ++index)
    {
        const auto decibels = (float) index * stepDb;
        const auto y = std::round (dbToY (decibels, plot)) + 0.5f;
        const auto isMajor = (index % 5) == 0;

        g.setColour (gridColour);
        g.fillRect (juce::Rectangle<float> (plot.getX(), y - lineWidth * 0.5f,
                                            plot.getWidth(), lineWidth));

        if (! isMajor)
            continue;

        g.setColour (Look::gridText);
        g.drawText (juce::String (juce::roundToInt (decibels)) + (index == 0 ? " db" : ""),
                    juce::Rectangle<float> (2.0f, juce::jlimit (0.0f, (float) getHeight() - 15.0f, y - 7.0f), 38.0f, 14.0f),
                    juce::Justification::centredRight, false);
    }

    // Clear closing line at 25 kHz, in the same white as the grid lines.
    g.setColour (gridColour);
    g.fillRect (juce::Rectangle<float> (plot.getRight() - lineWidth, plot.getY(),
                                        lineWidth, plot.getHeight()));
}

void SpectrumCanvas::drawCurve (juce::Graphics& g, juce::Rectangle<float> plot,
                                const std::vector<float>& frequencyHz, const std::vector<float>& magnitudeDb,
                                WindowType window, juce::Colour colour, float fillAlpha, bool drawFill)
{
    if (frequencyHz.size() < 2 || magnitudeDb.size() != frequencyHz.size())
        return;

    // The drawn curve gets one analysis bin of averaging, so the small leakage
    // bumps next to every peak do not flicker. The peak height is restored
    // afterwards, and the readout keeps the measured value.
    constexpr int smoothingRadius = zeroPadding;   // padded bins = one analysis bin

    std::vector<float> curveDb (magnitudeDb);

    int firstVisible = (int) curveDb.size();
    int lastVisible = 0;

    for (size_t i = 0; i < frequencyHz.size(); ++i)
    {
        if ((double) frequencyHz[i] < freqLow || (double) frequencyHz[i] > freqHigh)
            continue;

        firstVisible = juce::jmin (firstVisible, (int) i);
        lastVisible = juce::jmax (lastVisible, (int) i);
    }

    smoothCurve (curveDb, smoothingRadius, firstVisible, lastVisible);

    const auto compensationDb = smoothingPeakCompensationDb (window);

    for (auto i = firstVisible; i <= lastVisible; ++i)
        curveDb[(size_t) i] += compensationDb;

    // Below -85 dB the curve shows only the sidelobe texture of the window: a
    // dense saw tooth, not signal. Those values get a short triangular average
    // over the neighbouring bins, so the foot of the peak reads as a smooth
    // line. Everything above the floor is plotted untouched.
    constexpr float sideLobeFloorDb = -85.0f;
    constexpr int sideLobeTaps = 2;

    std::vector<float> sideLobeSmoothed (curveDb.size());

    for (size_t i = 0; i < curveDb.size(); ++i)
    {
        double weightedSum = 0.0;
        double weightSum = 0.0;

        for (int k = -sideLobeTaps; k <= sideLobeTaps; ++k)
        {
            const auto index = (long long) i + k;

            if (index < 0 || index >= (long long) curveDb.size())
                continue;

            const auto weight = (double) (sideLobeTaps + 1 - std::abs (k));
            weightedSum += weight * (double) curveDb[(size_t) index];
            weightSum += weight;
        }

        sideLobeSmoothed[i] = (float) (weightedSum / weightSum);
    }

    // Display Gain moves the whole drawing up or down. It is added here, after the
    // side lobe averaging, and it never reaches the audio.
    const auto displayGain = getDisplayGainDb();

    // One point per pixel column. When several FFT bins fall on the same column
    // (always true in the high range), only the peak is kept. This gives a clean
    // envelope instead of a dense zigzag.
    std::vector<juce::Point<float>> points;
    points.reserve (frequencyHz.size());

    for (size_t i = 0; i < frequencyHz.size(); ++i)
    {
        const auto hertz = (double) frequencyHz[i];

        if (hertz < freqLow || hertz > freqHigh)
            continue;

        auto levelDb = curveDb[i];

        if (levelDb < sideLobeFloorDb)
        {
            // Full average 10 dB below the floor, no change at the floor itself.
            const auto blend = juce::jlimit (0.0f, 1.0f, (sideLobeFloorDb - levelDb) / 10.0f);
            levelDb += blend * (sideLobeSmoothed[i] - levelDb);
        }

        const auto x = frequencyToX (hertz, plot);
        const auto y = juce::jlimit (plot.getY(), plot.getBottom(), dbToY (levelDb + displayGain, plot));

        if (! points.empty() && std::floor (x) <= std::floor (points.back().x))
        {
            // Same pixel column: keep the higher level (smaller y).
            if (y < points.back().y)
                points.back() = { x, y };

            continue;
        }

        points.push_back ({ x, y });
    }

    if (points.size() < 2)
        return;

    const auto firstX = points.front().x;
    const auto lastX = points.back().x;

    if (lastX <= firstX)
        return;

    // Points that are more than one pixel apart come from a sparse spectrum, i.e.
    // the low range. They are joined with a Catmull-Rom spline, so the peaks are
    // round. The control points are clamped to the segment, so nothing overshoots.
    constexpr auto tension = 1.0f / 6.0f;

    juce::Path path;
    path.startNewSubPath (points.front());

    for (size_t i = 0; i + 1 < points.size(); ++i)
    {
        const auto p1 = points[i];
        const auto p2 = points[i + 1];

        if (p2.x - p1.x <= 1.0f)
        {
            path.lineTo (p2);
            continue;
        }

        const auto p0 = i > 0 ? points[i - 1] : p1;
        const auto p3 = i + 2 < points.size() ? points[i + 2] : p2;

        auto control1 = p1 + (p2 - p0) * tension;
        auto control2 = p2 - (p3 - p1) * tension;

        const auto lowY = juce::jmin (p1.y, p2.y);
        const auto highY = juce::jmax (p1.y, p2.y);

        control1.x = juce::jlimit (p1.x, p2.x, control1.x);
        control1.y = juce::jlimit (lowY, highY, control1.y);
        control2.x = juce::jlimit (p1.x, p2.x, control2.x);
        control2.y = juce::jlimit (lowY, highY, control2.y);

        path.cubicTo (control1, control2, p2);
    }

    if (drawFill && fillAlpha > 0.001f)
    {
        juce::Path filled (path);
        filled.lineTo (lastX, plot.getBottom());
        filled.lineTo (firstX, plot.getBottom());
        filled.closeSubPath();

        g.setColour (colour.withAlpha (juce::jlimit (0.0f, 1.0f, fillAlpha)));
        g.fillPath (filled);
    }

    // Line strength comes from the settings, 0.5 .. 2.0 px.
    const auto thickness = juce::jlimit (0.5f, 2.0f,
                                         processor.apvts.getRawParameterValue ("outlineThickness")->load());

    g.setColour (colour);
    g.strokePath (path, juce::PathStrokeType (thickness, juce::PathStrokeType::curved,
                                              juce::PathStrokeType::rounded));
}

void SpectrumCanvas::drawBars (juce::Graphics& g, juce::Rectangle<float> plot)
{
    const auto& frame = processor.getSpectrumAnalyzer().getFrame();

    const auto fillEnabled = processor.apvts.getRawParameterValue ("octaveFillEnabled")->load() > 0.5f;
    const auto opacity = juce::jlimit (0.0f, 1.0f,
                                       processor.apvts.getRawParameterValue ("octaveFillOpacity")->load());

    // Same line strength as the curves, 0.5 .. 2.0 px.
    const auto thickness = juce::jlimit (0.5f, 2.0f,
                                         processor.apvts.getRawParameterValue ("outlineThickness")->load());

    // The octave bars move with the curve: same Display Gain, no audio effect.
    const auto displayGain = getDisplayGainDb();

    for (size_t i = 0; i < frame.bandCentreHz.size(); ++i)
    {
        const auto lower = (double) frame.bandLowerHz[i];
        const auto upper = (double) frame.bandUpperHz[i];

        if (upper < freqLow || lower > freqHigh)
            continue;

        const auto left = frequencyToX (juce::jmax (lower, freqLow), plot);
        const auto right = frequencyToX (juce::jmin (upper, freqHigh), plot);
        const auto y = juce::jlimit (plot.getY(), plot.getBottom(),
                                     dbToY (frame.bandLevelDb[i] + displayGain, plot));

        const juce::Rectangle<float> bar (left + 1.0f, y,
                                          juce::jmax (1.0f, right - left - 2.0f),
                                          plot.getBottom() - y);

        if (fillEnabled)
        {
            g.setColour (Look::octaveBar.withAlpha (opacity));
            g.fillRect (bar);
        }

        // Contour is always drawn with full opacity, same strength as the curves.
        g.setColour (Look::octaveBar);
        g.drawRect (bar.reduced (thickness * 0.5f), thickness);
    }
}

void SpectrumCanvas::drawReadout (juce::Graphics& g, juce::Rectangle<float> plot)
{
    if (! readoutActive
        || ! plot.contains (readoutPosition)
        || processor.apvts.getRawParameterValue ("mouseReadout")->load() < 0.5f)
        return;

    // Same inverse functions as the grid, so the values match the lines exactly.
    // The curve is drawn with the Display Gain added to the level, so this axis
    // value already contains it: the readout moves in parallel with the curve and
    // the gain is not added a second time.
    const auto hertz = xToFrequency (readoutPosition.x, plot);
    const auto level = yToDb (readoutPosition.y, plot);
    const auto referencePitch = (double) processor.apvts.getRawParameterValue ("referencePitch")->load();

    // Int. MIDI standard: one octave lower than SPN, 440 Hz reads A3.
    const auto octaveOffset =
        processor.apvts.getRawParameterValue ("noteNaming")->load() < 0.5f ? -1 : 0;

    // Crosshair.
    g.setColour (Look::gridText.withAlpha (0.45f));
    g.drawVerticalLine ((int) std::round (readoutPosition.x), plot.getY(), plot.getBottom());
    g.drawHorizontalLine ((int) std::round (readoutPosition.y), plot.getX(), plot.getRight());

    juce::StringArray lines;
    lines.add (juce::String (hertz, hertz < 1000.0 ? 1 : 0) + " Hz");
    lines.add (std::isfinite (level) ? juce::String (level, 1) + " dB" : juce::String ("-- dB"));
    lines.add (noteReadout (hertz, referencePitch, octaveOffset));

    g.setFont (gridFont());

    auto textWidth = 0.0f;

    for (const auto& line : lines)
        textWidth = juce::jmax (textWidth, (float) juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), line));

    const auto boxWidth = juce::jmax (74.0f, textWidth + 14.0f);
    const auto boxHeight = (float) lines.size() * 13.0f + 8.0f;

    auto box = juce::Rectangle<float> (readoutPosition.x + 14.0f, readoutPosition.y + 14.0f, boxWidth, boxHeight);

    if (box.getRight() > (float) getWidth() - 2.0f)
        box.setX (readoutPosition.x - boxWidth - 14.0f);

    if (box.getBottom() > (float) getHeight() - 2.0f)
        box.setY (readoutPosition.y - boxHeight - 14.0f);

    box.setX (juce::jlimit (2.0f, (float) getWidth() - boxWidth - 2.0f, box.getX()));
    box.setY (juce::jlimit (2.0f, (float) getHeight() - boxHeight - 2.0f, box.getY()));

    g.setColour (Look::panelBackground.withAlpha (0.94f));
    g.fillRoundedRectangle (box, 3.0f);

    g.setColour (Look::controlOutline.withAlpha (0.65f));
    g.drawRoundedRectangle (box.reduced (0.5f), 3.0f, 1.0f);

    g.setColour (Look::controlText);

    auto textArea = box.reduced (7.0f, 4.0f);

    for (const auto& line : lines)
        g.drawText (line, textArea.removeFromTop (13.0f), juce::Justification::centredLeft, false);
}

void SpectrumCanvas::drawTargetLine (juce::Graphics& g, juce::Rectangle<float> plot)
{
    const auto* enabled = processor.apvts.getRawParameterValue ("targetLineEnabled");
    const auto* slope = processor.apvts.getRawParameterValue ("targetLineSlope");
    const auto* offset = processor.apvts.getRawParameterValue ("targetLineOffsetDb");
    const auto* analyzer = processor.apvts.getRawParameterValue ("slopeDbPerOctave");
    const auto* colourValue = processor.apvts.getRawParameterValue ("targetLineColor");

    // Never draw from a missing parameter: a null pointer here would crash the host.
    if (enabled == nullptr || slope == nullptr || offset == nullptr
        || analyzer == nullptr || colourValue == nullptr)
        return;

    if (enabled->load() < 0.5f)
        return;

    const auto targetSlope = slope->load();
    const auto offsetDb = offset->load();
    const auto analyzerSlope = analyzer->load();
    const auto colour = juce::Colour (0xff000000u | (juce::uint32) (int) colourValue->load());

    const auto displayGain = getDisplayGainDb();

    // The stored curve already carries the analyser slope, with 1 kHz as its
    // reference. The line gets the same slope added, so it keeps the chosen tilt
    // when the analyser slope changes, and the display gain moves it like the curve.
    const auto combinedSlope = targetSlope + analyzerSlope;

    const auto levelAt = [offsetDb, combinedSlope, displayGain] (double hertz)
    {
        return offsetDb + combinedSlope * (float) std::log2 (juce::jmax (1.0, hertz) / 1000.0)
             + displayGain;
    };

    // Only the two ends are needed: in this axis the curve is a straight line.
    const juce::Line<float> line (plot.getX(), dbToY (levelAt (freqLow), plot),
                                  plot.getRight(), dbToY (levelAt (freqHigh), plot));

    const juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (plot.toNearestInt());

    g.setColour (colour);
    g.drawLine (line, 1.5f);
}

void SpectrumCanvas::drawCompareCurves (juce::Graphics& g, juce::Rectangle<float> plot)
{
    static constexpr const char* colourIDs[] { "compareColour1", "compareColour2", "compareColour3" };

    std::array<juce::Colour, 3> colours { Look::compareA, Look::compareB, Look::compareC };

    for (size_t i = 0; i < colours.size(); ++i)
    {
        if (auto* value = processor.apvts.getRawParameterValue (colourIDs[i]))
            colours[i] = juce::Colour (0xff000000u | (juce::uint32) (int) value->load());
    }

    for (int slot = 0; slot < 3; ++slot)
    {
        const auto& snapshot = processor.getCompareSlot (slot);

        if (! snapshot.filled || ! snapshot.visible)
            continue;

        drawCurve (g, plot, snapshot.frequencyHz, snapshot.magnitudeDb, snapshot.window,
                   colours[(size_t) slot], 0.0f, false);
    }
}

//==============================================================================
void SpectrumCanvas::setDecibelRange (float rangeDb)
{
    const auto clamped = juce::jlimit (30.0f, 144.0f, rangeDb);

    if (juce::exactlyEqual (clamped, decibelRange))
        return;

    decibelRange = clamped;
    dbTop = 0.0f;
    dbBottom = -decibelRange;

    notifyViewChanged();
    repaint();
}

void SpectrumCanvas::setFrequencyView (double lowHz, double highHz)
{
    const auto absoluteLow = std::log10 (minimumFrequency);
    const auto absoluteHigh = std::log10 (maximumFrequency);

    auto lowLog = juce::jlimit (absoluteLow, absoluteHigh - 0.1, std::log10 (juce::jmax (minimumFrequency, lowHz)));
    auto highLog = juce::jlimit (lowLog + 0.1, absoluteHigh, std::log10 (juce::jmax (minimumFrequency * 2.0, highHz)));

    freqLow = std::pow (10.0, lowLog);
    freqHigh = std::pow (10.0, highLog);

    repaint();
}

void SpectrumCanvas::setDecibelView (float topDb, float bottomDb)
{
    // The view may zoom down to 10 dB, but never further out than the selected
    // dynamic range, and it always stays inside 0 dB ... -range.
    const auto span = juce::jlimit (10.0f, decibelRange, topDb - bottomDb);
    const auto top = juce::jlimit (-decibelRange + span, 0.0f, topDb);

    dbTop = top;
    dbBottom = top - span;

    repaint();
}

void SpectrumCanvas::resetDecibelView()
{
    dbTop = 0.0f;
    dbBottom = -decibelRange;

    notifyViewChanged();
    repaint();
}

void SpectrumCanvas::notifyViewChanged()
{
    if (onViewChanged != nullptr)
        onViewChanged();
}

void SpectrumCanvas::zoomFrequency (double factor, double aroundHz)
{
    const auto lowLog = std::log10 (freqLow);
    const auto highLog = std::log10 (freqHigh);
    const auto span = highLog - lowLog;
    const auto centre = std::log10 (juce::jlimit (freqLow, freqHigh, aroundHz));
    const auto ratio = juce::jlimit (0.0, 1.0, (centre - lowLog) / juce::jmax (1.0e-9, span));

    const auto absoluteLow = std::log10 (minimumFrequency);
    const auto absoluteHigh = std::log10 (maximumFrequency);

    auto newSpan = juce::jlimit (0.08, absoluteHigh - absoluteLow, span * factor);
    auto newLow = centre - ratio * newSpan;
    auto newHigh = newLow + newSpan;

    if (newLow < absoluteLow)
    {
        newHigh += absoluteLow - newLow;
        newLow = absoluteLow;
    }

    if (newHigh > absoluteHigh)
    {
        newLow -= newHigh - absoluteHigh;
        newHigh = absoluteHigh;
    }

    newLow = juce::jmax (absoluteLow, newLow);

    freqLow = std::pow (10.0, newLow);
    freqHigh = std::pow (10.0, newHigh);

    notifyViewChanged();
    repaint();
}

void SpectrumCanvas::panFrequency (double fractionOfSpan)
{
    const auto absoluteLow = std::log10 (minimumFrequency);
    const auto absoluteHigh = std::log10 (maximumFrequency);

    const auto lowLog = std::log10 (freqLow);
    const auto span = std::log10 (freqHigh) - lowLog;

    auto newLow = juce::jlimit (absoluteLow, absoluteHigh - span, lowLog + fractionOfSpan * span);

    freqLow = std::pow (10.0, newLow);
    freqHigh = std::pow (10.0, newLow + span);

    notifyViewChanged();
    repaint();
}

void SpectrumCanvas::zoomDecibels (float factor, float aroundDb)
{
    const auto span = dbTop - dbBottom;
    const auto ratio = juce::jlimit (0.0f, 1.0f, (dbTop - aroundDb) / juce::jmax (1.0f, span));

    // Zooming out stops at the full view: 0 dB down to the selected range.
    const auto newSpan = juce::jlimit (10.0f, decibelRange, span * factor);
    const auto newTop = aroundDb + ratio * newSpan;

    setDecibelView (newTop, newTop - newSpan);
    notifyViewChanged();
}

void SpectrumCanvas::panDecibels (float deltaDb)
{
    setDecibelView (dbTop + deltaDb, dbBottom + deltaDb);
    notifyViewChanged();
}

void SpectrumCanvas::resetView()
{
    freqLow = 10.0;
    freqHigh = 25000.0;
    dbTop = 0.0f;
    dbBottom = -decibelRange;

    notifyViewChanged();
    repaint();
}

//==============================================================================
void SpectrumCanvas::mouseDown (const juce::MouseEvent& event)
{
    lastMousePosition = event.getPosition();
}

void SpectrumCanvas::mouseMove (const juce::MouseEvent& event)
{
    readoutPosition = event.position;
    readoutActive = true;
    repaint();
}

void SpectrumCanvas::mouseExit (const juce::MouseEvent&)
{
    readoutActive = false;
    repaint();
}

void SpectrumCanvas::mouseDrag (const juce::MouseEvent& event)
{
    const auto delta = event.getPosition() - lastMousePosition;
    lastMousePosition = event.getPosition();

    const auto plot = getPlotArea();

    if (event.mods.isShiftDown())
        panDecibels ((dbTop - dbBottom) * (float) delta.y / juce::jmax (1.0f, plot.getHeight()));
    else
        panFrequency (-(double) delta.x / juce::jmax (1.0, (double) plot.getWidth()));
}

void SpectrumCanvas::mouseWheelMove (const juce::MouseEvent& event, const juce::MouseWheelDetails& wheel)
{
    const auto delta = wheel.deltaY;

    if (std::abs (delta) < 1.0e-4f)
        return;

    const auto plot = getPlotArea();
    const auto factor = delta > 0.0f ? 0.85f : 1.18f;

    if (event.mods.isShiftDown())
        zoomDecibels (factor, yToDb (event.position.y, plot));
    else
        zoomFrequency (factor, xToFrequency (event.position.x, plot));
}

} // namespace signalizer::ui
