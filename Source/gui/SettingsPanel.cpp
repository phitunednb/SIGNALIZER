// SPDX-License-Identifier: GPL-3.0-or-later
//
// SIGNALIZER - Copyright (C) 2026 PHITUNE
//
#include "SettingsPanel.h"

#include "BinaryData.h"
#include "ManualLanguages.h"
#include "SignalizerLookAndFeel.h"
#include "dsp/SpectrumAnalyzerDSP.h"

namespace signalizer::ui
{

namespace
{
using Look = SignalizerLookAndFeel;

constexpr int rowHeight = 24;
constexpr int rowGap = 4;
constexpr int captionWidth = 96;

juce::Font panelFont (float height, bool bold = false)
{
    auto options = juce::FontOptions().withHeight (height);

    if (bold)
        options = options.withStyle ("Bold");

    return juce::Font (options);
}

void setFloatParameter (juce::AudioProcessorValueTreeState& apvts, const juce::String& parameterID, float value)
{
    if (auto* parameter = apvts.getParameter (parameterID))
        parameter->setValueNotifyingHost (parameter->getNormalisableRange().convertTo0to1 (value));
}

juce::String percentText (double value)
{
    return juce::String (juce::roundToInt (value * 100.0)) + " %";
}

double percentValue (const juce::String& text)
{
    return juce::jlimit (0.0, 1.0, text.getDoubleValue() / 100.0);
}

/** Preset label for a slope: "-6", "-4.5", "0", "+12". */
juce::String presetText (double value)
{
    const auto decimals = std::abs (value - std::round (value)) < 0.01 ? 0 : 1;
    const auto text = juce::String (value, decimals);

    return value > 0.0 ? "+" + text : text;
}

void styleCaption (juce::Label& label, const juce::String& text)
{
    label.setText (text, juce::dontSendNotification);
    label.setFont (panelFont (12.0f));
    label.setColour (juce::Label::textColourId, Look::controlText);
}

void styleHeading (juce::Label& label, const juce::String& text)
{
    label.setText (text, juce::dontSendNotification);
    label.setFont (panelFont (11.0f, true));
    label.setColour (juce::Label::textColourId, Look::accent);
}

void styleBox (juce::ComboBox& box)
{
    box.setColour (juce::ComboBox::backgroundColourId, Look::controlFill);
    box.setColour (juce::ComboBox::outlineColourId, Look::controlOutline);
    box.setColour (juce::ComboBox::textColourId, Look::controlText);
    box.setColour (juce::ComboBox::arrowColourId, Look::controlText);
}

void styleSlider (juce::Slider& slider)
{
    slider.setColour (juce::Slider::textBoxTextColourId, Look::numberText);
    slider.setColour (juce::Slider::textBoxBackgroundColourId, Look::numberBackground);
    slider.setColour (juce::Slider::textBoxOutlineColourId, Look::controlOutline);
    slider.setColour (juce::Slider::textBoxHighlightColourId, Look::accent.withAlpha (0.35f));
    slider.setColour (juce::Slider::trackColourId, Look::accent);
    slider.setColour (juce::Slider::backgroundColourId, Look::controlFill);
    slider.setColour (juce::Slider::rotarySliderFillColourId, Look::accent);
    slider.setColour (juce::Slider::thumbColourId, Look::controlText);
}

void styleToggle (juce::ToggleButton& toggle)
{
    toggle.setColour (juce::ToggleButton::textColourId, Look::controlText);
    toggle.setColour (juce::ToggleButton::tickColourId, Look::accent);
    toggle.setColour (juce::ToggleButton::tickDisabledColourId, Look::controlOutline);
}
} // namespace

//==============================================================================
SettingsPanel::SettingsPanel (juce::AudioProcessorValueTreeState& stateToUse)
    : apvts (stateToUse)
{
    setOpaque (false);

    titleLabel.setText ("SETTINGS", juce::dontSendNotification);
    titleLabel.setFont (panelFont (14.0f, true));
    titleLabel.setColour (juce::Label::textColourId, Look::controlText);
    // Let the panel receive the mouse in the title row, so dragging works.
    titleLabel.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (titleLabel);

    closeButton.setColour (juce::TextButton::buttonColourId, Look::controlFill);
    closeButton.setColour (juce::TextButton::textColourOffId, Look::controlText);
    closeButton.onClick = [this] { if (onClose != nullptr) onClose(); };
    addAndMakeVisible (closeButton);

    // The user manual, bottom right corner of the panel.
    manualButton.setColour (juce::TextButton::buttonColourId, Look::controlFill);
    manualButton.setColour (juce::TextButton::textColourOffId, Look::controlText);
    manualButton.onClick = [this] { openUserManual(); };
    addAndMakeVisible (manualButton);

    // The language of the manual, right above the MANUAL button.
    styleCaption (manualLanguageCaption, "MANUAL LANGUAGE");

    manualLanguageBox.addItemList (ManualLanguages::getNames(), 1);
    styleBox (manualLanguageBox);

    addAndMakeVisible (manualLanguageCaption);
    addAndMakeVisible (manualLanguageBox);

    manualLanguageAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        apvts, "manualLanguage", manualLanguageBox);

