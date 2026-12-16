// SPDX-License-Identifier: GPL-3.0-or-later
//
// SIGNALIZER - Copyright (C) 2026 PHITUNE
//
#pragma once

#include <juce_core/juce_core.h>

#include <atomic>
#include <memory>
#include <vector>

namespace signalizer
{

/**
    Captures the audio that the system plays (browser, media player, ...)
    without a manual cable route.

    - Windows: WASAPI loopback on the default render endpoint.
    - macOS:   CoreAudio input on a loopback driver (BlackHole, Loopback,
               Soundflower). The driver is picked by name; the user does not
               have to route anything.
    - other:   not supported, start() returns false with a message.

    The capture runs in its own thread and pushes interleaved stereo frames
    into an AbstractFifo. read() is called from the audio thread, so the
    hand-over is lock-free.
*/
class SystemAudioCapture
{
public:
    SystemAudioCapture();
    ~SystemAudioCapture();

    /** True when this platform has a capture backend. */
    static bool isCaptureSupported() noexcept;

    /** Opens the stream and starts the capture thread. Returns true when audio flows. */
    bool start (const juce::String& preferredDeviceNameOrId = {});
    void stop();

    bool isRunning() const noexcept            { return running.load (std::memory_order_relaxed); }

    juce::String getStatusText() const;
    juce::String getLastError() const;
    double getSourceSampleRate() const noexcept  { return sourceSampleRate.load (std::memory_order_relaxed); }
    int getSourceChannelCount() const noexcept   { return sourceChannelCount.load (std::memory_order_relaxed); }
    juce::int64 getDroppedFrameCount() const noexcept { return droppedFrames.load (std::memory_order_relaxed); }

    //== Audio thread ==========================================================
    /** Reads up to maxFrames stereo frames. Unread frames stay zero, the caller clears them. */
    int read (float* left, float* right, int maxFrames) noexcept;
    int getNumReady() const noexcept    { return fifo.getNumReady(); }
    void discardAll() noexcept          { fifo.reset(); }

    //== Capture thread ========================================================
    void pushInterleaved (const float* interleaved, int numFrames, int numChannels) noexcept;
    void pushSilence (int numFrames) noexcept;

private:
    class CaptureThread;
    friend class CaptureThread;

    void setStatus (const juce::String& newStatus);
    void setError (const juce::String& newError);

    // About 2.7 s at 48 kHz - enough slack for a slow GUI, small enough to stay cache friendly.
    static constexpr int fifoCapacityInFrames = 1 << 17;

    juce::AbstractFifo fifo;
    std::vector<float> fifoStorage;   // interleaved stereo

    mutable juce::CriticalSection statusLock;
    juce::String statusText { "system audio: idle" };
    juce::String errorText;
    juce::String preferredDevice;

    std::unique_ptr<CaptureThread> captureThread;
    juce::WaitableEvent startedSignal { false };

    std::atomic<bool> running { false };
    std::atomic<double> sourceSampleRate { 0.0 };
    std::atomic<int> sourceChannelCount { 0 };
    std::atomic<juce::int64> droppedFrames { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SystemAudioCapture)
};

} // namespace signalizer
