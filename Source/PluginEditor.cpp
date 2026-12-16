// SPDX-License-Identifier: GPL-3.0-or-later
//
// SIGNALIZER - Copyright (C) 2026 PHITUNE
//
#include "PluginEditor.h"

#include "BinaryData.h"

#include <cmath>
#include <functional>
#include <utility>

using namespace signalizer;
using namespace signalizer::ui;

namespace
{
juce::Font captionFont()
{
    return juce::Font (juce::FontOptions().withHeight (11.0f));
}

/** Fixed height of the logo in the header, in pixels. */
constexpr int logoHeight = 46;

/** Bounds of the visible pixels, so the transparent margins of the file drop away. */
juce::Rectangle<int> visibleBounds (const juce::Image& image)
{
    if (! image.isValid())
        return {};

    const juce::Image::BitmapData pixels (image, juce::Image::BitmapData::readOnly);

    // Ignore the soft edge of the plate, so the crop starts at the solid white.
    constexpr int alphaThreshold = 200;

    auto left = image.getWidth();
    auto top = image.getHeight();
    auto right = -1;
    auto bottom = -1;

    for (int y = 0; y < image.getHeight(); ++y)
    {
        for (int x = 0; x < image.getWidth(); ++x)
        {
            if (pixels.getPixelColour (x, y).getAlpha() <= alphaThreshold)
                continue;

            left = juce::jmin (left, x);
            right = juce::jmax (right, x);
            top = juce::jmin (top, y);
            bottom = juce::jmax (bottom, y);
        }
    }

    if (right < left || bottom < top)
        return image.getBounds();

    return { left, top, right - left + 1, bottom - top + 1 };
}

/**
    Window that holds the settings panel.

    No native title bar: the panel draws its own title row and the user drags
    that row to move the window. The window stays above the plugin. A system
    close request (Alt+F4 on Windows) hides the panel, so SETTINGS opens it again.
*/
class SettingsDocumentWindow final : public juce::DocumentWindow
{
public:
    SettingsDocumentWindow (juce::Colour backgroundColour, std::function<void()> onCloseRequested)
        : juce::DocumentWindow ("SETTINGS", backgroundColour, 0),
          closeCallback (std::move (onCloseRequested))
    {
        setUsingNativeTitleBar (false);
        setTitleBarHeight (0);
        setResizable (false, false);
        setAlwaysOnTop (true);
    }

    /** Windows asks this for every mouse point over the window. The title row of the
        panel reports as caption, so the system moves the window itself. That works
        the same in the standalone app and in a plugin.
    */
    juce::Component::WindowControlKind findControlAtPoint (juce::Point<float> point) const override
    {
        if (auto* panel = dynamic_cast<SettingsPanel*> (getContentComponent()))
        {
            auto panelPoint = panel->getLocalPoint (this, point).roundToInt();

            // The 1 px window border above the panel belongs to the title row.
            if (panelPoint.y < 0 && panelPoint.y >= -panel->getY())
                panelPoint.y = 0;

            if (panel->isTitleBarPoint (panelPoint))
                return juce::Component::WindowControlKind::caption;
        }

        return juce::DocumentWindow::findControlAtPoint (point);
    }

    void closeButtonPressed() override
    {
        if (closeCallback != nullptr)
            closeCallback();
    }

private:
    std::function<void()> closeCallback;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SettingsDocumentWindow)
};

} // namespace

