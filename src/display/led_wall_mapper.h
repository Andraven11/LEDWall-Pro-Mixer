#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  LEDWallMapper — pixel mapping engine for LED wall and multi-panel setups.
//
//  Handles:
//    • Panel layout definition (position, size, rotation per panel)
//    • Bezel compensation (gap between physical panels)
//    • Per-panel color calibration (brightness, contrast, gamma, RGB gain)
//    • Pixel-accurate mapping from source content to panel grid
//    • Alignment test pattern generation
//    • Controller protocol stubs (Novastar, Linsn, Colorlight)
//
//  The mapper works in "wall space" — a virtual canvas that represents the
//  entire LED wall surface.  Each panel occupies a region of that canvas,
//  with optional bezel gaps between panels.  Content is cropped and mapped
//  to each panel's pixel grid.
//
//  Usage:
//    LEDWallMapper mapper;
//    mapper.setWallResolution(5760, 1080);  // total wall surface
//    mapper.addPanel({0, 0, 1920, 1080});   // left panel
//    mapper.addPanel({1920, 0, 1920, 1080}); // center
//    mapper.addPanel({3840, 0, 1920, 1080}); // right
//    mapper.setBezelCompensation(0, {0, 4, 0, 0}); // 4px right bezel on panel 0
// ═══════════════════════════════════════════════════════════════════════════════

#include <QObject>
#include <QString>
#include <QRect>
#include <QRectF>
#include <QJsonObject>
#include <QJsonArray>
#include <QMutex>

#include <cmath>
#include <vector>
#include <optional>
#include <algorithm>

#include "display/led_controller_profiles.h"

namespace display {

/// LED controller protocol (for future direct-send support).
enum class LEDControllerType : int {
    None       = 0,   ///< No controller — use GPU output
    Novastar   = 1,   ///< Novastar MCTRL series
    Linsn      = 2,   ///< Linsn TS / RV series
    Colorlight = 3,   ///< Colorlight Z / A series
    Brompton   = 4,   ///< Brompton Tessera
    Custom     = 5    ///< User-defined protocol
};

/// Bezel thickness in pixels (gap between panels).
struct BezelConfig {
    int top    = 0;
    int right  = 0;
    int bottom = 0;
    int left   = 0;

    [[nodiscard]] bool hasBezel() const noexcept {
        return top > 0 || right > 0 || bottom > 0 || left > 0;
    }

    [[nodiscard]] QJsonObject toJson() const {
        QJsonObject j;
        j[QStringLiteral("top")]    = top;
        j[QStringLiteral("right")]  = right;
        j[QStringLiteral("bottom")] = bottom;
        j[QStringLiteral("left")]   = left;
        return j;
    }

    static BezelConfig fromJson(const QJsonObject& j) {
        BezelConfig b;
        b.top    = j[QStringLiteral("top")].toInt(0);
        b.right  = j[QStringLiteral("right")].toInt(0);
        b.bottom = j[QStringLiteral("bottom")].toInt(0);
        b.left   = j[QStringLiteral("left")].toInt(0);
        return b;
    }
};

/// Per-panel color calibration.
struct PanelColorCalibration {
    float brightness = 0.0f;     ///< -1..+1 (0 = neutral)
    float contrast   = 1.0f;     ///< 0..2 (1 = neutral)
    float gamma      = 1.0f;     ///< 0.1..3 (1 = neutral)
    float redGain    = 1.0f;
    float greenGain  = 1.0f;
    float blueGain   = 1.0f;

    [[nodiscard]] bool isNeutral() const noexcept {
        constexpr float eps = 1e-5f;
        return std::abs(brightness) < eps && std::abs(contrast - 1.0f) < eps &&
               std::abs(gamma - 1.0f) < eps && std::abs(redGain - 1.0f) < eps &&
               std::abs(greenGain - 1.0f) < eps && std::abs(blueGain - 1.0f) < eps;
    }

    [[nodiscard]] QJsonObject toJson() const {
        QJsonObject j;
        j[QStringLiteral("brightness")] = static_cast<double>(brightness);
        j[QStringLiteral("contrast")]   = static_cast<double>(contrast);
        j[QStringLiteral("gamma")]      = static_cast<double>(gamma);
        j[QStringLiteral("redGain")]    = static_cast<double>(redGain);
        j[QStringLiteral("greenGain")]  = static_cast<double>(greenGain);
        j[QStringLiteral("blueGain")]   = static_cast<double>(blueGain);
        return j;
    }

