// SPDX-License-Identifier: GPL-3.0-or-later
//
// SIGNALIZER - Copyright (C) 2026 PHITUNE
//
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "PluginProcessor.h"
#include "gui/HeaderControls.h"
#include "gui/SettingsPanel.h"
#include "gui/SignalizerLookAndFeel.h"
#include "gui/SpectrumCanvas.h"

#include <array>
#include <memory>

//==============================================================================
class SignalizerAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                             private juce::Timer
{
public:
    explicit SignalizerAudioProcessorEditor (SignalizerAudioProcessor&);
    ~SignalizerAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    void updateHeaderStates();
    void updateScrollerPositions();
    /** Shows or hides the settings panel in its own desktop window. */
    void toggleSettingsWindow();
    void setChoiceParameter (const juce::String& parameterID, int index);
    void setFloatParameter (const juce::String& parameterID, float value);

    SignalizerAudioProcessor& processor;

    signalizer::ui::SignalizerLookAndFeel lookAndFeel;

    juce::Image logo;

    juce::TextButton channelButton { "L/R" };
    juce::TextButton settingsButton { "SETTINGS" };
    juce::TextButton bitDepthButton { "16 BIT" };
    signalizer::ui::SnowflakeButton freezeButton;

    signalizer::ui::AverageControl averageControl { processor.apvts };
    signalizer::ui::SegmentedControl spectrumControl { juce::StringArray { "N", "1/3", "1/1" }, 0 };
    std::array<std::unique_ptr<signalizer::ui::CompareButton>, 3> compareButtons;

    signalizer::ui::SpectrumCanvas canvas { processor };
    signalizer::ui::AxisScroller frequencyScroller { false };
    signalizer::ui::AxisScroller levelScroller { true };

    signalizer::ui::SettingsPanel settingsPanel { processor.apvts };

    /** Holds the settings panel, so the user can move it outside the plugin window. */
    std::unique_ptr<juce::DocumentWindow> settingsWindow;

    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> freezeAttachment;

    juce::Rectangle<int> logoBounds, logoSource;
    juce::Rectangle<int> averageCaptionBounds, spectrumCaptionBounds, compareCaptionBounds;

    int headerHeight = 86;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SignalizerAudioProcessorEditor)
};
