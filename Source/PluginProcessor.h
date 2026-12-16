// SPDX-License-Identifier: GPL-3.0-or-later
//
// SIGNALIZER - Copyright (C) 2026 PHITUNE
//
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_events/juce_events.h>

#include "analysis/AudioRingBuffer.h"
#include "dsp/SpectrumAnalyzerDSP.h"
#include "standalone/StandaloneAudioSetup.h"

#include <array>
#include <atomic>
#include <memory>
#include <vector>

//==============================================================================
/**
    Analyses the DAW audio (plugin) or the system audio (standalone).

    processBlock() hands the analyse block to the GUI over a lock-free
    AbstractFifo (signalizer::AudioRingBuffer) and publishes the tempo and the
    note-value intervals with atomics.
*/
class SignalizerAudioProcessor final : public juce::AudioProcessor
{
public:
    SignalizerAudioProcessor();
    ~SignalizerAudioProcessor() override;

    //== AudioProcessor ========================================================
    void prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                                  { return true; }

    const juce::String getName() const override                      { return JucePlugin_Name; }
    bool acceptsMidi() const override                                { return false; }
    bool producesMidi() const override                               { return false; }
    bool isMidiEffect() const override                               { return false; }
    double getTailLengthSeconds() const override                     { return 0.0; }

    int getNumPrograms() override                                    { return 1; }
    int getCurrentProgram() override                                 { return 0; }
    void setCurrentProgram (int) override                            {}
    const juce::String getProgramName (int) override                 { return {}; }
    void changeProgramName (int, const juce::String&) override       {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //== Parameters ============================================================
    juce::AudioProcessorValueTreeState apvts;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    //== Analysis hand-over (GUI thread) ======================================
    signalizer::AudioRingBuffer& getAnalysisBuffer() noexcept        { return analysisBuffer; }

    double getEffectiveBpm() const noexcept                          { return effectiveBpm.load (std::memory_order_relaxed); }
    bool isSyncedToHostTempo() const noexcept;
    bool isHostTempoKnown() const noexcept                           { return hostBpmValid.load (std::memory_order_relaxed); }
    double getAveragingSeconds() const noexcept;
    double getAveragingSamples() const noexcept;
    int getFftSize() const noexcept;
    float getMeasuredRms() const noexcept                            { return measuredRms.load (std::memory_order_relaxed); }
    float getMeasuredPeak() const noexcept                           { return measuredPeak.load (std::memory_order_relaxed); }

    /** FFT engine. Call update() from the message thread to get a new frame. */
    signalizer::SpectrumAnalyzerDSP& getSpectrumAnalyzer() noexcept { return *spectrumAnalyzer; }

    /** Copies every APVTS value into the FFT engine. Safe from any thread. */
    void syncSpectrumAnalyzerParameters();

    bool isFrozen() const noexcept;

    //== Compare curves (message thread only) =================================
    struct CompareSlot
    {
        bool filled = false;
        bool visible = false;
        /** Window of the stored frame: the canvas needs it for its display smoothing. */
        signalizer::WindowType window = signalizer::WindowType::hann;
        std::vector<float> frequencyHz;
        std::vector<float> magnitudeDb;
    };

    /** Empty slot: stores the frame. Filled slot: shows or hides the curve. */
    void handleCompareClick (int slot);
    void clearCompareSnapshot (int slot);
    const CompareSlot& getCompareSlot (int slot) const;

    //== Standalone system audio loopback =====================================
    bool runsStandalone() const noexcept;
    void startSystemAudioLoopback (const juce::String& preferredDeviceNameOrId = {});
    void stopSystemAudioLoopback();
    signalizer::SystemAudioCapture* getSystemAudioCapture() noexcept;
    juce::String getSystemAudioStatus() const;

private:
    void updateTempoState (double hostBpmFromPlayHead);

    std::atomic<float>* inputGainDb = nullptr;
    /** Display only: shifts the drawn curve, never the audio. */
    std::atomic<float>* displayGainDb = nullptr;
    std::atomic<float>* fftSizeIndex = nullptr;
    std::atomic<float>* windowTypeIndex = nullptr;
    std::atomic<float>* overlapIndex = nullptr;
    std::atomic<float>* analysisModeIndex = nullptr;
    std::atomic<float>* channelModeIndex = nullptr;
    std::atomic<float>* slopeDbPerOctave = nullptr;

    std::atomic<float>* averagingMs = nullptr;
    std::atomic<float>* averagingSynced = nullptr;
    std::atomic<float>* averagingNoteIndex = nullptr;

    std::atomic<float>* bpmSync = nullptr;
    std::atomic<float>* manualBpm = nullptr;
    std::atomic<float>* freeze = nullptr;
    std::atomic<float>* dbRange = nullptr;
    std::atomic<float>* mouseReadout = nullptr;
    std::atomic<float>* referencePitch = nullptr;
    std::atomic<float>* noteNaming = nullptr;
    std::atomic<float>* outlineThickness = nullptr;

    std::array<CompareSlot, 3> compareSlots;

    signalizer::AudioRingBuffer analysisBuffer;
    juce::AudioBuffer<float> analysisScratch { 2, 4096 };

    std::unique_ptr<signalizer::SpectrumAnalyzerDSP> spectrumAnalyzer;

    std::unique_ptr<signalizer::StandaloneAudioSetup> standaloneAudio;
    juce::String preferredSystemAudioDevice;
    std::atomic<bool> systemAudioStartAttempted { false };

    std::atomic<double> hostBpm { 0.0 };
    std::atomic<bool> hostBpmValid { false };
    std::atomic<double> effectiveBpm { 120.0 };
    std::atomic<double> currentSampleRate { 48000.0 };
    std::atomic<float> measuredRms { 0.0f };
    std::atomic<float> measuredPeak { 0.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SignalizerAudioProcessor)
};