    static PanelColorCalibration fromJson(const QJsonObject& j) {
        PanelColorCalibration c;
        c.brightness = static_cast<float>(j[QStringLiteral("brightness")].toDouble(0.0));
        c.contrast   = static_cast<float>(j[QStringLiteral("contrast")].toDouble(1.0));
        c.gamma      = static_cast<float>(j[QStringLiteral("gamma")].toDouble(1.0));
        c.redGain    = static_cast<float>(j[QStringLiteral("redGain")].toDouble(1.0));
        c.greenGain  = static_cast<float>(j[QStringLiteral("greenGain")].toDouble(1.0));
        c.blueGain   = static_cast<float>(j[QStringLiteral("blueGain")].toDouble(1.0));
        return c;
    }
};

/// Configuration for a single LED panel within the wall.
struct PanelConfig {
    int    id         = 0;        ///< Unique panel ID (auto-assigned)
    QString name;                 ///< User-friendly name (e.g. "Panel A1")

    // Position and size in wall-space pixels
    int    x          = 0;
    int    y          = 0;
    int    width      = 1920;
    int    height     = 1080;

    // Physical panel pixel resolution (may differ from wall-space if rotated)
    int    nativeWidth  = 1920;
    int    nativeHeight = 1080;

    float  rotation   = 0.0f;    ///< Rotation in degrees (0, 90, 180, 270 typical)

    BezelConfig          bezel;
    PanelColorCalibration color;

    /// The GPU output index this panel is sent to (for direct-out setups).
    int    outputIndex = -1;      ///< -1 = auto/not assigned

    /// Receiver card model assigned to this panel (optional).
    QString receiverCardModel;    ///< e.g. "MRV328", "A5s", "i5A-F"

    /// Ethernet output port index on the controller feeding this panel.
    int    controllerPort = -1;   ///< -1 = auto/not assigned

    // ── Convenience ──────────────────────────────────────────────

    /// Region this panel occupies in wall space (without bezel compensation).
    [[nodiscard]] QRect wallRect() const noexcept {
        return {x, y, width, height};
    }

    /// Region with bezel compensation applied (content area shrinks).
    [[nodiscard]] QRect contentRect() const noexcept {
        return {x + bezel.left,
                y + bezel.top,
                std::max(0, width - bezel.left - bezel.right),
                std::max(0, height - bezel.top - bezel.bottom)};
    }

    /// Normalized region [0..1] relative to a given wall size.
    [[nodiscard]] QRectF normalizedRect(int wallW, int wallH) const {
        if (wallW <= 0 || wallH <= 0) return {0, 0, 1, 1};
        return {static_cast<double>(x) / wallW,
                static_cast<double>(y) / wallH,
                static_cast<double>(width) / wallW,
                static_cast<double>(height) / wallH};
    }

    [[nodiscard]] QJsonObject toJson() const {
        QJsonObject j;
        j[QStringLiteral("id")]           = id;
        j[QStringLiteral("name")]         = name;
        j[QStringLiteral("x")]            = x;
        j[QStringLiteral("y")]            = y;
        j[QStringLiteral("width")]        = width;
        j[QStringLiteral("height")]       = height;
        j[QStringLiteral("nativeWidth")]  = nativeWidth;
        j[QStringLiteral("nativeHeight")] = nativeHeight;
        j[QStringLiteral("rotation")]     = static_cast<double>(rotation);
        j[QStringLiteral("bezel")]        = bezel.toJson();
        j[QStringLiteral("color")]        = color.toJson();
        j[QStringLiteral("outputIndex")]  = outputIndex;
        j[QStringLiteral("receiverCardModel")] = receiverCardModel;
        j[QStringLiteral("controllerPort")]    = controllerPort;
        return j;
    }

    static PanelConfig fromJson(const QJsonObject& j) {
        PanelConfig p;
        p.id           = j[QStringLiteral("id")].toInt(0);
        p.name         = j[QStringLiteral("name")].toString();
        p.x            = j[QStringLiteral("x")].toInt(0);
        p.y            = j[QStringLiteral("y")].toInt(0);
        p.width        = j[QStringLiteral("width")].toInt(1920);
        p.height       = j[QStringLiteral("height")].toInt(1080);
        p.nativeWidth  = j[QStringLiteral("nativeWidth")].toInt(p.width);
        p.nativeHeight = j[QStringLiteral("nativeHeight")].toInt(p.height);
        p.rotation     = static_cast<float>(j[QStringLiteral("rotation")].toDouble(0.0));
        p.bezel        = BezelConfig::fromJson(j[QStringLiteral("bezel")].toObject());
        p.color        = PanelColorCalibration::fromJson(j[QStringLiteral("color")].toObject());
        p.outputIndex  = j[QStringLiteral("outputIndex")].toInt(-1);
        p.receiverCardModel = j[QStringLiteral("receiverCardModel")].toString();
        p.controllerPort    = j[QStringLiteral("controllerPort")].toInt(-1);
        return p;
    }
};

// ═══════════════════════════════════════════════════════════════════════════════
//  LEDWallMapper
// ═══════════════════════════════════════════════════════════════════════════════

class LEDWallMapper : public QObject {
    Q_OBJECT

public:
    explicit LEDWallMapper(QObject* parent = nullptr);
    ~LEDWallMapper() override;

