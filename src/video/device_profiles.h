#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

namespace video {

// ═══════════════════════════════════════════════════════════════════════════════
//  Device brand / category identification
// ═══════════════════════════════════════════════════════════════════════════════

/// Known professional A/V hardware brands
enum class DeviceBrand {
    Unknown = 0,
    Blackmagic,    ///< Blackmagic Design (DeckLink, UltraStudio, ATEM)
    Elgato,        ///< Elgato (HD60, Cam Link, 4K60 Pro)
    Roland,        ///< Roland (V-8HD, VR-1HD, UVC-01)
    Focusrite,     ///< Focusrite (Scarlett, Clarett, Red series)
    Behringer,     ///< Behringer (UMC, U-PHORIA, X32)
    AJA,           ///< AJA (Kona, Corvid, T-TAP)
    Magewell,      ///< Magewell (Pro Capture, USB Capture)
    Datapath,      ///< Datapath (VisionSC, VisionAV)
};

/// Device category
enum class DeviceCategory {
    Unknown = 0,
    VideoCapture,  ///< Video capture card (PCIe or USB)
    AudioInterface,///< Audio interface (USB, Thunderbolt)
    Switcher,      ///< Video switcher with capture output
    Webcam,        ///< Generic webcam
};

/// Interface type
enum class DeviceInterface {
    Unknown = 0,
    USB,           ///< USB 2.0/3.0
    PCIe,          ///< PCI Express
    Thunderbolt,   ///< Thunderbolt 3/4
};

// ═══════════════════════════════════════════════════════════════════════════════
//  Capture device profile — hardware-specific optimization settings
// ═══════════════════════════════════════════════════════════════════════════════

/**
 * @brief Hardware-specific capture optimization profile.
 *
 * Each profile tunes FFmpeg DirectShow capture parameters for a specific
 * brand/model family. These settings ensure optimal latency, buffer sizes,
 * and pixel format selection for professional capture hardware.
 */
struct CaptureDeviceProfile {
    DeviceBrand    brand           = DeviceBrand::Unknown;
    DeviceCategory category        = DeviceCategory::Unknown;
    DeviceInterface deviceInterface = DeviceInterface::Unknown;  ///< Avoid 'interface' — Windows macro conflict

    // ── DirectShow / FFmpeg capture settings ────────────────────
    QString rtbufsize;          ///< Real-time buffer size (e.g. "150M", "256M")
    int     probesize    = 32;  ///< Probe size in bytes (lower = faster start)
    int     analyzeDuration = 0;///< Analysis duration in microseconds (0 = none)
    bool    nobuffer     = true;///< fflags nobuffer
    bool    lowDelay     = true;///< flags low_delay

    // ── Preferred capture format ────────────────────────────────
    QString preferredPixelFormat; ///< e.g. "nv12", "yuyv422", "rawvideo"
    int     preferredWidth  = 0; ///< 0 = don't override
    int     preferredHeight = 0;
    double  preferredFps    = 0.0;

    // ── Decoder settings ────────────────────────────────────────
    int     decoderThreads = 0; ///< 0 = auto
    bool    useHWDecode    = false; ///< Force HW decode for compressed capture
    bool    forceFlush     = false; ///< Force decoder flush on each frame (for raw formats)

    // ── Buffer / latency tuning ─────────────────────────────────
    int     maxConsecutiveErrors = 30;  ///< Before declaring signal lost
    int     captureQueueDepth    = 4;   ///< Frames to pre-buffer
    int     threadPriority       = 0;   ///< 0=normal, 1=above_normal, 2=high

    // ── Audio settings (for audio interfaces) ───────────────────
    int     audioSampleRate     = 48000; ///< Preferred sample rate
    int     audioBufferSizeMs   = 10;    ///< Buffer size in milliseconds
    int     audioChannels       = 2;     ///< Number of channels
    bool    useASIO             = false; ///< Prefer ASIO driver

    // ── Identification ──────────────────────────────────────────
    QString profileName;        ///< Human-readable profile name
    QString notes;              ///< Optimization notes for logs
};

// ═══════════════════════════════════════════════════════════════════════════════
//  Device profile database — identifies and profiles known hardware
// ═══════════════════════════════════════════════════════════════════════════════

/**
 * @brief Database of known professional A/V device profiles.
 *
 * Identifies devices by name (from DirectShow enumeration) and returns
 * optimized capture/audio settings for each brand family.
 *
 * Supported hardware:
 * - Blackmagic DeckLink (Duo, Quad, Mini, 4K Extreme, etc.)
 * - Elgato (HD60 S+, Cam Link 4K, 4K60 Pro MK.2, etc.)
 * - Roland (V-8HD, VR-1HD, UVC-01, etc.)
 * - Focusrite (Scarlett Solo/2i2/4i4/18i20, Clarett+, etc.)
 * - Behringer (UMC22/202HD/404HD, U-PHORIA, etc.)
 */
class DeviceProfileDatabase {
public:
    /// Get the singleton instance
    static DeviceProfileDatabase& instance();

    /// Detect brand from device name (case-insensitive)
    [[nodiscard]] DeviceBrand detectBrand(const QString& deviceName) const;

    /// Detect category from device name and brand
    [[nodiscard]] DeviceCategory detectCategory(const QString& deviceName,
                                                 DeviceBrand brand) const;

    /// Detect interface type from device path
    [[nodiscard]] DeviceInterface detectInterface(const QString& devicePath) const;

    /// Get the optimized profile for a device (by name + path)
    /// Returns the default profile if no specific match found.
    [[nodiscard]] CaptureDeviceProfile profileForDevice(const QString& deviceName,
                                                         const QString& devicePath = {}) const;

    /// Get the default (generic) capture profile
    [[nodiscard]] static CaptureDeviceProfile defaultProfile();

    /// Get all known brand names (for UI display)
    [[nodiscard]] static QStringList knownBrands();

private:
    DeviceProfileDatabase() = default;

    CaptureDeviceProfile buildBlackmagicProfile(const QString& deviceName,
                                                 DeviceInterface iface) const;
    CaptureDeviceProfile buildElgatoProfile(const QString& deviceName,
                                             DeviceInterface iface) const;
    CaptureDeviceProfile buildRolandProfile(const QString& deviceName,
                                             DeviceInterface iface) const;
    CaptureDeviceProfile buildFocusriteProfile(const QString& deviceName) const;
    CaptureDeviceProfile buildBehringerProfile(const QString& deviceName) const;
};

} // namespace video
