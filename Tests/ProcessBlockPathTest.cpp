// SPDX-License-Identifier: GPL-3.0-or-later
//
// End to end level test: a calibrated sine goes through
// SignalizerAudioProcessor::processBlock() and comes out of the spectrum frame.
//
// Input: 1000 Hz sine, amplitude 0.29853826 (-10.50 dBFS), both channels.
// Expected: the peak bin of the frame reads -10.50 dB (+/- 0.1 dB).

#include "PluginProcessor.h"

#include <juce_events/juce_events.h>

#include <cmath>
#include <cstdio>
#include <vector>

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    constexpr double sampleRate = 48000.0;
    constexpr int blockSize = 512;
    constexpr double toneHz = 1000.0;
    constexpr float amplitude = 0.29853826f;   // -10.50 dBFS peak
    constexpr int numBlocks = 600;             // about 6.4 s

    SignalizerAudioProcessor processor;
    processor.setPlayConfigDetails (2, 2, sampleRate, blockSize);
    processor.prepareToPlay (sampleRate, blockSize);

    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;

    double phase = 0.0;
    const auto phaseStep = 2.0 * juce::MathConstants<double>::pi * toneHz / sampleRate;

    for (int blockIndex = 0; blockIndex < numBlocks; ++blockIndex)
    {
        for (int i = 0; i < blockSize; ++i)
        {
            const auto sample = amplitude * (float) std::sin (phase);
            phase += phaseStep;

            if (phase >= 2.0 * juce::MathConstants<double>::pi)
                phase -= 2.0 * juce::MathConstants<double>::pi;

            buffer.setSample (0, i, sample);
            buffer.setSample (1, i, sample);
        }

        processor.processBlock (buffer, midi);
        processor.getSpectrumAnalyzer().update();
    }

    const auto& frame = processor.getSpectrumAnalyzer().getFrame();

    float peakDb = -200.0f;
    float peakHz = 0.0f;

    for (size_t i = 0; i < frame.magnitudeDb.size(); ++i)
    {
        if (frame.magnitudeDb[i] > peakDb)
        {
            peakDb = frame.magnitudeDb[i];
            peakHz = frame.frequencyHz[i];
        }
    }

    const auto inputPeakDb = juce::Decibels::gainToDecibels (processor.getMeasuredPeak(), -200.0f);
    const auto difference = peakDb - (-10.5f);

    std::printf ("\n=== processBlock path: 1000 Hz sine, amplitude 0.29853826 ===\n");
    std::printf ("    input peak (time domain, from the processor) %+8.4f dBFS\n", (double) inputPeakDb);
    std::printf ("    frame peak bin                                %+8.4f dB at %.1f Hz\n",
                 (double) peakDb, (double) peakHz);
    std::printf ("    frame bins                                    %d, FFT size %d, mode %d\n",
                 (int) frame.magnitudeDb.size(), frame.fftSize, (int) frame.mode);
    std::printf ("    difference to -10.50 dB                       %+8.4f dB\n", (double) difference);

    const bool pass = std::abs (difference) <= 0.1f;

    std::printf ("    result: %s\n\n", pass ? "PASS" : "FAIL");

    return pass ? 0 : 1;
}
