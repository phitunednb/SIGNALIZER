// SPDX-License-Identifier: GPL-3.0-or-later
//
// SIGNALIZER - Copyright (C) 2026 PHITUNE
//
#pragma once

#include <juce_core/juce_core.h>

#include "SystemAudioCapture.h"

#include <memory>

namespace signalizer
{

/**
    Owns the system audio loopback of the standalone app.

    The standalone version analyses what the computer plays, so no DAW audio
    is available. The processor asks this class for audio and mutes its own
    output while the loopback runs - otherwise the plugin would capture its
    own signal and build a feedback loop.
*/
class StandaloneAudioSetup
{
public:
    StandaloneAudioSetup() = default;
    ~StandaloneAudioSetup();

    void start (const juce::String& preferredDeviceNameOrId = {});
    void stop();

    bool isActive() const noexcept;
    bool shouldMuteOutput() const noexcept   { return isActive(); }

    juce::String getStatusText() const;

    SystemAudioCapture* getCapture() noexcept               { return capture.get(); }
    const SystemAudioCapture* getCapture() const noexcept   { return capture.get(); }

private:
    std::unique_ptr<SystemAudioCapture> capture;
    juce::String statusMessage { "system audio: not started" };
    juce::String preferredDevice;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StandaloneAudioSetup)
};

} // namespace signalizer
