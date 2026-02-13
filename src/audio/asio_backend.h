#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  ASIOBackend — ASIO audio driver integration for professional audio I/O
//
//  Provides low-latency audio output through ASIO-compatible drivers:
//    • Focusrite (Scarlett, Clarett, RedNet)
//    • Behringer (X32, XR18, WING, UMC)
//    • ASIO4ALL (generic ASIO for any WDM device)
//    • Any other ASIO-compliant driver
//
//  ASIO is loaded dynamically from the Windows registry — no SDK headers
//  required at build time. The ASIO specification is an open standard
//  published by Steinberg (https://www.steinberg.net/asiosdk).
//
//  Architecture:
//    Registry scan → CoCreateInstance per driver → ASIOInit → ASIOStart
//    Callback from driver thread → renderCallback → mixer fills buffer
//
//  Thread safety: all public methods are safe from the UI thread.
//  The ASIO callback runs on a driver-managed RT thread.
// ═══════════════════════════════════════════════════════════════════════════════

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "audio/audio_types.h"

#include <QObject>
#include <QString>
#include <QStringList>
#include <QList>
#include <QMutex>

#include <atomic>
#include <functional>
#include <memory>
#include <vector>

namespace audio {

// ─── ASIO Device Descriptor ─────────────────────────────────────────────────

/// Describes a single ASIO driver found in the Windows registry.
struct ASIODeviceInfo {
    QString id;             ///< Registry CLSID string
    QString name;           ///< Human-readable driver name
    QString manufacturer;   ///< Detected manufacturer (Focusrite, Behringer, etc.)
    int     maxInputChannels  = 0;
    int     maxOutputChannels = 0;
    int     preferredBufferSize = 512;
    int     minBufferSize     = 64;
    int     maxBufferSize     = 8192;
    double  sampleRate        = 48000.0;
    bool    isActive          = false;  ///< Currently loaded and initialized
};

// ─── ASIO Error Codes ────────────────────────────────────────────────────────

enum class ASIOError : int {
    OK                  = 0,
    Success             = 0x3F4847A0,
    NotPresent          = -1000,
    HWMalfunction       = -999,
    InvalidParameter    = -998,
    InvalidMode         = -997,
    SPNotAdvancing      = -996,
    NoClock             = -995,
    NoMemory            = -994
};

// ─── ASIO Sample Types ──────────────────────────────────────────────────────

enum class ASIOSampleType : int {
    Int16MSB    = 0,
    Int24MSB    = 1,
    Int32MSB    = 2,
    Float32MSB  = 3,
    Float64MSB  = 4,
    Int32MSB16  = 8,
    Int32MSB18  = 9,
    Int32MSB20  = 10,
    Int32MSB24  = 11,
    Int16LSB    = 16,
    Int24LSB    = 17,
    Int32LSB    = 18,
    Float32LSB  = 19,
    Float64LSB  = 20,
    Int32LSB16  = 24,
    Int32LSB18  = 25,
    Int32LSB20  = 26,
    Int32LSB24  = 27,
    DSDInt8LSB1 = 32,
    DSDInt8MSB1 = 33,
    DSDInt8NER8 = 40
};

// ═══════════════════════════════════════════════════════════════════════════════
//  ASIOBackend
// ═══════════════════════════════════════════════════════════════════════════════

class ASIOBackend : public QObject {
    Q_OBJECT

public:
    /// Callback signature: fill the buffer with interleaved Float32 samples.
    using RenderCallback = std::function<void(float* dest, int frames, int channels)>;

    explicit ASIOBackend(QObject* parent = nullptr);
    ~ASIOBackend() override;

    // ── Initialization ───────────────────────────────────────────

    /// Scan the Windows registry for ASIO drivers and populate the device list.
    bool initialize();

    /// Shut down, releasing the loaded ASIO driver.
    void shutdown();

    [[nodiscard]] bool isInitialized() const noexcept { return m_initialized; }

    // ── Device enumeration ───────────────────────────────────────

    /// Available ASIO drivers on this system.
    [[nodiscard]] std::vector<ASIODeviceInfo> availableDevices() const;

    /// Number of available ASIO drivers.
    [[nodiscard]] int deviceCount() const;

    /// Currently active device (empty if none loaded).
    [[nodiscard]] ASIODeviceInfo currentDevice() const;

    /// Load and initialize a specific ASIO driver by its registry CLSID.
    /// Returns true on success. Must be stopped first.
    bool loadDriver(const QString& deviceId);

    /// Unload the currently loaded ASIO driver.
    void unloadDriver();

