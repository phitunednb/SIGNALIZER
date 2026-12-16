// SPDX-License-Identifier: GPL-3.0-or-later
//
// SIGNALIZER - Copyright (C) 2026 PHITUNE
//
#include "PluginProcessor.h"

#include "PluginEditor.h"

#include "gui/ManualLanguages.h"

#include <utility>

//==============================================================================
SignalizerAudioProcessor::SignalizerAudioProcessor()
    : juce::AudioProcessor (BusesProperties()
                                .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMETERS", createParameterLayout())
{
    inputGainDb = apvts.getRawParameterValue ("inputGainDb");
    displayGainDb = apvts.getRawParameterValue ("displayGainDb");
    fftSizeIndex = apvts.getRawParameterValue ("fftSize");
    windowTypeIndex = apvts.getRawParameterValue ("windowType");
    overlapIndex = apvts.getRawParameterValue ("overlap");
    analysisModeIndex = apvts.getRawParameterValue ("analysisMode");
    channelModeIndex = apvts.getRawParameterValue ("channelMode");
    slopeDbPerOctave = apvts.getRawParameterValue ("slopeDbPerOctave");
    averagingMs = apvts.getRawParameterValue ("averagingMs");
    averagingSynced = apvts.getRawParameterValue ("averagingSynced");
    averagingNoteIndex = apvts.getRawParameterValue ("averagingNote");
    bpmSync = apvts.getRawParameterValue ("bpmSync");
    manualBpm = apvts.getRawParameterValue ("manualBpm");
    freeze = apvts.getRawParameterValue ("freeze");
    dbRange = apvts.getRawParameterValue ("dbRange");
    mouseReadout = apvts.getRawParameterValue ("mouseReadout");
    referencePitch = apvts.getRawParameterValue ("referencePitch");
    noteNaming = apvts.getRawParameterValue ("noteNaming");
    outlineThickness = apvts.getRawParameterValue ("outlineThickness");

    jassert (inputGainDb != nullptr && displayGainDb != nullptr
             && fftSizeIndex != nullptr && windowTypeIndex != nullptr
             && overlapIndex != nullptr && analysisModeIndex != nullptr
             && channelModeIndex != nullptr && slopeDbPerOctave != nullptr
             && averagingMs != nullptr && averagingSynced != nullptr
             && averagingNoteIndex != nullptr
             && bpmSync != nullptr && manualBpm != nullptr && freeze != nullptr
             && dbRange != nullptr && mouseReadout != nullptr && referencePitch != nullptr
             && noteNaming != nullptr && outlineThickness != nullptr);

    spectrumAnalyzer = std::make_unique<signalizer::SpectrumAnalyzerDSP>();
}

SignalizerAudioProcessor::~SignalizerAudioProcessor()
{
    stopSystemAudioLoopback();
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout SignalizerAudioProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "inputGainDb", 1 }, "Input Gain",
        juce::NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB")));

    // Display Gain: moves only the drawn curve and the bars. The audio path never
    // reads this parameter, so the DAW signal stays bit for bit unchanged.
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "displayGainDb", 1 }, "Display Gain",
        juce::NormalisableRange<float> (-24.0f, 24.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB")));

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "fftSize", 1 }, "FFT Size",
        signalizer::SpectrumAnalyzerDSP::getFftSizeNames(), 4));

    // Window Type starts on Hann (index 2), same start as the reference analyser.
    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "windowType", 1 }, "Window Type",
        signalizer::SpectrumAnalyzerDSP::getWindowNames(), 2));

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "overlap", 1 }, "FFT Overlap",
        signalizer::SpectrumAnalyzerDSP::getOverlapNames(), 2));

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "analysisMode", 1 }, "Analysis Mode",
        signalizer::SpectrumAnalyzerDSP::getAnalysisModeNames(), 0));

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "channelMode", 1 }, "Channel",
        signalizer::SpectrumAnalyzerDSP::getChannelModeNames(), 0));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "slopeDbPerOctave", 1 }, "Slope",
        juce::NormalisableRange<float> (-18.0f, 18.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB/oct")));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "bpmSync", 1 }, "Sync to Host Tempo", true));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "manualBpm", 1 }, "Manual Tempo",
        juce::NormalisableRange<float> (20.0f, 300.0f, 0.01f, 0.35f), 120.0f,
        juce::AudioParameterFloatAttributes().withLabel ("BPM")));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "averagingMs", 1 }, "Averaging",
        juce::NormalisableRange<float> (0.0f, 10000.0f, 1.0f, 0.35f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("ms")));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "averagingSynced", 1 }, "Averaging Tempo Sync", false));

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "averagingNote", 1 }, "Averaging Note Value",
        signalizer::SpectrumAnalyzerDSP::getNoteValueNames(), 3));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "freeze", 1 }, "Freeze", false));

    // Fill and transparency settings, used later by the FFT and octave displays.
    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "fftFillEnabled", 1 }, "FFT Fill", true));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "fftFillOpacity", 1 }, "FFT Fill Opacity",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.35f));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "octaveFillEnabled", 1 }, "Octave Fill", true));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "octaveFillOpacity", 1 }, "Octave Fill Opacity",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.001f), 0.50f));

    // Display range: 30 ... 144 dB, the quick buttons use 96 dB (16 bit) and 144 dB (24 bit).
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "dbRange", 1 }, "Dynamic Range",
        juce::NormalisableRange<float> (30.0f, 144.0f, 0.1f), 96.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB")));

    // Hover readout above the analysis grid.
    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "mouseReadout", 1 }, "Mouse Readout", true));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "referencePitch", 1 }, "Reference Pitch A4",
        juce::NormalisableRange<float> (415.0f, 465.0f, 0.1f), 440.0f,
        juce::AudioParameterFloatAttributes().withLabel ("Hz")));

    // Line strength of the curves and of the octave bar outlines, in pixels.
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "outlineThickness", 1 }, "Outline Thickness",
        juce::NormalisableRange<float> (0.5f, 2.0f, 0.05f), 1.0f,
        juce::AudioParameterFloatAttributes().withLabel ("px")));

    // Octave numbering of the note readout.
    // 0 = International MIDI standard: middle C (MIDI 60) is C3, so 440 Hz reads A3.
    // 1 = Scientific pitch notation: 440 Hz reads A4.
    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "noteNaming", 1 }, "Note Octave Standard",
        juce::StringArray { "Int. MIDI (C3)", "Scientific (C4)" }, 0));

    // Compare curve colours, stored as 0xRRGGBB.
    const std::array<std::pair<const char*, int>, 3> compareColours {
        std::pair<const char*, int> { "compareColour1", 0x2e6f8e },
        std::pair<const char*, int> { "compareColour2", 0xb03a2e },
        std::pair<const char*, int> { "compareColour3", 0x5b8c5f }
    };

    for (const auto& [parameterID, defaultColour] : compareColours)
    {
        layout.add (std::make_unique<juce::AudioParameterInt> (
            juce::ParameterID { parameterID, 1 }, "Compare Colour",
            0, 0xffffff, defaultColour));
    }

    // Target curve: a guide line over the whole spectrum. Display only, the audio
    // path never reads these parameters.
    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "targetLineEnabled", 1 }, "Target Line", false));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "targetLineSlope", 1 }, "Target Slope",
        juce::NormalisableRange<float> (-6.0f, 30.0f, 0.1f), -4.5f,
        juce::AudioParameterFloatAttributes().withLabel ("dB/oct")));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "targetLineOffsetDb", 1 }, "Target Offset",
        juce::NormalisableRange<float> (-144.0f, 12.0f, 0.1f), -18.0f,
        juce::AudioParameterFloatAttributes().withLabel ("dB")));

    // Target line colour, stored as 0xRRGGBB.
    layout.add (std::make_unique<juce::AudioParameterInt> (
        juce::ParameterID { "targetLineColor", 1 }, "Target Colour",
        0, 0xffffff, 0xe67e22));

    // Language of the user manual. The MANUAL button searches the PDF of this
    // language and falls back to English.
    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { "manualLanguage", 1 }, "Manual Language",
        signalizer::ManualLanguages::getNames(), signalizer::ManualLanguages::getDefaultIndex()));

    return layout;
}

