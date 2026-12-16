// SPDX-License-Identifier: GPL-3.0-or-later
//
// SIGNALIZER - Copyright (C) 2026 PHITUNE
//
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "PluginProcessor.h"

#include <functional>
#include <utility>
#include <vector>

namespace signalizer::ui
{

/**
    Log frequency axis 10 Hz ... 25 kHz, linear dB axis 0 ... minimum.
    Draws the live FFT curve or the octave bars, plus the visible compare curves.
    Mouse wheel zooms, drag pans; the scrollbars of the editor move the same view.
*/
class SpectrumCanvas final : public juce::Component
{
public:
    explicit SpectrumCanvas (SignalizerAudioProcessor&);

    void paint (juce::Graphics&) override;
    void resized() override          { repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

    /** Sets the dB range of the display, 30 ... 144 dB below 0 dB. */
    void setDecibelRange (float rangeDb);
    void setFrequencyView (double lowHz, double highHz);
    void setDecibelView (float topDb, float bottomDb);

    /** Back to the full level view: 0 dB down to the selected dynamic range. */
    void resetDecibelView();

    std::pair<double, double> getFrequencyView() const   { return { freqLow, freqHigh }; }
    std::pair<float, float> getDecibelView() const       { return { dbTop, dbBottom }; }

    void zoomFrequency (double factor, double aroundHz);
    void panFrequency (double fractionOfSpan);
    void zoomDecibels (float factor, float aroundDb);
    void panDecibels (float deltaDb);
    void resetView();

    std::function<void()> onViewChanged;

private:
    static constexpr double minimumFrequency = 10.0;
    static constexpr double maximumFrequency = 25000.0;
    static constexpr float maximumDecibels = 12.0f;
    static constexpr float minimumDecibels = -180.0f;

    juce::Rectangle<float> getPlotArea() const;

    /** Display Gain in dB, -24 ... +24. It moves the drawing only, never the audio. */
    float getDisplayGainDb() const;

    /** Forward mapping: frequency -> x and level -> y of the plot area. */
    float frequencyToX (double hertz, juce::Rectangle<float> plot) const;
    float dbToY (float decibels, juce::Rectangle<float> plot) const;

    /** Exact inverses of frequencyToX() and dbToY(), used for the mouse readout. */
    double xToFrequency (float x, juce::Rectangle<float> plot) const;
    float yToDb (float y, juce::Rectangle<float> plot) const;

    void drawGrid (juce::Graphics&, juce::Rectangle<float> plot);
    void drawCurve (juce::Graphics&, juce::Rectangle<float> plot,
                    const std::vector<float>& frequencyHz, const std::vector<float>& magnitudeDb,
                    signalizer::WindowType window, juce::Colour colour, float fillAlpha, bool drawFill);
    void drawBars (juce::Graphics&, juce::Rectangle<float> plot);
    void drawCompareCurves (juce::Graphics&, juce::Rectangle<float> plot);
    void drawTargetLine (juce::Graphics&, juce::Rectangle<float> plot);
    void drawReadout (juce::Graphics&, juce::Rectangle<float> plot);

    void notifyViewChanged();

    SignalizerAudioProcessor& processor;

    double freqLow = 10.0;
    double freqHigh = 25000.0;
    float dbTop = 0.0f;
    float dbBottom = -96.0f;
    float decibelRange = 96.0f;

    juce::Point<int> lastMousePosition;
    juce::Point<float> readoutPosition;
    bool readoutActive = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SpectrumCanvas)
};

} // namespace signalizer::ui
