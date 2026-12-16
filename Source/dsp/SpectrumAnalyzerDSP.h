// SPDX-License-Identifier: GPL-3.0-or-later
//
// SIGNALIZER - Copyright (C) 2026 PHITUNE
//
#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>
#include <juce_dsp/juce_dsp.h>

#include <array>
#include <atomic>
#include <memory>
#include <vector>

namespace signalizer
{

//==============================================================================
/** Zero padding factor of the analysis FFT: the spectrum is sampled at 1/8 of a
    bin. The canvas uses the same factor for its display smoothing. */
inline constexpr int zeroPadding = 8;

//==============================================================================
enum class WindowType
{
    rectangular = 0,
    hamming,
    hann,
    blackman,
    lanczos,
    bartlett,
    gauss,
    kaiser
};

/** Overlap of the analysis frames. 0 %, 50 %, 75 %, 87.5 %, 93.75 %. */
enum class OverlapMode
{
    none = 0,     // hop = fft size
    half,         // hop = 1/2
    quarter,      // hop = 1/4
    eighth,       // hop = 1/8
    sixteenth     // hop = 1/16
};

enum class AnalysisMode
{
    normalFft = 0,
    thirdOctave,
    fullOctave
};

enum class ChannelMode
{
    monoSum = 0,   // L + R
    left,
    right
};

/** How a timing value is chosen: in milliseconds, or as a note value at the host tempo. */
enum class IntervalMode
{
    milliseconds = 0,
    noteValue
};

//==============================================================================
/** One analysis result. Written on the consumer (message) thread. */
struct SpectrumFrame
{
    int sequence = 0;
    double sampleRate = 0.0;
    AnalysisMode mode = AnalysisMode::normalFft;
    WindowType window = WindowType::hann;
    int fftSize = 0;
    float minFrequency = 10.0f;
    float maxFrequency = 25000.0f;

    // Normal FFT output.
    std::vector<float> frequencyHz;
    std::vector<float> magnitudeDb;

    // Octave output.
    std::vector<float> bandCentreHz;
    std::vector<float> bandLowerHz;
    std::vector<float> bandUpperHz;
    std::vector<float> bandLevelDb;
    juce::StringArray bandLabels;

    void clear();
    bool hasBins() const noexcept   { return ! frequencyHz.empty(); }
    bool hasBands() const noexcept  { return ! bandCentreHz.empty(); }
};

//==============================================================================
struct SpectrumAnalyzerSettings
{
    int fftSize = 8192;
    OverlapMode overlap = OverlapMode::quarter;
    WindowType window = WindowType::hann;
    AnalysisMode mode = AnalysisMode::normalFft;
    ChannelMode channelMode = ChannelMode::monoSum;

    float minFrequency = 10.0f;
    float maxFrequency = 25000.0f;

    /** Tilt in dB per octave, -18 .. +18, zero at slopeReferenceHz. */
    float slopeDbPerOctave = 0.0f;
    float slopeReferenceHz = 1000.0f;

    /** Ballistics: exponential smoothing time. 0 ms = no smoothing. */
    IntervalMode averagingMode = IntervalMode::milliseconds;
    float averagingMs = 0.0f;
    int averagingNoteIndex = 3;   // note value table index, see getNoteValueNames()
};

//==============================================================================
/**
    Complete analysis engine: windowed FFT, octave bands, slope, ballistics and
    channel selection.

    Threading model
    ---------------
    - pushBlock() runs on the audio thread. It only copies into an AbstractFifo.
    - setSettings() and update() run on one consumer thread (the message thread).
    - update() drains the FIFO, computes at most one frame, and publishes it in
      getFrame(). No lock is needed: the FIFO is single-producer / single-consumer.
    - setHostTempo() is safe from any thread.

    A frame is computed only when at least one hop (overlap) has passed.
*/
class SpectrumAnalyzerDSP
{
public:
    SpectrumAnalyzerDSP();
    ~SpectrumAnalyzerDSP();

    void prepare (double newSampleRate, int maximumExpectedBlockSize);
    void reset();

    void setSettings (const SpectrumAnalyzerSettings& newSettings);
    SpectrumAnalyzerSettings getSettings() const;

