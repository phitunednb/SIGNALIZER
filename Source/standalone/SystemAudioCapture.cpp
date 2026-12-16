// SPDX-License-Identifier: GPL-3.0-or-later
//
// SIGNALIZER - Copyright (C) 2026 PHITUNE
//
#include "SystemAudioCapture.h"

#if JUCE_WINDOWS
    #include <windows.h>
    #include <mmdeviceapi.h>
    #include <audioclient.h>
    #include <ksmedia.h>
#elif JUCE_MAC
    #include <AudioToolbox/AudioToolbox.h>
    #include <AudioUnit/AudioUnit.h>
    #include <CoreAudio/CoreAudio.h>
    #include <CoreFoundation/CoreFoundation.h>
#endif

namespace signalizer
{

namespace
{
constexpr int maxFramesPerBlock = 8192;

#if JUCE_WINDOWS
//==============================================================================
template <typename Type>
class ComPtr
{
public:
    ComPtr() = default;
    ~ComPtr() { reset(); }

    Type* operator->() const noexcept        { return object; }
    Type* get() const noexcept               { return object; }
    Type** getAddressOf() noexcept           { return &object; }
    explicit operator bool() const noexcept  { return object != nullptr; }

    void adopt (Type* newObject) noexcept
    {
        reset();
        object = newObject;
    }

    void reset() noexcept
    {
        if (object != nullptr)
        {
            object->Release();
            object = nullptr;
        }
    }

private:
    Type* object = nullptr;

    JUCE_DECLARE_NON_COPYABLE (ComPtr)
};

juce::String describeHResult (HRESULT result)
{
    LPSTR messageBuffer = nullptr;
    const auto length = FormatMessageA (FORMAT_MESSAGE_ALLOCATE_BUFFER
                                            | FORMAT_MESSAGE_FROM_SYSTEM
                                            | FORMAT_MESSAGE_IGNORE_INSERTS,
                                        nullptr, (DWORD) result, 0,
                                        (LPSTR) &messageBuffer, 0, nullptr);

    juce::String message (messageBuffer != nullptr ? messageBuffer : "", (int) length);

    if (messageBuffer != nullptr)
        LocalFree (messageBuffer);

    message = message.trim();

    auto code = juce::String::toHexString ((int) result).paddedLeft ('0', 8);
    return message.isNotEmpty() ? code + " (" + message + ")" : code;
}

/** Describes the sample layout of a WASAPI mix format. */
struct StreamFormat
{
    int numChannels = 2;
    int bytesPerSample = 4;
    bool isFloat = true;

    void read (const WAVEFORMATEX& format) noexcept
    {
        numChannels = juce::jmax (1, (int) format.nChannels);
        bytesPerSample = juce::jmax (1, (int) format.wBitsPerSample / 8);
        isFloat = format.wFormatTag == WAVE_FORMAT_IEEE_FLOAT;

        if (format.wFormatTag == WAVE_FORMAT_EXTENSIBLE && format.cbSize >= 22)
        {
            const auto& extended = reinterpret_cast<const WAVEFORMATEXTENSIBLE&> (format);
            isFloat = IsEqualGUID (extended.SubFormat, KSDATAFORMAT_SUBTYPE_IEEE_FLOAT) != FALSE;
        }
    }

