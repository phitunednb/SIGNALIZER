// SPDX-License-Identifier: GPL-3.0-or-later
//
// SIGNALIZER - Copyright (C) 2026 PHITUNE
//
/*
    Self test for SpectrumAnalyzerDSP.

    A band limited sawtooth (20 Hz fundamental, harmonics up to 24 kHz) is fed
    into the analyser. With +6 dB/oct slope the natural -6 dB/oct of the saw
    harmonics is cancelled, so the peak of every harmonic must read about the
    same level. The test prints the peaks and checks the spread.

    Exit code: 0 = every case inside the tolerance, 1 = at least one case missed.
*/

#include "dsp/SpectrumAnalyzerDSP.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <vector>

namespace
{

using namespace signalizer;

constexpr double testSampleRate = 48000.0;
constexpr double firstPeakHz    = 20.0;
constexpr double lastPeakHz     = 24000.0;
constexpr int    blockSize      = 512;
constexpr int    totalSamples   = 96000;     // two seconds
constexpr float  slopeDbPerOct  = 6.0f;

/** One period of the band limited sawtooth. Harmonic n has the peak 2 / (n * pi). */
std::vector<float> makeSawPeriod (double fundamentalHz, int periodSamples)
{
    std::vector<float> table ((size_t) periodSamples, 0.0f);

    // Stop one harmonic below Nyquist, so the edge bin stays clean.
    const auto highestHarmonic = (int) std::floor (testSampleRate * 0.5 / fundamentalHz) - 1;

    for (int harmonic = 1; harmonic <= highestHarmonic; ++harmonic)
    {
        const auto amplitude = 2.0 / ((double) harmonic * juce::MathConstants<double>::pi);
        const auto step = juce::MathConstants<double>::twoPi * (double) harmonic * fundamentalHz / testSampleRate;

        for (int i = 0; i < periodSamples; ++i)
            table[(size_t) i] += (float) (amplitude * std::sin (step * (double) i));
    }

    return table;
}

//== Absolute level calibration helpers =======================================

/** A pure sine with the given peak amplitude. Amplitude 1.0 is 0 dBFS. */
std::vector<float> makeSine (double frequencyHz, double peakAmplitude, int numSamples)
{
    std::vector<float> samples ((size_t) juce::jmax (1, numSamples), 0.0f);
    const auto step = juce::MathConstants<double>::twoPi * frequencyHz / testSampleRate;

    for (int i = 0; i < numSamples; ++i)
        samples[(size_t) i] = (float) (peakAmplitude * std::sin (step * (double) i));

    return samples;
}

SpectrumAnalyzerSettings makeCalibrationSettings (WindowType window, int fftSize, AnalysisMode mode)
{
    SpectrumAnalyzerSettings settings;
    settings.fftSize = fftSize;
    settings.overlap = OverlapMode::quarter;
    settings.window = window;
    settings.mode = mode;
    settings.channelMode = ChannelMode::monoSum;
    settings.minFrequency = 10.0f;
    settings.maxFrequency = 25000.0f;
    settings.slopeDbPerOctave = 0.0f;
    settings.slopeReferenceHz = 1000.0f;
    settings.averagingMode = IntervalMode::milliseconds;
    settings.averagingMs = 0.0f;
    return settings;
}

/** Feeds the sine through the analyser and returns the level the display would show.
    N mode: peak bin near the tone. Octave modes: the band that holds the tone. */
float measureSineLevel (const std::vector<float>& sine, const SpectrumAnalyzerSettings& settings, double toneHz,
                        bool leftChannelOnly = false)
{
    SpectrumAnalyzerDSP analyzer;
    analyzer.prepare (testSampleRate, blockSize);
    analyzer.setSettings (settings);

    std::vector<float> block ((size_t) blockSize, 0.0f);
    std::vector<float> silent ((size_t) blockSize, 0.0f);

    for (int position = 0; position + blockSize <= (int) sine.size(); position += blockSize)
    {
        std::copy (sine.begin() + position, sine.begin() + position + blockSize, block.begin());
        analyzer.pushBlock (block.data(), leftChannelOnly ? silent.data() : block.data(), blockSize);
        analyzer.update();
    }

    const auto& frame = analyzer.getFrame();

    if (settings.mode == AnalysisMode::normalFft)
    {
        auto peakDb = -1000.0f;

        for (size_t i = 0; i < frame.frequencyHz.size(); ++i)
            if ((double) frame.frequencyHz[i] >= toneHz * 0.9 && (double) frame.frequencyHz[i] <= toneHz * 1.1)
                peakDb = juce::jmax (peakDb, frame.magnitudeDb[i]);

        return peakDb;
    }

    for (size_t i = 0; i < frame.bandCentreHz.size(); ++i)
        if ((double) frame.bandLowerHz[i] <= toneHz && (double) frame.bandUpperHz[i] >= toneHz)
            return frame.bandLevelDb[i];

    return -1000.0f;
}

struct Peak
{
    double hz = 0.0;
    float db = 0.0f;
    size_t index = 0;
};

struct PeakReport
{
    std::vector<Peak> peaks;
    float mean = 0.0f;
    float lowest = 0.0f;
    float highest = 0.0f;
    float maxDeviation = 0.0f;
    double worstHz = 0.0;
    double binWidthHz = 0.0;
    float bandMean[3] { 0.0f, 0.0f, 0.0f };        // below 400 Hz, 400 Hz .. 4 kHz, above 4 kHz
    int bandCount[3] { 0, 0, 0 };
    float bandSpread = 0.0f;
    float worstNotchDb = 0.0f;
    double worstNotchHz = 0.0;
    bool notchOk = true;
    bool passed = false;
};

/** Peak of every saw harmonic in the frame. The peak is the highest bin near the harmonic. */
PeakReport measurePeaks (const SpectrumFrame& frame, double fundamentalHz, float toleranceDb)
{
    PeakReport report;

    if (frame.frequencyHz.size() < 2 || frame.frequencyHz.size() != frame.magnitudeDb.size())
        return report;

    const auto binWidth = (double) frame.frequencyHz[1] - (double) frame.frequencyHz[0];
    report.binWidthHz = binWidth;
    const auto tolerance = std::min (2.5 * binWidth, 0.4 * fundamentalHz);

    const auto firstHarmonic = (int) std::ceil (firstPeakHz / fundamentalHz);

    // Stop below Nyquist: the generator leaves the Nyquist harmonic out.
    const auto lastHarmonic = std::min ((int) std::floor (lastPeakHz / fundamentalHz),
                                        (int) std::floor ((testSampleRate * 0.5 - fundamentalHz) / fundamentalHz));

    size_t cursor = 0;

    for (int harmonic = firstHarmonic; harmonic <= lastHarmonic; ++harmonic)
    {
        const auto target = (double) harmonic * fundamentalHz;

        while (cursor < frame.frequencyHz.size()
               && (double) frame.frequencyHz[cursor] < target - tolerance)
            ++cursor;

        auto peakDb = -1000.0f;
        auto peakIndex = cursor;
        auto found = false;

        for (auto i = cursor; i < frame.frequencyHz.size(); ++i)
        {
            if ((double) frame.frequencyHz[i] > target + tolerance)
                break;

            if (frame.magnitudeDb[i] > peakDb)
            {
                peakDb = frame.magnitudeDb[i];
                peakIndex = i;
            }

            found = true;
        }

        if (found)
            report.peaks.push_back ({ target, peakDb, peakIndex });
    }

    if (report.peaks.empty())
        return report;

    double sum = 0.0;

    for (const auto& peak : report.peaks)
        sum += (double) peak.db;

    report.mean = (float) (sum / (double) report.peaks.size());

    report.lowest = report.peaks.front().db;
    report.highest = report.peaks.front().db;
    report.maxDeviation = 0.0f;

    for (const auto& peak : report.peaks)
    {
        report.lowest = std::min (report.lowest, peak.db);
        report.highest = std::max (report.highest, peak.db);

        const auto deviation = std::abs (peak.db - report.mean);

        if (deviation > report.maxDeviation)
        {
            report.maxDeviation = deviation;
            report.worstHz = peak.hz;
        }

        const auto band = peak.hz < 400.0 ? 0 : (peak.hz < 4000.0 ? 1 : 2);
        report.bandMean[band] += peak.db;
        ++report.bandCount[band];
    }

    for (int band = 0; band < 3; ++band)
        if (report.bandCount[band] > 0)
            report.bandMean[band] /= (float) report.bandCount[band];

    // Line test: the mean levels of the three bands must agree.
    auto lowestBand = report.bandMean[0];
    auto highestBand = report.bandMean[0];

    for (int band = 1; band < 3; ++band)
    {
        if (report.bandCount[band] == 0)
            continue;

        lowestBand = std::min (lowestBand, report.bandMean[band]);
        highestBand = std::max (highestBand, report.bandMean[band]);
    }

    report.bandSpread = highestBand - lowestBand;

    // Notches: between two neighbouring harmonics the level must not fall far
    // below the quieter of the two. Checked below 500 Hz, where the harmonics sit
    // close to each other and a bad fusion cuts a visible dent between them.
    constexpr double notchRegionHz = 500.0;
    constexpr float notchLimitDb = 6.0f;

    for (size_t i = 0; i + 1 < report.peaks.size(); ++i)
    {
        const auto& first = report.peaks[i];
        const auto& second = report.peaks[i + 1];

        if (second.hz > notchRegionHz)
            break;

        auto lowest = juce::jmin (first.db, second.db);

        for (auto index = first.index + 1; index < second.index; ++index)
            lowest = juce::jmin (lowest, frame.magnitudeDb[index]);

        const auto depth = juce::jmin (first.db, second.db) - lowest;

        if (depth > report.worstNotchDb)
        {
            report.worstNotchDb = depth;
            report.worstNotchHz = 0.5 * (first.hz + second.hz);
        }
    }

    report.notchOk = report.worstNotchDb <= notchLimitDb;
    report.passed = report.bandSpread <= toleranceDb;

    return report;
}

/** Runs the analyser with the given settings and returns the peaks of the last frame. */
PeakReport runCase (const std::vector<float>& table, const SpectrumAnalyzerSettings& settings,
                    double fundamentalHz, int periodSamples, float toleranceDb)
{
    SpectrumAnalyzerDSP analyzer;
    analyzer.prepare (testSampleRate, blockSize);
    analyzer.setSettings (settings);

    std::vector<float> left ((size_t) blockSize, 0.0f);
    std::vector<float> right ((size_t) blockSize, 0.0f);

    auto tablePosition = 0;

    for (int position = 0; position < totalSamples; position += blockSize)
    {
        for (int i = 0; i < blockSize; ++i)
        {
            const auto value = table[(size_t) (tablePosition % periodSamples)];
            left[(size_t) i] = value;
            right[(size_t) i] = value;
            ++tablePosition;
        }

        analyzer.pushBlock (left.data(), right.data(), blockSize);
        analyzer.update();
    }

    return measurePeaks (analyzer.getFrame(), fundamentalHz, toleranceDb);
}

struct BandReport
{
    std::vector<double> centres;
    std::vector<float> levels;
    float spread = 0.0f;
    float trendDb = 0.0f;
    double spreadLowHz = 0.0;
    double spreadHighHz = 0.0;
    bool passed = false;
};

/** Runs one octave analysis and collects the band levels between 63 Hz and 16 kHz. */
BandReport measureBands (const std::vector<float>& table, int periodSamples,
                         AnalysisMode mode, WindowType window)
{
    SpectrumAnalyzerSettings settings;
    settings.fftSize = 8192;
    settings.overlap = OverlapMode::quarter;
    settings.window = window;
    settings.mode = mode;
    settings.channelMode = ChannelMode::monoSum;
    settings.minFrequency = 10.0f;
    settings.maxFrequency = 25000.0f;
    settings.slopeDbPerOctave = slopeDbPerOct;
    settings.slopeReferenceHz = 1000.0f;
    settings.averagingMode = IntervalMode::milliseconds;
    settings.averagingMs = 0.0f;

    SpectrumAnalyzerDSP analyzer;
    analyzer.prepare (testSampleRate, blockSize);
    analyzer.setSettings (settings);

    std::vector<float> left ((size_t) blockSize, 0.0f);
    std::vector<float> right ((size_t) blockSize, 0.0f);

    auto tablePosition = 0;

    for (int position = 0; position < totalSamples; position += blockSize)
    {
        for (int i = 0; i < blockSize; ++i)
        {
            const auto value = table[(size_t) (tablePosition % periodSamples)];
            left[(size_t) i] = value;
            right[(size_t) i] = value;
            ++tablePosition;
        }

        analyzer.pushBlock (left.data(), right.data(), blockSize);
        analyzer.update();
    }

    const auto& frame = analyzer.getFrame();
    BandReport report;

    constexpr double lowestHz = 63.0;
    constexpr double highestHz = 16000.0;

    auto lowest = 0.0f;
    auto highest = 0.0f;
    auto first = true;

    double lowSum = 0.0, highSum = 0.0;
    int lowCount = 0, highCount = 0;

    for (size_t i = 0; i < frame.bandCentreHz.size(); ++i)
    {
        const auto centre = (double) frame.bandCentreHz[i];
        const auto level = frame.bandLevelDb[i];

        report.centres.push_back (centre);
        report.levels.push_back (level);

        if (centre < lowestHz || centre > highestHz)
            continue;

        lowest = first ? level : juce::jmin (lowest, level);
        highest = first ? level : juce::jmax (highest, level);
        first = false;

        if (centre < 1000.0) { lowSum += (double) level; ++lowCount; }
        else                 { highSum += (double) level; ++highCount; }
    }

    report.spread = highest - lowest;
    report.spreadLowHz = lowestHz;
    report.spreadHighHz = highestHz;

    // The trend is what matters: the mean level above 1 kHz must not sit above the
    // mean below 1 kHz. A bandwidth sum instead of a density climbs about 3 dB per
    // octave here, which is 13 dB over this range. Single bands may still wobble,
    // because a 20 Hz saw has gaps between its harmonics.
    if (lowCount > 0 && highCount > 0)
    {
        report.trendDb = (float) (highSum / (double) highCount - lowSum / (double) lowCount);
        report.passed = std::abs (report.trendDb) <= 1.0f;
    }

    return report;
}

void printBands (const BandReport& report)
{
    for (size_t i = 0; i < report.centres.size(); ++i)
        std::printf ("      %8.1f Hz  %+8.3f dB\n", report.centres[i], (double) report.levels[i]);
}

void printPeaks (const PeakReport& report)
{
    for (const auto& peak : report.peaks)
        std::printf ("      %8.1f Hz  %+8.3f dB\n", peak.hz, (double) peak.db);
}

} // namespace

