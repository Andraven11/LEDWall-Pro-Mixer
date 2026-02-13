#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  PiPPresets — Picture-in-Picture preset layouts for layers.
//
//  Provides predefined layout positions for common PiP use cases:
//    • Corner insets (small, medium, large at each corner)
//    • Split-screen (horizontal, vertical, diagonal)
//    • Side-by-side, stacked, grid (2x2, 3x3)
//    • Custom presets (user-defined)
//
//  Each preset is a LayerTransform with optional border/shadow decoration.
// ═══════════════════════════════════════════════════════════════════════════════

#include <QString>
#include <QColor>
#include <QJsonObject>

#include <vector>
#include <memory>

#include "compositing/layer.h"

namespace animation { class KeyframeTimeline; }

namespace compositing {

/// Visual decoration for PiP windows (border and drop shadow).
struct PiPDecoration {
    bool    hasBorder    = false;
    float   borderWidth  = 0.003f;   ///< Normalized border width
    QColor  borderColor  = QColor(255, 255, 255, 200);

    bool    hasShadow    = false;
    float   shadowOffset = 0.005f;   ///< Normalized shadow offset
    float   shadowBlur   = 0.01f;    ///< Normalized shadow blur radius
    QColor  shadowColor  = QColor(0, 0, 0, 128);

    float   cornerRadius = 0.0f;     ///< Normalized corner radius (0 = square)

    [[nodiscard]] bool hasDecoration() const noexcept {
        return hasBorder || hasShadow;
    }

    [[nodiscard]] QJsonObject toJson() const;
    static PiPDecoration fromJson(const QJsonObject& json);
};

// ── PiP animated transition types ────────────────────────────────
/// Direction from which the PiP window enters or exits the canvas.
enum class PiPTransitionDir : int {
    Auto = 0,       ///< Infer from preset corner position
    Left,
    Right,
    Top,
    Bottom,
};

/// Animation style for PiP preset application.
enum class PiPTransitionType : int {
    None    = 0,    ///< Instant (legacy behavior)
    FlyIn,          ///< Slide into position from off-screen
    FlyOut,         ///< Slide out of current position off-screen
    Bounce,         ///< FlyIn with elastic overshoot
    Resize,         ///< Smoothly scale from current to target size
    FadeIn,         ///< Fade opacity from 0 → 1 while moving
};

/// Human-readable name for a PiP transition type (for UI).
[[nodiscard]] const char* pipTransitionTypeName(PiPTransitionType type) noexcept;

/// Parameters controlling how a PiP preset is animated into position.
struct PiPTransitionParams {
    PiPTransitionType type     = PiPTransitionType::None;
    PiPTransitionDir  dir      = PiPTransitionDir::Auto;
    int               durationMs = 400;    ///< Animation duration in ms
    bool              easeInOut  = true;    ///< EaseInOut (true) or Linear (false)

    [[nodiscard]] QJsonObject toJson() const;
    static PiPTransitionParams fromJson(const QJsonObject& json);
};

/// A complete PiP preset combining name, transform, decoration and animation.
struct PiPPreset {
    QString              name;          ///< Display name (e.g. "Bottom-Right Small")
    QString              category;      ///< Group (e.g. "Corner", "Split", "Grid")
    LayerTransform       transform;     ///< Target position and scale
    PiPDecoration        decoration;    ///< Visual decoration
    PiPTransitionParams  transition;    ///< Animated transition (default: instant)
    bool                 isBuiltIn = true;  ///< Built-in vs user-created

    [[nodiscard]] QJsonObject toJson() const;
    static PiPPreset fromJson(const QJsonObject& json);
};

/**
 * @brief Factory for built-in and user-defined PiP presets.
 *
 * Provides a library of common PiP layouts. User-created presets are
 * serialized to JSON for persistence.
 */
class PiPPresetLibrary {
public:
    PiPPresetLibrary();
    ~PiPPresetLibrary() = default;

    /// All presets (built-in + user).
    [[nodiscard]] const std::vector<PiPPreset>& presets() const noexcept { return m_presets; }

    /// Get presets filtered by category.
    [[nodiscard]] std::vector<PiPPreset> presetsByCategory(const QString& category) const;

    /// Get all category names.
    [[nodiscard]] std::vector<QString> categories() const;

    /// Find a preset by name. Returns nullptr if not found.
    [[nodiscard]] const PiPPreset* findPreset(const QString& name) const;

    /// Add a user-defined preset.
    void addUserPreset(const PiPPreset& preset);

    /// Remove a user-defined preset by name. Returns false if not found or built-in.
    bool removeUserPreset(const QString& name);

    /// Apply a preset to a layer with optional animation.
    /// If the preset has a transition (type != None), creates a KeyframeTimeline
    /// that interpolates from the layer's current transform to the preset transform
    /// over the configured duration. The returned timeline must be added to an
    /// AnimationEngine for playback. Returns nullptr for instant (None) transitions.
    /// @param layer   the target layer (transform is read for the starting state)
    /// @param preset  the preset to apply
    /// @return        a newly allocated KeyframeTimeline, or nullptr if instant
    std::unique_ptr<animation::KeyframeTimeline> applyPresetAnimated(
        Layer* layer, const PiPPreset& preset) const;

    /// Number of presets.
    [[nodiscard]] int count() const { return static_cast<int>(m_presets.size()); }

    // ── Serialization ────────────────────────────────────────────
    /// Save user presets to JSON.
    [[nodiscard]] QJsonObject toJson() const;

    /// Load user presets from JSON. Built-in presets are always regenerated.
    void loadFromJson(const QJsonObject& json);

private:
    void createBuiltInPresets();

    std::vector<PiPPreset> m_presets;
};

} // namespace compositing