    styleHeading (analysisHeading, "ANALYSIS");
    styleHeading (displayHeading, "DISPLAY");
    styleHeading (tuningHeading, "TUNING & READOUT");
    styleHeading (coloursHeading, "COMPARE COLOURS");

    for (auto* heading : { &analysisHeading, &displayHeading,
                           &tuningHeading, &coloursHeading })
        addAndMakeVisible (heading);

    //== Analysis ==============================================================
    styleCaption (fftSizeCaption, "FFT Size");
    styleCaption (overlapCaption, "FFT Overlap");
    styleCaption (windowCaption, "Window Type");
    styleCaption (slopeCaption, "Slope (dB/Oct)");

    fftSizeBox.addItemList (SpectrumAnalyzerDSP::getFftSizeNames(), 1);
    overlapBox.addItemList (SpectrumAnalyzerDSP::getOverlapNames(), 1);
    windowBox.addItemList (SpectrumAnalyzerDSP::getWindowNames(), 1);

    slopeSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    slopeSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 66, 18);
    slopeSlider.setTextValueSuffix (" dB/oct");

    for (auto* box : { &fftSizeBox, &overlapBox, &windowBox })
        styleBox (*box);

    for (auto* component : std::initializer_list<juce::Component*> { &fftSizeCaption, &overlapCaption,
                                                                     &windowCaption, &slopeCaption,
                                                                     &fftSizeBox, &overlapBox, &windowBox,
                                                                     &slopeSlider })
        addAndMakeVisible (*component);

    styleSlider (slopeSlider);

    fftSizeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        apvts, "fftSize", fftSizeBox);
    overlapAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        apvts, "overlap", overlapBox);
    windowAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        apvts, "windowType", windowBox);
    slopeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "slopeDbPerOctave", slopeSlider);

    //== Display ===============================================================
    styleCaption (dbRangeCaption, "dB Range");
    styleCaption (fftFillCaption, "FFT Fill");
    styleCaption (fftOpacityCaption, "Fill Opacity");
    styleCaption (octaveFillCaption, "Octave Fill");
    styleCaption (octaveOpacityCaption, "Octave Opacity");
    styleCaption (outlineCaption, "Outline (px)");

    dbRangeSlider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    dbRangeSlider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f,
                                       juce::MathConstants<float>::pi * 2.75f, true);
    dbRangeSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 66, 18);
    dbRangeSlider.setTextValueSuffix (" dB");
    dbRangeSlider.setNumDecimalPlacesToDisplay (0);

    for (auto* button : { &bit16Button, &bit24Button })
    {
        button->setColour (juce::TextButton::buttonColourId, Look::controlFill);
        button->setColour (juce::TextButton::textColourOffId, Look::controlText);
        addAndMakeVisible (*button);
    }

    bit16Button.onClick = [this] { setFloatParameter (apvts, "dbRange", 96.0f); updateFromParameters(); };
    bit24Button.onClick = [this] { setFloatParameter (apvts, "dbRange", 144.0f); updateFromParameters(); };

    for (auto* slider : { &fftOpacitySlider, &octaveOpacitySlider })
    {
        slider->setSliderStyle (juce::Slider::LinearHorizontal);
        slider->setTextBoxStyle (juce::Slider::TextBoxRight, false, 50, 18);
        slider->textFromValueFunction = [] (double value) { return percentText (value); };
        slider->valueFromTextFunction = [] (const juce::String& text) { return percentValue (text); };
        styleSlider (*slider);
        addAndMakeVisible (*slider);
    }

    outlineSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    outlineSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 50, 18);
    styleSlider (outlineSlider);

    styleToggle (fftFillToggle);
    styleToggle (octaveFillToggle);

    for (auto* component : std::initializer_list<juce::Component*> { &dbRangeCaption, &fftFillCaption,
                                                                     &fftOpacityCaption, &octaveFillCaption,
                                                                     &octaveOpacityCaption, &dbRangeSlider,
                                                                     &fftFillToggle, &octaveFillToggle,
                                                                     &outlineCaption, &outlineSlider })
        addAndMakeVisible (*component);

    styleSlider (dbRangeSlider);

    dbRangeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "dbRange", dbRangeSlider);
    fftOpacityAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "fftFillOpacity", fftOpacitySlider);
    octaveOpacityAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "octaveFillOpacity", octaveOpacitySlider);
    fftFillAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        apvts, "fftFillEnabled", fftFillToggle);
    octaveFillAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        apvts, "octaveFillEnabled", octaveFillToggle);
    outlineAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "outlineThickness", outlineSlider);

    // The attachment sets its own text functions, so the px suffix is applied after it.
    outlineSlider.setTextValueSuffix (" px");
    outlineSlider.setNumDecimalPlacesToDisplay (2);
    outlineSlider.updateText();

    //== Display Gain ==========================================================
    // Same layout as the slope slider: same slider, same number field, same dark
    // text. The value moves only the drawing, never the audio.
    styleCaption (displayGainCaption, "Display Gain");

    displayGainSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    displayGainSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 66, 18);
    styleSlider (displayGainSlider);

    addAndMakeVisible (displayGainCaption);
    addAndMakeVisible (displayGainSlider);

    displayGainAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "displayGainDb", displayGainSlider);

    // The attachment sets its own text functions, so the suffix comes after it.
    displayGainSlider.setTextValueSuffix (" dB");
    displayGainSlider.setNumDecimalPlacesToDisplay (1);
    displayGainSlider.updateText();

    //== Tuning and readout ====================================================
    styleCaption (referenceCaption, "A4 Reference");

    referenceSlider.setSliderStyle (juce::Slider::LinearBar);
    referenceSlider.setTextValueSuffix (" Hz");
    referenceSlider.setNumDecimalPlacesToDisplay (1);
    styleSlider (referenceSlider);

    styleToggle (readoutToggle);

    styleCaption (noteNamingCaption, "Note Names");

    noteNamingBox.addItemList ({ "Int. MIDI (C3)", "Scientific (C4)" }, 1);
    styleBox (noteNamingBox);

    addAndMakeVisible (referenceCaption);
    addAndMakeVisible (referenceSlider);
    addAndMakeVisible (readoutToggle);
    addAndMakeVisible (noteNamingCaption);
    addAndMakeVisible (noteNamingBox);

    referenceAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "referencePitch", referenceSlider);
    readoutAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        apvts, "mouseReadout", readoutToggle);
    noteNamingAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        apvts, "noteNaming", noteNamingBox);

    //== Compare colours =======================================================
    for (int slot = 0; slot < 3; ++slot)
    {
        styleCaption (curveCaptions[slot], "Curve " + juce::String (slot + 1));
        addAndMakeVisible (curveCaptions[slot]);

        auto& button = curveButtons[slot];
        button.setButtonText ({});
        button.setColour (juce::TextButton::textColourOffId, juce::Colours::transparentBlack);
        button.onClick = [this, slot] { openColourSelector (slot); };
        addAndMakeVisible (button);
    }

    //== Target curve ==========================================================
    styleHeading (targetHeading, "TARGET CURVE");
    styleCaption (targetEnableCaption, "Target Line");
    styleCaption (targetSlopeCaption, "Slope (dB/Oct)");
    styleCaption (targetOffsetCaption, "Position (dB)");

    styleToggle (targetEnableToggle);

    targetColourButton.setButtonText ({});
    targetColourButton.setColour (juce::TextButton::textColourOffId, juce::Colours::transparentBlack);
    targetColourButton.onClick = [this] { openTargetColourSelector(); };

    for (auto* slider : { &targetSlopeSlider, &targetOffsetSlider })
    {
        slider->setSliderStyle (juce::Slider::LinearHorizontal);
        slider->setTextBoxStyle (juce::Slider::TextBoxRight, false, 66, 18);
        styleSlider (*slider);
    }

    static constexpr double presetValues[8] { -6.0, -4.5, -3.0, 0.0, 3.0, 4.5, 6.0, 12.0 };

    for (size_t i = 0; i < targetPresetButtons.size(); ++i)
    {
        auto& button = targetPresetButtons[i];

        button.setButtonText (presetText (presetValues[i]));
        button.setColour (juce::TextButton::buttonColourId, Look::controlFill);
        button.setColour (juce::TextButton::textColourOffId, Look::controlText);
        button.onClick = [this, value = presetValues[i]]
        {
            setFloatParameter (apvts, "targetLineSlope", (float) value);
        };

        addAndMakeVisible (button);
    }

    for (auto* component : std::initializer_list<juce::Component*> { &targetHeading, &targetEnableCaption,
                                                                     &targetEnableToggle, &targetColourButton,
                                                                     &targetSlopeCaption, &targetSlopeSlider,
                                                                     &targetOffsetCaption, &targetOffsetSlider })
        addAndMakeVisible (*component);

    targetEnableAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        apvts, "targetLineEnabled", targetEnableToggle);
    targetSlopeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "targetLineSlope", targetSlopeSlider);
    targetOffsetAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "targetLineOffsetDb", targetOffsetSlider);

    // The attachments set their own text functions, so the suffixes come after them.
    targetSlopeSlider.setTextValueSuffix (" dB/oct");
    targetSlopeSlider.setNumDecimalPlacesToDisplay (1);
    targetSlopeSlider.updateText();

    targetOffsetSlider.setTextValueSuffix (" dB");
    targetOffsetSlider.setNumDecimalPlacesToDisplay (1);
    targetOffsetSlider.updateText();

    // The attachments above set their own text functions, so the percent display
    // must be applied afterwards.
    for (auto* slider : std::initializer_list<juce::Slider*> { &fftOpacitySlider, &octaveOpacitySlider })
    {
        slider->textFromValueFunction = [] (double value) { return percentText (value); };
        slider->valueFromTextFunction = [] (const juce::String& text) { return percentValue (text); };
        slider->setNumDecimalPlacesToDisplay (0);
        slider->updateText();
    }

    updateFromParameters();
}

