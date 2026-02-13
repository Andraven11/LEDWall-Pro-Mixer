#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "audio/audio_backend.h"
#include "core/logger.h"

#include <algorithm>
#include <cstring>
#include <thread>

#ifdef _WIN32
#include <Windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <functiondiscoverykeys_devpkey.h>
#include <comdef.h>
#endif

namespace audio {

// ── Construction / Destruction ───────────────────────────────────

AudioBackend::AudioBackend(QObject* parent)
    : QObject(parent)
{
}

AudioBackend::~AudioBackend() {
    shutdown();
}

// ── Initialize / Shutdown ────────────────────────────────────────

bool AudioBackend::initialize() {
    if (m_initialized) return true;

#ifdef _WIN32
    if (!initWASAPI()) {
        core::Logger::error("AudioBackend: WASAPI initialization failed");
        return false;
    }
#else
    core::Logger::warn("AudioBackend: no audio backend available on this platform (stub)");
#endif

    m_initialized = true;
    core::Logger::info("AudioBackend: initialized");
    return true;
}

void AudioBackend::shutdown() {
    if (!m_initialized) return;

    stop();

#ifdef _WIN32
    shutdownWASAPI();
#endif

    m_initialized = false;
    core::Logger::info("AudioBackend: shutdown");
}

// ── Device enumeration ───────────────────────────────────────────

std::vector<AudioBackend::DeviceInfo> AudioBackend::outputDevices() const {
    QMutexLocker lock(&m_mutex);
    return m_devices;
}

AudioBackend::DeviceInfo AudioBackend::currentDevice() const {
    QMutexLocker lock(&m_mutex);
    for (const auto& dev : m_devices) {
        if (dev.id == m_selectedDeviceId) return dev;
    }
    // Return default if selected not found
    for (const auto& dev : m_devices) {
        if (dev.isDefault) return dev;
    }
    return {};
}

bool AudioBackend::selectDevice(const QString& deviceId) {
    if (m_playing.load(std::memory_order_relaxed)) {
        core::Logger::warn("AudioBackend: cannot change device while playing");
        return false;
    }

    QMutexLocker lock(&m_mutex);
    m_selectedDeviceId = deviceId;
    core::Logger::info(QStringLiteral("AudioBackend: selected device '%1'").arg(deviceId));
    return true;
}

// ── Configuration ────────────────────────────────────────────────

void AudioBackend::setFormat(const AudioFormat& format) {
    QMutexLocker lock(&m_mutex);
    m_format = format;
}

void AudioBackend::setBufferFrames(int frames) {
    m_bufferFrames = std::max(64, frames);
}

void AudioBackend::setRenderCallback(RenderCallback callback) {
    // Must be called before start() and not changed during playback.
    // The render thread reads m_renderCallback without a lock for
    // real-time safety, so mutating it while playing is undefined.
    Q_ASSERT(!m_playing.load(std::memory_order_relaxed));
    m_renderCallback = std::move(callback);
}

// ── WASAPI Implementation ────────────────────────────────────────

#ifdef _WIN32

bool AudioBackend::initWASAPI() {
    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(hr) && hr != RPC_E_CHANGED_MODE) {
        core::Logger::error("AudioBackend: COM initialization failed");
        return false;
    }
    m_comInitialized = (hr != RPC_E_CHANGED_MODE);

    hr = CoCreateInstance(
        __uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
        __uuidof(IMMDeviceEnumerator),
        reinterpret_cast<void**>(&m_enumerator));

    if (FAILED(hr) || !m_enumerator) {
        core::Logger::error("AudioBackend: failed to create device enumerator");
        return false;
    }

    // Enumerate output devices
    IMMDeviceCollection* collection = nullptr;
    hr = m_enumerator->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &collection);
    if (SUCCEEDED(hr) && collection) {
        UINT count = 0;
        collection->GetCount(&count);

        // Get default device ID
        IMMDevice* defaultDevice = nullptr;
        QString defaultId;
        if (SUCCEEDED(m_enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &defaultDevice)) && defaultDevice) {
            LPWSTR defId = nullptr;
            if (SUCCEEDED(defaultDevice->GetId(&defId)) && defId) {
                defaultId = QString::fromWCharArray(defId);
                CoTaskMemFree(defId);
            }
            defaultDevice->Release();
        }

        for (UINT i = 0; i < count; ++i) {
            IMMDevice* device = nullptr;
            if (FAILED(collection->Item(i, &device)) || !device) continue;

            DeviceInfo info;

            // Get device ID
            LPWSTR deviceId = nullptr;
            if (SUCCEEDED(device->GetId(&deviceId)) && deviceId) {
                info.id = QString::fromWCharArray(deviceId);
                CoTaskMemFree(deviceId);
            }

            // Get device name
            IPropertyStore* props = nullptr;
            if (SUCCEEDED(device->OpenPropertyStore(STGM_READ, &props)) && props) {
                PROPVARIANT varName;
                PropVariantInit(&varName);
                if (SUCCEEDED(props->GetValue(PKEY_Device_FriendlyName, &varName))) {
                    info.name = QString::fromWCharArray(varName.pwszVal);
                    PropVariantClear(&varName);
                }
                props->Release();
            }

            info.isDefault = (info.id == defaultId);
            info.maxChannels = 2;  // Default, updated when device is opened
            info.sampleRate = kDefaultSampleRate;

            m_devices.push_back(info);
            device->Release();
        }
        collection->Release();
    }

    core::Logger::info(QStringLiteral("AudioBackend: enumerated %1 output devices")
        .arg(m_devices.size()));

    // Select default device
    for (const auto& dev : m_devices) {
        if (dev.isDefault) {
            m_selectedDeviceId = dev.id;
            break;
        }
    }

    return true;
}

