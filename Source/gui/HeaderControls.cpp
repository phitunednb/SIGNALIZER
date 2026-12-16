// SPDX-License-Identifier: GPL-3.0-or-later
//
// SIGNALIZER - Copyright (C) 2026 PHITUNE
//
#include "HeaderControls.h"

#include "SignalizerLookAndFeel.h"
#include "dsp/SpectrumAnalyzerDSP.h"

#include <cmath>

namespace signalizer::ui
{

namespace
{
using Look = SignalizerLookAndFeel;

void setChoiceIndex (juce::AudioProcessorValueTreeState& apvts, const juce::String& parameterID, int index)
{
    if (auto* parameter = apvts.getParameter (parameterID))
        parameter->setValueNotifyingHost (parameter->getNormalisableRange().convertTo0to1 ((float) index));
}

void setBoolValue (juce::AudioProcessorValueTreeState& apvts, const juce::String& parameterID, bool value)
{
    if (auto* parameter = apvts.getParameter (parameterID))
        parameter->setValueNotifyingHost (value ? 1.0f : 0.0f);
}

void setFloatValue (juce::AudioProcessorValueTreeState& apvts, const juce::String& parameterID, float value)
{
    if (auto* parameter = apvts.getParameter (parameterID))
        parameter->setValueNotifyingHost (parameter->getNormalisableRange().convertTo0to1 (value));
}

float getParameterValue (juce::AudioProcessorValueTreeState& apvts, const juce::String& parameterID)
{
    if (auto* value = apvts.getRawParameterValue (parameterID))
        return value->load();

    return 0.0f;
}

juce::Font controlFont (float height, bool bold = false)
{
    auto options = juce::FontOptions().withHeight (height);

    if (bold)
        options = options.withStyle ("Bold");

    return juce::Font (options);
}
} // namespace

//==============================================================================
SegmentedControl::SegmentedControl (juce::StringArray itemLabels, int initialIndex)
    : labels (std::move (itemLabels)),
      activeIndex (juce::jlimit (0, juce::jmax (0, labels.size() - 1), initialIndex))
{
    setInterceptsMouseClicks (true, false);
}

void SegmentedControl::setActiveIndex (int index, bool sendNotification)
{
    const auto clamped = juce::jlimit (0, juce::jmax (0, labels.size() - 1), index);

    if (clamped == activeIndex)
        return;

    activeIndex = clamped;
    repaint();

    if (sendNotification && onChange != nullptr)
        onChange (activeIndex);
}

int SegmentedControl::indexAt (juce::Point<int> position) const
{
    const auto count = juce::jmax (1, labels.size());
    const auto width = juce::jmax (1, getWidth());
    const auto index = (position.x * count) / width;

    return juce::jlimit (0, count - 1, index);
}

void SegmentedControl::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    const auto count = juce::jmax (1, labels.size());
    const auto segmentWidth = (bounds.getWidth() + 3.0f) / (float) count;

    for (int i = 0; i < count; ++i)
    {
        auto segment = bounds.withWidth (segmentWidth - 3.0f)
                             .translated ((float) i * segmentWidth, 0.0f)
                             .reduced (0.0f, 0.0f);

        const auto active = (i == activeIndex);

        g.setColour (active ? Look::accent : Look::controlFill);
        g.fillRoundedRectangle (segment, 2.0f);

        g.setColour (active ? Look::accent.darker (0.35f) : Look::controlOutline);
        g.drawRoundedRectangle (segment.reduced (0.5f), 2.0f, 1.0f);

        g.setColour (active ? juce::Colours::white : Look::controlText);
        g.setFont (controlFont (12.0f));
        g.drawText (labels[i], segment.toNearestInt(), juce::Justification::centred, false);
    }
}

void SegmentedControl::mouseDown (const juce::MouseEvent& event)
{
    setActiveIndex (indexAt (event.getPosition()), true);
}

//==============================================================================
CompareButton::CompareButton (int slotIndex)
    : slot (slotIndex)
{
    setInterceptsMouseClicks (true, false);
}

void CompareButton::setState (bool isFilled, bool isVisible)
{
    if (filled == isFilled && visible == isVisible)
        return;

    filled = isFilled;
    visible = isVisible;
    repaint();
}