SettingsPanel::~SettingsPanel()
{
    if (colourSelector != nullptr)
        colourSelector->removeChangeListener (this);
}

//==============================================================================
juce::Array<juce::File> SettingsPanel::getManualFolders() const
{
    const auto executableFolder = juce::File::getSpecialLocation (juce::File::currentExecutableFile)
                                      .getParentDirectory();
    const auto userData = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
    const auto commonData = juce::File::getSpecialLocation (juce::File::commonApplicationDataDirectory);

    juce::Array<juce::File> folders;

    // Installed manuals first, so a newer installation always wins over older
    // copies that may still sit in the user data folder.
    folders.add (executableFolder.getChildFile ("Manuals"));
    folders.add (executableFolder.getChildFile ("SIGNALIZER Manuals"));
    folders.add (juce::File::getSpecialLocation (juce::File::globalApplicationsDirectory)
                     .getChildFile ("SIGNALIZER")
                     .getChildFile ("Manuals"));

   #if JUCE_MAC
    // The macOS installer copies the PDFs to /Library/Application Support/SIGNALIZER/Manuals.
    folders.add (commonData.getChildFile ("Application Support").getChildFile ("SIGNALIZER").getChildFile ("Manuals"));
   #endif

    folders.add (userData.getChildFile ("SIGNALIZER").getChildFile ("Manuals"));
    folders.add (commonData.getChildFile ("SIGNALIZER").getChildFile ("Manuals"));

   #if JUCE_MAC
    // Per-user manuals in ~/Library/Application Support/SIGNALIZER/Manuals.
    folders.add (userData.getChildFile ("Application Support").getChildFile ("SIGNALIZER").getChildFile ("Manuals"));
   #endif

    return folders;
}