    /// Show the ASIO driver's native control panel (buffer size, clock, etc.)
    bool showControlPanel();

    // ── Configuration ────────────────────────────────────────────

    /// Set audio format. Must be called before start().
    void setFormat(const AudioFormat& format);

    /// Get active format.
    [[nodiscard]] AudioFormat format() const noexcept { return m_format; }

    /// Set the desired buffer size in frames. The actual size will be
    /// negotiated with the ASIO driver (clamped to its supported range).
    void setBufferSize(int frames);

    /// Get the actual negotiated buffer size.
    [[nodiscard]] int bufferSize() const noexcept { return m_bufferSize; }

    /// Set the render callback (called from the ASIO driver thread).
    void setRenderCallback(RenderCallback callback);

    // ── Playback ─────────────────────────────────────────────────

    /// Start ASIO streaming.
    bool start();

    /// Stop ASIO streaming.
    void stop();

    [[nodiscard]] bool isPlaying() const noexcept { return m_playing.load(std::memory_order_relaxed); }

    // ── Metrics ──────────────────────────────────────────────────

    /// Actual output latency in milliseconds (driver-reported).
    [[nodiscard]] double latencyMs() const noexcept { return m_latencyMs; }

    /// Number of buffer switch callbacks since start().
    [[nodiscard]] int64_t callbackCount() const noexcept { return m_callbackCount.load(std::memory_order_relaxed); }

    /// Number of xruns (underruns/overruns) detected.
    [[nodiscard]] int64_t xrunCount() const noexcept { return m_xrunCount.load(std::memory_order_relaxed); }

    // ── Helper: detect manufacturer from driver name ─────────────

    /// Returns a recognized manufacturer name for known ASIO drivers.
    [[nodiscard]] static QString detectManufacturer(const QString& driverName);

    /// Available sample rates that the loaded driver supports.
    [[nodiscard]] QList<double> supportedSampleRates() const;

signals:
    void deviceLoaded(const QString& deviceName);
    void deviceUnloaded();
    void playbackStateChanged(bool playing);
    void xrunDetected();
    void latencyChanged(double ms);
    void sampleRateChanged(double rate);

private:
    // ── Registry scanning ────────────────────────────────────────
    void scanASIODrivers();

    // ── ASIO driver interface (loaded dynamically via COM) ───────
    // These wrap the ASIO SDK functions via the COM interface pointer.
    bool asioInit();
    void asioExit();
    bool asioCreateBuffers();
    void asioDisposeBuffers();
    bool asioCanSampleRate(double rate) const;
    bool asioSetSampleRate(double rate);
    bool asioGetChannels(int& numInput, int& numOutput) const;
    bool asioGetBufferSize(int& minSize, int& maxSize, int& preferredSize, int& granularity) const;
    bool asioGetLatencies(int& inputLatency, int& outputLatency) const;

    // ── ASIO callback (static, thunked to instance) ─────────────
    static void bufferSwitchCallback(long doubleBufferIndex, long directProcess);
    static void sampleRateChangedCallback(double sRate);
    static long asioMessageCallback(long selector, long value, void* message, double* opt);
    static void* bufferSwitchTimeInfoCallback(void* params, long doubleBufferIndex, long directProcess);
    void processBufferSwitch(int bufferIndex);

    // ── State ────────────────────────────────────────────────────
    bool                        m_initialized = false;
    std::atomic<bool>           m_playing{false};

    // ASIO driver COM interface pointer (IASIO*)
    void*                       m_asioDriver = nullptr;

    // Device list
    std::vector<ASIODeviceInfo> m_devices;
    ASIODeviceInfo              m_currentDevice;
    mutable QMutex              m_mutex;

    // Configuration
    AudioFormat                 m_format;
    int                         m_bufferSize = 512;
    int                         m_numOutputChannels = 0;
    RenderCallback              m_renderCallback;

    // ASIO buffer info (opaque, per-channel)
    struct ASIOBufferData {
        bool    isInput;
        int     channelNum;
        void*   buffers[2];  // double-buffered
    };
    std::vector<ASIOBufferData> m_bufferInfos;

    // Interleaved mix buffer for render callback output
    std::vector<float>          m_interleavedBuffer;

    // Metrics
    double                      m_latencyMs = 0.0;
    std::atomic<int64_t>        m_callbackCount{0};
    std::atomic<int64_t>        m_xrunCount{0};

    // Singleton pointer for static callbacks (ASIO spec limitation: one driver at a time)
    static ASIOBackend*         s_instance;
};

} // namespace audio
