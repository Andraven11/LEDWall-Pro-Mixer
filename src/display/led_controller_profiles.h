#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  LED Controller Profiles — comprehensive database of LED wall processors
//  and receiver cards from all major manufacturers.
//
//  This file provides hardware specification profiles so the software can:
//    • Validate GPU output resolution against controller input limits
//    • Warn when total pixel load exceeds controller capacity
//    • Set correct EDID/custom resolution for the controller
//    • Apply controller-specific color/gamma curves
//    • Match Ethernet output topology (sender → receiver card mapping)
//    • Support per-port loading constraints
//    • Track receiver card specifications (pixels per card, HUB ports)
//
//  Supported manufacturers (priority: Novastar first):
//    Novastar  — MCTRL300/600/660/4K, NovaPro HD/UHD, VX4S/VX6S/VX1000
//    Linsn     — TS802D/TS921/TS952+
//    Colorlight— A35/Z6/X16/S2
//    Brompton  — Tessera M2/SX40/S4/S8
//    AOTO      — typically uses generic/Novastar processing
//    Absen     — typically uses Novastar/Colorlight
//    ROE Visual— partners with Brompton Tessera
//    dbstar    — DBS-HVT11IN/13IN
//
//  Copyright © 2025 LEDWall Pro Mixer — All rights reserved.
// ═══════════════════════════════════════════════════════════════════════════════

#include <QString>
#include <QStringList>
#include <QJsonObject>
#include <QJsonArray>
#include <QSize>

#include <vector>
#include <optional>

namespace display {

// ─── Enums ───────────────────────────────────────────────────────────────────

/// Video input connectors on the controller.
enum class ControllerInputType : int {
    DVI_D      = 0,
    HDMI_1_4   = 1,
    HDMI_2_0   = 2,
    DisplayPort= 3,
    SDI_3G     = 4,
    SDI_12G    = 5,
    HDBaseT    = 6,
    USB        = 7,    ///< USB for config only (e.g. Linsn TS802D)
    Fiber      = 8,
    Custom     = 9
};

/// Data output connector from controller to receiver cards.
enum class ControllerOutputType : int {
    Ethernet_100M  = 0,   ///< Standard 100 Mbps Ethernet (RJ45)
    Ethernet_1G    = 1,   ///< Gigabit Ethernet
    Ethernet_10G   = 2,   ///< 10G Ethernet (Brompton SX40)
    Fiber_Single   = 3,   ///< Single-mode fiber
    Fiber_Multi    = 4,   ///< Multi-mode fiber
    Custom         = 5
};

/// Color processing bit depth.
enum class ColorBitDepth : int {
    Bit8     = 8,
    Bit10    = 10,
    Bit12    = 12,
    Bit14    = 14,
    Bit16    = 16
};

/// Gamma curve type used by the controller.
enum class GammaCurveType : int {
    Linear    = 0,
    sRGB      = 1,    ///< Standard sRGB 2.2
    Gamma2_2  = 2,    ///< Pure 2.2 power curve
    Gamma2_4  = 3,    ///< BT.1886 / broadcast
    Gamma2_6  = 4,    ///< Cinema dark room
    CustomLUT = 5,    ///< Point-by-point LUT from calibration
    Perceptual= 6     ///< Controller-specific perceptual curve
};

/// Receiver card HUB connector type.
enum class ReceiverHubType : int {
    HUB75   = 0,   ///< Standard 16-pin (most common)
    HUB75E  = 1,   ///< Extended HUB75 (extra address lines)
    HUB320  = 2,   ///< Novastar Hub320
    HUB12   = 3,   ///< Older 12-pin HUB
    Custom  = 4
};

// ─── Receiver Card Profile ──────────────────────────────────────────────────

/// Specification of a receiving card (sits behind the LED panels).
struct ReceiverCardProfile {
    QString model;                 ///< e.g. "MRV300", "A5s", "i5A-F"
    QString manufacturer;          ///< e.g. "Novastar", "Colorlight"

    int maxPixelsWidth  = 256;     ///< Max horizontal pixels per card
    int maxPixelsHeight = 256;     ///< Max vertical pixels per card
    int maxTotalPixels  = 65536;   ///< Max total pixels (W × H may be flexible)