    void setHostTempo (double bpm) noexcept;
    double getHostTempo() const noexcept;

    //== Audio thread ==========================================================
    void pushBlock (const float* left, const float* right, int numSamples) noexcept;
    void pushInterleaved (const float* interleaved, int numFrames, int numChannels) noexcept;

    //== Consumer thread =======================================================
    /** Computes a frame when enough new samples are waiting. Returns true on a new frame. */
    bool update();
    const SpectrumFrame& getFrame() const noexcept   { return frame; }

    double getSampleRate() const noexcept            { return sampleRate.load (std::memory_order_relaxed); }

    //== Tables for the user interface ========================================
    static const std::array<int, 6>& getSupportedFftSizes() noexcept;
    static juce::StringArray getFftSizeNames();
    static int getFftSizeIndex (int fftSize) noexcept;
    static int getFftSizeForIndex (int index) noexcept;

    static juce::StringArray getWindowNames();
    static juce::StringArray getOverlapNames();
    static juce::StringArray getAnalysisModeNames();
    static juce::StringArray getChannelModeNames();
    static juce::StringArray getNoteValueNames();
    static int getNumNoteValues() noexcept;
    static double getNoteValueSeconds (int index, double bpm) noexcept;

    static int getHopDivisor (OverlapMode overlap) noexcept;
    static int calculateHopSize (int fftSize, OverlapMode overlap) noexcept;

private:
    void applyPendingSettings();
    void ensureFftObjects();
    void rebuildWindows();
    void rebuildBands();

    void drainInput();
    void writeHistory (const float* mono, int numSamples) noexcept;
    void copyLatest (int numSamples, float* destination) const noexcept;
    float toMono (const float* stereo) const noexcept;

    void computeFftAmplitudes (const juce::dsp::FFT& fftObject, int fftSize,
                               const std::vector<float>& window, float coherentGain,
                               std::vector<float>& amplitudes);

    void computeNormalFrame (float smoothingAlpha);
    void computeBandFrame (float smoothingAlpha);

    void smoothInto (const std::vector<float>& input, std::vector<float>& state,
                     std::vector<float>& output, float smoothingAlpha);

    int getComputeThresholdSamples() const;
    int getRequiredHistorySamples() const;
    float getAveragingCoefficient (double elapsedSeconds) const;
    float getSlopeDb (double frequencyHz) const;
    double resolveIntervalSeconds (IntervalMode mode, float milliseconds, int noteIndex) const;

    struct Band
    {
        double centre = 1000.0;
        double lower = 900.0;
        double upper = 1100.0;
    };

    std::atomic<double> sampleRate { 0.0 };
    std::atomic<double> hostBpm { 120.0 };

    SpectrumAnalyzerSettings pendingSettings, settings;
    std::atomic<bool> settingsChanged { true };
    /** Guards pendingSettings: the audio thread, prepareToPlay and the message thread may write. */
    mutable juce::SpinLock settingsLock;
    /** Guards the rebuild of FFT objects, windows and bands, so nobody sees half of it. */
    juce::SpinLock rebuildLock;

    //== Audio thread input ====================================================
    juce::AbstractFifo inputFifo;
    std::vector<float> inputStorage;

    //== Consumer thread state =================================================
    std::vector<float> monoScratch;
    std::vector<float> history;
    int historyWritePos = 0;
    int historyFillSamples = 0;
    int samplesSinceCompute = 0;
    bool smoothingFresh = true;

    std::vector<float> fftScratch;

    std::unique_ptr<juce::dsp::FFT> mainFft;
    int mainFftOrder = 0;

    std::vector<float> mainWindow;
    float mainWindowGain = 1.0f;
    float mainWindowEnbw = 1.0f;

    std::vector<float> magnitudes;
    std::vector<float> rawDb;
    std::vector<float> displayFrequencies, displayValues;
    std::vector<float> smoothingState, smoothedValues;
    std::vector<float> bandValues, bandSmoothingState, smoothedBands;

    std::vector<Band> bands;
    juce::StringArray bandLabels;

    SpectrumFrame frame;
    int frameSequence = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SpectrumAnalyzerDSP)
};

} // namespace signalizer