//==============================================================================
void SignalizerAudioProcessor::prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock)
{
    currentSampleRate.store (sampleRate > 0.0 ? sampleRate : 48000.0, std::memory_order_relaxed);

    analysisScratch.setSize (2, juce::jmax (32, maximumExpectedSamplesPerBlock), false, true, true);
    analysisBuffer.reset();

    spectrumAnalyzer->prepare (sampleRate, maximumExpectedSamplesPerBlock);
    syncSpectrumAnalyzerParameters();

    // Standalone: no DAW audio exists, so analyse what the system plays.
    // This runs once, before the audio stream starts.
    if (runsStandalone() && ! systemAudioStartAttempted.exchange (true))
        startSystemAudioLoopback (preferredSystemAudioDevice);
}

void SignalizerAudioProcessor::releaseResources()
{
    // The loopback capture stays open, so a device change does not need a new start.
}

bool SignalizerAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto input = layouts.getMainInputChannelSet();
    const auto output = layouts.getMainOutputChannelSet();

    const auto isMonoOrStereo = [] (const juce::AudioChannelSet& set)
    {
        return set == juce::AudioChannelSet::mono() || set == juce::AudioChannelSet::stereo();
    };

    return isMonoOrStereo (input) && isMonoOrStereo (output);
}