    ReceiverHubType hubType = ReceiverHubType::HUB75;
    int hubPorts            = 16;  ///< Number of HUB output connectors

    ColorBitDepth colorDepth = ColorBitDepth::Bit14;
    int refreshRate          = 3840; ///< Max refresh rate in Hz (PWM, not video)

    bool supportsCalibration = true;  ///< Per-module calibration support
    bool supportsGrayScale16 = false; ///< 16-bit grayscale
    bool supportsHDR         = false; ///< HDR processing on card

    [[nodiscard]] QJsonObject toJson() const {
        QJsonObject j;
        j[QStringLiteral("model")]            = model;
        j[QStringLiteral("manufacturer")]     = manufacturer;
        j[QStringLiteral("maxPixelsWidth")]   = maxPixelsWidth;
        j[QStringLiteral("maxPixelsHeight")]  = maxPixelsHeight;
        j[QStringLiteral("maxTotalPixels")]   = maxTotalPixels;
        j[QStringLiteral("hubType")]          = static_cast<int>(hubType);
        j[QStringLiteral("hubPorts")]         = hubPorts;
        j[QStringLiteral("colorDepth")]       = static_cast<int>(colorDepth);
        j[QStringLiteral("refreshRate")]      = refreshRate;
        j[QStringLiteral("supportsCalibration")] = supportsCalibration;
        j[QStringLiteral("supportsHDR")]      = supportsHDR;
        return j;
    }
};

// ─── Controller Output Port ─────────────────────────────────────────────────

/// A single Ethernet/fiber output port on the controller.
struct ControllerOutputPort {
    int portIndex            = 0;
    ControllerOutputType type = ControllerOutputType::Ethernet_1G;
    int maxPixelsPerPort     = 650000;   ///< Max pixel load for this port
    int maxWidthPerPort      = 4096;     ///< Max horizontal span
    int maxHeightPerPort     = 2160;     ///< Max vertical span
    bool supportsBackup      = false;    ///< Redundancy / backup port
};

// ─── Controller Input ────────────────────────────────────────────────────────

/// A video input on the controller.
struct ControllerInput {
    int inputIndex             = 0;
    ControllerInputType type   = ControllerInputType::HDMI_2_0;
    int maxWidth               = 3840;
    int maxHeight              = 2160;
    int maxRefreshHz           = 60;
    bool supportsCustomEDID    = true;   ///< Can we push a custom EDID?
    bool supportsInterlaced    = false;
};

// ═══════════════════════════════════════════════════════════════════════════════
//  LEDControllerProfile — full specification for a controller/processor
// ═══════════════════════════════════════════════════════════════════════════════

struct LEDControllerProfile {
    // ── Identity ─────────────────────────────────────────────────
    QString model;                ///< e.g. "MCTRL4K", "VX6S", "TS952+"
    QString manufacturer;         ///< e.g. "Novastar", "Linsn", "Colorlight"
    QString series;               ///< e.g. "MCTRL", "NovaPro", "VX", "Tessera"
    QString description;          ///< Human-readable summary

    // ── Capacity ─────────────────────────────────────────────────
    int maxTotalPixels       = 0; ///< Max total loading capacity (all outputs combined)
    int maxWidthSingleOutput = 0; ///< Max width on a single output port
    int maxHeightSingleOutput= 0; ///< Max height on a single output port
    int maxCascadeDepth      = 0; ///< Max receiver cards chained on one port

    // ── Video Inputs ─────────────────────────────────────────────
    std::vector<ControllerInput> inputs;

    // ── Data Outputs ─────────────────────────────────────────────
    std::vector<ControllerOutputPort> outputs;
    int outputPortCount      = 0; ///< Total Ethernet/fiber output ports

    // ── Color Processing ─────────────────────────────────────────
    ColorBitDepth colorDepth = ColorBitDepth::Bit16;
    GammaCurveType defaultGamma = GammaCurveType::Gamma2_2;
    bool supportsCustomGamma = true;
    bool supportsPointByPointCalibration = false;
    bool supports3DLUT       = false;    ///< 3D lookup table support
    bool supportsHDR10       = false;
    bool supportsHLG         = false;