//==============================================================================
SignalizerAudioProcessorEditor::SignalizerAudioProcessorEditor (SignalizerAudioProcessor& p)
    : juce::AudioProcessorEditor (&p),
      processor (p)
{
    setLookAndFeel (&lookAndFeel);
    setOpaque (true);

    // The image holds the mark and the wordmark; it is drawn as it is.
    logo = juce::ImageFileFormat::loadFrom (BinaryData::LOGO__SIGNALIZER_png,
                                            (size_t) BinaryData::LOGO__SIGNALIZER_pngSize);
    logoSource = visibleBounds (logo);

    //== Header buttons ========================================================
    for (auto* button : { &channelButton, &settingsButton, &bitDepthButton })
    {
        button->setColour (juce::TextButton::buttonColourId, SignalizerLookAndFeel::controlFill);
        button->setColour (juce::TextButton::buttonOnColourId, SignalizerLookAndFeel::accent);
        button->setColour (juce::TextButton::textColourOffId, SignalizerLookAndFeel::controlText);
        button->setColour (juce::TextButton::textColourOnId, juce::Colours::white);
        addAndMakeVisible (button);
    }

    addAndMakeVisible (freezeButton);
    freezeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        processor.apvts, "freeze", freezeButton);

    channelButton.onClick = [this]
    {
        const auto current = (int) processor.apvts.getRawParameterValue ("channelMode")->load();
        setChoiceParameter ("channelMode", (current + 1) % 3);
        updateHeaderStates();
    };

    bitDepthButton.onClick = [this]
    {
        // 96 dB (16 bit) and 144 dB (24 bit) are the two quick ranges.
        const auto current = processor.apvts.getRawParameterValue ("dbRange")->load();
        const auto range = current > 96.5f ? 96.0f : 144.0f;

        setFloatParameter ("dbRange", range);
        canvas.setDecibelRange (range);

        // A new range always shows the whole level view: 0 dB down to the range.
        canvas.resetDecibelView();

        updateHeaderStates();
        updateScrollerPositions();
    };

    settingsButton.onClick = [this] { toggleSettingsWindow(); };

    settingsPanel.onClose = [this]
    {
        if (settingsWindow != nullptr)
            settingsWindow->setVisible (false);
    };

    //== AVERAGE and SPEKTRUM =================================================
    addAndMakeVisible (averageControl);

    addAndMakeVisible (spectrumControl);
    spectrumControl.onChange = [this] (int index) { setChoiceParameter ("analysisMode", index); };

    //== COMPARE ==============================================================
    for (int slot = 0; slot < 3; ++slot)
    {
        auto button = std::make_unique<CompareButton> (slot);

        button->onClick = [this] (int index)
        {
            processor.handleCompareClick (index);
            updateHeaderStates();
        };

        button->onClear = [this] (int index)
        {
            processor.clearCompareSnapshot (index);
            updateHeaderStates();
        };

        addAndMakeVisible (*button);
        compareButtons[(size_t) slot] = std::move (button);
    }

    //== Analysis surface and zoom ============================================
    addAndMakeVisible (canvas);
    addAndMakeVisible (frequencyScroller);
    addAndMakeVisible (levelScroller);

    canvas.onViewChanged = [this] { updateScrollerPositions(); };

    frequencyScroller.onViewChanged = [this] (double start, double size)
    {
        // Same limits as the canvas: 10 Hz ... 25 kHz.
        const auto minLog = std::log10 (10.0);
        const auto span = std::log10 (25000.0) - minLog;

        canvas.setFrequencyView (std::pow (10.0, minLog + start * span),
                                 std::pow (10.0, minLog + (start + size) * span));

        // The canvas may clamp, so the thumb follows the real view again.
        updateScrollerPositions();
    };

    frequencyScroller.onZoom = [this] (int direction)
    {
        const auto view = canvas.getFrequencyView();
        canvas.zoomFrequency (direction > 0 ? 0.8 : 1.25, std::sqrt (view.first * view.second));
    };

    levelScroller.onViewChanged = [this] (double start, double size)
    {
        // The scroll range is exactly the selected dynamic range: 0 dB ... -range.
        const auto range = (double) processor.apvts.getRawParameterValue ("dbRange")->load();
        const auto top = -start * range;

        canvas.setDecibelView ((float) top, (float) (top - size * range));
        updateScrollerPositions();
    };

    levelScroller.onZoom = [this] (int direction)
    {
        const auto view = canvas.getDecibelView();
        canvas.zoomDecibels (direction > 0 ? 0.85f : 1.18f, 0.5f * (view.first + view.second));
    };

    setResizable (true, true);
    // 24 px frame + 654 px fixed header blocks on the right + 52 px for L/R
    // + 310 px up to the right end of the fixed logo. The rest is the gap
    // between logo and L/R: 36 px at the minimum width.
    setResizeLimits (1064, 520, 2400, 1400);
    setSize (1100, 620);

    updateHeaderStates();
    updateScrollerPositions();

    startTimerHz (30);
}