//==============================================================================
void SignalizerAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ignoreUnused (midiMessages);
    juce::ScopedNoDenormals noDenormals;

    const auto numSamples = buffer.getNumSamples();

    for (int channel = getTotalNumInputChannels(); channel < getTotalNumOutputChannels(); ++channel)
        buffer.clear (channel, 0, numSamples);

    if (numSamples <= 0)
        return;

    //== 1. DAW sync: read the tempo of the host ===============================
    double hostBpmFromPlayHead = 0.0;

    if (auto* head = getPlayHead())
        if (const auto position = head->getPosition())
            if (const auto tempo = position->getBpm())
                hostBpmFromPlayHead = *tempo;

    updateTempoState (hostBpmFromPlayHead);

    //== 2. Choose the source: system audio loopback or host audio ============
    const auto frames = juce::jmin (numSamples, analysisScratch.getNumSamples());

    if (frames <= 0)
        return;

    float* analysisLeft = analysisScratch.getWritePointer (0);
    float* analysisRight = analysisScratch.getWritePointer (1);

    auto* capture = getSystemAudioCapture();
    const bool loopbackActive = capture != nullptr && capture->isRunning();

    if (loopbackActive)
    {
        const auto captured = capture->read (analysisLeft, analysisRight, frames);

        if (captured < frames)
        {
            juce::FloatVectorOperations::clear (analysisLeft + captured, frames - captured);
            juce::FloatVectorOperations::clear (analysisRight + captured, frames - captured);
        }

        // Do not play the captured system audio back: that would feed the loopback.
        buffer.clear();
    }
    else
    {
        const auto* leftSource = buffer.getReadPointer (0);
        const auto* rightSource = buffer.getNumChannels() > 1 ? buffer.getReadPointer (1) : leftSource;

        juce::FloatVectorOperations::copy (analysisLeft, leftSource, frames);
        juce::FloatVectorOperations::copy (analysisRight, rightSource, frames);
    }

    //== 4. Metering, then hand the block to the GUI thread ===================
    const auto gain = juce::Decibels::decibelsToGain (inputGainDb->load());

    if (! juce::approximatelyEqual (gain, 1.0f))
    {
        juce::FloatVectorOperations::multiply (analysisLeft, gain, frames);
        juce::FloatVectorOperations::multiply (analysisRight, gain, frames);
    }

    //== 3. FFT engine: audio thread only copies into its lock-free input FIFO ==
    spectrumAnalyzer->setHostTempo (getEffectiveBpm());
    spectrumAnalyzer->pushBlock (analysisLeft, analysisRight, frames);

    double sumOfSquares = 0.0;

    for (int i = 0; i < frames; ++i)
        sumOfSquares += (double) analysisLeft[i] * (double) analysisLeft[i]
                      + (double) analysisRight[i] * (double) analysisRight[i];

    const auto leftRange = juce::FloatVectorOperations::findMinAndMax (analysisLeft, frames);
    const auto rightRange = juce::FloatVectorOperations::findMinAndMax (analysisRight, frames);

    const auto peak = juce::jmax (juce::jmax (std::abs (leftRange.getStart()), std::abs (leftRange.getEnd())),
                                  juce::jmax (std::abs (rightRange.getStart()), std::abs (rightRange.getEnd())));

    measuredRms.store ((float) std::sqrt (sumOfSquares / (double) (juce::jmax (1, frames) * 2)),
                       std::memory_order_relaxed);
    measuredPeak.store (peak, std::memory_order_relaxed);

    if (freeze->load() < 0.5f)
    {
        const float* planar[2] = { analysisLeft, analysisRight };
        analysisBuffer.write (planar, 2, frames);
    }
}