    // ── Features ─────────────────────────────────────────────────
    bool supportsCustomEDID  = true;     ///< Can set arbitrary EDID resolution
    bool supportsHotBackup   = false;    ///< Hot-backup with redundant controller
    bool supportsPresetSwitch= false;    ///< Switch between saved presets live
    bool supportsBrightnessLock = true;  ///< Lock brightness from software
    bool supportsDaisyChain  = false;    ///< Cascade controller outputs

    // ── Compatible Receiver Cards ────────────────────────────────
    QStringList compatibleReceiverCards;  ///< Model names that work with this controller

    // ── Recommended EDID Resolutions ─────────────────────────────
    /// Common EDID resolutions this controller accepts reliably.
    /// Format: {width, height, refreshHz}.
    struct EDIDPreset {
        int width;
        int height;
        int refreshHz;
        QString label;    ///< e.g. "1920×1080@60 (Native)"
    };
    std::vector<EDIDPreset> recommendedEDID;

    // ── Convenience ──────────────────────────────────────────────

    /// Check if a given resolution fits within this controller's capacity.
    [[nodiscard]] bool canHandleResolution(int w, int h) const noexcept {
        const int totalPixels = w * h;
        return totalPixels <= maxTotalPixels;
    }

    /// Check if a single port can handle the given pixel span.
    [[nodiscard]] bool portCanHandle(int w, int h) const noexcept {
        return w <= maxWidthSingleOutput && h <= maxHeightSingleOutput;
    }

    /// Estimate how many output ports are needed for a given total resolution.
    [[nodiscard]] int estimatePortsNeeded(int totalPixels) const {
        if (outputPortCount <= 0 || outputs.empty()) return 1;
        const int pixelsPerPort = outputs[0].maxPixelsPerPort;
        if (pixelsPerPort <= 0) return 1;
        return (totalPixels + pixelsPerPort - 1) / pixelsPerPort;
    }

    [[nodiscard]] QString displayName() const {
        return QStringLiteral("%1 %2").arg(manufacturer, model);
    }

    [[nodiscard]] QJsonObject toJson() const {
        QJsonObject j;
        j[QStringLiteral("model")]         = model;
        j[QStringLiteral("manufacturer")]  = manufacturer;
        j[QStringLiteral("series")]        = series;
        j[QStringLiteral("maxTotalPixels")]= maxTotalPixels;
        j[QStringLiteral("maxWidth")]      = maxWidthSingleOutput;
        j[QStringLiteral("maxHeight")]     = maxHeightSingleOutput;
        j[QStringLiteral("outputPorts")]   = outputPortCount;
        j[QStringLiteral("colorDepth")]    = static_cast<int>(colorDepth);
        j[QStringLiteral("supportsHDR10")] = supportsHDR10;
        j[QStringLiteral("supports3DLUT")] = supports3DLUT;
        j[QStringLiteral("supportsCustomEDID")] = supportsCustomEDID;
        return j;
    }
};

// ═══════════════════════════════════════════════════════════════════════════════
//  LEDControllerDatabase — factory for pre-built profiles
// ═══════════════════════════════════════════════════════════════════════════════

class LEDControllerDatabase {
public:
    // ── Novastar Controllers ─────────────────────────────────────

    /// MCTRL300 — entry-level, DVI input, 1.3M pixels
    static LEDControllerProfile novastar_MCTRL300();

    /// MCTRL600 — mid-range, DVI input, 2.3M pixels
    static LEDControllerProfile novastar_MCTRL600();

    /// MCTRL660 — HDMI+DVI inputs, 2.6M pixels, 16-bit
    static LEDControllerProfile novastar_MCTRL660();

    /// MCTRL4K — 4K HDMI2.0, 8.3M pixels
    static LEDControllerProfile novastar_MCTRL4K();

    /// NovaPro HD — multi-input, 2.6M pixels, presets
    static LEDControllerProfile novastar_NovaProHD();

    /// NovaPro UHD Jr — 4K60, 3.9M pixels
    static LEDControllerProfile novastar_NovaProUHD_Jr();