juce::File SettingsPanel::getManualFileForLanguage (int languageIndex) const
{
    // Every language except English is a separate PDF file in a manual folder.
    const auto languageCode = ManualLanguages::getCode (languageIndex);

    if (languageCode == "en")
        return {};

    const auto fileName = ManualLanguages::getFileNameForCode (languageCode);

    for (const auto& folder : getManualFolders())
    {
        const auto file = folder.getChildFile (fileName);

        if (file.existsAsFile())
            return file;
    }

    return {};
}

void SettingsPanel::openUserManual()
{
    // The language that the user picked in the MANUAL LANGUAGE dropdown.
    const auto* languageParameter = apvts.getRawParameterValue ("manualLanguage");
    const auto languageIndex = languageParameter != nullptr ? (int) languageParameter->load()
                                                           : ManualLanguages::getDefaultIndex();

    const auto manualFile = getManualFileForLanguage (languageIndex);

    if (manualFile.existsAsFile())
    {
        manualFile.startAsProcess();
        return;
    }

    // English, or a language that is not installed: the embedded English manual.
    // A manual next to the program wins, so a newer file can be dropped in there.
    const auto nextToProgram = juce::File::getSpecialLocation (juce::File::currentExecutableFile)
                                   .getParentDirectory()
                                   .getChildFile ("SIGNALIZER-User-Manual.pdf");

    if (nextToProgram.existsAsFile())
    {
        nextToProgram.startAsProcess();
        return;
    }

    // Otherwise write the embedded manual to the temp folder and open that copy.
    const auto tempCopy = juce::File::getSpecialLocation (juce::File::tempDirectory)
                              .getChildFile ("SIGNALIZER-User-Manual.pdf");

    if (BinaryData::SIGNALIZERUserManual_pdf != nullptr)
        tempCopy.replaceWithData (BinaryData::SIGNALIZERUserManual_pdf,
                                  (size_t) BinaryData::SIGNALIZERUserManual_pdfSize);

    if (tempCopy.existsAsFile())
        tempCopy.startAsProcess();
}