//==============================================================================
void SignalizerAudioProcessor::updateTempoState (double hostBpmFromPlayHead)
{
    const bool hostKnown = hostBpmFromPlayHead > 1.0;

    hostBpm.store (hostKnown ? hostBpmFromPlayHead : 0.0, std::memory_order_relaxed);
    hostBpmValid.store (hostKnown, std::memory_order_relaxed);

    const bool synced = bpmSync->load() > 0.5f && hostKnown;
    const auto bpm = synced ? hostBpmFromPlayHead : (double) manualBpm->load();

    effectiveBpm.store (bpm, std::memory_order_relaxed);
}

//==============================================================================
bool SignalizerAudioProcessor::isSyncedToHostTempo() const noexcept
{
    return isHostTempoKnown() && apvts.getRawParameterValue ("bpmSync")->load() > 0.5f;
}

double SignalizerAudioProcessor::getAveragingSeconds() const noexcept
{
    const auto settings = spectrumAnalyzer->getSettings();

    if (settings.averagingMode == signalizer::IntervalMode::noteValue)
        return signalizer::SpectrumAnalyzerDSP::getNoteValueSeconds (settings.averagingNoteIndex, getEffectiveBpm());

    return (double) settings.averagingMs / 1000.0;
}

double SignalizerAudioProcessor::getAveragingSamples() const noexcept
{
    return getAveragingSeconds() * currentSampleRate.load (std::memory_order_relaxed);
}

int SignalizerAudioProcessor::getFftSize() const noexcept
{
    return signalizer::SpectrumAnalyzerDSP::getFftSizeForIndex ((int) fftSizeIndex->load());
}

void SignalizerAudioProcessor::syncSpectrumAnalyzerParameters()
{
    using namespace signalizer;

    SpectrumAnalyzerSettings newSettings;

    newSettings.fftSize = SpectrumAnalyzerDSP::getFftSizeForIndex ((int) fftSizeIndex->load());
    newSettings.window = (WindowType) juce::jlimit (0, 7, (int) windowTypeIndex->load());
    newSettings.overlap = (OverlapMode) juce::jlimit (0, 4, (int) overlapIndex->load());
    newSettings.mode = (AnalysisMode) juce::jlimit (0, 2, (int) analysisModeIndex->load());
    newSettings.channelMode = (ChannelMode) juce::jlimit (0, 2, (int) channelModeIndex->load());

    newSettings.minFrequency = 10.0f;
    newSettings.maxFrequency = 25000.0f;
    newSettings.slopeDbPerOctave = slopeDbPerOctave->load();
    newSettings.slopeReferenceHz = 1000.0f;

    newSettings.averagingMode = averagingSynced->load() > 0.5f ? IntervalMode::noteValue
                                                              : IntervalMode::milliseconds;
    newSettings.averagingMs = averagingMs->load();
    newSettings.averagingNoteIndex = juce::jlimit (0, SpectrumAnalyzerDSP::getNumNoteValues() - 1,
                                                  (int) averagingNoteIndex->load());

    spectrumAnalyzer->setSettings (newSettings);
}