SignalizerAudioProcessorEditor::~SignalizerAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);

    // The panel is a member, so detach it before the window that shows it is deleted.
    if (settingsWindow != nullptr)
        settingsWindow->clearContentComponent();
}

//==============================================================================
void SignalizerAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (SignalizerLookAndFeel::bodyBackground);

    auto header = getLocalBounds().removeFromTop (headerHeight);
    g.setColour (SignalizerLookAndFeel::header);
    g.fillRect (header);

    if (logo.isValid() && ! logoSource.isEmpty())
    {
        // Fixed size, left aligned. Only the visible part is drawn, so the white
        // plate of the mark ends exactly at the left logo margin.
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (logo,
                     logoBounds.getX(), logoBounds.getY(),
                     logoBounds.getWidth(), logoBounds.getHeight(),
                     logoSource.getX(), logoSource.getY(),
                     logoSource.getWidth(), logoSource.getHeight());
    }

    g.setFont (captionFont());
    g.setColour (SignalizerLookAndFeel::headerText.withAlpha (0.85f));
    g.drawText ("AVERAGE", averageCaptionBounds, juce::Justification::centredLeft, false);
    g.drawText ("SPECTRUM", spectrumCaptionBounds, juce::Justification::centredLeft, false);
    g.drawText ("COMPARE", compareCaptionBounds, juce::Justification::centredLeft, false);
}

void SignalizerAudioProcessorEditor::resized()
{
    auto header = getLocalBounds().removeFromTop (headerHeight).reduced (12, 9);

    // Fixed blocks, laid out from the right edge.
    auto settingsArea = header.removeFromRight (150);
    header.removeFromRight (16);

    auto compareArea = header.removeFromRight (120);
    header.removeFromRight (16);

    auto spectrumArea = header.removeFromRight (150);
    header.removeFromRight (16);

    auto averageArea = header.removeFromRight (170);
    header.removeFromRight (16);

    // L/R sits in the free slot left of the fixed right blocks, at the same
    // height as the SETTINGS row.
    channelButton.setBounds (header.removeFromRight (52).withSizeKeepingCentre (52, 26));

    // Logo: fixed size, the same margin on the left, the top and the bottom of
    // the header. It does not shrink when the window gets smaller.
    const auto logoMargin = (headerHeight - logoHeight) / 2;
    const auto logoWidth = logoSource.isEmpty()
                             ? 0
                             : juce::roundToInt ((float) logoHeight * (float) logoSource.getWidth()
                                                 / (float) juce::jmax (1, logoSource.getHeight()));

    // The plate of the mark has a soft left edge of about two pixels, so the
    // image starts two pixels further left. The white area then sits at exactly
    // the same distance from the header edge as from its top and bottom.
    logoBounds = { logoMargin - 2, logoMargin, logoWidth, logoHeight };

    // SETTINGS on top, freeze and bit depth below.
    settingsButton.setBounds (settingsArea.removeFromTop (26));
    settingsArea.removeFromTop (6);

    auto settingsRow = settingsArea.removeFromTop (26);
    freezeButton.setBounds (settingsRow.removeFromLeft (30));
    settingsRow.removeFromLeft (6);
    bitDepthButton.setBounds (settingsRow);

    // COMPARE 1 2 3.
    compareCaptionBounds = compareArea.removeFromTop (14);

    auto compareRow = compareArea.removeFromTop (26);
    const auto compareGap = 4;
    const auto compareWidth = (compareRow.getWidth() - 2 * compareGap) / 3;

    for (int slot = 0; slot < 3; ++slot)
    {
        compareButtons[(size_t) slot]->setBounds (compareRow.removeFromLeft (compareWidth));

        if (slot < 2)
            compareRow.removeFromLeft (compareGap);
    }

    // SPEKTRUM N / 1/3 / 1/1.
    spectrumCaptionBounds = spectrumArea.removeFromTop (14);
    spectrumControl.setBounds (spectrumArea.removeFromTop (26));

    // AVERAGE knob and value.
    averageCaptionBounds = averageArea.removeFromTop (14);
    averageControl.setBounds (averageArea.removeFromTop (40));

    //== Body: canvas, scrollbars =============================================
    auto body = getLocalBounds();
    body.removeFromTop (headerHeight);
    body.reduce (10, 10);

    // Bottom strip first, so the two zoom button groups do not meet in the corner.
    auto levelStrip = body.removeFromRight (20);

    // Narrow gap between the analysis field and the vertical scrollbar,
    // filled with the dark frame background.
    body.removeFromRight (5);

    auto timeStrip = body.removeFromBottom (20);

    // Same narrow gap below the analysis field as on its right side.
    body.removeFromBottom (5);

    levelScroller.setBounds (levelStrip);
    frequencyScroller.setBounds (timeStrip);
    canvas.setBounds (body);

}