//==============================================================================
void SettingsPanel::paint (juce::Graphics& g)
{
    auto bounds = getLocalBounds().toFloat().reduced (0.5f);

    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (bounds.translated (2.0f, 3.0f), 4.0f);

    g.setColour (Look::panelBackground);
    g.fillRoundedRectangle (bounds, 4.0f);

    g.setColour (Look::controlOutline);
    g.drawRoundedRectangle (bounds, 4.0f, 1.0f);

    g.setColour (Look::controlOutline.withAlpha (0.35f));
    g.drawHorizontalLine (36, bounds.getX() + 10.0f, bounds.getRight() - 10.0f);
}

bool SettingsPanel::isTitleBarPoint (juce::Point<int> point) const
{
    return point.y >= 0 && point.y < dragHeaderHeight
        && ! closeButton.getBounds().contains (point);
}

void SettingsPanel::mouseDown (const juce::MouseEvent& e)
{
    dragging = getParentComponent() != nullptr && isTitleBarPoint ({ e.x, e.y });

    if (! dragging)
        return;

    // Inside its own window the whole window moves, so the panel can leave the plugin area.
    dragWindow = findParentComponentOfClass<juce::DocumentWindow>();
    dragStartBounds = dragWindow != nullptr ? dragWindow->getBounds() : getBounds();

    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
}