bool SignalizerAudioProcessor::isFrozen() const noexcept
{
    return freeze != nullptr && freeze->load() > 0.5f;
}

//==============================================================================
bool SignalizerAudioProcessor::runsStandalone() const noexcept
{
    return wrapperType == wrapperType_Standalone
        || juce::JUCEApplicationBase::isStandaloneApp();
}

void SignalizerAudioProcessor::startSystemAudioLoopback (const juce::String& preferredDeviceNameOrId)
{
    if (standaloneAudio == nullptr)
        standaloneAudio = std::make_unique<signalizer::StandaloneAudioSetup>();

    standaloneAudio->start (preferredDeviceNameOrId);
}

void SignalizerAudioProcessor::stopSystemAudioLoopback()
{
    if (standaloneAudio != nullptr)
        standaloneAudio->stop();
}

signalizer::SystemAudioCapture* SignalizerAudioProcessor::getSystemAudioCapture() noexcept
{
    return standaloneAudio != nullptr ? standaloneAudio->getCapture() : nullptr;
}

juce::String SignalizerAudioProcessor::getSystemAudioStatus() const
{
    if (standaloneAudio != nullptr)
        return standaloneAudio->getStatusText();

    return "plugin mode: analysing the DAW audio input";
}

//==============================================================================
void SignalizerAudioProcessor::handleCompareClick (int slot)
{
    if (! juce::isPositiveAndBelow (slot, 3))
        return;

    auto& snapshot = compareSlots[(size_t) slot];

    if (! snapshot.filled)
    {
        const auto& frame = spectrumAnalyzer->getFrame();

        if (frame.hasBins())
        {
            snapshot.window = frame.window;
            snapshot.frequencyHz = frame.frequencyHz;
            snapshot.magnitudeDb = frame.magnitudeDb;
        }
        else if (frame.hasBands())
        {
            snapshot.window = frame.window;
            snapshot.frequencyHz = frame.bandCentreHz;
            snapshot.magnitudeDb = frame.bandLevelDb;
        }
        else
        {
            return;   // nothing to store yet
        }

        snapshot.filled = true;
        snapshot.visible = true;
        return;
    }

    snapshot.visible = ! snapshot.visible;
}

void SignalizerAudioProcessor::clearCompareSnapshot (int slot)
{
    if (! juce::isPositiveAndBelow (slot, 3))
        return;

    auto& snapshot = compareSlots[(size_t) slot];
    snapshot.filled = false;
    snapshot.visible = false;
    snapshot.frequencyHz.clear();
    snapshot.magnitudeDb.clear();
}

const SignalizerAudioProcessor::CompareSlot& SignalizerAudioProcessor::getCompareSlot (int slot) const
{
    static const CompareSlot emptySlot;

    if (! juce::isPositiveAndBelow (slot, 3))
        return emptySlot;

    return compareSlots[(size_t) slot];
}

//==============================================================================
juce::AudioProcessorEditor* SignalizerAudioProcessor::createEditor()
{
    return new SignalizerAudioProcessorEditor (*this);
}

void SignalizerAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    const auto state = apvts.copyState();
    const std::unique_ptr<juce::XmlElement> xml (state.createXml());

    if (xml != nullptr)
        copyXmlToBinary (*xml, destData);
}

void SignalizerAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    const std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, sizeInBytes));

    if (xml != nullptr && xml->hasTagName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*xml));

    syncSpectrumAnalyzerParameters();
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SignalizerAudioProcessor();
}