    /// NovaPro UHD — full 4K, 10.4M pixels
    static LEDControllerProfile novastar_NovaProUHD();

    /// VX4S — 4 Ethernet, HDMI+DVI, 2.3M pixels
    static LEDControllerProfile novastar_VX4S();

    /// VX6S — 6 Ethernet, 3.9M pixels
    static LEDControllerProfile novastar_VX6S();

    /// VX1000 — 10 Ethernet, 10.4M pixels
    static LEDControllerProfile novastar_VX1000();

    /// VX16S — 16 Ethernet, massive capacity
    static LEDControllerProfile novastar_VX16S();

    // ── Novastar Receiver Cards ──────────────────────────────────

    static ReceiverCardProfile novastar_MRV300();
    static ReceiverCardProfile novastar_MRV328();
    static ReceiverCardProfile novastar_MRV330();
    static ReceiverCardProfile novastar_MRV336();
    static ReceiverCardProfile novastar_A5s();
    static ReceiverCardProfile novastar_A8();
    static ReceiverCardProfile novastar_A10sPlus();

    // ── Linsn Controllers ────────────────────────────────────────

    /// TS802D — classic DVI sender, 1.3M pixels
    static LEDControllerProfile linsn_TS802D();

    /// TS921 — HDMI+DVI, 2.6M pixels
    static LEDControllerProfile linsn_TS921();

    /// TS952+ — multi-input, 5.2M pixels
    static LEDControllerProfile linsn_TS952Plus();

    // ── Linsn Receiver Cards ─────────────────────────────────────

    static ReceiverCardProfile linsn_RV908();
    static ReceiverCardProfile linsn_RV908T();
    static ReceiverCardProfile linsn_RV916();

    // ── Colorlight Controllers ───────────────────────────────────

    /// A35 — HDMI, 1.3M pixels
    static LEDControllerProfile colorlight_A35();

    /// Z6 — HDMI, 2.6M pixels
    static LEDControllerProfile colorlight_Z6();

    /// X16 — 16 Ethernet, large capacity
    static LEDControllerProfile colorlight_X16();

    // ── Colorlight Receiver Cards ────────────────────────────────

    static ReceiverCardProfile colorlight_i5AF();
    static ReceiverCardProfile colorlight_5A75B();

    // ── Brompton Tessera Controllers ─────────────────────────────

    /// Tessera M2 — 2 outputs, HDMI, 2.3M pixels
    static LEDControllerProfile brompton_TesseraM2();

    /// Tessera S4 — 4 outputs, HDMI+DP, 4.6M pixels
    static LEDControllerProfile brompton_TesseraS4();

    /// Tessera S8 — 8 outputs, HDMI+DP, 9.2M pixels
    static LEDControllerProfile brompton_TesseraS8();

    /// Tessera SX40 — 10G, massive capacity, HDR
    static LEDControllerProfile brompton_TesseraSX40();

    // ── Brompton Receiver Cards ──────────────────────────────────

    static ReceiverCardProfile brompton_TesseraR2();
    static ReceiverCardProfile brompton_TesseraR2Plus();

    // ── dbstar Controllers ───────────────────────────────────────

    static LEDControllerProfile dbstar_HVT13IN();

    // ── Aggregate helpers ────────────────────────────────────────

    /// Get all supported controller profiles (cached — lazy-initialized once).
    static const std::vector<LEDControllerProfile>& allControllers();

    /// Get all receiver card profiles (cached — lazy-initialized once).
    static const std::vector<ReceiverCardProfile>& allReceiverCards();

    /// Find controller by model name (case-insensitive).
    static std::optional<LEDControllerProfile> findController(const QString& model);

    /// Find receiver card by model name.
    static std::optional<ReceiverCardProfile> findReceiverCard(const QString& model);

    /// Get all controllers from a specific manufacturer.
    static std::vector<LEDControllerProfile> controllersByManufacturer(const QString& manufacturer);

    /// Get all receiver cards compatible with a given controller model.
    static std::vector<ReceiverCardProfile> receiverCardsForController(const QString& controllerModel);
};

} // namespace display