void SettingsPanel::mouseDrag (const juce::MouseEvent& e)
{
    auto* parent = getParentComponent();

    if (! dragging || parent == nullptr)
        return;

    // The mouse distance comes from the event and stays correct while the panel or
    // the window moves. A stored offset would feed back on itself.
    auto newBounds = dragStartBounds.translated (e.getDistanceFromDragStartX(),
                                                e.getDistanceFromDragStartY());

    if (dragWindow != nullptr)
    {
        dragWindow->setBounds (newBounds);
        return;
    }

    // Keep the whole panel inside the editor.
    const auto limits = parent->getLocalBounds();
    newBounds.setX (juce::jlimit (limits.getX(), juce::jmax (limits.getX(), limits.getRight() - newBounds.getWidth()), newBounds.getX()));
    newBounds.setY (juce::jlimit (limits.getY(), juce::jmax (limits.getY(), limits.getBottom() - newBounds.getHeight()), newBounds.getY()));

    setBounds (newBounds);
}

void SettingsPanel::mouseUp (const juce::MouseEvent&)
{
    if (dragging)
    {
        dragging = false;
        dragWindow = nullptr;
        setMouseCursor (juce::MouseCursor::ParentCursor);
    }
}

void SettingsPanel::resized()
{
    auto area = getLocalBounds().reduced (12);

    auto titleRow = area.removeFromTop (24);
    titleLabel.setBounds (titleRow.removeFromLeft (titleRow.getWidth() - 30));
    closeButton.setBounds (titleRow.removeFromRight (26).withSizeKeepingCentre (22, 20));

    area.removeFromTop (8);

    auto rightColumn = area.removeFromRight (306);
    area.removeFromRight (16);

    layoutLeftColumn (area);
    layoutRightColumn (rightColumn);

    // Bottom right corner: the manual language dropdown above the manual button.
    manualButton.setBounds (getWidth() - 12 - 96, getHeight() - 12 - 24, 96, 24);

    const auto languageWidth = juce::jmin (220, getWidth() - 24);
    const auto languageLeft = getWidth() - 12 - languageWidth;

    manualLanguageBox.setBounds (languageLeft, manualButton.getY() - 6 - 24, languageWidth, 24);
    manualLanguageCaption.setBounds (languageLeft, manualLanguageBox.getY() - 2 - 14,
                                     languageWidth, 14);

    if (colourSelector != nullptr && colourSelector->isVisible())
    {
        const auto selectorWidth = juce::jmin (250, getWidth() - 24);
        const auto selectorHeight = juce::jmin (270, getHeight() - 80);

        colourSelector->setBounds ((getWidth() - selectorWidth) / 2,
                                   (getHeight() - selectorHeight) / 2,
                                   selectorWidth, selectorHeight);

        colourCloseButton.setBounds (colourSelector->getRight() - 22,
                                     colourSelector->getY() - 24, 22, 20);
    }
}

void SettingsPanel::layoutLeftColumn (juce::Rectangle<int> area)
{
    auto place = [&area] (juce::Label& caption, juce::Component& control)
    {
        auto line = area.removeFromTop (rowHeight);
        caption.setBounds (line.removeFromLeft (captionWidth));
        control.setBounds (line);
        area.removeFromTop (rowGap);
    };

    analysisHeading.setBounds (area.removeFromTop (16));
    area.removeFromTop (4);

    place (fftSizeCaption, fftSizeBox);
    place (overlapCaption, overlapBox);
    place (windowCaption, windowBox);
    place (slopeCaption, slopeSlider);

    area.removeFromTop (4);
    displayHeading.setBounds (area.removeFromTop (16));
    area.removeFromTop (4);

    auto dbLine = area.removeFromTop (36);
    dbRangeCaption.setBounds (dbLine.removeFromLeft (70));
    dbRangeSlider.setBounds (dbLine.removeFromLeft (132));
    dbLine.removeFromLeft (6);

    const auto buttonWidth = juce::jlimit (44, 56, (dbLine.getWidth() - 4) / 2);
    bit16Button.setBounds (dbLine.removeFromLeft (buttonWidth).withSizeKeepingCentre (buttonWidth, 22));
    dbLine.removeFromLeft (4);
    bit24Button.setBounds (dbLine.removeFromLeft (buttonWidth).withSizeKeepingCentre (buttonWidth, 22));

    area.removeFromTop (6);

    place (displayGainCaption, displayGainSlider);

    place (fftFillCaption, fftFillToggle);
    place (fftOpacityCaption, fftOpacitySlider);
    place (octaveFillCaption, octaveFillToggle);
    place (octaveOpacityCaption, octaveOpacitySlider);
    place (outlineCaption, outlineSlider);
}

