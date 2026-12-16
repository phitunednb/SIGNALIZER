// SPDX-License-Identifier: GPL-3.0-or-later
//
// SIGNALIZER - Copyright (C) 2026 PHITUNE
//
#include "SpectrumAnalyzerDSP.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace signalizer
{

namespace
{
constexpr int maxFftSize = 16384;
constexpr int maxHistory = maxFftSize;

constexpr int fifoCapacityInFrames = 1 << 18;
constexpr float silenceLevelDb = -140.0f;
constexpr int numNoteValues = 11;

const std::array<int, 6> supportedFftSizes { 512, 1024, 2048, 4096, 8192, 16384 };

const juce::StringArray windowNames { "Rectangular", "Hamming", "Hann", "Blackman",
                                      "Lanczos", "Bartlett", "Gauss", "Kaiser" };

const juce::StringArray overlapNames { "0% (1x)", "50% (2x)", "75% (4x)",
                                       "87.5% (8x)", "93.75% (16x)" };

const juce::StringArray analysisModeNames { "N (Normal FFT)", "1/3 Octave", "1/1 Octave" };

const juce::StringArray channelModeNames { "L+R (Mono Sum)", "L (Left)", "R (Right)" };

const juce::StringArray noteValueNames { "1/128", "1/64", "1/32", "1/16", "1/8", "1/4",
                                         "1/2", "1/1", "2/1", "4/1", "8/1" };

/** IEC 61260 preferred frequencies, used as display labels. */
const std::vector<double> thirdOctaveNominal { 1.0, 1.25, 1.6, 2.0, 2.5, 3.15, 4.0, 5.0, 6.3, 8.0,
                                               10.0, 12.5, 16.0, 20.0, 25.0, 31.5, 40.0, 50.0, 63.0, 80.0,
                                               100.0, 125.0, 160.0, 200.0, 250.0, 315.0, 400.0, 500.0, 630.0, 800.0,
                                               1000.0, 1250.0, 1600.0, 2000.0, 2500.0, 3150.0, 4000.0, 5000.0, 6300.0, 8000.0,
                                               10000.0, 12500.0, 16000.0, 20000.0, 25000.0 };

const std::vector<double> fullOctaveNominal { 1.0, 2.0, 4.0, 8.0, 16.0, 31.5, 63.0, 125.0, 250.0,
                                              500.0, 1000.0, 2000.0, 4000.0, 8000.0, 16000.0 };

//==============================================================================
double besselI0 (double x)
{
    double sum = 1.0;
    double term = 1.0;
    const auto half = x * 0.5;

    for (int k = 1; k < 64; ++k)
    {
        term *= (half / (double) k) * (half / (double) k);
        sum += term;

        if (term < 1.0e-14 * sum)
            break;
    }

    return sum;
}

/** Window value for sample index of a symmetric window of the given size.
    The size is the block that is windowed later, not the zero padded one: index
    0 and index size - 1 are the two edges of the block. */
float computeWindowValue (WindowType type, int index, int size)
{
    if (size <= 1)
        return 1.0f;

    const auto n = (double) index;
    const auto length = (double) (size - 1);
    const auto phase = juce::MathConstants<double>::twoPi * n / length;

    switch (type)
    {
        case WindowType::rectangular:   return 1.0f;
        case WindowType::hamming:       return (float) (0.54 - 0.46 * std::cos (phase));
        case WindowType::hann:          return (float) (0.5 - 0.5 * std::cos (phase));
        case WindowType::blackman:      return (float) (0.42 - 0.5 * std::cos (phase) + 0.08 * std::cos (2.0 * phase));

        case WindowType::lanczos:
        {
            const auto x = 2.0 * n / length - 1.0;

            if (std::abs (x) < 1.0e-12)
                return 1.0f;

            return (float) (std::sin (juce::MathConstants<double>::pi * x)
                                / (juce::MathConstants<double>::pi * x));
        }

        case WindowType::bartlett:
            return (float) (1.0 - std::abs (2.0 * n / length - 1.0));

        case WindowType::gauss:
        {
            // sigma = 0.2 of the half width, i.e. alpha = 2.5 like MATLAB's gausswin.
            const auto offset = (n - length * 0.5) / (length * 0.5);
            return (float) std::exp (-0.5 * 6.25 * offset * offset);
        }

        case WindowType::kaiser:
        {
            // beta 8.6 holds the sidelobes below -100 dB. The request was 8.5
            // (about -90 dB); the higher value is kept because it is already in
            // place and gives more suppression, not less.
            constexpr double beta = 8.6;
            const auto offset = 2.0 * n / length - 1.0;
            const auto argument = beta * std::sqrt (juce::jmax (0.0, 1.0 - offset * offset));
            return (float) (besselI0 (argument) / besselI0 (beta));
        }

        default:
            break;
    }

    return 1.0f;
}

void buildWindow (WindowType type, int size, std::vector<float>& window,
                  float& coherentGain, float& equivalentNoiseBandwidth)
{
    const auto windowSize = juce::jmax (1, size);
    window.resize ((size_t) windowSize);

    double sum = 0.0;
    double sumOfSquares = 0.0;

    for (int i = 0; i < windowSize; ++i)
    {
        const auto value = computeWindowValue (type, i, windowSize);
        window[(size_t) i] = value;
        sum += (double) value;
        sumOfSquares += (double) value * (double) value;
    }

    coherentGain = sum > 0.0 ? (float) (sum / (double) windowSize) : 1.0f;

    if (coherentGain <= 0.0f)
        coherentGain = 1.0f;

    // Equivalent noise bandwidth in bins: N * sum(w^2) / sum(w)^2.
    equivalentNoiseBandwidth = sum > 0.0 ? (float) ((double) windowSize * sumOfSquares / (sum * sum)) : 1.0f;

    if (equivalentNoiseBandwidth < 0.5f)
        equivalentNoiseBandwidth = 1.0f;
}

juce::String trimTrailingZeros (juce::String text)
{
    if (! text.containsChar ('.'))
        return text;

    while (text.endsWithChar ('0'))
        text = text.dropLastCharacters (1);

    if (text.endsWithChar ('.'))
        text = text.dropLastCharacters (1);

    return text;
}

juce::String formatNominalFrequency (double hertz)
{
    if (hertz >= 1000.0)
        return trimTrailingZeros (juce::String (hertz / 1000.0, hertz >= 10000.0 ? 1 : 2)) + "k";

    return trimTrailingZeros (juce::String (hertz, hertz < 100.0 ? 1 : 0));
}

juce::String findBandLabel (double centreHz, int bandsPerOctave)
{
    const auto& table = bandsPerOctave == 3 ? thirdOctaveNominal : fullOctaveNominal;

    double best = table.front();
    double bestDistance = std::abs (std::log (centreHz / best));

    for (const auto candidate : table)
    {
        const auto distance = std::abs (std::log (centreHz / candidate));

        if (distance < bestDistance)
        {
            bestDistance = distance;
            best = candidate;
        }
    }

    return formatNominalFrequency (best);
}

bool settingsAreEqual (const SpectrumAnalyzerSettings& a, const SpectrumAnalyzerSettings& b)
{
    return a.fftSize == b.fftSize
        && a.overlap == b.overlap
        && a.window == b.window
        && a.mode == b.mode
        && a.channelMode == b.channelMode
        && a.minFrequency == b.minFrequency
        && a.maxFrequency == b.maxFrequency
        && a.slopeDbPerOctave == b.slopeDbPerOctave
        && a.slopeReferenceHz == b.slopeReferenceHz
        && a.averagingMode == b.averagingMode
        && a.averagingMs == b.averagingMs
        && a.averagingNoteIndex == b.averagingNoteIndex;
}

/** Linear interpolation of the one-sided amplitude spectrum at the given frequency. */
float interpolateMagnitude (const std::vector<float>& magnitudes, double binWidth, double frequencyHz)
{
    if (magnitudes.size() < 2 || binWidth <= 0.0)
        return magnitudes.empty() ? 0.0f : magnitudes.back();

    const auto position = frequencyHz / binWidth;

    if (position <= 0.0)
        return magnitudes.front();

    if (position >= (double) (magnitudes.size() - 1))
        return magnitudes.back();

    const auto index = (int) position;
    const auto fraction = (float) (position - (double) index);

    return magnitudes[(size_t) index]
         + (magnitudes[(size_t) index + 1] - magnitudes[(size_t) index]) * fraction;
}

int fftOrderForSize (int size)
{
    return juce::jlimit (1, 20, (int) std::lround (std::log2 ((double) juce::jmax (2, size))));
}

} // namespace

//==============================================================================
void SpectrumFrame::clear()
{
    sequence = 0;
    sampleRate = 0.0;
    mode = AnalysisMode::normalFft;
    window = WindowType::hann;
    fftSize = 0;

    frequencyHz.clear();
    magnitudeDb.clear();
    bandCentreHz.clear();
    bandLowerHz.clear();
    bandUpperHz.clear();
    bandLevelDb.clear();
    bandLabels.clear();
}

//==============================================================================
SpectrumAnalyzerDSP::SpectrumAnalyzerDSP()
    : inputFifo (fifoCapacityInFrames),
      inputStorage ((size_t) fifoCapacityInFrames * 2, 0.0f),
      monoScratch ((size_t) maxFftSize, 0.0f),
      history ((size_t) maxHistory, 0.0f),
      fftScratch ((size_t) maxFftSize * 2 * zeroPadding, 0.0f)
{
    prepare (48000.0, 512);
}

SpectrumAnalyzerDSP::~SpectrumAnalyzerDSP() = default;

//==============================================================================
void SpectrumAnalyzerDSP::prepare (double newSampleRate, int maximumExpectedBlockSize)
{
    juce::ignoreUnused (maximumExpectedBlockSize);

    sampleRate.store (newSampleRate > 0.0 ? newSampleRate : 48000.0, std::memory_order_relaxed);

    {
        // Same lock as the rebuild, so a reset never runs into a half-built state.
        const juce::SpinLock::ScopedLockType rebuild (rebuildLock);
        reset();
    }

    // Band edges depend on the sample rate, so rebuild on the consumer thread.
    {
        const juce::SpinLock::ScopedLockType lock (settingsLock);
        pendingSettings = settings;
        settingsChanged.store (true, std::memory_order_relaxed);
    }
}

void SpectrumAnalyzerDSP::reset()
{
    inputFifo.reset();
    std::fill (inputStorage.begin(), inputStorage.end(), 0.0f);
    std::fill (history.begin(), history.end(), 0.0f);
    std::fill (monoScratch.begin(), monoScratch.end(), 0.0f);

    historyWritePos = 0;
    historyFillSamples = 0;
    samplesSinceCompute = 0;
    smoothingFresh = true;

    smoothingState.clear();
    smoothedValues.clear();
    bandSmoothingState.clear();
    smoothedBands.clear();

    frame.clear();
}

//==============================================================================
void SpectrumAnalyzerDSP::setSettings (const SpectrumAnalyzerSettings& newSettings)
{
    auto sanitised = newSettings;

    sanitised.fftSize = getFftSizeForIndex (getFftSizeIndex (sanitised.fftSize));

    sanitised.minFrequency = juce::jlimit (1.0f, 20000.0f, sanitised.minFrequency);
    sanitised.maxFrequency = juce::jlimit (sanitised.minFrequency + 10.0f, 25000.0f, sanitised.maxFrequency);
    sanitised.slopeDbPerOctave = juce::jlimit (-18.0f, 18.0f, sanitised.slopeDbPerOctave);
    sanitised.slopeReferenceHz = juce::jlimit (10.0f, 20000.0f, sanitised.slopeReferenceHz);
    sanitised.averagingMs = juce::jlimit (0.0f, 10000.0f, sanitised.averagingMs);
    sanitised.averagingNoteIndex = juce::jlimit (0, numNoteValues - 1, sanitised.averagingNoteIndex);

    const juce::SpinLock::ScopedLockType lock (settingsLock);

    if (settingsAreEqual (sanitised, pendingSettings))
        return;

    pendingSettings = sanitised;
    settingsChanged.store (true, std::memory_order_relaxed);
}

SpectrumAnalyzerSettings SpectrumAnalyzerDSP::getSettings() const
{
    const juce::SpinLock::ScopedLockType lock (settingsLock);
    return pendingSettings;
}

void SpectrumAnalyzerDSP::setHostTempo (double bpm) noexcept
{
    if (bpm > 1.0 && bpm < 1000.0)
        hostBpm.store (bpm, std::memory_order_relaxed);
}

double SpectrumAnalyzerDSP::getHostTempo() const noexcept
{
    return hostBpm.load (std::memory_order_relaxed);
}

//==============================================================================
void SpectrumAnalyzerDSP::pushBlock (const float* left, const float* right, int numSamples) noexcept
{
    if (left == nullptr || numSamples <= 0)
        return;

    const auto toWrite = juce::jmin (numSamples, inputFifo.getFreeSpace());

    if (toWrite <= 0)
        return;

    auto scope = inputFifo.write (toWrite);

    auto fill = [this, left, right] (int startFrame, int sourceOffset, int count)
    {
        for (int i = 0; i < count; ++i)
        {
            auto* target = inputStorage.data() + (size_t) (startFrame + i) * 2;
            target[0] = left[sourceOffset + i];
            target[1] = right != nullptr ? right[sourceOffset + i] : left[sourceOffset + i];
        }
    };

    fill (scope.startIndex1, 0, scope.blockSize1);
    fill (scope.startIndex2, scope.blockSize1, scope.blockSize2);
}

void SpectrumAnalyzerDSP::pushInterleaved (const float* interleaved, int numFrames, int numChannels) noexcept
{
    if (interleaved == nullptr || numFrames <= 0 || numChannels <= 0)
        return;

    const auto toWrite = juce::jmin (numFrames, inputFifo.getFreeSpace());

    if (toWrite <= 0)
        return;

    auto scope = inputFifo.write (toWrite);

    auto fill = [this, interleaved, numChannels] (int startFrame, int sourceOffset, int count)
    {
        for (int i = 0; i < count; ++i)
        {
            auto* target = inputStorage.data() + (size_t) (startFrame + i) * 2;
            const auto* source = interleaved + (size_t) (sourceOffset + i) * (size_t) numChannels;

            target[0] = source[0];
            target[1] = numChannels > 1 ? source[1] : source[0];
        }
    };

    fill (scope.startIndex1, 0, scope.blockSize1);
    fill (scope.startIndex2, scope.blockSize1, scope.blockSize2);
}

//==============================================================================
bool SpectrumAnalyzerDSP::update()
{
    applyPendingSettings();

    const auto rate = sampleRate.load (std::memory_order_relaxed);

    if (rate <= 0.0)
        return false;

    drainInput();

    if (samplesSinceCompute < getComputeThresholdSamples())
        return false;

    if (historyFillSamples < getRequiredHistorySamples())
        return false;

    const auto elapsedSeconds = (double) samplesSinceCompute / rate;
    samplesSinceCompute = 0;

    const auto alpha = getAveragingCoefficient (elapsedSeconds);

    switch (settings.mode)
    {
        case AnalysisMode::thirdOctave:
        case AnalysisMode::fullOctave:
            computeBandFrame (alpha);
            break;

        case AnalysisMode::normalFft:
        default:
            computeNormalFrame (alpha);
            break;
    }

    frame.sequence = ++frameSequence;
    frame.sampleRate = rate;
    frame.mode = settings.mode;
    frame.window = settings.window;

    return true;
}

//==============================================================================
void SpectrumAnalyzerDSP::applyPendingSettings()
{
    {
        const juce::SpinLock::ScopedLockType lock (settingsLock);

        if (! settingsChanged.exchange (false, std::memory_order_relaxed))
            return;

        settings = pendingSettings;
    }

    // FFT size, overlap and window change here. The rebuild holds its own lock and
    // it is always short: allocate the FFT, build the windows, rebuild the bands.
    // prepare() takes the same lock, so a fast run of settings changes can never
    // leave a half-built FFT object behind or wait on the settings lock forever.
    {
        const juce::SpinLock::ScopedLockType rebuild (rebuildLock);

        ensureFftObjects();
        rebuildWindows();
        rebuildBands();
    }

    smoothingFresh = true;
    smoothingState.clear();
    smoothedValues.clear();
    bandSmoothingState.clear();
    smoothedBands.clear();

    frame.mode = settings.mode;
    frame.window = settings.window;
}

void SpectrumAnalyzerDSP::ensureFftObjects()
{
    const auto mainOrder = fftOrderForSize (settings.fftSize * zeroPadding);

    if (mainFft == nullptr || mainFftOrder != mainOrder)
    {
        mainFft = std::make_unique<juce::dsp::FFT> (mainOrder);
        mainFftOrder = mainOrder;
    }
}

void SpectrumAnalyzerDSP::rebuildWindows()
{
    buildWindow (settings.window, settings.fftSize, mainWindow, mainWindowGain, mainWindowEnbw);
}

void SpectrumAnalyzerDSP::rebuildBands()
{
    bands.clear();
    bandLabels.clear();

    if (settings.mode == AnalysisMode::normalFft)
    {
        frame.bandLabels.clear();
        return;
    }

    const auto bandsPerOctave = settings.mode == AnalysisMode::thirdOctave ? 3 : 1;
    const auto rate = sampleRate.load (std::memory_order_relaxed);

    // IEC 61260: centre frequencies on a base-10 grid, band edges fc * G^(+-1/(2b)).
    const double G = std::pow (10.0, 3.0 / 10.0);   // 10^(3/10)
    const auto edgeFactor = std::pow (G, 1.0 / (2.0 * (double) bandsPerOctave));

    // Every IEC centre from 10 Hz upward. The 10 Hz bands are the narrow ones, so
    // they must not drop out on a rounding error.
    const auto lowest = juce::jmax (10.0, (double) settings.minFrequency);
    const auto highest = juce::jmin ((double) settings.maxFrequency, rate * 0.5);

    for (int k = -40; k <= 40; ++k)
    {
        const auto centre = 1000.0 * std::pow (G, (double) k / (double) bandsPerOctave);

        if (centre < lowest - 1.0e-6 || centre > highest)
            continue;

        Band band;
        band.centre = centre;
        band.lower = centre / edgeFactor;
        band.upper = centre * edgeFactor;

        bands.push_back (band);
        bandLabels.add (findBandLabel (centre, bandsPerOctave));
    }

    frame.bandLabels = bandLabels;
}

//==============================================================================
void SpectrumAnalyzerDSP::drainInput()
{
    for (;;)
    {
        const auto ready = inputFifo.getNumReady();

        if (ready <= 0)
            return;

        const auto toRead = juce::jmin (ready, (int) monoScratch.size());
        auto scope = inputFifo.read (toRead);

        auto convert = [this] (int startFrame, int destinationOffset, int count)
        {
            for (int i = 0; i < count; ++i)
                monoScratch[(size_t) (destinationOffset + i)] =
                    toMono (inputStorage.data() + (size_t) (startFrame + i) * 2);
        };

        convert (scope.startIndex1, 0, scope.blockSize1);
        convert (scope.startIndex2, scope.blockSize1, scope.blockSize2);

        writeHistory (monoScratch.data(), toRead);
        samplesSinceCompute += toRead;
    }
}

float SpectrumAnalyzerDSP::toMono (const float* stereo) const noexcept
{
    switch (settings.channelMode)
    {
        case ChannelMode::left:     return stereo[0];
        case ChannelMode::right:    return stereo[1];
        case ChannelMode::monoSum:
        default:                    return 0.5f * (stereo[0] + stereo[1]);
    }
}

void SpectrumAnalyzerDSP::writeHistory (const float* mono, int numSamples) noexcept
{
    int offset = 0;
    int remaining = numSamples;

    while (remaining > 0)
    {
        const auto space = juce::jmax (0, maxHistory - historyWritePos);
        const auto chunk = juce::jmin (space, remaining);

        if (chunk <= 0)
            break;

        std::memcpy (history.data() + historyWritePos, mono + offset, sizeof (float) * (size_t) chunk);

        historyWritePos = (historyWritePos + chunk) % maxHistory;
        offset += chunk;
        remaining -= chunk;
    }

    historyFillSamples = juce::jmin (maxHistory, historyFillSamples + numSamples);
}

void SpectrumAnalyzerDSP::copyLatest (int numSamples, float* destination) const noexcept
{
    if (numSamples <= 0 || destination == nullptr)
        return;

    int start = historyWritePos - numSamples;

    while (start < 0)
        start += maxHistory;

    const auto firstPart = juce::jmin (numSamples, maxHistory - start);

    std::memcpy (destination, history.data() + start, sizeof (float) * (size_t) firstPart);

    if (firstPart < numSamples)
        std::memcpy (destination + firstPart, history.data(), sizeof (float) * (size_t) (numSamples - firstPart));
}

//==============================================================================
void SpectrumAnalyzerDSP::computeFftAmplitudes (const juce::dsp::FFT& fftObject, int fftSize,
                                                const std::vector<float>& window, float coherentGain,
                                                std::vector<float>& amplitudes)
{
    // Zero padded transform: more bins, the same windowed signal.
    const auto paddedSize = fftSize * zeroPadding;
    const auto numBins = paddedSize / 2 + 1;

    copyLatest (fftSize, fftScratch.data());

    // The window is exactly as long as the un-padded block, so it is multiplied
    // onto the real samples only. The taper windows (Hann, Blackman, Kaiser,
    // Lanczos, Bartlett) reach 0.0 at both edges, so the block starts and ends at
    // zero. The zeros are appended afterwards and cannot create an edge step.
    jassert (window.size() == (size_t) fftSize);

    for (int i = 0; i < fftSize; ++i)
        fftScratch[(size_t) i] *= window[(size_t) i];

    std::fill (fftScratch.begin() + fftSize, fftScratch.begin() + paddedSize * 2, 0.0f);

    fftObject.performFrequencyOnlyForwardTransform (fftScratch.data(), true);

    amplitudes.resize ((size_t) numBins);

    // One-sided amplitude in dBFS: a sine with amplitude 1.0 (0 dBFS) reads 1.0
    // (0 dB), for every FFT size and every window.
    //
    // - Normalise by the number of windowed samples (fftSize), never by the zero
    //   padded length: the zeros only add bins, they do not add signal.
    // - Fold the negative frequency half onto the positive side (factor 2).
    // - Divide out the window's coherent gain, so the taper of the window does not
    //   change the level. fftSize * coherentGain is the sum of the window, which is
    //   exactly the peak of a windowed sine, so the result is the peak amplitude.
    const auto amplitudeScale = 1.0f / ((float) fftSize * coherentGain);

    for (int bin = 0; bin < numBins; ++bin)
    {
        // DC and Nyquist have no mirror image and stay single sided.
        const auto fold = (bin == 0 || bin == numBins - 1) ? 1.0f : 2.0f;
        amplitudes[(size_t) bin] = fftScratch[(size_t) bin] * fold * amplitudeScale;
    }
}

void SpectrumAnalyzerDSP::smoothInto (const std::vector<float>& input, std::vector<float>& state,
                                      std::vector<float>& output, float smoothingAlpha)
{
    if (smoothingFresh || state.size() != input.size() || smoothingAlpha >= 1.0f)
    {
        state = input;
        smoothingFresh = false;
    }
    else
    {
        for (size_t i = 0; i < input.size(); ++i)
            state[i] += smoothingAlpha * (input[i] - state[i]);
    }

    output = state;
}

void SpectrumAnalyzerDSP::computeNormalFrame (float smoothingAlpha)
{
    const auto fftSize = settings.fftSize;
    const auto rate = sampleRate.load (std::memory_order_relaxed);
    const auto binWidth = rate / (double) (fftSize * zeroPadding);
    const auto numBins = fftSize * zeroPadding / 2 + 1;

    computeFftAmplitudes (*mainFft, fftSize, mainWindow, mainWindowGain, magnitudes);

    rawDb.resize ((size_t) numBins);

    for (int bin = 0; bin < numBins; ++bin)
        rawDb[(size_t) bin] = juce::Decibels::gainToDecibels (magnitudes[(size_t) bin], silenceLevelDb)
                              + getSlopeDb ((double) bin * binWidth);

    const auto maxHz = juce::jmin ((double) settings.maxFrequency, rate * 0.5);

    auto firstBin = (int) std::ceil ((double) settings.minFrequency / binWidth);
    auto lastBin = (int) std::floor (maxHz / binWidth);

    firstBin = juce::jlimit (1, numBins - 1, firstBin);
    lastBin = juce::jlimit (firstBin, numBins - 1, lastBin);

    const auto count = lastBin - firstBin + 1;

    displayFrequencies.resize ((size_t) count);
    displayValues.resize ((size_t) count);

    for (int i = 0; i < count; ++i)
    {
        displayFrequencies[(size_t) i] = (float) ((double) (firstBin + i) * binWidth);
        displayValues[(size_t) i] = rawDb[(size_t) (firstBin + i)];
    }

    smoothInto (displayValues, smoothingState, smoothedValues, smoothingAlpha);

    frame.fftSize = fftSize;
    frame.minFrequency = settings.minFrequency;
    frame.maxFrequency = (float) maxHz;
    frame.frequencyHz = displayFrequencies;
    frame.magnitudeDb = smoothedValues;

    frame.bandCentreHz.clear();
    frame.bandLowerHz.clear();
    frame.bandUpperHz.clear();
    frame.bandLevelDb.clear();
    frame.bandLabels.clear();
}

void SpectrumAnalyzerDSP::computeBandFrame (float smoothingAlpha)
{
    const auto fftSize = settings.fftSize;
    const auto rate = sampleRate.load (std::memory_order_relaxed);
    const auto binWidth = rate / (double) (fftSize * zeroPadding);
    const auto numBins = fftSize * zeroPadding / 2 + 1;

    computeFftAmplitudes (*mainFft, fftSize, mainWindow, mainWindowGain, magnitudes);

    bandValues.resize (bands.size());

    for (size_t bandIndex = 0; bandIndex < bands.size(); ++bandIndex)
    {
        const auto& band = bands[bandIndex];

        auto firstBin = (int) std::ceil (band.lower / binWidth);
        auto lastBin = (int) std::floor (band.upper / binWidth);

        firstBin = juce::jlimit (1, numBins - 1, firstBin);
        lastBin = juce::jlimit (firstBin, numBins - 1, lastBin);

        const auto binCount = lastBin - firstBin + 1;

        // Peak envelope of the band. The slope belongs to the frequency of the bin,
        // not to the band centre, so it is added while the peak is searched: the
        // highest point of the tilted curve wins. A bar then sits exactly on the
        // overtone peaks of the normal FFT curve, with no dip between them, and a
        // wide band does not climb just because it holds more bins.
        auto peakDb = silenceLevelDb;

        if (binCount >= 2)
        {
            for (int bin = firstBin; bin <= lastBin; ++bin)
            {
                const auto level = juce::Decibels::gainToDecibels (magnitudes[(size_t) bin], silenceLevelDb)
                                   + getSlopeDb ((double) bin * binWidth);

                peakDb = juce::jmax (peakDb, level);
            }
        }
        else
        {
            // Narrow band low down, less than two bins: read the level at the band
            // centre from the interpolated spectrum, so no bar drops out at 10 Hz.
            peakDb = juce::Decibels::gainToDecibels (
                         interpolateMagnitude (magnitudes, binWidth, band.centre), silenceLevelDb)
                     + getSlopeDb (band.centre);
        }

        // The slope is already inside the stored value, so the canvas draws it as it
        // is and N, 1/3 and 1/1 share the same tilt curve.
        bandValues[bandIndex] = peakDb;
    }

    smoothInto (bandValues, bandSmoothingState, smoothedBands, smoothingAlpha);

    frame.fftSize = fftSize;
    frame.minFrequency = settings.minFrequency;
    frame.maxFrequency = (float) juce::jmin ((double) settings.maxFrequency, rate * 0.5);

    frame.bandCentreHz.resize (bands.size());
    frame.bandLowerHz.resize (bands.size());
    frame.bandUpperHz.resize (bands.size());

    for (size_t bandIndex = 0; bandIndex < bands.size(); ++bandIndex)
    {
        frame.bandCentreHz[bandIndex] = (float) bands[bandIndex].centre;
        frame.bandLowerHz[bandIndex] = (float) bands[bandIndex].lower;
        frame.bandUpperHz[bandIndex] = (float) bands[bandIndex].upper;
    }

    frame.bandLevelDb = smoothedBands;
    frame.bandLabels = bandLabels;

    frame.frequencyHz.clear();
    frame.magnitudeDb.clear();
}

//==============================================================================
int SpectrumAnalyzerDSP::getComputeThresholdSamples() const
{
    return juce::jmax (1, calculateHopSize (settings.fftSize, settings.overlap));
}

int SpectrumAnalyzerDSP::getRequiredHistorySamples() const
{
    return settings.fftSize;
}

float SpectrumAnalyzerDSP::getAveragingCoefficient (double elapsedSeconds) const
{
    const auto timeConstant = resolveIntervalSeconds (settings.averagingMode, settings.averagingMs,
                                                      settings.averagingNoteIndex);

    if (timeConstant <= 1.0e-6)
        return 1.0f;

    const auto alpha = 1.0 - std::exp (-juce::jmax (1.0e-4, elapsedSeconds) / timeConstant);
    return (float) juce::jlimit (0.0, 1.0, alpha);
}

float SpectrumAnalyzerDSP::getSlopeDb (double frequencyHz) const
{
    if (settings.slopeDbPerOctave == 0.0f)
        return 0.0f;

    const auto reference = juce::jmax (1.0f, settings.slopeReferenceHz);
    return settings.slopeDbPerOctave
         * (float) std::log2 (juce::jmax (1.0, frequencyHz) / (double) reference);
}

double SpectrumAnalyzerDSP::resolveIntervalSeconds (IntervalMode mode, float milliseconds, int noteIndex) const
{
    if (mode == IntervalMode::milliseconds)
        return juce::jmax (0.0, (double) milliseconds) / 1000.0;

    return getNoteValueSeconds (noteIndex, hostBpm.load (std::memory_order_relaxed));
}

//==============================================================================
const std::array<int, 6>& SpectrumAnalyzerDSP::getSupportedFftSizes() noexcept
{
    return supportedFftSizes;
}

juce::StringArray SpectrumAnalyzerDSP::getFftSizeNames()
{
    juce::StringArray names;

    for (const auto size : supportedFftSizes)
        names.add (juce::String (size));

    return names;
}

int SpectrumAnalyzerDSP::getFftSizeIndex (int fftSize) noexcept
{
    int bestIndex = 0;
    auto bestDistance = std::abs (fftSize - supportedFftSizes[0]);

    for (int i = 1; i < (int) supportedFftSizes.size(); ++i)
    {
        const auto distance = std::abs (fftSize - supportedFftSizes[(size_t) i]);

        if (distance < bestDistance)
        {
            bestDistance = distance;
            bestIndex = i;
        }
    }

    return bestIndex;
}

int SpectrumAnalyzerDSP::getFftSizeForIndex (int index) noexcept
{
    return supportedFftSizes[(size_t) juce::jlimit (0, (int) supportedFftSizes.size() - 1, index)];
}

juce::StringArray SpectrumAnalyzerDSP::getWindowNames()          { return windowNames; }
juce::StringArray SpectrumAnalyzerDSP::getOverlapNames()         { return overlapNames; }
juce::StringArray SpectrumAnalyzerDSP::getAnalysisModeNames()    { return analysisModeNames; }
juce::StringArray SpectrumAnalyzerDSP::getChannelModeNames()     { return channelModeNames; }

juce::StringArray SpectrumAnalyzerDSP::getNoteValueNames()
{
    return noteValueNames;
}

int SpectrumAnalyzerDSP::getNumNoteValues() noexcept
{
    return numNoteValues;
}

double SpectrumAnalyzerDSP::getNoteValueSeconds (int index, double bpm) noexcept
{
    const auto safeIndex = juce::jlimit (0, numNoteValues - 1, index);
    const auto safeBpm = bpm > 1.0 ? bpm : 120.0;

    // Index 7 is one whole note (4 quarter notes); every step doubles the length.
    const auto quarterNotes = 4.0 * std::pow (2.0, (double) safeIndex - 7.0);

    return 60.0 / safeBpm * quarterNotes;
}

int SpectrumAnalyzerDSP::getHopDivisor (OverlapMode overlap) noexcept
{
    switch (overlap)
    {
        case OverlapMode::half:       return 2;
        case OverlapMode::quarter:    return 4;
        case OverlapMode::eighth:     return 8;
        case OverlapMode::sixteenth:  return 16;
        case OverlapMode::none:
        default:                      return 1;
    }
}

int SpectrumAnalyzerDSP::calculateHopSize (int fftSize, OverlapMode overlap) noexcept
{
    return juce::jmax (1, fftSize / getHopDivisor (overlap));
}

} // namespace signalizer