void SignalizerAudioProcessorEditor::toggleSettingsWindow()
{
    if (settingsWindow == nullptr)
    {
        settingsWindow = std::make_unique<SettingsDocumentWindow> (
            SignalizerLookAndFeel::panelBackground,
            [this]
            {
                if (settingsWindow != nullptr)
                    settingsWindow->setVisible (false);
            });

        // The panel must stay visible while the user works on the plugin window.
        settingsWindow->setContentNonOwned (&settingsPanel, false);
        settingsWindow->setContentComponentSize (660, 432);
        settingsWindow->centreAroundComponent (this, settingsWindow->getWidth(), settingsWindow->getHeight());
        settingsWindow->setVisible (false);
    }

    settingsWindow->setVisible (! settingsWindow->isVisible());

    if (settingsWindow->isVisible())
        settingsWindow->toFront (true);
}

//==============================================================================
void SignalizerAudioProcessorEditor::timerCallback()
{
    processor.syncSpectrumAnalyzerParameters();

    if (! processor.isFrozen())
        processor.getSpectrumAnalyzer().update();

    updateHeaderStates();

    if (settingsWindow != nullptr && settingsWindow->isVisible())
        settingsPanel.updateFromParameters();

    canvas.repaint();
}

void SignalizerAudioProcessorEditor::updateHeaderStates()
{
    const auto channel = (int) processor.apvts.getRawParameterValue ("channelMode")->load();
    channelButton.setButtonText (channel == 0 ? "L/R" : (channel == 1 ? "L" : "R"));

    const auto range = processor.apvts.getRawParameterValue ("dbRange")->load();
    bitDepthButton.setButtonText (range > 96.5f ? "24 BIT" : "16 BIT");
    canvas.setDecibelRange (range);

    const auto mode = (int) processor.apvts.getRawParameterValue ("analysisMode")->load();
    spectrumControl.setActiveIndex (mode, false);

    averageControl.updateFromParameters();

    for (int slot = 0; slot < 3; ++slot)
    {
        const auto& compare = processor.getCompareSlot (slot);
        compareButtons[(size_t) slot]->setState (compare.filled, compare.visible);
    }
}

void SignalizerAudioProcessorEditor::updateScrollerPositions()
{
    const auto minLog = std::log10 (10.0);
    const auto span = std::log10 (25000.0) - minLog;

    const auto frequencyView = canvas.getFrequencyView();
    const auto lowLog = std::log10 (frequencyView.first);
    const auto highLog = std::log10 (frequencyView.second);

    frequencyScroller.setView ((lowLog - minLog) / span, (highLog - lowLog) / span);

    const auto decibelView = canvas.getDecibelView();
    const auto total = juce::jmax (1.0, (double) processor.apvts.getRawParameterValue ("dbRange")->load());

    levelScroller.setView (-(double) decibelView.first / total,
                           ((double) decibelView.first - (double) decibelView.second) / total);
}

void SignalizerAudioProcessorEditor::setChoiceParameter (const juce::String& parameterID, int index)
{
    if (auto* parameter = processor.apvts.getParameter (parameterID))
        parameter->setValueNotifyingHost (parameter->getNormalisableRange().convertTo0to1 ((float) index));
}

void SignalizerAudioProcessorEditor::setFloatParameter (const juce::String& parameterID, float value)
{
    if (auto* parameter = processor.apvts.getParameter (parameterID))
        parameter->setValueNotifyingHost (parameter->getNormalisableRange().convertTo0to1 (value));
}