void SettingsPanel::layoutRightColumn (juce::Rectangle<int> area)
{
    auto place = [&area] (juce::Label& caption, juce::Component& control)
    {
        auto line = area.removeFromTop (rowHeight);
        caption.setBounds (line.removeFromLeft (captionWidth - 12));
        control.setBounds (line);
        area.removeFromTop (rowGap);
    };

    tuningHeading.setBounds (area.removeFromTop (16));
    area.removeFromTop (4);

    place (referenceCaption, referenceSlider);

    auto readoutLine = area.removeFromTop (rowHeight);
    readoutToggle.setBounds (readoutLine.withTrimmedLeft (captionWidth - 12));
    area.removeFromTop (rowGap);

    place (noteNamingCaption, noteNamingBox);

    area.removeFromTop (6);
    coloursHeading.setBounds (area.removeFromTop (16));
    area.removeFromTop (4);

    auto colourLine = area.removeFromTop (rowHeight);

    for (int slot = 0; slot < 3; ++slot)
    {
        auto cell = colourLine.removeFromLeft (colourLine.getWidth() / (3 - slot));

        curveCaptions[slot].setBounds (cell.removeFromLeft (54));
        curveButtons[slot].setBounds (cell.reduced (1, 2).removeFromLeft (42));
    }

    //== Target curve ==========================================================
    area.removeFromTop (6);
    targetHeading.setBounds (area.removeFromTop (16));
    area.removeFromTop (4);

    auto enableLine = area.removeFromTop (rowHeight);
    targetEnableCaption.setBounds (enableLine.removeFromLeft (captionWidth - 12));
    targetEnableToggle.setBounds (enableLine.removeFromLeft (80));
    targetColourButton.setBounds (enableLine.removeFromLeft (52).withSizeKeepingCentre (46, 20));
    area.removeFromTop (rowGap);

    place (targetSlopeCaption, targetSlopeSlider);

    // Eight presets in one row, each cell the same width.
    auto presetLine = area.removeFromTop (rowHeight);
    const auto cellWidth = presetLine.getWidth() / (int) targetPresetButtons.size();

    for (size_t i = 0; i < targetPresetButtons.size(); ++i)
    {
        const juce::Rectangle<int> cell (presetLine.getX() + (int) i * cellWidth, presetLine.getY(),
                                         cellWidth, presetLine.getHeight());

        targetPresetButtons[i].setBounds (cell.reduced (1, 1));
    }

    area.removeFromTop (rowGap);

    place (targetOffsetCaption, targetOffsetSlider);
}

//==============================================================================
void SettingsPanel::updateFromParameters()
{
    // A parameter change that this function triggers must never call itself again.
    if (updating)
        return;

    const juce::ScopedValueSetter<bool> guard (updating, true);

    if (apvts.getRawParameterValue ("dbRange") != nullptr)
    {
        const auto range = apvts.getRawParameterValue ("dbRange")->load();

        bit16Button.setColour (juce::TextButton::buttonColourId,
                               juce::approximatelyEqual (range, 96.0f) ? Look::accent : Look::controlFill);
        bit24Button.setColour (juce::TextButton::buttonColourId,
                               juce::approximatelyEqual (range, 144.0f) ? Look::accent : Look::controlFill);
    }

    for (int slot = 0; slot < 3; ++slot)
    {
        const auto colour = getCompareColour (slot);
        curveButtons[slot].setColour (juce::TextButton::buttonColourId, colour);
        curveButtons[slot].repaint();
    }

    targetColourButton.setColour (juce::TextButton::buttonColourId, getTargetColour());
    targetColourButton.repaint();
}

