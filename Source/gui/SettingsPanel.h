// SPDX-License-Identifier: GPL-3.0-or-later
//
// SIGNALIZER - Copyright (C) 2026 PHITUNE
//
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <functional>
#include <memory>

namespace signalizer::ui
{

/**
    Overlay panel with every analysis and display setting.

    Two columns: analysis and display on the left, tuning and compare colours
    on the right. All controls are attached to APVTS parameters.
*/
class SettingsPanel final : public juce::Component,
                            private juce::ChangeListener
{
public:
    explicit SettingsPanel (juce::AudioProcessorValueTreeState& stateToUse);
    ~SettingsPanel() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    /** Drags the whole panel when the mouse grabs the title row. */
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

    /** True for points on the title row that start a window drag, in panel coordinates.
        The close button is not part of it.
    */
    bool isTitleBarPoint (juce::Point<int> point) const;

    /** Copies the parameter state into controls that need custom text (interval, colours). */
    void updateFromParameters();

    /** The manual PDF that the MANUAL button opens for a language, or an invalid file.
        English is embedded in the program, so it returns an invalid file.
    */
    juce::File getManualFileForLanguage (int languageIndex) const;

    std::function<void()> onClose;

private:
    void layoutLeftColumn (juce::Rectangle<int> area);
    void layoutRightColumn (juce::Rectangle<int> area);

    void ensureColourSelector();
    void showColourSelector (juce::Colour colour);
    void openColourSelector (int slot);
    void openTargetColourSelector();
    void hideColourSelector();
    void setCompareColour (int slot, juce::Colour colour);
    juce::Colour getCompareColour (int slot) const;
    void setTargetColour (juce::Colour colour);
    juce::Colour getTargetColour() const;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;

    juce::AudioProcessorValueTreeState& apvts;

    /** Opens the user manual with the default program of the computer. */
    void openUserManual();

    /** Folders that can hold the manual PDFs of the 30 languages. */
    juce::Array<juce::File> getManualFolders() const;

    juce::Label titleLabel;
    juce::TextButton closeButton { "X" };
    juce::TextButton manualButton { "MANUAL" };
    juce::Label manualLanguageCaption;
    juce::ComboBox manualLanguageBox;

    juce::Label analysisHeading, displayHeading, tuningHeading, coloursHeading;

    //== Analysis ==============================================================
    juce::Label fftSizeCaption, overlapCaption, windowCaption, slopeCaption;
    juce::ComboBox fftSizeBox, overlapBox, windowBox;
    juce::Slider slopeSlider;

    //== Display ===============================================================
    juce::Label dbRangeCaption, fftFillCaption, fftOpacityCaption, octaveFillCaption, octaveOpacityCaption;
    juce::Label outlineCaption, displayGainCaption;
    juce::Slider dbRangeSlider, displayGainSlider;
    juce::TextButton bit16Button { "16 BIT" }, bit24Button { "24 BIT" };
    juce::ToggleButton fftFillToggle { "On" }, octaveFillToggle { "On" };
    juce::Slider fftOpacitySlider, octaveOpacitySlider;
    juce::Slider outlineSlider;

    //== Tuning and readout ====================================================
    juce::Label referenceCaption;
    juce::Slider referenceSlider;
    juce::ToggleButton readoutToggle { "Show on hover" };
    juce::Label noteNamingCaption;
    juce::ComboBox noteNamingBox;

    //== Compare colours =======================================================
    juce::Label curveCaptions[3];
    juce::TextButton curveButtons[3];

    //== Target curve ==========================================================
    juce::Label targetHeading, targetEnableCaption, targetSlopeCaption, targetOffsetCaption;
    juce::ToggleButton targetEnableToggle { "On" };
    juce::TextButton targetColourButton;
    juce::Slider targetSlopeSlider, targetOffsetSlider;
    std::array<juce::TextButton, 8> targetPresetButtons;

    /** Non modal colour picker: a plain child of this panel, nothing else is blocked. */
    std::unique_ptr<juce::ColourSelector> colourSelector;
    juce::TextButton colourCloseButton { "X" };
    int editSlot = 0;
    /** True while the picker edits the target line colour instead of a compare slot. */
    bool editingTargetColour = false;

    /** Guards against a parameter update that re-enters this function. */
    bool updating = false;

    /** Height of the title row that starts a drag, in panel coordinates. */
    static constexpr int dragHeaderHeight = 36;

    bool dragging = false;
    juce::Rectangle<int> dragStartBounds;
    /** The desktop window that holds the panel, or nullptr when it is a child component. */
    juce::Component* dragWindow = nullptr;

    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> fftSizeAttachment,
                                                                           windowAttachment,
                                                                           overlapAttachment,
                                                                           noteNamingAttachment;

    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> slopeAttachment,
                                                                         dbRangeAttachment,
                                                                         displayGainAttachment,
                                                                         fftOpacityAttachment,
                                                                         octaveOpacityAttachment,
                                                                         referenceAttachment,
                                                                         outlineAttachment;

    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> fftFillAttachment,
                                                                         octaveFillAttachment,
                                                                         readoutAttachment,
                                                                         targetEnableAttachment;

    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> targetSlopeAttachment,
                                                                         targetOffsetAttachment;

    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> manualLanguageAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SettingsPanel)
};

} // namespace signalizer::ui