void AudioBackend::shutdownWASAPI() {
    closeDevice();
    if (m_enumerator) {
        m_enumerator->Release();
        m_enumerator = nullptr;
    }
    if (m_comInitialized) {
        CoUninitialize();
        m_comInitialized = false;
    }
}

bool AudioBackend::openDevice(const QString& deviceId) {
    closeDevice();

    if (!m_enumerator) return false;

    // Get the device
    IMMDevice* device = nullptr;
    if (deviceId.isEmpty()) {
        // Use default
        HRESULT hr = m_enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device);
        if (FAILED(hr) || !device) {
            core::Logger::error("AudioBackend: failed to get default audio endpoint");
            return false;
        }
    } else {
        auto wideId = deviceId.toStdWString();
        HRESULT hr = m_enumerator->GetDevice(wideId.c_str(), &device);
        if (FAILED(hr) || !device) {
            core::Logger::error(QStringLiteral("AudioBackend: failed to get device '%1'").arg(deviceId));
            return false;
        }
    }

    // Activate IAudioClient
    HRESULT hr = device->Activate(
        __uuidof(IAudioClient), CLSCTX_ALL, nullptr,
        reinterpret_cast<void**>(&m_audioClient));
    device->Release();

    if (FAILED(hr) || !m_audioClient) {
        core::Logger::error("AudioBackend: failed to activate audio client");
        return false;
    }

    // Set up format: Float32, stereo, 48 kHz
    WAVEFORMATEX wfx = {};
    wfx.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
    wfx.nChannels = static_cast<WORD>(m_format.channels);
    wfx.nSamplesPerSec = static_cast<DWORD>(m_format.sampleRate);
    wfx.wBitsPerSample = 32;
    wfx.nBlockAlign = wfx.nChannels * (wfx.wBitsPerSample / 8);
    wfx.nAvgBytesPerSec = wfx.nSamplesPerSec * wfx.nBlockAlign;
    wfx.cbSize = 0;

    // Buffer duration in 100-nanosecond units
    const REFERENCE_TIME bufferDuration =
        static_cast<REFERENCE_TIME>(10'000'000.0 * m_bufferFrames / m_format.sampleRate);

    // Initialize in shared mode with event-driven buffering
    hr = m_audioClient->Initialize(
        AUDCLNT_SHAREMODE_SHARED,
        AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_NOPERSIST,
        bufferDuration,
        0,      // periodicity (0 for shared mode)
        &wfx,
        nullptr // session GUID
    );

    if (FAILED(hr)) {
        core::Logger::error(QStringLiteral("AudioBackend: IAudioClient::Initialize failed (0x%1)")
            .arg(static_cast<uint32_t>(hr), 8, 16, QChar('0')));
        closeDevice();
        return false;
    }

    // Create render event
    m_renderEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    m_stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!m_renderEvent || !m_stopEvent) {
        core::Logger::error("AudioBackend: failed to create events");
        closeDevice();
        return false;
    }

    hr = m_audioClient->SetEventHandle(static_cast<HANDLE>(m_renderEvent));
    if (FAILED(hr)) {
        core::Logger::error("AudioBackend: failed to set event handle");
        closeDevice();
        return false;
    }

    // Get render client
    hr = m_audioClient->GetService(
        __uuidof(IAudioRenderClient),
        reinterpret_cast<void**>(&m_renderClient));
    if (FAILED(hr) || !m_renderClient) {
        core::Logger::error("AudioBackend: failed to get render client");
        closeDevice();
        return false;
    }

    // Get actual buffer size
    UINT32 actualBufferSize = 0;
    m_audioClient->GetBufferSize(&actualBufferSize);
    m_bufferFrames = static_cast<int>(actualBufferSize);

    // Calculate latency
    m_latencyMs = 1000.0 * m_bufferFrames / m_format.sampleRate;

    core::Logger::info(QStringLiteral("AudioBackend: device opened — %1 Hz, %2 ch, buffer %3 frames (%4 ms)")
        .arg(m_format.sampleRate).arg(m_format.channels).arg(m_bufferFrames)
        .arg(m_latencyMs, 0, 'f', 1));

    return true;
}