juce::Colour SettingsPanel::getCompareColour (int slot) const
{
    static constexpr const char* colourIDs[] { "compareColour1", "compareColour2", "compareColour3" };

    if (auto* value = apvts.getRawParameterValue (colourIDs[juce::jlimit (0, 2, slot)]))
        return juce::Colour (0xff000000u | (juce::uint32) (int) value->load());

    return Look::compareA;
}

void SettingsPanel::setCompareColour (int slot, juce::Colour colour)
{
    static constexpr const char* colourIDs[] { "compareColour1", "compareColour2", "compareColour3" };

    const auto safeSlot = juce::jlimit (0, 2, slot);

    if (auto* parameter = apvts.getParameter (colourIDs[safeSlot]))
        parameter->setValueNotifyingHost (
            parameter->getNormalisableRange().convertTo0to1 ((float) (colour.getARGB() & 0x00ffffff)));

    updateFromParameters();
}

void SettingsPanel::ensureColourSelector()
{
    if (colourSelector != nullptr)
        return;

    colourSelector = std::make_unique<juce::ColourSelector> (
                         juce::ColourSelector::showColourspace
                         | juce::ColourSelector::showSliders, 4, 7);

    addChildComponent (*colourSelector);

    colourCloseButton.setColour (juce::TextButton::buttonColourId, Look::controlFill);
    colourCloseButton.setColour (juce::TextButton::textColourOffId, Look::controlText);
    colourCloseButton.onClick = [this] { hideColourSelector(); };
    addChildComponent (colourCloseButton);
}

void SettingsPanel::showColourSelector (juce::Colour colour)
{
    // Non modal child, no CallOutBox and no modal state: the rest of the panel and
    // the close button stay usable while the picker is open.
    colourSelector->removeChangeListener (this);
    colourSelector->setCurrentColour (colour, juce::dontSendNotification);
    colourSelector->addChangeListener (this);

    colourSelector->setVisible (true);
    colourCloseButton.setVisible (true);
    colourSelector->toFront (false);
    colourCloseButton.toFront (false);

    resized();
    repaint();
}

void SettingsPanel::openColourSelector (int slot)
{
    editSlot = juce::jlimit (0, 2, slot);
    editingTargetColour = false;

    ensureColourSelector();
    showColourSelector (getCompareColour (editSlot));
}

juce::Colour SettingsPanel::getTargetColour() const
{
    if (auto* value = apvts.getRawParameterValue ("targetLineColor"))
        return juce::Colour (0xff000000u | (juce::uint32) (int) value->load());

    return juce::Colour (0xffe67e22u);
}

void SettingsPanel::setTargetColour (juce::Colour colour)
{
    if (auto* parameter = apvts.getParameter ("targetLineColor"))
        parameter->setValueNotifyingHost (
            parameter->getNormalisableRange().convertTo0to1 ((float) (colour.getARGB() & 0x00ffffff)));

    updateFromParameters();
}

void SettingsPanel::openTargetColourSelector()
{
    editingTargetColour = true;

    ensureColourSelector();
    showColourSelector (getTargetColour());
}

void SettingsPanel::hideColourSelector()
{
    if (colourSelector != nullptr)
        colourSelector->setVisible (false);

    colourCloseButton.setVisible (false);
    repaint();
}

void SettingsPanel::changeListenerCallback (juce::ChangeBroadcaster* source)
{
    if (colourSelector == nullptr || source != colourSelector.get())
        return;

    if (editingTargetColour)
        setTargetColour (colourSelector->getCurrentColour());
    else
        setCompareColour (editSlot, colourSelector->getCurrentColour());
}

} // namespace signalizer::ui
