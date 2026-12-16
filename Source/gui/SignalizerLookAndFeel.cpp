// SPDX-License-Identifier: GPL-3.0-or-later
//
// SIGNALIZER - Copyright (C) 2026 PHITUNE
//
#include "SignalizerLookAndFeel.h"

namespace signalizer::ui
{

const juce::Colour SignalizerLookAndFeel::header              { 0xff4a4a4a };
const juce::Colour SignalizerLookAndFeel::headerText          { 0xffffffff };
const juce::Colour SignalizerLookAndFeel::analysisBackground  { 0xffd8d8d8 };
const juce::Colour SignalizerLookAndFeel::gridLine            { 0xffffffff };
const juce::Colour SignalizerLookAndFeel::gridText            { 0xff4a4a4a };
const juce::Colour SignalizerLookAndFeel::curve               { 0xff1f1f1f };
const juce::Colour SignalizerLookAndFeel::octaveBar           { 0xff3a3a3a };
const juce::Colour SignalizerLookAndFeel::compareA            { 0xff2e6f8e };
const juce::Colour SignalizerLookAndFeel::compareB            { 0xffb03a2e };
const juce::Colour SignalizerLookAndFeel::compareC            { 0xff5b8c5f };
const juce::Colour SignalizerLookAndFeel::controlFill         { 0xffffffff };
const juce::Colour SignalizerLookAndFeel::controlText         { 0xff2b2b2b };
const juce::Colour SignalizerLookAndFeel::controlOutline      { 0xff2b2b2b };
const juce::Colour SignalizerLookAndFeel::accent              { 0xff2e6f8e };
const juce::Colour SignalizerLookAndFeel::panelBackground     { 0xffefefef };
const juce::Colour SignalizerLookAndFeel::scrollTrack         { 0xffffffff };
const juce::Colour SignalizerLookAndFeel::scrollThumb         { 0xff9a9a9a };
const juce::Colour SignalizerLookAndFeel::bodyBackground      { 0xff303030 };
const juce::Colour SignalizerLookAndFeel::numberText          { 0xff1a1a1a };
const juce::Colour SignalizerLookAndFeel::numberBackground    { 0xffffffff };

namespace
{
juce::Font makeFont (float height, bool bold = false)
{
    auto options = juce::FontOptions().withHeight (height);

    if (bold)
        options = options.withStyle ("Bold");

    return juce::Font (options);
}
} // namespace

//==============================================================================
SignalizerLookAndFeel::SignalizerLookAndFeel()
{
    setColour (juce::TextButton::buttonColourId, controlFill);
    setColour (juce::TextButton::buttonOnColourId, accent);
    setColour (juce::TextButton::textColourOffId, controlText);
    setColour (juce::TextButton::textColourOnId, juce::Colours::white);

    setColour (juce::Label::textColourId, controlText);
    setColour (juce::ComboBox::backgroundColourId, controlFill);
    setColour (juce::ComboBox::textColourId, controlText);
    setColour (juce::ComboBox::outlineColourId, controlOutline);
    setColour (juce::ComboBox::arrowColourId, controlText);
    setColour (juce::ComboBox::buttonColourId, controlFill);

    setColour (juce::PopupMenu::backgroundColourId, controlFill);
    setColour (juce::PopupMenu::textColourId, controlText);

    setColour (juce::Slider::rotarySliderFillColourId, accent);
    setColour (juce::Slider::rotarySliderOutlineColourId, controlOutline);
    setColour (juce::Slider::thumbColourId, controlText);
    setColour (juce::Slider::textBoxTextColourId, numberText);
    setColour (juce::Slider::textBoxBackgroundColourId, numberBackground);
    setColour (juce::Slider::textBoxOutlineColourId, controlOutline);
    setColour (juce::Slider::textBoxHighlightColourId, accent.withAlpha (0.35f));

    // Field while the user types: dark grey on white, so the number stays readable.
    setColour (juce::Label::textWhenEditingColourId, numberText);
    setColour (juce::Label::backgroundWhenEditingColourId, numberBackground);
    setColour (juce::Label::outlineWhenEditingColourId, controlOutline);

    setColour (juce::TextEditor::textColourId, numberText);
    setColour (juce::TextEditor::backgroundColourId, numberBackground);
    setColour (juce::TextEditor::outlineColourId, controlOutline);
    setColour (juce::TextEditor::focusedOutlineColourId, accent);
    setColour (juce::TextEditor::highlightColourId, accent.withAlpha (0.35f));
    setColour (juce::TextEditor::highlightedTextColourId, numberText);
    setColour (juce::CaretComponent::caretColourId, numberText);

    setColour (juce::ScrollBar::backgroundColourId, scrollTrack);
    setColour (juce::ScrollBar::thumbColourId, scrollThumb);

    setColour (juce::AlertWindow::backgroundColourId, panelBackground);
    setColour (juce::AlertWindow::textColourId, controlText);
}

//==============================================================================
void SignalizerLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& button,
                                                  const juce::Colour& backgroundColour,
                                                  bool isHighlighted, bool isDown)
{
    const auto bounds = button.getLocalBounds().toFloat().reduced (0.5f);
    const auto active = button.getToggleState();

    auto fill = active ? button.findColour (juce::TextButton::buttonOnColourId) : backgroundColour;

    if (isDown)
        fill = fill.darker (0.18f);
    else if (isHighlighted)
        fill = fill.brighter (0.10f);

    g.setColour (fill);
    g.fillRoundedRectangle (bounds, 2.0f);

    g.setColour (active ? fill.darker (0.35f) : controlOutline);
    g.drawRoundedRectangle (bounds, 2.0f, 1.0f);
}

void SignalizerLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& button,
                                            bool, bool)
{
    const auto active = button.getToggleState();

    g.setColour (button.findColour (active ? juce::TextButton::textColourOnId
                                           : juce::TextButton::textColourOffId));
    g.setFont (getTextButtonFont (button, button.getHeight()));

    g.drawFittedText (button.getButtonText(), button.getLocalBounds().reduced (4, 0),
                      juce::Justification::centred, 2, 1.0f);
}

void SignalizerLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& button,
                                              bool isHighlighted, bool)
{
    auto area = button.getLocalBounds();
    auto box = area.removeFromLeft (18).withSizeKeepingCentre (14, 14).toFloat();

    g.setColour (controlFill);
    g.fillRoundedRectangle (box, 2.0f);

    g.setColour (isHighlighted ? accent : controlOutline.withAlpha (0.8f));
    g.drawRoundedRectangle (box, 2.0f, 1.0f);

    if (button.getToggleState())
    {
        juce::Path tick;
        tick.startNewSubPath (box.getX() + 3.0f, box.getCentreY());
        tick.lineTo (box.getCentreX() - 0.5f, box.getBottom() - 4.0f);
        tick.lineTo (box.getRight() - 3.0f, box.getY() + 4.0f);

        g.setColour (accent);
        g.strokePath (tick, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved,
                                                  juce::PathStrokeType::rounded));
    }

    g.setColour (controlText);
    g.setFont (makeFont (12.0f));
    g.drawText (button.getButtonText(), area.reduced (4, 0), juce::Justification::centredLeft, false);
}

void SignalizerLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                                              float sliderPos, float startAngle, float endAngle,
                                              juce::Slider& slider)
{
    const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (3.0f);
    const auto radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto centre = bounds.getCentre();
    const auto angle = startAngle + sliderPos * (endAngle - startAngle);

    g.setColour (controlFill);
    g.fillEllipse (juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (centre));

    g.setColour (controlOutline.withAlpha (0.55f));
    g.drawEllipse (juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (centre), 1.0f);

    // Value arc.
    juce::Path arc;
    arc.addCentredArc (centre.x, centre.y, radius - 4.0f, radius - 4.0f, 0.0f, startAngle, angle, true);

    g.setColour (slider.findColour (juce::Slider::rotarySliderFillColourId));
    g.strokePath (arc, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved,
                                             juce::PathStrokeType::rounded));

    // Pointer.
    juce::Path pointer;
    pointer.addRectangle (-1.2f, -radius + 5.0f, 2.4f, radius * 0.55f);
    pointer.applyTransform (juce::AffineTransform::rotation (angle).translated (centre));

    g.setColour (controlText);
    g.fillPath (pointer);
}

void SignalizerLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool,
                                          int, int, int, int, juce::ComboBox& box)
{
    const auto bounds = juce::Rectangle<int> (0, 0, width, height).toFloat().reduced (0.5f);

    g.setColour (box.findColour (juce::ComboBox::backgroundColourId));
    g.fillRoundedRectangle (bounds, 2.0f);

    g.setColour (controlOutline);
    g.drawRoundedRectangle (bounds, 2.0f, 1.0f);

    juce::Path arrow;
    const auto arrowArea = juce::Rectangle<float> ((float) width - 16.0f, 0.0f, 12.0f, (float) height);
    arrow.addTriangle (arrowArea.getX() + 1.0f, arrowArea.getCentreY() - 2.0f,
                       arrowArea.getRight() - 1.0f, arrowArea.getCentreY() - 2.0f,
                       arrowArea.getCentreX(), arrowArea.getCentreY() + 3.0f);

    g.setColour (box.findColour (juce::ComboBox::arrowColourId));
    g.fillPath (arrow);
}

void SignalizerLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (4, 0, box.getWidth() - 20, box.getHeight());
    label.setFont (getComboBoxFont (box));
    label.setJustificationType (juce::Justification::centredLeft);
}

void SignalizerLookAndFeel::drawScrollbar (juce::Graphics& g, juce::ScrollBar&, int x, int y,
                                           int width, int height, bool isScrollbarVertical,
                                           int thumbStartPosition, int thumbSize,
                                           bool isMouseOver, bool /*isMouseDown*/)
{
    g.setColour (scrollTrack);
    g.fillRect (x, y, width, height);

    if (thumbSize <= 0)
        return;

    juce::Rectangle<int> thumb;

    if (isScrollbarVertical)
        thumb = { x + 3, thumbStartPosition, width - 6, thumbSize };
    else
        thumb = { thumbStartPosition, y + 3, thumbSize, height - 6 };

    g.setColour (isMouseOver ? scrollThumb.brighter (0.15f) : scrollThumb);
    g.fillRoundedRectangle (thumb.toFloat(), 2.0f);

    g.setColour (controlOutline.withAlpha (0.5f));
    g.drawRoundedRectangle (thumb.toFloat().reduced (0.5f), 2.0f, 1.0f);
}

juce::Font SignalizerLookAndFeel::getTextButtonFont (juce::TextButton&, int buttonHeight)
{
    return makeFont (juce::jlimit (11.0f, 15.0f, (float) buttonHeight * 0.5f));
}

juce::Font SignalizerLookAndFeel::getComboBoxFont (juce::ComboBox&)
{
    return makeFont (12.0f);
}

juce::Font SignalizerLookAndFeel::getLabelFont (juce::Label&)
{
    return makeFont (12.0f);
}

juce::Label* SignalizerLookAndFeel::createSliderTextBox (juce::Slider& slider)
{
    auto* label = new NumberEditorLabel();

    label->setJustificationType (juce::Justification::centred);
    label->setColour (juce::Label::outlineColourId, slider.findColour (juce::Slider::textBoxOutlineColourId));
    label->setColour (juce::Label::backgroundColourId, slider.findColour (juce::Slider::textBoxBackgroundColourId));
    label->setColour (juce::Label::textColourId, slider.findColour (juce::Slider::textBoxTextColourId));
    label->setColour (juce::Label::outlineWhenEditingColourId, controlOutline);
    label->setColour (juce::Label::backgroundWhenEditingColourId, numberBackground);
    label->setColour (juce::Label::textWhenEditingColourId, numberText);
    label->setFont (makeFont (12.0f));

    return label;
}

//==============================================================================
void NumberEditorLabel::SelectAllEditor::focusGained (juce::Component::FocusChangeType cause)
{
    juce::TextEditor::focusGained (cause);

    // The whole value is marked, so the first typed key replaces the old number.
    selectAll();
}

juce::TextEditor* NumberEditorLabel::createEditorComponent()
{
    auto* textEditor = new SelectAllEditor();

    textEditor->setColour (juce::TextEditor::textColourId, SignalizerLookAndFeel::numberText);
    textEditor->setColour (juce::TextEditor::backgroundColourId, SignalizerLookAndFeel::numberBackground);
    textEditor->setColour (juce::TextEditor::highlightColourId, SignalizerLookAndFeel::accent.withAlpha (0.35f));
    textEditor->setColour (juce::TextEditor::highlightedTextColourId, SignalizerLookAndFeel::numberText);
    textEditor->setColour (juce::CaretComponent::caretColourId, SignalizerLookAndFeel::numberText);
    textEditor->setJustification (juce::Justification::centred);
    textEditor->setBorder (juce::BorderSize<int> (0, 3, 0, 3));

    return textEditor;
}

} // namespace signalizer::ui