    /** Converts packed interleaved device samples to float. */
    void convertToFloat (const BYTE* source, int numFrames, float* destination) const noexcept
    {
        const auto total = (size_t) numFrames * (size_t) numChannels;

        if (isFloat && bytesPerSample == 4)
        {
            std::memcpy (destination, source, total * sizeof (float));
            return;
        }

        switch (bytesPerSample)
        {
            case 2:
            {
                const auto* samples = reinterpret_cast<const int16_t*> (source);

                for (size_t i = 0; i < total; ++i)
                    destination[i] = (float) samples[i] / 32768.0f;

                break;
            }

            case 3:
            {
                for (size_t i = 0; i < total; ++i)
                {
                    const auto* sample = source + i * 3;
                    uint32_t raw = (uint32_t) sample[0]
                                 | ((uint32_t) sample[1] << 8)
                                 | ((uint32_t) sample[2] << 16);

                    if ((raw & 0x800000u) != 0)
                        raw |= 0xff000000u;

                    destination[i] = (float) (int32_t) raw / 8388608.0f;
                }

                break;
            }

            case 4:
            {
                // 32 bit integer, and also 24 bit samples stored in a 32 bit container.
                const auto* samples = reinterpret_cast<const int32_t*> (source);

                for (size_t i = 0; i < total; ++i)
                    destination[i] = (float) ((double) samples[i] / 2147483648.0);

                break;
            }

            default:
                std::fill (destination, destination + total, 0.0f);
                break;
        }
    }
};
#endif // JUCE_WINDOWS

#if JUCE_MAC
//==============================================================================
juce::String cfStringToJuceString (CFStringRef text)
{
    if (text == nullptr)
        return {};

    const auto length = CFStringGetLength (text);
    const auto maxSize = CFStringGetMaximumSizeForEncoding (length, kCFStringEncodingUTF8) + 1;

    std::vector<char> buffer ((size_t) maxSize, 0);
    CFStringGetCString (text, buffer.data(), maxSize, kCFStringEncodingUTF8);

    return juce::String::fromUTF8 (buffer.data());
}

struct CoreAudioDevice
{
    AudioDeviceID id = 0;
    juce::String name;
    int inputChannels = 0;
};

int getInputChannelCount (AudioDeviceID deviceId)
{
    const AudioObjectPropertyAddress address { kAudioDevicePropertyStreamConfiguration,
                                               kAudioDevicePropertyScopeInput,
                                               kAudioObjectPropertyElementMain };

    UInt32 size = 0;

    if (AudioObjectGetPropertyDataSize (deviceId, &address, 0, nullptr, &size) != noErr || size == 0)
        return 0;

    juce::HeapBlock<char> storage (size);
    auto* list = reinterpret_cast<AudioBufferList*> (storage.getData());

    if (AudioObjectGetPropertyData (deviceId, &address, 0, nullptr, &size, list) != noErr)
        return 0;

    int channels = 0;

    for (UInt32 i = 0; i < list->mNumberBuffers; ++i)
        channels += (int) list->mBuffers[i].mNumberChannels;

    return channels;
}

juce::Array<CoreAudioDevice> enumerateInputDevices()
{
    juce::Array<CoreAudioDevice> result;

    const AudioObjectPropertyAddress address { kAudioHardwarePropertyDevices,
                                               kAudioObjectPropertyScopeGlobal,
                                               kAudioObjectPropertyElementMain };

    UInt32 size = 0;

    if (AudioObjectGetPropertyDataSize (kAudioObjectSystemObject, &address, 0, nullptr, &size) != noErr || size == 0)
        return result;

    std::vector<AudioDeviceID> ids ((size_t) (size / sizeof (AudioDeviceID)));

    if (AudioObjectGetPropertyData (kAudioObjectSystemObject, &address, 0, nullptr, &size, ids.data()) != noErr)
        return result;

    for (auto deviceId : ids)
    {
        const auto inputChannels = getInputChannelCount (deviceId);

        if (inputChannels <= 0)
            continue;

        CoreAudioDevice device;
        device.id = deviceId;
        device.inputChannels = inputChannels;

        const AudioObjectPropertyAddress nameAddress { kAudioObjectPropertyName,
                                                       kAudioObjectPropertyScopeGlobal,
                                                       kAudioObjectPropertyElementMain };

        CFStringRef name = nullptr;
        UInt32 nameSize = sizeof (name);

        if (AudioObjectGetPropertyData (deviceId, &nameAddress, 0, nullptr, &nameSize, &name) == noErr
            && name != nullptr)
        {
            device.name = cfStringToJuceString (name);
            CFRelease (name);
        }

        result.add (device);
    }

    return result;
}

AudioDeviceID getDefaultOutputDevice()
{
    const AudioObjectPropertyAddress address { kAudioHardwarePropertyDefaultOutputDevice,
                                               kAudioObjectPropertyScopeGlobal,
                                               kAudioObjectPropertyElementMain };

    AudioDeviceID deviceId = 0;
    UInt32 size = sizeof (deviceId);

    if (AudioObjectGetPropertyData (kAudioObjectSystemObject, &address, 0, nullptr, &size, &deviceId) != noErr)
        return 0;

    return deviceId;
}

/** Picks the device that carries the system audio. No manual routing needed. */
CoreAudioDevice findSystemAudioDevice (const juce::String& preferred)
{
    const auto devices = enumerateInputDevices();

    if (preferred.isNotEmpty())
        for (const auto& device : devices)
            if (device.name.containsIgnoreCase (preferred))
                return device;

    // Common virtual loopback drivers, in order of preference.
    const juce::StringArray loopbackDriverNames { "BlackHole", "Loopback Audio", "Soundflower", "Existential" };

    for (const auto& driverName : loopbackDriverNames)
        for (const auto& device : devices)
            if (device.name.containsIgnoreCase (driverName))
                return device;

    // Last resort: the output device itself, if it exposes an input stream.
    const auto defaultOutput = getDefaultOutputDevice();

    if (defaultOutput != 0)
        for (const auto& device : devices)
            if (device.id == defaultOutput)
                return device;

    return {};
}
#endif // JUCE_MAC

} // namespace

//==============================================================================
class SystemAudioCapture::CaptureThread final : public juce::Thread
{
public:
    explicit CaptureThread (SystemAudioCapture& ownerToUse)
        : juce::Thread ("SIGNALIZER system audio capture"),
          owner (ownerToUse)
    {
    }

