// SPDX-License-Identifier: GPL-3.0-or-later
//
// SIGNALIZER - Copyright (C) 2026 PHITUNE
//
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace signalizer::ui
{

/**
    All SIGNALIZER colours live here as fixed constants.

    Dark grey header, light grey analysis surface, white controls with dark text.
    Every drawing routine in the plugin reads these values, so the look can be
    changed in one place.
*/
class SignalizerLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    SignalizerLookAndFeel();

    //== Palette ===============================================================
    static const juce::Colour header;              // #4A4A4A
    static const juce::Colour headerText;
    static const juce::Colour analysisBackground;  // #D8D8D8
    static const juce::Colour gridLine;
    static const juce::Colour gridText;
    static const juce::Colour curve;
    static const juce::Colour octaveBar;
    static const juce::Colour compareA;
    static const juce::Colour compareB;
    static const juce::Colour compareC;
    static const juce::Colour controlFill;
    static const juce::Colour controlText;
    static const juce::Colour controlOutline;
    static const juce::Colour accent;
    static const juce::Colour panelBackground;
    static const juce::Colour scrollTrack;
    static const juce::Colour scrollThumb;
    static const juce::Colour bodyBackground;
    static const juce::Colour numberText;          // #1A1A1A, text inside an editor
    static const juce::Colour numberBackground;    // #FFFFFF, fill of an editor

    //== LookAndFeel ===========================================================
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour& backgroundColour,
                               bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&,
                         bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&,
                           bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;
    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float sliderPosProportional,
                           float rotaryStartAngle, float rotaryEndAngle, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int width, int height, bool isButtonDown,
                       int buttonX, int buttonY, int buttonW, int buttonH, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    void drawScrollbar (juce::Graphics&, juce::ScrollBar&, int x, int y, int width, int height,
                        bool isScrollbarVertical, int thumbStartPosition, int thumbSize,
                        bool isMouseOver, bool isMouseDown) override;

    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::Font getLabelFont (juce::Label&) override;

    /** Text box of a slider: always dark text on a white field, also while editing. */
    juce::Label* createSliderTextBox (juce::Slider&) override;

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SignalizerLookAndFeel)
};

//==============================================================================
/**
    Label that holds a number. When the editor opens, the whole value is selected,
    so the first key press replaces it. The text stays dark on white during editing.
*/
class NumberEditorLabel final : public juce::Label
{
public:
    juce::TextEditor* createEditorComponent() override;

private:
    /** Editor that marks all text as soon as it has the keyboard focus. */
    class SelectAllEditor final : public juce::TextEditor
    {
    public:
        void focusGained (Component::FocusChangeType cause) override;
    };
};

} // namespace signalizer::ui
