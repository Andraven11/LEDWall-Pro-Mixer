#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QTimer>
#include <QMutex>

#include "video/device_profiles.h"

namespace video {

/// Describes a single capture device format capability
struct CaptureFormat {
    int  width       = 0;
    int  height      = 0;
    double minFps    = 0.0;
    double maxFps    = 0.0;
    QString pixelFormat;       ///< e.g. "yuyv422", "nv12", "mjpeg"
};

/// Describes a single capture device (USB or PCIe)
struct CaptureDeviceInfo {
    QString deviceId;          ///< Unique device identifier (DirectShow moniker path)
    QString displayName;       ///< User-friendly name (e.g. "Elgato HD60 S+")
    QString alternativeName;   ///< DirectShow alternative name (for FFmpeg)
    QString interfaceType;     ///< "USB" or "PCIe" or "Unknown"
    bool    connected = true;  ///< Currently connected

    // ── Brand detection (auto-populated) ────────────────────────
    DeviceBrand    brand    = DeviceBrand::Unknown;    ///< Detected manufacturer
    DeviceCategory category = DeviceCategory::Unknown; ///< Video capture, audio, etc.

    QVector<CaptureFormat> formats;  ///< Supported capture formats
};

/**
 * @brief Enumerates and monitors USB/PCIe capture cards via DirectShow (Windows).
 *
 * Features:
 * - Enumerate all video capture devices via DirectShow
 * - Auto-detect brand (Blackmagic, Elgato, Roland, Focusrite, Behringer)
 * - Query supported formats per device (resolution, fps, pixel format)
 * - Hot-plug detection with configurable poll interval
 * - Interface type detection (USB vs PCIe)
 * - Provides device paths for FFmpeg dshow input
 * - Device profile lookup for hardware-specific optimization
 *
 * On Windows, uses DirectShow (dshow) via COM to enumerate devices.
 * FFmpeg opens capture devices via: -f dshow -i video="Device Name"
 */
class CaptureDeviceManager : public QObject {
    Q_OBJECT

public:
    explicit CaptureDeviceManager(QObject* parent = nullptr);
    ~CaptureDeviceManager() override;

    /// Initialize COM and perform first device scan
    bool initialize();

    /// Shutdown and release COM
    void shutdown();

    /// Force a re-scan of devices
    void rescanDevices();

    /// Get all known devices (thread-safe copy)
    [[nodiscard]] QVector<CaptureDeviceInfo> devices() const;

    /// Get only connected devices
    [[nodiscard]] QVector<CaptureDeviceInfo> connectedDevices() const;

    /// Get connected devices filtered by brand
    [[nodiscard]] QVector<CaptureDeviceInfo> devicesByBrand(DeviceBrand brand) const;

    /// Find a device by ID
    [[nodiscard]] CaptureDeviceInfo deviceById(const QString& deviceId) const;

    /// Number of connected devices
    [[nodiscard]] int connectedCount() const;

    /// Whether a specific device is currently connected
    [[nodiscard]] bool isDeviceConnected(const QString& deviceId) const;

    /// Get the FFmpeg input device name for a capture device
    /// Returns the string to use with -i video="..." for FFmpeg dshow
    [[nodiscard]] static QString ffmpegDeviceName(const CaptureDeviceInfo& device);

    /// Get the optimized profile for a specific device
    [[nodiscard]] static CaptureDeviceProfile profileForDevice(const CaptureDeviceInfo& device);

    /// Hot-plug poll interval (default 2000ms)
    void setHotPlugPollInterval(int ms);
    [[nodiscard]] int hotPlugPollInterval() const { return m_pollIntervalMs; }

signals:
    /// Emitted when device list changes (added, removed, or reconnected)
    void devicesChanged();

    /// Emitted when a specific device is connected
    void deviceConnected(const QString& deviceId, const QString& displayName);

    /// Emitted when a specific device is disconnected
    void deviceDisconnected(const QString& deviceId, const QString& displayName);

private slots:
    void pollDevices();

private:
    void enumerateDirectShow();
    void mergeDeviceList(const QVector<CaptureDeviceInfo>& freshDevices);
    QString detectInterfaceType(const QString& devicePath) const;
    static void classifyDevice(CaptureDeviceInfo& info);

    mutable QMutex m_mutex;
    QVector<CaptureDeviceInfo> m_devices;
    QTimer m_pollTimer;
    int m_pollIntervalMs = 2000;
    bool m_initialized = false;
    bool m_comInitialized = false;
};

} // namespace video