    ~CaptureThread() override
    {
        stopThread (3000);
    }

    void run() override;

#if JUCE_WINDOWS
    bool openStream();
    bool pumpStream();
    void closeStream();

    ComPtr<IMMDeviceEnumerator> enumerator;
    ComPtr<IAudioClient> audioClient;
    ComPtr<IAudioCaptureClient> captureClient;
    WAVEFORMATEX* mixFormat = nullptr;
    HANDLE wakeEvent = nullptr;
    StreamFormat streamFormat;
    bool eventDriven = false;
    std::vector<float> conversionBuffer;

#elif JUCE_MAC
    bool openStream();
    void closeStream();
    static OSStatus inputCallback (void* reference,
                                   AudioUnitRenderActionFlags*,
                                   const AudioTimeStamp*,
                                   UInt32,
                                   UInt32 numFrames,
                                   AudioBufferList*);
    OSStatus handleInput (UInt32 numFrames);

    AudioUnit audioUnit = nullptr;
    int numChannels = 2;
    std::vector<float> captureBuffer;
    CoreAudioDevice device;
#endif

private:
    SystemAudioCapture& owner;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CaptureThread)
};

//==============================================================================
#if JUCE_WINDOWS
void SystemAudioCapture::CaptureThread::run()
{
    const auto comResult = CoInitializeEx (nullptr, COINIT_MULTITHREADED);
    const bool comInitialised = SUCCEEDED (comResult);

    if (! comInitialised && comResult != RPC_E_CHANGED_MODE)
    {
        owner.setError ("COM could not be started: " + describeHResult (comResult));
        owner.startedSignal.signal();
        return;
    }

    if (openStream())
    {
        owner.running = true;
        owner.startedSignal.signal();

        while (! threadShouldExit())
            if (! pumpStream())
                break;

        closeStream();
    }
    else
    {
        closeStream();
        owner.startedSignal.signal();
    }

    owner.running = false;

    if (comInitialised)
        CoUninitialize();
}

