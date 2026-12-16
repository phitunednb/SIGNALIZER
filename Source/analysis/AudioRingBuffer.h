// SPDX-License-Identifier: GPL-3.0-or-later
//
// SIGNALIZER - Copyright (C) 2026 PHITUNE
//
#pragma once

#include <juce_core/juce_core.h>

#include <vector>

namespace signalizer
{

/**
    Lock-free single-producer / single-consumer ring buffer for float audio.

    The audio thread writes the analyse block in processBlock(), the GUI thread
    reads it in a timer callback. juce::AbstractFifo does the index bookkeeping,
    so no lock and no allocation happens while the audio stream runs.
*/
class AudioRingBuffer
{
public:
    AudioRingBuffer (int capacityInFrames = 1 << 17, int numChannels = 2)
        : fifo (capacityInFrames),
          channelCount (juce::jmax (1, numChannels)),
          storage ((size_t) capacityInFrames * (size_t) channelCount, 0.0f)
    {
    }

    int getNumChannels() const noexcept        { return channelCount; }
    int getCapacityInFrames() const noexcept   { return fifo.getTotalSize(); }
    int getNumReady() const noexcept           { return fifo.getNumReady(); }
    int getFreeSpace() const noexcept          { return fifo.getFreeSpace(); }

    void reset() noexcept                      { fifo.reset(); }

    /** Audio thread: copies planar channels into the buffer. Returns the frames written. */
    int write (const float* const* source, int sourceChannels, int numFrames) noexcept
    {
        if (source == nullptr || sourceChannels <= 0 || numFrames <= 0)
            return 0;

        const auto toWrite = juce::jmin (numFrames, fifo.getFreeSpace());

        if (toWrite <= 0)
            return 0;

        auto scope = fifo.write (toWrite);

        copyToStorage (scope.startIndex1, source, sourceChannels, 0, scope.blockSize1);
        copyToStorage (scope.startIndex2, source, sourceChannels, scope.blockSize1, scope.blockSize2);

        return scope.blockSize1 + scope.blockSize2;
    }

    /** GUI thread: copies planar channels out of the buffer. Returns the frames read. */
    int read (float* const* destination, int destinationChannels, int maxFrames) noexcept
    {
        if (destination == nullptr || destinationChannels <= 0 || maxFrames <= 0)
            return 0;

        auto scope = fifo.read (maxFrames);

        copyFromStorage (scope.startIndex1, destination, destinationChannels, 0, scope.blockSize1);
        copyFromStorage (scope.startIndex2, destination, destinationChannels, scope.blockSize1, scope.blockSize2);

        return scope.blockSize1 + scope.blockSize2;
    }

private:
    void copyToStorage (int startFrame, const float* const* source,
                        int sourceChannels, int sourceOffset, int count) noexcept
    {
        for (int i = 0; i < count; ++i)
        {
            auto* target = storage.data() + (size_t) (startFrame + i) * (size_t) channelCount;

            for (int channel = 0; channel < channelCount; ++channel)
                target[channel] = source[juce::jmin (channel, sourceChannels - 1)][sourceOffset + i];
        }
    }

    void copyFromStorage (int startFrame, float* const* destination,
                          int destinationChannels, int destinationOffset, int count) noexcept
    {
        for (int i = 0; i < count; ++i)
        {
            const auto* source = storage.data() + (size_t) (startFrame + i) * (size_t) channelCount;

            for (int channel = 0; channel < channelCount; ++channel)
                destination[juce::jmin (channel, destinationChannels - 1)][destinationOffset + i] = source[channel];
        }
    }

    juce::AbstractFifo fifo;
    int channelCount = 2;
    std::vector<float> storage;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioRingBuffer)
};

} // namespace signalizer
