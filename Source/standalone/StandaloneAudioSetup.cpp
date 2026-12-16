// SPDX-License-Identifier: GPL-3.0-or-later
//
// SIGNALIZER - Copyright (C) 2026 PHITUNE
//
#include "StandaloneAudioSetup.h"

namespace signalizer
{

StandaloneAudioSetup::~StandaloneAudioSetup()
{
    stop();
}

void StandaloneAudioSetup::start (const juce::String& preferredDeviceNameOrId)
{
    stop();

    preferredDevice = preferredDeviceNameOrId;

    if (! SystemAudioCapture::isCaptureSupported())
    {
        statusMessage = "system audio: not supported on this platform - "
                        "the audio input of the host is analysed instead";
        return;
    }

    capture = std::make_unique<SystemAudioCapture>();

    if (capture->start (preferredDevice))
    {
        statusMessage = capture->getStatusText();
        return;
    }

    statusMessage = "system audio: " + capture->getLastError()
                    + " - the audio input of the audio device is analysed instead";

    capture.reset();
}

void StandaloneAudioSetup::stop()
{
    if (capture != nullptr)
    {
        capture->stop();
        capture.reset();
    }

    statusMessage = "system audio: stopped";
}

bool StandaloneAudioSetup::isActive() const noexcept
{
    return capture != nullptr && capture->isRunning();
}

juce::String StandaloneAudioSetup::getStatusText() const
{
    return statusMessage;
}

} // namespace signalizer
