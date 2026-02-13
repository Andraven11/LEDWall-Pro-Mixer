#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "audio/audio_types.h"

#include <QObject>
#include <QString>
#include <QMutex>

#include <atomic>
#include <functional>
#include <memory>
#include <thread>
#include <vector>

#ifdef _WIN32
struct IMMDeviceEnumerator;
struct IAudioClient;
struct IAudioRenderClient;
#endif

namespace audio {

/**
 * @brief Audio output backend — abstraction over the OS audio API.
 *
 * On Windows: WASAPI (shared mode, event-driven)
 * On Linux:   Would use PulseAudio/ALSA (stub for now)
 *
 * The backend runs a dedicated render thread that periodically
 * requests mixed audio data via a callback. The callback is
 * typically provided by the AudioMixer.
 *
 * Lifecycle:
 *   initialize() → setRenderCallback() → start() → [callback loop] → stop() → shutdown()
 */
class AudioBackend : public QObject {
    Q_OBJECT

public:
    /// Callback signature: fill the buffer with `frames` interleaved Float32 samples.
    /// @param dest     Destination buffer (interleaved float)
    /// @param frames   Number of frames to fill
    /// @param channels Number of channels per frame
    using RenderCallback = std::function<void(float* dest, int frames, int channels)>;

    /// Audio device descriptor
    struct DeviceInfo {
        QString id;           ///< System-specific device ID
        QString name;         ///< Human-readable name
        bool    isDefault;    ///< Whether this is the default device
        int     maxChannels;  ///< Maximum supported channels
        int     sampleRate;   ///< Preferred sample rate
    };

    explicit AudioBackend(QObject* parent = nullptr);
    ~AudioBackend() override;

    // ── Initialization ───────────────────────────────────────────

    /// Initialize the audio subsystem (enumerate devices, etc.)
    bool initialize();

    /// Shut down the audio subsystem
    void shutdown();

    [[nodiscard]] bool isInitialized() const noexcept { return m_initialized; }

    // ── Device enumeration ───────────────────────────────────────

    /// Get list of available output devices
    [[nodiscard]] std::vector<DeviceInfo> outputDevices() const;

    /// Get the currently selected device
    [[nodiscard]] DeviceInfo currentDevice() const;

    /// Select an output device by ID. Must be stopped first.
    bool selectDevice(const QString& deviceId);

    // ── Configuration ────────────────────────────────────────────

    /// Set the audio format for output. Must be called before start().
    void setFormat(const AudioFormat& format);

    /// Get the active audio format
    [[nodiscard]] AudioFormat format() const noexcept { return m_format; }

    /// Set the buffer size in frames (lower = lower latency, higher CPU)
    void setBufferFrames(int frames);

    /// Get the actual buffer size (may differ from requested)
    [[nodiscard]] int bufferFrames() const noexcept { return m_bufferFrames; }

    /// Set the render callback (called from the audio thread)
    void setRenderCallback(RenderCallback callback);

    // ── Playback ─────────────────────────────────────────────────

    /// Start audio output (begins calling the render callback)
    bool start();

    /// Stop audio output
    void stop();

    /// Whether audio is currently playing
    [[nodiscard]] bool isPlaying() const noexcept { return m_playing.load(std::memory_order_relaxed); }

    // ── Metrics ──────────────────────────────────────────────────

    /// Estimated output latency in milliseconds
    [[nodiscard]] double latencyMs() const noexcept { return m_latencyMs; }

    /// Number of buffer underruns since start()
    [[nodiscard]] int64_t underrunCount() const noexcept { return m_underruns.load(std::memory_order_relaxed); }

signals:
    /// Emitted when a buffer underrun occurs
    void underrunDetected();

    /// Emitted when the audio device changes (e.g., unplugged)
    void deviceChanged();

    /// Emitted when playback starts/stops
    void playbackStateChanged(bool playing);

private:
#ifdef _WIN32
    bool initWASAPI();
    void shutdownWASAPI();
    bool openDevice(const QString& deviceId);
    void closeDevice();
    void renderThread();

    IMMDeviceEnumerator*    m_enumerator = nullptr;
    IAudioClient*           m_audioClient = nullptr;
    IAudioRenderClient*     m_renderClient = nullptr;
    void*                   m_renderEvent = nullptr;  // HANDLE
    void*                   m_stopEvent = nullptr;     // HANDLE
    std::unique_ptr<std::thread> m_thread;
#endif

    // Configuration
    AudioFormat             m_format;
    int                     m_bufferFrames = kDefaultBufferFrames;
    RenderCallback          m_renderCallback;
    mutable QMutex          m_mutex;

    // State
    bool                    m_initialized = false;
    bool                    m_comInitialized = false;
    std::atomic<bool>       m_playing{false};
    double                  m_latencyMs = 0.0;
    std::atomic<int64_t>    m_underruns{0};

    // Device cache
    std::vector<DeviceInfo> m_devices;
    QString                 m_selectedDeviceId;
};

} // namespace audio