    // ── Wall canvas ──────────────────────────────────────────────

    /// Total wall resolution (virtual canvas covering all panels).
    [[nodiscard]] int wallWidth() const noexcept { return m_wallWidth; }
    [[nodiscard]] int wallHeight() const noexcept { return m_wallHeight; }
    void setWallResolution(int width, int height);

    /// Auto-calculate wall resolution from panel layout (bounding box).
    void autoCalculateWallResolution();

    // ── Panel management ─────────────────────────────────────────

    /// Add a panel to the wall layout. Returns the assigned panel ID.
    int addPanel(const PanelConfig& config);

    /// Remove a panel by ID. Returns true if found and removed.
    bool removePanel(int panelId);

    /// Update an existing panel's configuration.
    bool updatePanel(int panelId, const PanelConfig& config);

    /// Get panel by ID. Returns std::nullopt if not found.
    [[nodiscard]] std::optional<PanelConfig> panel(int panelId) const;

    /// Get all panels.
    [[nodiscard]] std::vector<PanelConfig> panels() const;

    /// Number of panels.
    [[nodiscard]] int panelCount() const;

    /// Clear all panels.
    void clearPanels();

    // ── Bezel compensation ───────────────────────────────────────

    /// Set bezel config for a specific panel.
    bool setBezelCompensation(int panelId, const BezelConfig& bezel);

    // ── Color calibration ────────────────────────────────────────

    /// Set color calibration for a specific panel.
    bool setPanelColorCalibration(int panelId, const PanelColorCalibration& cal);

    /// Reset all panels to neutral calibration.
    void resetAllCalibration();

    // ── Controller ───────────────────────────────────────────────

    [[nodiscard]] LEDControllerType controllerType() const noexcept { return m_controllerType; }
    void setControllerType(LEDControllerType type);

    [[nodiscard]] QString controllerAddress() const;
    void setControllerAddress(const QString& address);

    // ── Controller profile integration ───────────────────────────

    /// Set a specific controller model (e.g. "MCTRL4K", "VX6S").
    /// Automatically looks up the profile from the database.
    void setControllerModel(const QString& model);

    /// Get the currently selected controller model name.
    [[nodiscard]] QString controllerModel() const;

    /// Get the full controller profile (if a known model is selected).
    [[nodiscard]] std::optional<LEDControllerProfile> controllerProfile() const;

    /// Get all validation warnings for the current layout + controller.
    /// Checks: total pixels, per-port limits, EDID compatibility, cascade depth.
    [[nodiscard]] QStringList validateLayout() const;

    /// Get capacity usage as fraction [0..1]. Returns -1 if no controller set.
    [[nodiscard]] double capacityUsage() const;

    /// Get total pixel count of the current wall layout.
    [[nodiscard]] int totalPixelCount() const;

    /// Get number of output ports needed for the current layout.
    [[nodiscard]] int estimatedPortsNeeded() const;

    /// Get compatible receiver cards for the current controller.
    [[nodiscard]] std::vector<ReceiverCardProfile> compatibleReceiverCards() const;

    /// Get recommended EDID presets for the current controller.
    [[nodiscard]] std::vector<LEDControllerProfile::EDIDPreset> recommendedEDIDPresets() const;

    // ── Presets ──────────────────────────────────────────────────

    /// Common wall layouts.
    void createPreset_3x1(int panelW, int panelH);      ///< 3 panels side-by-side
    void createPreset_2x2(int panelW, int panelH);      ///< 2×2 grid
    void createPreset_4x1(int panelW, int panelH);      ///< 4 panels side-by-side
    void createPreset_Custom(int cols, int rows, int panelW, int panelH);

    // ── Serialization ────────────────────────────────────────────

    [[nodiscard]] QJsonObject toJson() const;
    bool fromJson(const QJsonObject& json);

    /// Save wall config to file.
    bool saveToFile(const QString& filePath) const;

    /// Load wall config from file.
    bool loadFromFile(const QString& filePath);

signals:
    void wallResolutionChanged(int width, int height);
    void panelAdded(int panelId);
    void panelRemoved(int panelId);
    void panelUpdated(int panelId);
    void layoutChanged();
    void controllerModelChanged(const QString& model);
    void validationWarning(const QString& message);
    void capacityChanged(double usageFraction);

private:
    int findPanelIndex(int panelId) const;

    mutable QMutex m_mutex;

    int m_wallWidth  = 1920;
    int m_wallHeight = 1080;

    std::vector<PanelConfig> m_panels;
    int m_nextPanelId = 1;

    LEDControllerType m_controllerType = LEDControllerType::None;
    QString           m_controllerAddress;
    QString           m_controllerModel;
    std::optional<LEDControllerProfile> m_controllerProfile;
};

} // namespace display