void CompareButton::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat().reduced (0.5f);

    auto fill = Look::controlFill;

    if (visible)
        fill = Look::accent;
    else if (hovered && filled)
        fill = Look::controlFill.darker (0.06f);

    g.setColour (fill);
    g.fillRoundedRectangle (bounds, 2.0f);

    g.setColour (visible ? Look::accent.darker (0.35f) : Look::controlOutline);
    g.drawRoundedRectangle (bounds, 2.0f, 1.0f);

    g.setColour (visible ? juce::Colours::white : (filled ? Look::controlText : Look::controlText.withAlpha (0.55f)));
    g.setFont (controlFont (12.0f, visible));
    g.drawText (juce::String (slot + 1), getLocalBounds(), juce::Justification::centred, false);

    if (filled && ! visible)
    {
        g.setColour (Look::controlText);
        g.fillEllipse ((float) getWidth() - 7.0f, 3.0f, 3.5f, 3.5f);
    }
}

void CompareButton::mouseDown (const juce::MouseEvent& event)
{
    if (event.mods.isPopupMenu())
    {
        stopTimer();
        if (onClear != nullptr)
            onClear (slot);

        return;
    }

    longPressHandled = false;
    startTimer (700);
}

void CompareButton::mouseUp (const juce::MouseEvent&)
{
    if (longPressHandled)
    {
        longPressHandled = false;
        return;
    }

    if (isTimerRunning())
    {
        stopTimer();

        if (onClick != nullptr)
            onClick (slot);
    }
}

void CompareButton::timerCallback()
{
    stopTimer();
    longPressHandled = true;

    if (onClear != nullptr)
        onClear (slot);
}

void CompareButton::mouseEnter (const juce::MouseEvent&)
{
    hovered = true;
    repaint();
}

void CompareButton::mouseExit (const juce::MouseEvent&)
{
    hovered = false;
    repaint();
}

//==============================================================================
SnowflakeButton::SnowflakeButton()
    : juce::Button ("freeze")
{
    setClickingTogglesState (true);
}

void SnowflakeButton::paintButton (juce::Graphics& g, bool isHighlighted, bool isDown)
{
    const auto bounds = getLocalBounds().toFloat().reduced (0.5f);
    auto fill = getToggleState() ? Look::accent : Look::controlFill;

    if (isDown)
        fill = fill.darker (0.2f);
    else if (isHighlighted)
        fill = fill.brighter (0.1f);

    g.setColour (fill);
    g.fillRoundedRectangle (bounds, 2.0f);

    g.setColour (getToggleState() ? Look::accent.darker (0.35f) : Look::controlOutline);
    g.drawRoundedRectangle (bounds, 2.0f, 1.0f);

    const auto centre = bounds.getCentre();
    const auto radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.30f;

    g.setColour (getToggleState() ? juce::Colours::white : Look::controlText);

    for (int i = 0; i < 3; ++i)
    {
        const auto angle = juce::MathConstants<float>::pi * (float) i / 3.0f;
        const auto dx = std::cos (angle) * radius;
        const auto dy = std::sin (angle) * radius;

        g.drawLine (centre.x - dx, centre.y - dy, centre.x + dx, centre.y + dy, 1.3f);
    }
}

//==============================================================================
void AverageSourceComboBox::showPopup()
{
    if (menuOpen || getNumItems() == 0)
        return;

    juce::PopupMenu menu;

    for (int i = 0; i < getNumItems(); ++i)
    {
        const auto itemId = getItemId (i);
        menu.addItem (itemId, getItemText (i), true, itemId == getSelectedId());
    }

    menuOpen = true;

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this),
                        [this] (int result)
                        {
                            menuOpen = false;

                            // showPopupIfNotActive() sets the ComboBox's internal menuActive
                            // flag. Only hidePopup() clears it again, so the next click
                            // could not open the menu without this call.
                            hidePopup();

                            if (result > 0)
                                setSelectedId (result, juce::sendNotificationSync);
                        });
}

