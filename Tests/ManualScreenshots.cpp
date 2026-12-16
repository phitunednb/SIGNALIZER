// SPDX-License-Identifier: GPL-3.0-or-later
//
// Manual screenshots: runs the real editor with synthetic audio and writes PNG
// images for the user manual. No audio device, no desktop window, no timer loop.

#include "PluginEditor.h"
#include "PluginProcessor.h"
#include "gui/ManualLanguages.h"
#include "gui/SettingsPanel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <cmath>
#include <cstdio>
#include <memory>

namespace
{
constexpr double sampleRate = 48000.0;
constexpr int blockSize = 256;

struct Partial
{
    double hertz;
    float levelDb;
};

// A musical, broadband-looking spectrum with harmonics and a soft top end.
const std::array<Partial, 16> partials {{
    { 55.0, -18.0f }, { 82.0, -24.0f }, { 110.0, -13.0f }, { 138.0, -27.0f },
    { 165.0, -22.0f }, { 220.0, -15.0f }, { 275.0, -28.0f }, { 330.0, -20.0f },
    { 440.0, -14.0f }, { 550.0, -26.0f }, { 660.0, -19.0f }, { 880.0, -21.0f },
    { 1320.0, -25.0f }, { 1760.0, -23.0f }, { 3520.0, -31.0f }, { 7040.0, -38.0f }
}};

void setFloat (SignalizerAudioProcessor& processor, const char* id, float value)
{
    if (auto* parameter = processor.apvts.getParameter (id))
        parameter->setValueNotifyingHost (parameter->getNormalisableRange().convertTo0to1 (value));
}

void setChoice (SignalizerAudioProcessor& processor, const char* id, int index)
{
    setFloat (processor, id, (float) index);
}

void pumpTimers()
{
    juce::Thread::sleep (60);
    juce::Timer::callPendingTimersSynchronously();
    juce::Thread::sleep (60);
    juce::Timer::callPendingTimersSynchronously();
}

/** Feeds the given number of blocks of a steady test mix into the processor. */
void feedAudio (SignalizerAudioProcessor& processor, int numBlocks, float gainScale)
{
    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;

    std::array<double, partials.size()> phases {};
    double noiseState = 0.37;

    for (int block = 0; block < numBlocks; ++block)
    {
        for (int i = 0; i < blockSize; ++i)
        {
            double sum = 0.0;

            for (size_t p = 0; p < partials.size(); ++p)
            {
                const auto amplitude = (double) juce::Decibels::decibelsToGain (partials[p].levelDb);
                sum += amplitude * std::sin (phases[p]);
                phases[p] += 2.0 * juce::MathConstants<double>::pi * partials[p].hertz / sampleRate;

                if (phases[p] > 2.0 * juce::MathConstants<double>::pi)
                    phases[p] -= 2.0 * juce::MathConstants<double>::pi;
            }

            // A little noise so the curve has a natural floor.
            noiseState = std::fmod (noiseState * 1103515245.0 + 12345.0, 2147483648.0);
            sum += 1.0e-4 * ((noiseState / 2147483648.0) - 0.5);

            const auto sample = (float) (sum * (double) gainScale);
            buffer.setSample (0, i, sample);
            buffer.setSample (1, i, sample);
        }

        processor.processBlock (buffer, midi);
        processor.getSpectrumAnalyzer().update();
    }
}

juce::TextButton* findButton (juce::Component& parent, const juce::String& text)
{
    for (auto* child : parent.getChildren())
    {
        if (auto* button = dynamic_cast<juce::TextButton*> (child))
            if (button->getButtonText() == text)
                return button;

        if (auto* found = findButton (*child, text))
            return found;
    }

    return nullptr;
}

/** Finds the settings panel, which lives in its own desktop window. */
juce::Component* findSettingsPanel (juce::Component& component)
{
    if (dynamic_cast<signalizer::ui::SettingsPanel*> (&component) != nullptr)
        return &component;

    for (auto* child : component.getChildren())
        if (auto* found = findSettingsPanel (*child))
            return found;

    return nullptr;
}

void writePng (juce::Component& component, const juce::File& file, juce::Rectangle<int> area, float scale)
{
    const auto image = component.createComponentSnapshot (area, true, scale);
    file.deleteFile();

    juce::FileOutputStream stream (file);
    juce::PNGImageFormat png;

    if (! stream.openedOk() || ! png.writeImageToStream (image, stream))
    {
        std::printf ("  FAILED  %s\n", file.getFullPathName().toRawUTF8());
        return;
    }

    std::printf ("  wrote %s (%d x %d)\n", file.getFileName().toRawUTF8(),
                 image.getWidth(), image.getHeight());
}
} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    const auto outputDir = juce::File::getCurrentWorkingDirectory().getChildFile ("Manual/images");
    outputDir.createDirectory();

    SignalizerAudioProcessor processor;
    processor.setPlayConfigDetails (2, 2, sampleRate, blockSize);
    processor.prepareToPlay (sampleRate, blockSize);

    // Analysis defaults of the app: 8192 FFT, Hann, 4x overlap, full range.
    for (int index = 0; index < 8; ++index)
        if (signalizer::SpectrumAnalyzerDSP::getFftSizeForIndex (index) == 8192)
            setChoice (processor, "fftSize", index);

    setChoice (processor, "windowType", 2);
    setChoice (processor, "overlap", 2);
    setChoice (processor, "analysisMode", 0);
    setChoice (processor, "channelMode", 0);
    setFloat (processor, "dbRange", 96.0f);
    setFloat (processor, "averagingMs", 120.0f);

    processor.syncSpectrumAnalyzerParameters();
    feedAudio (processor, 400, 1.0f);

    std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
    editor->setSize (1100, 620);
    editor->setVisible (true);
    pumpTimers();

    const auto width = editor->getWidth();
    const auto height = editor->getHeight();
    constexpr float scale = 2.0f;

    std::printf ("Manual screenshots (%d x %d, %.0fx)\n", width, height, (double) scale);

    // 1. Main window, live FFT curve.
    writePng (*editor, outputDir.getChildFile ("01-main-window.png"),
              { 0, 0, width, height }, scale);

    // 2. Header strip only, for the control descriptions.
    writePng (*editor, outputDir.getChildFile ("02-header.png"),
              { 0, 0, width, 86 }, scale);

    // 3. Settings panel open. The panel lives in its own desktop window, so the
    //    figure shows the panel itself.
    juce::Component* settingsPanel = nullptr;

    if (auto* settings = findButton (*editor, "SETTINGS"))
    {
        if (settings->onClick != nullptr)
            settings->onClick();

        pumpTimers();

        auto& desktop = juce::Desktop::getInstance();

        for (int i = 0; i < desktop.getNumComponents() && settingsPanel == nullptr; ++i)
            settingsPanel = findSettingsPanel (*desktop.getComponent (i));

        if (settingsPanel != nullptr)
            writePng (*settingsPanel, outputDir.getChildFile ("03-settings-panel.png"),
                      settingsPanel->getLocalBounds(), scale);
        else
            std::printf ("  FAILED  %s (settings panel not found)\n",
                         outputDir.getChildFile ("03-settings-panel.png").getFullPathName().toRawUTF8());

        if (settings->onClick != nullptr)
            settings->onClick();

        pumpTimers();
    }

    // 4. Third octave bars.
    setChoice (processor, "analysisMode", 1);
    processor.syncSpectrumAnalyzerParameters();
    feedAudio (processor, 120, 1.0f);
    pumpTimers();
    writePng (*editor, outputDir.getChildFile ("04-third-octave.png"),
              { 0, 0, width, height }, scale);

    // 5. Compare curve: store the current frame, change the mix, show the stored one.
    setChoice (processor, "analysisMode", 0);
    processor.syncSpectrumAnalyzerParameters();
    feedAudio (processor, 120, 1.0f);
    pumpTimers();

    processor.handleCompareClick (0);          // stores slot 1
    feedAudio (processor, 200, 0.45f);         // quieter mix
    pumpTimers();

    processor.handleCompareClick (0);          // hide slot 1
    processor.handleCompareClick (0);          // show slot 1 again
    pumpTimers();
    writePng (*editor, outputDir.getChildFile ("05-compare-curve.png"),
              { 0, 0, width, height }, scale);

    processor.handleCompareClick (0);          // hide slot 1 again
    processor.clearCompareSnapshot (0);
    pumpTimers();

    // 6. Target line over the live curve.
    setFloat (processor, "targetLineEnabled", 1.0f);
    setFloat (processor, "targetLineSlope", -4.5f);
    setFloat (processor, "targetLineOffsetDb", -18.0f);
    feedAudio (processor, 150, 0.85f);
    pumpTimers();
    writePng (*editor, outputDir.getChildFile ("06-target-line.png"),
              { 0, 0, width, height }, scale);

    // 7. Zoombar and level bar detail, bottom right corner.
    writePng (*editor, outputDir.getChildFile ("07-scrollbars.png"),
              { width - 420, height - 180, 420, 180 }, scale);

    // The MANUAL button lives in the settings panel. Only check that it exists:
    // a click would open the user's PDF viewer.
    if (settingsPanel != nullptr && findButton (*settingsPanel, "MANUAL") != nullptr)
        std::printf ("MANUAL button: found\n");
    else
        std::printf ("MANUAL button: not found\n");

    // Every language of the MANUAL LANGUAGE dropdown: which PDF the button opens.
    {
        signalizer::ui::SettingsPanel languageCheck (processor.apvts);
        int missing = 0;

        std::printf ("manual languages:\n");

        for (int index = 0; index < signalizer::ManualLanguages::getNumLanguages(); ++index)
        {
            const auto file = languageCheck.getManualFileForLanguage (index);

            if (file.existsAsFile())
                std::printf ("  %-3s %s\n", signalizer::ManualLanguages::getCode (index).toRawUTF8(),
                             file.getFullPathName().toRawUTF8());
            else
            {
                std::printf ("  %-3s %s\n", signalizer::ManualLanguages::getCode (index).toRawUTF8(),
                             "(embedded English)");
                ++missing;
            }
        }

        std::printf ("manual languages without own file: %d of %d\n", missing,
                     signalizer::ManualLanguages::getNumLanguages());
    }

    editor->setVisible (false);
    editor.reset();

    std::printf ("done\n");
    return 0;
}