bool SystemAudioCapture::CaptureThread::openStream()
{
    auto fail = [this] (const juce::String& step, HRESULT result)
    {
        owner.setError (step + " failed: " + describeHResult (result));
        return false;
    };

    auto createEnumerator = [this]()
    {
        return CoCreateInstance (__uuidof (MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                 IID_PPV_ARGS (enumerator.getAddressOf()));
    };

    auto result = createEnumerator();

    if (FAILED (result))
        return fail ("Creating the audio device enumerator", result);

    ComPtr<IMMDevice> device;

    // Optional: a specific render endpoint, given by its device id or a suffix of it.
    if (owner.preferredDevice.isNotEmpty())
    {
        ComPtr<IMMDeviceCollection> collection;

        if (SUCCEEDED (enumerator->EnumAudioEndpoints (eRender, DEVICE_STATE_ACTIVE,
                                                       collection.getAddressOf())))
        {
            UINT count = 0;

            if (SUCCEEDED (collection->GetCount (&count)))
            {
                for (UINT i = 0; i < count; ++i)
                {
                    ComPtr<IMMDevice> candidate;

                    if (FAILED (collection->Item (i, candidate.getAddressOf())))
                        continue;

                    LPWSTR nativeId = nullptr;

                    if (FAILED (candidate->GetId (&nativeId)) || nativeId == nullptr)
                        continue;

                    const juce::String deviceId (nativeId);
                    CoTaskMemFree (nativeId);

                    if (deviceId == owner.preferredDevice || deviceId.endsWith (owner.preferredDevice))
                    {
                        device.adopt (candidate.get());
                        break;
                    }
                }
            }
        }
    }

    if (! device)
    {
        result = enumerator->GetDefaultAudioEndpoint (eRender, eConsole, device.getAddressOf());

        if (FAILED (result))
            return fail ("Finding the default playback device", result);
    }

    auto activateClient = [this, &device]()
    {
        audioClient.reset();
        return device->Activate (__uuidof (IAudioClient), CLSCTX_ALL, nullptr,
                                 reinterpret_cast<void**> (audioClient.getAddressOf()));
    };

    result = activateClient();

    if (FAILED (result))
        return fail ("Starting the audio client", result);

    if (mixFormat == nullptr)
        result = audioClient->GetMixFormat (&mixFormat);

    if (FAILED (result) || mixFormat == nullptr)
        return fail ("Reading the mix format", result);

    streamFormat.read (*mixFormat);

    if (streamFormat.isFloat && streamFormat.bytesPerSample != 4)
        return fail ("Unsupported sample layout", E_FAIL);

    wakeEvent = CreateEventW (nullptr, FALSE, FALSE, nullptr);

    if (wakeEvent == nullptr)
        return fail ("Creating the capture event", HRESULT_FROM_WIN32 (GetLastError()));

    // Loopback capture reproduces exactly what the render endpoint plays.
    const auto eventDrivenFlags = AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_EVENTCALLBACK;

    result = audioClient->Initialize (AUDCLNT_SHAREMODE_SHARED, eventDrivenFlags,
                                      0, 0, mixFormat, nullptr);

    if (SUCCEEDED (result))
    {
        result = audioClient->SetEventHandle (wakeEvent);
        eventDriven = SUCCEEDED (result);
    }

    if (FAILED (result))
    {
        // Older Windows versions reject event driven loopback: poll the client instead.
        result = activateClient();

        if (FAILED (result))
            return fail ("Starting the audio client", result);

        result = audioClient->Initialize (AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK,
                                          0, 0, mixFormat, nullptr);

        eventDriven = false;

        if (FAILED (result))
            return fail ("Opening the loopback stream", result);
    }

    result = audioClient->GetService (__uuidof (IAudioCaptureClient),
                                      reinterpret_cast<void**> (captureClient.getAddressOf()));

    if (FAILED (result))
        return fail ("Reading the capture service", result);

    result = audioClient->Start();

    if (FAILED (result))
        return fail ("Starting the loopback stream", result);

    owner.sourceSampleRate = (double) mixFormat->nSamplesPerSec;
    owner.sourceChannelCount = streamFormat.numChannels;
    owner.setStatus ("system audio: WASAPI loopback, "
                     + juce::String ((int) mixFormat->nSamplesPerSec) + " Hz, "
                     + juce::String (streamFormat.numChannels) + " ch");

    return true;
}

bool SystemAudioCapture::CaptureThread::pumpStream()
{
    if (eventDriven)
    {
        const auto waitResult = WaitForSingleObject (wakeEvent, 100);

        if (waitResult == WAIT_FAILED)
            return false;
    }
    else
    {
        if (wait (10))
            return false;
    }

    for (;;)
    {
        UINT32 packetFrames = 0;

        if (FAILED (captureClient->GetNextPacketSize (&packetFrames)))
            return false;

        if (packetFrames == 0)
            return true;

        BYTE* data = nullptr;
        UINT32 numFrames = 0;
        DWORD flags = 0;

        if (FAILED (captureClient->GetBuffer (&data, &numFrames, &flags, nullptr, nullptr)))
            return false;

        if (numFrames > 0)
        {
            if ((flags & AUDCLNT_BUFFERFLAGS_SILENT) != 0 || data == nullptr)
            {
                owner.pushSilence ((int) numFrames);
            }
            else
            {
                conversionBuffer.resize ((size_t) numFrames * (size_t) streamFormat.numChannels);
                streamFormat.convertToFloat (data, (int) numFrames, conversionBuffer.data());
                owner.pushInterleaved (conversionBuffer.data(), (int) numFrames, streamFormat.numChannels);
            }
        }

        captureClient->ReleaseBuffer (numFrames);
    }
}

void SystemAudioCapture::CaptureThread::closeStream()
{
    if (audioClient)
        audioClient->Stop();

    captureClient.reset();
    audioClient.reset();
    enumerator.reset();

    if (mixFormat != nullptr)
    {
        CoTaskMemFree (mixFormat);
        mixFormat = nullptr;
    }

    if (wakeEvent != nullptr)
    {
        CloseHandle (wakeEvent);
        wakeEvent = nullptr;
    }

    owner.sourceSampleRate = 0.0;
    owner.sourceChannelCount = 0;
}

#elif JUCE_MAC
void SystemAudioCapture::CaptureThread::run()
{
    if (openStream())
    {
        owner.running = true;
        owner.startedSignal.signal();

        while (! threadShouldExit())
            wait (20);

        closeStream();
    }
    else
    {
        closeStream();
        owner.startedSignal.signal();
    }

    owner.running = false;
}

bool SystemAudioCapture::CaptureThread::openStream()
{
    device = findSystemAudioDevice (owner.preferredDevice);

    if (device.id == 0)
    {
        owner.setError ("no CoreAudio device with audio input found - install a loopback driver "
                        "such as BlackHole, or select the system output as input");
        return false;
    }

    numChannels = juce::jlimit (1, 8, device.inputChannels);

    AudioComponentDescription description { kAudioUnitType_Output,
                                            kAudioUnitSubType_HALOutput,
                                            kAudioUnitManufacturer_Apple,
                                            0, 0 };

    auto component = AudioComponentFindNext (nullptr, &description);

    if (component == nullptr)
    {
        owner.setError ("CoreAudio HAL output unit is not available");
        return false;
    }

    if (AudioComponentInstanceNew (component, &audioUnit) != noErr || audioUnit == nullptr)
    {
        owner.setError ("the CoreAudio HAL output unit could not be created");
        return false;
    }

    // Input on bus 1 only - the standalone app must not play anything back.
    UInt32 enableInput = 1;
    UInt32 disableOutput = 0;

    AudioUnitSetProperty (audioUnit, kAudioOutputUnitProperty_EnableIO,
                          kAudioUnitScope_Input, 1, &enableInput, sizeof (enableInput));
    AudioUnitSetProperty (audioUnit, kAudioOutputUnitProperty_EnableIO,
                          kAudioUnitScope_Output, 0, &disableOutput, sizeof (disableOutput));
    AudioUnitSetProperty (audioUnit, kAudioOutputUnitProperty_CurrentDevice,
                          kAudioUnitScope_Global, 0, &device.id, sizeof (device.id));

    AudioStreamBasicDescription deviceFormat {};
    const AudioObjectPropertyAddress formatAddress { kAudioDevicePropertyStreamFormat,
                                                     kAudioDevicePropertyScopeInput,
                                                     kAudioObjectPropertyElementMain };
    UInt32 formatSize = sizeof (deviceFormat);

    if (AudioObjectGetPropertyData (device.id, &formatAddress, 0, nullptr, &formatSize, &deviceFormat) != noErr)
        deviceFormat = {};

    const auto sampleRate = deviceFormat.mSampleRate > 0.0 ? deviceFormat.mSampleRate : 48000.0;

    AudioStreamBasicDescription format {};
    format.mSampleRate = sampleRate;
    format.mFormatID = kAudioFormatLinearPCM;
    format.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked;
    format.mBytesPerFrame = (UInt32) (sizeof (float) * (size_t) numChannels);
    format.mBytesPerPacket = format.mBytesPerFrame;
    format.mFramesPerPacket = 1;
    format.mChannelsPerFrame = (UInt32) numChannels;
    format.mBitsPerChannel = 32;

    if (AudioUnitSetProperty (audioUnit, kAudioUnitProperty_StreamFormat,
                              kAudioUnitScope_Output, 1, &format, sizeof (format)) != noErr)
    {
        owner.setError ("the input format of the CoreAudio device was rejected");
        return false;
    }

    AURenderCallbackStruct callback {};
    callback.inputProc = &CaptureThread::inputCallback;
    callback.inputProcRefCon = this;

    if (AudioUnitSetProperty (audioUnit, kAudioOutputUnitProperty_SetInputCallback,
                              kAudioUnitScope_Global, 0, &callback, sizeof (callback)) != noErr)
    {
        owner.setError ("the CoreAudio input callback could not be attached");
        return false;
    }

    captureBuffer.assign ((size_t) maxFramesPerBlock * (size_t) numChannels, 0.0f);

    if (AudioUnitInitialize (audioUnit) != noErr || AudioOutputUnitStart (audioUnit) != noErr)
    {
        owner.setError ("the CoreAudio input stream did not start");
        return false;
    }

    owner.sourceSampleRate = sampleRate;
    owner.sourceChannelCount = numChannels;
    owner.setStatus ("system audio: CoreAudio input '" + device.name + "', "
                     + juce::String ((int) sampleRate) + " Hz, "
                     + juce::String (numChannels) + " ch");

    return true;
}

void SystemAudioCapture::CaptureThread::closeStream()
{
    if (audioUnit != nullptr)
    {
        AudioOutputUnitStop (audioUnit);
        AudioUnitUninitialize (audioUnit);
        AudioComponentInstanceDispose (audioUnit);
        audioUnit = nullptr;
    }

    owner.sourceSampleRate = 0.0;
    owner.sourceChannelCount = 0;
}

OSStatus SystemAudioCapture::CaptureThread::inputCallback (void* reference,
                                                           AudioUnitRenderActionFlags*,
                                                           const AudioTimeStamp*,
                                                           UInt32,
                                                           UInt32 numFrames,
                                                           AudioBufferList*)
{
    return static_cast<CaptureThread*> (reference)->handleInput (numFrames);
}

OSStatus SystemAudioCapture::CaptureThread::handleInput (UInt32 numFrames)
{
    const auto required = (size_t) numFrames * (size_t) numChannels;

    if (numFrames == 0 || required > captureBuffer.size())
        return noErr;

    AudioBufferList bufferList;
    bufferList.mNumberBuffers = 1;
    bufferList.mBuffers[0].mNumberChannels = (UInt32) numChannels;
    bufferList.mBuffers[0].mDataByteSize = (UInt32) (required * sizeof (float));
    bufferList.mBuffers[0].mData = captureBuffer.data();

    const auto status = AudioUnitRender (audioUnit, nullptr, nullptr, 1, numFrames, &bufferList);

    if (status == noErr)
        owner.pushInterleaved (captureBuffer.data(), (int) numFrames, numChannels);

    return status;
}

#else
void SystemAudioCapture::CaptureThread::run()
{
    owner.setError ("system audio loopback is not implemented for this platform");
    owner.startedSignal.signal();
    owner.running = false;
}
#endif

//==============================================================================
SystemAudioCapture::SystemAudioCapture()
    : fifo (fifoCapacityInFrames),
      fifoStorage ((size_t) fifoCapacityInFrames * 2, 0.0f)
{
}

SystemAudioCapture::~SystemAudioCapture()
{
    stop();
}

bool SystemAudioCapture::isCaptureSupported() noexcept
{
#if JUCE_WINDOWS || JUCE_MAC
    return true;
#else
    return false;
#endif
}

bool SystemAudioCapture::start (const juce::String& preferredDeviceNameOrId)
{
    if (isRunning())
        return true;

    {
        const juce::ScopedLock lock (statusLock);

        if (captureThread != nullptr)
            return false;

        preferredDevice = preferredDeviceNameOrId;
        errorText.clear();
        statusText = "system audio: starting";
    }

    startedSignal.reset();
    captureThread = std::make_unique<CaptureThread> (*this);
    captureThread->startThread (juce::Thread::Priority::normal);

    // The capture thread signals success or failure once the stream is open.
    startedSignal.wait (3000);

    return isRunning();
}

void SystemAudioCapture::stop()
{
    std::unique_ptr<CaptureThread> thread;

    {
        const juce::ScopedLock lock (statusLock);
        thread = std::move (captureThread);
    }

    if (thread != nullptr)
    {
        thread->signalThreadShouldExit();
        thread->notify();
        thread->stopThread (3000);

        running = false;

        const juce::ScopedLock lock (statusLock);
        statusText = "system audio: stopped";
    }
}

void SystemAudioCapture::setStatus (const juce::String& newStatus)
{
    const juce::ScopedLock lock (statusLock);
    statusText = newStatus;
}

void SystemAudioCapture::setError (const juce::String& newError)
{
    const juce::ScopedLock lock (statusLock);
    errorText = newError;
    statusText = "system audio: error - " + newError;
}

juce::String SystemAudioCapture::getStatusText() const
{
    const juce::ScopedLock lock (statusLock);
    return statusText;
}

juce::String SystemAudioCapture::getLastError() const
{
    const juce::ScopedLock lock (statusLock);
    return errorText;
}

void SystemAudioCapture::pushInterleaved (const float* interleaved, int numFrames, int numChannels) noexcept
{
    if (interleaved == nullptr || numFrames <= 0 || numChannels <= 0)
        return;

    const auto toWrite = juce::jmin (numFrames, fifo.getFreeSpace());

    if (toWrite < numFrames)
        droppedFrames.fetch_add ((juce::int64) (numFrames - toWrite), std::memory_order_relaxed);

    if (toWrite <= 0)
        return;

    auto scope = fifo.write (toWrite);

    auto copyFrames = [this, interleaved, numChannels] (int startFrameInFifo, int startFrameInSource, int count)
    {
        for (int i = 0; i < count; ++i)
        {
            auto* target = fifoStorage.data() + (size_t) (startFrameInFifo + i) * 2;
            const auto* source = interleaved + (size_t) (startFrameInSource + i) * (size_t) numChannels;

            target[0] = source[0];
            target[1] = numChannels > 1 ? source[1] : source[0];
        }
    };

    copyFrames (scope.startIndex1, 0, scope.blockSize1);
    copyFrames (scope.startIndex2, scope.blockSize1, scope.blockSize2);
}

void SystemAudioCapture::pushSilence (int numFrames) noexcept
{
    if (numFrames <= 0)
        return;

    const auto toWrite = juce::jmin (numFrames, fifo.getFreeSpace());

    if (toWrite <= 0)
        return;

    auto scope = fifo.write (toWrite);

    auto clearFrames = [this] (int startFrameInFifo, int count)
    {
        std::fill_n (fifoStorage.data() + (size_t) startFrameInFifo * 2, (size_t) count * 2, 0.0f);
    };

    clearFrames (scope.startIndex1, scope.blockSize1);
    clearFrames (scope.startIndex2, scope.blockSize2);
}

int SystemAudioCapture::read (float* left, float* right, int maxFrames) noexcept
{
    if (left == nullptr || right == nullptr || maxFrames <= 0)
        return 0;

    auto scope = fifo.read (maxFrames);

    auto copyFrames = [this, left, right] (int startFrameInFifo, int startFrameInDest, int count)
    {
        for (int i = 0; i < count; ++i)
        {
            const auto* source = fifoStorage.data() + (size_t) (startFrameInFifo + i) * 2;

            left[startFrameInDest + i] = source[0];
            right[startFrameInDest + i] = source[1];
        }
    };

    copyFrames (scope.startIndex1, 0, scope.blockSize1);
    copyFrames (scope.startIndex2, scope.blockSize1, scope.blockSize2);

    return scope.blockSize1 + scope.blockSize2;
}

} // namespace signalizer
