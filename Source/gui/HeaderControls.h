// SPDX-License-Identifier: GPL-3.0-or-later
//
// SIGNALIZER - Copyright (C) 2026 PHITUNE
//
#pragma once

#include "SignalizerLookAndFeel.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <functional>
#include <memory>

namespace signalizer::ui
{

//==============================================================================
/** Joined group of toggle buttons, e.g. N / 1/3 / 1/1. */
class SegmentedControl final : public juce::Component
{
public:
    SegmentedControl (juce::StringArray itemLabels, int initialIndex);

    void setActiveIndex (int index, bool sendNotification = false);
    int getActiveIndex() const noexcept   { return activeIndex; }

    std::function<void (int)> onChange;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    int indexAt (juce::Point<int> position) const;

    juce::StringArray labels;
    int activeIndex = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SegmentedControl)
};

//==============================================================================
/** Compare slot button: click stores or shows a curve, right-click or long press deletes it. */
class CompareButton final : public juce::Component,
                            private juce::Timer
{
public:
    explicit CompareButton (int slotIndex);

    void setState (bool isFilled, bool isVisible);

    std::function<void (int)> onClick;
    std::function<void (int)> onClear;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

private:
    void timerCallback() override;

    int slot = 0;
    bool filled = false;
    bool visible = false;
    bool hovered = false;
    bool longPressHandled = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CompareButton)
};

//==============================================================================
/** Freeze button with a drawn snowflake instead of a font glyph. */
class SnowflakeButton final : public juce::Button
{
public:
    SnowflakeButton();

    void paintButton (juce::Graphics&, bool shouldDrawButtonAsHighlighted,
                      bool shouldDrawButtonAsDown) override;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SnowflakeButton)
};

//==============================================================================
/**
    Dropdown for the averaging source. The choice is applied synchronously when
    the popup closes. juce::ComboBox sends onChange asynchronously, so the 30 Hz
    editor timer could reset the selected item before onChange read it.
*/
class AverageSourceComboBox final : public juce::ComboBox
{
public:
    AverageSourceComboBox() : juce::ComboBox ("averagingSource") {}

    void showPopup() override;

private:
    bool menuOpen = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AverageSourceComboBox)
};

//==============================================================================
/** AVERAGE: rotary knob for milliseconds plus a dropdown for ms / note values. */
class AverageControl final : public juce::Component
{
public:
    explicit AverageControl (juce::AudioProcessorValueTreeState& stateToUse);

    /** Copies the parameter state into the controls. Call from the message thread. */
    void updateFromParameters();

    void resized() override;

private:
    juce::AudioProcessorValueTreeState& apvts;

    juce::Slider knob;
    AverageSourceComboBox sourceBox;
    NumberEditorLabel valueLabel;

    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> knobAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AverageControl)
};

//==============================================================================
/** Scrollbar plus zoom buttons for one axis of the spectrum. */
class AxisScroller final : public juce::Component,
                           private juce::ScrollBar::Listener
{
public:
    explicit AxisScroller (bool shouldBeVertical);

    juce::ScrollBar& getBar() noexcept   { return bar; }

    /** start and size are in the range 0 ... 1. */
    void setView (double start, double size);

    std::function<void (double start, double size)> onViewChanged;
    std::function<void (int direction)> onZoom;   // +1 = zoom in, -1 = zoom out

    void resized() override;

private:
    void scrollBarMoved (juce::ScrollBar*, double newRangeStart) override;

    juce::ScrollBar bar;
    juce::TextButton zoomOutButton { "-" };
    juce::TextButton zoomInButton { "+" };
    bool vertical = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AxisScroller)
};

} // namespace signalizer::ui