//==============================================================================
AverageControl::AverageControl (juce::AudioProcessorValueTreeState& stateToUse)
    : apvts (stateToUse)
{
    knob.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    knob.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    knob.setRotaryParameters (juce::MathConstants<float>::pi * 1.2f,
                              juce::MathConstants<float>::pi * 2.8f, true);
    addAndMakeVisible (knob);

    knobAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "averagingMs", knob);

    sourceBox.addItem ("ms", 1);

    auto itemId = 2;

    for (const auto& name : SpectrumAnalyzerDSP::getNoteValueNames())
        sourceBox.addItem (name, itemId++);

    sourceBox.setSelectedId (1, juce::dontSendNotification);
    sourceBox.onChange = [this]
    {
        const auto selected = sourceBox.getSelectedId();

        if (selected > 1)
            setChoiceIndex (apvts, "averagingNote", selected - 2);

        setBoolValue (apvts, "averagingSynced", selected > 1);

        updateFromParameters();
    };
    addAndMakeVisible (sourceBox);

    valueLabel.setFont (controlFont (11.0f));
    valueLabel.setColour (juce::Label::textColourId, juce::Colours::white);
    valueLabel.setColour (juce::Label::textWhenEditingColourId, SignalizerLookAndFeel::numberText);
    valueLabel.setColour (juce::Label::backgroundWhenEditingColourId, SignalizerLookAndFeel::numberBackground);
    valueLabel.setJustificationType (juce::Justification::centredLeft);

    // Double click opens the field. The editor marks the whole value, so a new
    // number can be typed straight away.
    valueLabel.setEditable (false, true, false);
    valueLabel.onTextChange = [this]
    {
        const auto digits = valueLabel.getText().retainCharacters ("0123456789.");

        if (digits.isEmpty())
            return;

        setBoolValue (apvts, "averagingSynced", false);
        setFloatValue (apvts, "averagingMs", juce::jlimit (0.0f, 10000.0f, digits.getFloatValue()));
        updateFromParameters();
    };

    addAndMakeVisible (valueLabel);
}

void AverageControl::updateFromParameters()
{
    const auto synced = getParameterValue (apvts, "averagingSynced") > 0.5f;
    const auto noteIndex = juce::jlimit (0, SpectrumAnalyzerDSP::getNumNoteValues() - 1,
                                         (int) getParameterValue (apvts, "averagingNote"));
    const auto milliseconds = getParameterValue (apvts, "averagingMs");

    const auto wantedId = synced ? noteIndex + 2 : 1;

    if (sourceBox.getSelectedId() != wantedId)
        sourceBox.setSelectedId (wantedId, juce::dontSendNotification);

    knob.setEnabled (! synced);

    // Do not touch the text while the user types into it.
    if (valueLabel.isBeingEdited())
        return;

    if (synced)
        valueLabel.setText (SpectrumAnalyzerDSP::getNoteValueNames()[noteIndex],
                            juce::dontSendNotification);
    else
        valueLabel.setText (juce::String (juce::roundToInt (milliseconds)) + " ms",
                            juce::dontSendNotification);
}

void AverageControl::resized()
{
    auto area = getLocalBounds();

    knob.setBounds (area.removeFromLeft (40).withSizeKeepingCentre (38, 38));

    area.removeFromLeft (6);

    valueLabel.setBounds (area.removeFromTop (juce::jmax (14, area.getHeight() / 2)));
    sourceBox.setBounds (area);
}

//==============================================================================
AxisScroller::AxisScroller (bool shouldBeVertical)
    : bar (shouldBeVertical),
      vertical (shouldBeVertical)
{
    bar.setAutoHide (false);
    bar.setRangeLimits (0.0, 1.0);
    bar.setCurrentRange (0.0, 1.0);
    bar.addListener (this);
    addAndMakeVisible (bar);

    for (auto* button : { &zoomOutButton, &zoomInButton })
    {
        button->setColour (juce::TextButton::buttonColourId, Look::controlFill);
        addAndMakeVisible (button);
    }

    zoomOutButton.onClick = [this] { if (onZoom != nullptr) onZoom (-1); };
    zoomInButton.onClick  = [this] { if (onZoom != nullptr) onZoom (1); };
}

void AxisScroller::setView (double start, double size)
{
    bar.setCurrentRange (juce::jlimit (0.0, 1.0, start), juce::jlimit (0.01, 1.0, size),
                         juce::dontSendNotification);
}

void AxisScroller::resized()
{
    auto area = getLocalBounds();

    if (vertical)
    {
        // Stacked below the bar: + on top, - below. Full column width, 20 x 20 px each.
        constexpr auto buttonSize = 20;
        constexpr auto gap = 4;

        auto buttonArea = area.removeFromBottom (2 * buttonSize + gap);

        zoomInButton.setBounds (buttonArea.removeFromTop (buttonSize));
        buttonArea.removeFromTop (gap);
        zoomOutButton.setBounds (buttonArea.removeFromTop (buttonSize));
    }
    else
    {
        auto buttonColumn = area.removeFromRight (38);
        zoomOutButton.setBounds (buttonColumn.removeFromLeft (18));
        buttonColumn.removeFromLeft (2);
        zoomInButton.setBounds (buttonColumn.removeFromLeft (18));
    }

    bar.setBounds (area);
}

void AxisScroller::scrollBarMoved (juce::ScrollBar*, double newRangeStart)
{
    if (onViewChanged != nullptr)
        onViewChanged (newRangeStart, bar.getCurrentRangeSize());
}

} // namespace signalizer::ui