void AudioBackend::closeDevice() {
    if (m_renderClient) {
        m_renderClient->Release();
        m_renderClient = nullptr;
    }
    if (m_audioClient) {
        m_audioClient->Release();
        m_audioClient = nullptr;
    }
    if (m_renderEvent) {
        CloseHandle(static_cast<HANDLE>(m_renderEvent));
        m_renderEvent = nullptr;
    }
    if (m_stopEvent) {
        CloseHandle(static_cast<HANDLE>(m_stopEvent));
        m_stopEvent = nullptr;
    }
}

bool AudioBackend::start() {
    if (m_playing.load(std::memory_order_relaxed)) return true;
    if (!m_initialized) return false;

    if (!openDevice(m_selectedDeviceId)) {
        return false;
    }

    // Reset stop event
    ResetEvent(static_cast<HANDLE>(m_stopEvent));

    // Pre-fill buffer with silence
    UINT32 bufferSize = 0;
    m_audioClient->GetBufferSize(&bufferSize);
    BYTE* data = nullptr;
    if (SUCCEEDED(m_renderClient->GetBuffer(bufferSize, &data)) && data) {
        std::memset(data, 0, static_cast<size_t>(bufferSize) * m_format.bytesPerFrame());
        m_renderClient->ReleaseBuffer(bufferSize, 0);
    }

    // Start the audio stream
    HRESULT hr = m_audioClient->Start();
    if (FAILED(hr)) {
        core::Logger::error("AudioBackend: failed to start audio stream");
        closeDevice();
        return false;
    }

    m_playing.store(true, std::memory_order_release);
    m_underruns.store(0, std::memory_order_relaxed);

    // Start render thread
    m_thread = std::make_unique<std::thread>(&AudioBackend::renderThread, this);

    core::Logger::info("AudioBackend: playback started");
    emit playbackStateChanged(true);
    return true;
}

void AudioBackend::stop() {
    if (!m_playing.load(std::memory_order_relaxed)) return;

    m_playing.store(false, std::memory_order_release);

    // Signal the render thread to stop
    if (m_stopEvent) {
        SetEvent(static_cast<HANDLE>(m_stopEvent));
    }

    // Wait for render thread
    if (m_thread && m_thread->joinable()) {
        m_thread->join();
    }
    m_thread.reset();

    // Stop the audio stream
    if (m_audioClient) {
        m_audioClient->Stop();
        m_audioClient->Reset();
    }

    closeDevice();

    core::Logger::info("AudioBackend: playback stopped");
    emit playbackStateChanged(false);
}

void AudioBackend::renderThread() {
    // Set thread priority for low-latency audio
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);

    HANDLE waitEvents[2] = {
        static_cast<HANDLE>(m_stopEvent),
        static_cast<HANDLE>(m_renderEvent)
    };

    while (m_playing.load(std::memory_order_acquire)) {
        DWORD waitResult = WaitForMultipleObjects(2, waitEvents, FALSE, 2000);

        if (waitResult == WAIT_OBJECT_0) {
            // Stop event signaled
            break;
        }

        if (waitResult != WAIT_OBJECT_0 + 1) {
            // Timeout or error
            if (waitResult == WAIT_TIMEOUT) {
                m_underruns.fetch_add(1, std::memory_order_relaxed);
            }
            continue;
        }

        // Get the amount of padding (frames already queued)
        UINT32 padding = 0;
        if (FAILED(m_audioClient->GetCurrentPadding(&padding))) continue;

        UINT32 bufferSize = 0;
        m_audioClient->GetBufferSize(&bufferSize);
        const UINT32 available = bufferSize - padding;

        if (available == 0) continue;

        // Get buffer from WASAPI
        BYTE* data = nullptr;
        HRESULT hr = m_renderClient->GetBuffer(available, &data);
        if (FAILED(hr) || !data) {
            m_underruns.fetch_add(1, std::memory_order_relaxed);
            continue;
        }

        // Callback is immutable while playing — set before start(), no lock needed.
        // This avoids copying a std::function under mutex on every RT callback.
        if (m_renderCallback) {
            m_renderCallback(reinterpret_cast<float*>(data),
                             static_cast<int>(available),
                             m_format.channels);
        } else {
            // No callback — fill with silence
            std::memset(data, 0, static_cast<size_t>(available) * m_format.bytesPerFrame());
        }

        m_renderClient->ReleaseBuffer(available, 0);
    }
}

#else
// ── Stub implementation for non-Windows platforms ────────────────

bool AudioBackend::start() {
    core::Logger::warn("AudioBackend: start() not implemented on this platform");
    return false;
}

void AudioBackend::stop() {
    m_playing.store(false, std::memory_order_release);
}

#endif // _WIN32

} // namespace audio
