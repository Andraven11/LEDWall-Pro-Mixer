#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  OutputDevice — immutable descriptor for a single output destination.
//
//  Three kinds:
//    Physical  – a real monitor detected via QScreen (HDMI, DP, …)
//    Virtual   – a software-rendered window that simulates a display
//    NDI       – an NDI network output
//
//  This file intentionally has NO dependencies on Qt widgets, GPU, or
//  networking so it can be included anywhere without pulling in extras.
// ═══════════════════════════════════════════════════════════════════════════════

#include <QString>
#include <QSize>
#include <QPoint>

namespace display {

/// Type of output device.
enum class OutputType : int {
    Physical = 0,   ///< Real hardware monitor
    Virtual  = 1,   ///< Simulated on-screen display
    NDI      = 2,   ///< NDI network output
    LEDWall  = 3,   ///< LED wall (multi-panel, arbitrary resolution)
    Spout    = 4    ///< Spout shared texture output
};

/// Connection technology for physical outputs.
enum class ConnectionKind : int {
    Unknown = 0,
    HDMI,
    DisplayPort,
    SDI,
    USBC,
    DVI,
    VGA,
    Internal,       ///< Laptop panel
    NDI,            ///< NDI protocol (used with OutputType::NDI)
    Virtual,        ///< No physical cable (OutputType::Virtual)
    Spout           ///< Spout shared texture (OutputType::Spout)
};

// ─── Conversion helpers ──────────────────────────────────────────────────────

[[nodiscard]] inline QString connectionKindToString(ConnectionKind k) noexcept {
    switch (k) {
    case ConnectionKind::HDMI:        return QStringLiteral("HDMI");
    case ConnectionKind::DisplayPort: return QStringLiteral("DP");
    case ConnectionKind::SDI:         return QStringLiteral("SDI");
    case ConnectionKind::USBC:        return QStringLiteral("USB-C");
    case ConnectionKind::DVI:         return QStringLiteral("DVI");
    case ConnectionKind::VGA:         return QStringLiteral("VGA");
    case ConnectionKind::Internal:    return QStringLiteral("INT");
    case ConnectionKind::NDI:         return QStringLiteral("NDI");
    case ConnectionKind::Virtual:     return QStringLiteral("VIRT");
    case ConnectionKind::Spout:       return QStringLiteral("SPOUT");
    default:                          return QStringLiteral("AUTO");
    }
}

[[nodiscard]] inline QString outputTypeToString(OutputType t) noexcept {
    switch (t) {
    case OutputType::Physical: return QStringLiteral("Physical");
    case OutputType::Virtual:  return QStringLiteral("Virtual");
    case OutputType::NDI:      return QStringLiteral("NDI");
    case OutputType::LEDWall:  return QStringLiteral("LED Wall");
    case OutputType::Spout:    return QStringLiteral("Spout");
    default:                   return QStringLiteral("Unknown");
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  OutputDevice — read/write descriptor
// ═══════════════════════════════════════════════════════════════════════════════

struct OutputDevice {
    /// Stable unique id (e.g. "phys-3a7b2c91", "virtual-0", "ndi-0")
    QString       id;

    /// Human-readable label shown in the UI (may be user-renamed)
    QString       name;

    /// Original system name from QScreen (e.g. "\\\\.\\DISPLAY1").
    /// Used as cache key for config persistence across unplug/replug.
    /// Empty for Virtual/NDI outputs.
    QString       nativeName;

    /// Category
    OutputType    type        = OutputType::Physical;
    ConnectionKind connection = ConnectionKind::Unknown;

    /// Native or configured resolution
    int           width       = 1920;
    int           height      = 1080;
    int           refreshHz   = 60;

    /// Desktop position (relevant for physical screens)
    QPoint        position    {0, 0};

    /// True for the primary monitor
    bool          isPrimary   = false;

    /// True while the device is actively reachable / plugged in
    bool          connected   = true;

    // ── Convenience ──────────────────────────────────────────────

    [[nodiscard]] QSize resolution() const noexcept { return {width, height}; }

    [[nodiscard]] double aspectRatio() const noexcept {
        return (height > 0) ? static_cast<double>(width) / height : 16.0 / 9.0;
    }

    [[nodiscard]] QString displayLabel() const {
        return QStringLiteral("%1 — %2×%3 %4Hz (%5)")
            .arg(name)
            .arg(width).arg(height).arg(refreshHz)
            .arg(connectionKindToString(connection));
    }

    [[nodiscard]] bool isPhysical() const noexcept { return type == OutputType::Physical; }
    [[nodiscard]] bool isVirtual()  const noexcept { return type == OutputType::Virtual; }
    [[nodiscard]] bool isNDI()      const noexcept { return type == OutputType::NDI; }
    [[nodiscard]] bool isLEDWall()  const noexcept { return type == OutputType::LEDWall; }
    [[nodiscard]] bool isSpout()    const noexcept { return type == OutputType::Spout; }

    bool operator==(const OutputDevice& o) const noexcept { return id == o.id; }
    bool operator!=(const OutputDevice& o) const noexcept { return id != o.id; }
};

} // namespace display
