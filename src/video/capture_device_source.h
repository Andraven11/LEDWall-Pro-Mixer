#pragma once

#include "video/input_source.h"
#include "video/device_profiles.h"

#include <memory>
#include <atomic>
#include <chrono>

#ifdef HAVE_FFMPEG
struct AVFormatContext;
struct AVCodecContext;
struct AVFrame;
struct AVPacket;
struct SwsContext;
struct AVDictionary;
struct AVIOInterruptCB;
#endif

namespace video {

struct CaptureDeviceInfo;

/**
 * @brief Live capture input source from USB/PCIe capture cards.
 *
 * Uses FFmpeg dshow (DirectShow) on Windows to capture live video from
 * professional capture cards (Blackmagic DeckLink, Elgato, Roland, etc.)
 *
 * Automatically applies hardware-specific optimization profiles via
 * DeviceProfileDatabase for optimal latency, buffer sizes, and format
 * selection.
 *
 * Design for zero-latency:
 * - Device-specific buffer sizes and timing
 * - Direct frame delivery without intermediate queues
 * - No unnecessary pixel format conversions
 * - Thread priority tuning per device class
 * - Minimal packet buffering (rtbufsize tuned per device)
 *
 * Supported hardware (optimized profiles):
 * - Blackmagic DeckLink (PCIe) — UYVY422, 512M buffer, high priority
 * - Elgato HD60/Cam Link (USB) — NV12, 150M buffer
 * - Roland V-8HD/UVC-01 (USB) — YUYV422, 128M buffer
 * - Generic UVC devices — default settings
 *
 * Usage:
 *   auto src = new CaptureDeviceSource();
 *   src->setDeviceName("Elgato HD60 S+");
 *   src->setRequestedFormat(1920, 1080, 60.0);
 *   src->open(); // Auto-detects brand, applies optimized profile
 *   src->start();
 *   // On decode thread: frame = src->nextFrame();
 */
class CaptureDeviceSource : public InputSource {
    Q_OBJECT

public:
    explicit CaptureDeviceSource(QObject* parent = nullptr);
    ~CaptureDeviceSource() override;

    /// Set the device name (DirectShow friendly name) before open()
    void setDeviceName(const QString& name) { m_deviceName = name; }
    [[nodiscard]] QString deviceName() const { return m_deviceName; }

    /// Set the device ID (DirectShow moniker path)
    void setDeviceId(const QString& id) { m_deviceId = id; }
    [[nodiscard]] QString deviceId() const { return m_deviceId; }

    /// Request a specific capture format (0 = use device default / profile default)
    void setRequestedFormat(int width, int height, double fps);

    /// Get the device profile applied to this source
    [[nodiscard]] const CaptureDeviceProfile& deviceProfile() const { return m_profile; }

    /// Get the detected brand
    [[nodiscard]] DeviceBrand detectedBrand() const { return m_profile.brand; }

    // ── InputSource interface ────────────────────────────────────
    bool open() override;
    void close() override;
    bool start() override;
    void stop() override;

    [[nodiscard]] VideoFrame nextFrame() override;

    [[nodiscard]] int width() const override { return m_width; }
    [[nodiscard]] int height() const override { return m_height; }
    [[nodiscard]] double fps() const override { return m_fps; }
    [[nodiscard]] QString codecName() const override { return m_codecName; }
    [[nodiscard]] bool isLive() const override { return true; }

signals:
    /// Emitted when the capture device signal is lost
    void signalLost();

    /// Emitted when the capture device signal is restored
    void signalRestored();

    /// Emitted when the watchdog times out (device hung)
    void watchdogTimeout();

private:
#ifdef HAVE_FFMPEG
    bool openDirectShow();
    void freeResources();
    PixelFormat mapPixelFormat(int avPixFmt) const;
    void applyProfileToOptions(AVDictionary** options) const;

    /// FFmpeg interrupt callback — returns 1 to abort blocking I/O when watchdog fires
    static int interruptCallback(void* opaque);

    /// Update watchdog timestamp (call before any blocking FFmpeg operation)
    void watchdogPing();

    /// Check if watchdog has timed out
    [[nodiscard]] bool isWatchdogExpired() const;
#endif

    QString m_deviceName;
    QString m_deviceId;
    CaptureDeviceProfile m_profile;  ///< Hardware-specific optimization profile

    // Requested format (0 = default / from profile)
    int m_requestedWidth  = 0;
    int m_requestedHeight = 0;
    double m_requestedFps = 0.0;

    // Actual format (filled after open)
    int m_width  = 0;
    int m_height = 0;
    double m_fps = 0.0;
    QString m_codecName;

#ifdef HAVE_FFMPEG
    AVFormatContext* m_fmtCtx   = nullptr;
    AVCodecContext*  m_codecCtx = nullptr;
    AVFrame*         m_frame    = nullptr;
    AVPacket*        m_packet   = nullptr;
    int m_videoStreamIdx = -1;
#endif

    std::atomic<bool> m_signalLost{false};
    int m_consecutiveErrors = 0;

    // ── Capture watchdog ──
    /// Timeout for blocking I/O operations (av_read_frame, etc.)
    int m_watchdogTimeoutMs = 5000;  ///< Default 5 seconds
    std::atomic<std::chrono::steady_clock::time_point> m_watchdogDeadline{};
    std::atomic<bool> m_watchdogTripped{false};
};

} // namespace video