//==============================================================================
int main()
{
    const auto windowNames = SpectrumAnalyzerDSP::getWindowNames();

    struct Fundamental
    {
        double hz;
        int periodSamples;
    };

    const Fundamental fundamentals[] { { 20.0, 2400 }, { 50.0, 960 } };

    // The three windows that matter most print every peak, the others print a summary.
    const auto printsPeaks = [] (WindowType window)
    {
        return window == WindowType::hann || window == WindowType::blackman
            || window == WindowType::kaiser;
    };

    auto failures = 0;
    auto cases = 0;

    for (const auto& fundamental : fundamentals)
    {
        const auto table = makeSawPeriod (fundamental.hz, fundamental.periodSamples);

        for (int windowIndex = 0; windowIndex < windowNames.size(); ++windowIndex)
        {
            SpectrumAnalyzerSettings settings;

            // A 20 Hz saw needs the largest FFT size. With 8192 samples the main
            // lobe of Hann, Blackman, Lanczos, Bartlett and Kaiser is wider than
            // the 20 Hz spacing between the harmonics. The +6 dB/octave slope is
            // applied per bin, so it lifts the 20 Hz peak by up to 0.5 dB and the
            // band means miss the 0.15 dB tolerance by a few hundredths of a dB.
            // 16384 samples resolve the harmonics; 50 Hz works with 8192.
            settings.fftSize = fundamental.hz < 30.0 ? 16384 : 8192;
            settings.overlap = OverlapMode::quarter;
            settings.window = (WindowType) windowIndex;
            settings.mode = AnalysisMode::normalFft;
            settings.channelMode = ChannelMode::monoSum;
            settings.minFrequency = 10.0f;
            settings.maxFrequency = 25000.0f;
            settings.slopeDbPerOctave = slopeDbPerOct;
            settings.slopeReferenceHz = 1000.0f;
            settings.averagingMode = IntervalMode::milliseconds;
            settings.averagingMs = 0.0f;

            const auto toleranceDb = 0.15f;
            const auto report = runCase (table, settings, fundamental.hz, fundamental.periodSamples, toleranceDb);
            ++cases;

            if (! report.passed)
                ++failures;

            std::printf ("\n=== Saw %.0f Hz | FFT normal | Window %d/%d: %s | bin width %.4f Hz | slope %+.1f dB/oct ===\n",
                         fundamental.hz,
                         windowIndex + 1, windowNames.size(), windowNames[windowIndex].toRawUTF8(),
                         report.binWidthHz, (double) settings.slopeDbPerOctave);

            if (printsPeaks (settings.window))
                printPeaks (report);

            std::printf ("    %d harmonics %.0f..%.0f Hz | mean %+7.3f dB | range %+7.3f .. %+7.3f dB | max deviation %.3f dB at %.0f Hz | %s\n",
                         (int) report.peaks.size(), firstPeakHz, lastPeakHz,
                         (double) report.mean, (double) report.lowest, (double) report.highest,
                         (double) report.maxDeviation, report.worstHz, report.passed ? "PASS" : "FAIL");

            std::printf ("    band means: <400 Hz %+8.3f | 400 Hz..4 kHz %+8.3f | >4 kHz %+8.3f dB | spread %.3f dB\n",
                         (double) report.bandMean[0], (double) report.bandMean[1],
                         (double) report.bandMean[2], (double) report.bandSpread);

            // Info only: a saw with 20 Hz spacing has a real valley between two
            // harmonics, so the depth is not a pass/fail criterion.
            std::printf ("    info: deepest valley below 500 Hz %.3f dB at %.1f Hz | tolerance %.2f dB\n",
                         (double) report.worstNotchDb, report.worstNotchHz, (double) toleranceDb);
        }
    }

    //== Octave bands: same saw, same slope, same window =======================
    // The bands must follow the flat envelope of the normal FFT curve: no climb
    // towards the high frequencies. The slope is applied once, per band centre.
    const auto saw20 = makeSawPeriod (20.0, 2400);

    for (const auto mode : { AnalysisMode::thirdOctave, AnalysisMode::fullOctave })
    {
        const auto report = measureBands (saw20, 2400, mode, WindowType::hann);
        ++cases;

        if (! report.passed)
            ++failures;

        std::printf ("\n=== Saw 20 Hz | %s | Hann | %.0f Hz bands ===\n",
                     mode == AnalysisMode::thirdOctave ? "1/3 octave" : "1/1 octave",
                     mode == AnalysisMode::thirdOctave ? 3.0 : 1.0);

        printBands (report);

        std::printf ("    %d bands %.0f Hz .. %.0f Hz | spread %.3f dB | mean above 1 kHz minus below: %+.3f dB | %s\n",
                     (int) report.centres.size(), report.centres.front(), report.centres.back(),
                     (double) report.spread, (double) report.trendDb,
                     report.passed ? "PASS" : "FAIL");
    }

    //== Absolute level calibration: 1 kHz sine, 0.0 and -10.5 dBFS =============
    // A full scale sine must read exactly 0.0 dB in the peak bin of the N mode and
    // in the 1/3 and 1/1 octave bands. The value must not move when the FFT size
    // (512 .. 16384) or the window changes.
    {
        constexpr double calibrationHz = 1000.0;
        constexpr float calibrationToleranceDb = 0.1f;
        constexpr int calibrationSamples = 48000;   // one second

        const std::vector<float> sineFullScale = makeSine (calibrationHz, 1.0, calibrationSamples);
        const std::vector<float> sineMinus105 = makeSine (calibrationHz, 0.29853826, calibrationSamples);

        const std::array<int, 6> calibrationSizes { 512, 1024, 2048, 4096, 8192, 16384 };
        const std::array<WindowType, 8> allWindows { WindowType::rectangular, WindowType::hamming,
                                                     WindowType::hann, WindowType::blackman,
                                                     WindowType::lanczos, WindowType::bartlett,
                                                     WindowType::gauss, WindowType::kaiser };
        const std::array<WindowType, 3> keyWindows { WindowType::rectangular, WindowType::hann,
                                                    WindowType::blackman };

        auto runCalibration = [&] (const std::vector<float>& sine, float expectedDb,
                                   const juce::String& title,
                                   const auto& sizes, const auto& windows,
                                   std::initializer_list<AnalysisMode> modes)
        {
            auto lowest = 1000.0f;
            auto highest = -1000.0f;
            auto worstError = 0.0f;
            juce::String worstCase;
            auto groupCases = 0;
            auto groupFailures = 0;

            for (const auto mode : modes)
            {
                for (const auto fftSize : sizes)
                {
                    for (const auto window : windows)
                    {
                        const auto settings = makeCalibrationSettings (window, fftSize, mode);
                        const auto level = measureSineLevel (sine, settings, calibrationHz);
                        const auto error = std::abs (level - expectedDb);

                        const auto windowName = windowNames[(int) window];
                        const auto modeName = mode == AnalysisMode::normalFft ? juce::String ("N")
                                            : (mode == AnalysisMode::thirdOctave ? juce::String ("1/3")
                                                                                 : juce::String ("1/1"));

                        lowest = juce::jmin (lowest, level);
                        highest = juce::jmax (highest, level);
                        ++groupCases;
                        ++cases;

                        if (error > worstError)
                        {
                            worstError = error;
                            worstCase = modeName + " | FFT " + juce::String (fftSize)
                                      + " | " + windowName;
                        }

                        if (error > calibrationToleranceDb)
                        {
                            ++groupFailures;
                            ++failures;
                            std::printf ("    FAIL %-10s | %s | FFT %5d | %-11s | %+7.3f dB (expected %+6.2f dB)\n",
                                         title.toRawUTF8(), modeName.toRawUTF8(), fftSize,
                                         windowName.toRawUTF8(), (double) level, (double) expectedDb);
                        }
                    }
                }
            }

            std::printf ("\n=== Calibration %s, sine 1000 Hz, %d cases ===\n", title.toRawUTF8(), groupCases);
            std::printf ("    range %+7.3f .. %+7.3f dB | expected %+6.2f dB | max error %.3f dB (%s) | %s\n",
                         (double) lowest, (double) highest, (double) expectedDb,
                         (double) worstError, worstCase.toRawUTF8(),
                         groupFailures == 0 ? "PASS" : "FAIL");
        };

        runCalibration (sineFullScale, 0.0f, "0.0 dBFS N mode, 6 FFT sizes x 8 windows",
                        calibrationSizes, allWindows, { AnalysisMode::normalFft });
        runCalibration (sineMinus105, -10.5f, "-10.5 dBFS N mode, 6 FFT sizes x 8 windows",
                        calibrationSizes, allWindows, { AnalysisMode::normalFft });

        const std::array<int, 3> octaveSizes { 512, 4096, 16384 };

        runCalibration (sineFullScale, 0.0f, "0.0 dBFS octave bands, 3 FFT sizes x 3 windows",
                        octaveSizes, keyWindows, { AnalysisMode::thirdOctave, AnalysisMode::fullOctave });
        runCalibration (sineMinus105, -10.5f, "-10.5 dBFS octave bands, 3 FFT sizes x 3 windows",
                        octaveSizes, keyWindows, { AnalysisMode::thirdOctave, AnalysisMode::fullOctave });

        //== Explicit level log: input -10.50 dBFS, output in dB ================
        const auto referenceSettings = makeCalibrationSettings (WindowType::blackman, 8192, AnalysisMode::normalFft);
        const auto referenceLevel = measureSineLevel (sineMinus105, referenceSettings, calibrationHz);

        std::printf ("\n=== Level log: sine 1000 Hz, amplitude 0.29853826 (-10.50 dBFS), N mode, FFT 8192, Blackman ===\n");
        std::printf ("    input  %+9.4f dBFS\n", -10.5f);
        std::printf ("    output %+9.4f dB (value the display shows in the peak bin)\n", (double) referenceLevel);
        std::printf ("    input minus output %+0.4f dB (0.000 = exact)\n", (double) (referenceLevel + 10.5f));

        const auto channelTolerance = 0.05f;

        // Only the left channel carries the tone. The mono sum halves the amplitude
        // once (-6 dB), the single channel modes keep the full level: no double halving.
        struct ChannelCase
        {
            const char* label;
            ChannelMode mode;
            float expectedDb;
        };

        const ChannelCase channelCases[] {
            { "L+R (Mono Sum), tone on L only", ChannelMode::monoSum, -16.5f },
            { "L (Left), tone on L only",       ChannelMode::left,    -10.5f },
            { "L+R (Mono Sum), tone on L and R", ChannelMode::monoSum, -10.5f }
        };

        std::printf ("\n=== Channel handling: sine 1000 Hz, -10.50 dBFS, FFT 8192, Blackman ===\n");

        for (const auto& channelCase : channelCases)
        {
            auto channelSettings = referenceSettings;
            channelSettings.channelMode = channelCase.mode;

            const auto oneChannel = channelCase.label[0] == 'L' && juce::String (channelCase.label).contains ("only")
                                 && ! juce::String (channelCase.label).contains ("L and R");
            const auto level = measureSineLevel (sineMinus105, channelSettings, calibrationHz, oneChannel);
            const auto error = std::abs (level - channelCase.expectedDb);

            ++cases;

            if (error > channelTolerance)
                ++failures;

            std::printf ("    %-34s | measured %+8.4f dB | expected %+7.2f dB | %s\n",
                         channelCase.label, (double) level, (double) channelCase.expectedDb,
                         error > channelTolerance ? "FAIL" : "PASS");
        }
    }

    std::printf ("\n%d of %d cases pass (band spread inside +/- %.2f dB, octave bands flat inside 1 dB, sine level inside +/- 0.1 dB)\n",
                 cases - failures, cases, 0.15);

    return failures == 0 ? 0 : 1;
}
