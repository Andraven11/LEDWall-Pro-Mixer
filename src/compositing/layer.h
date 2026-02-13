#pragma once

#include <QObject>
#include <QString>
#include <QColor>
#include <QRectF>
#include <QMutex>

#include <atomic>
#include <memory>
#include <cstdint>

namespace video { class InputSource; }
namespace effects { class EffectChain; }

namespace compositing {

// ── Blend modes ──────────────────────────────────────────────────
// Must match the GLSL fragment_shader.glsl constants (BLEND_*)
enum class BlendMode : int {
    Normal      = 0,
    Multiply    = 1,
    Screen      = 2,
    Overlay     = 3,
    SoftLight   = 4,
    HardLight   = 5,
    ColorDodge  = 6,
    ColorBurn   = 7,
    Darken      = 8,
    Lighten     = 9,
    Difference  = 10,
    Exclusion   = 11,
    Hue         = 12,
    Saturation  = 13,
    Color       = 14,
    Luminosity  = 15,
    // ── Mask / Stencil modes ─────────────────────────────────
    MaskAlpha     = 16,  ///< Layer's alpha masks underlying content
    MaskLuminance = 17,  ///< Layer's luminance controls alpha of underlying content
};

/// Human-readable name for a blend mode (for UI)
[[nodiscard]] const char* blendModeName(BlendMode mode) noexcept;

/// Total number of blend modes
inline constexpr int kBlendModeCount = 18;

// ── Transform ────────────────────────────────────────────────────

/// 2D transform applied to a layer inside the composition canvas.
/// All coordinates are normalized [0,1] relative to the output resolution.
struct LayerTransform {
    // Position of the layer's top-left corner (0,0 = top-left of canvas)
    float posX      = 0.0f;
    float posY      = 0.0f;

    // Size (1.0 = full canvas width/height)
    float scaleX    = 1.0f;
    float scaleY    = 1.0f;

    // Rotation in degrees (clockwise)
    float rotation  = 0.0f;

    // Anchor point for rotation/scale (0.5 = center)
    float anchorX   = 0.5f;
    float anchorY   = 0.5f;

    // Crop — amount to trim from each edge [0,1]
    float cropLeft   = 0.0f;
    float cropRight  = 0.0f;
    float cropTop    = 0.0f;
    float cropBottom = 0.0f;

    /// True if this is the identity transform (full-screen, no crop, no rotation)
    [[nodiscard]] bool isIdentity() const noexcept;

    /// Return the visible rectangle after crop+position+scale (in normalized coords)
    [[nodiscard]] QRectF visibleRect() const noexcept;

    /// Reset to identity
    void reset() noexcept;

    bool operator==(const LayerTransform& o) const noexcept = default;
};

// ── Layer ────────────────────────────────────────────────────────

/**
 * @brief A single compositing layer.
 *
 * Wraps an InputSource with transform, blend mode, opacity, and z-order.
 * Layers are owned and ordered by a Scene.
 *
 * Thread-safety: properties can be read/written from any thread; atomic for
 * scalar values, QMutex for transform.
 */
class Layer : public QObject {
    Q_OBJECT

public:
    /// Construct a layer referencing the given source.
    /// The layer does NOT own the source; InputManager retains ownership.
    explicit Layer(const QString& sourceId,
                   video::InputSource* source,
                   QObject* parent = nullptr);

    ~Layer() override;

    // ── Identity ─────────────────────────────────────────────────
    [[nodiscard]] QString id() const noexcept { return m_id; }
    [[nodiscard]] QString name() const noexcept;
    void setName(const QString& name);

    [[nodiscard]] QString sourceId() const;
    [[nodiscard]] video::InputSource* source() const;

    /// Replace the source this layer is bound to (e.g. hot-swap)
    void setSource(const QString& sourceId, video::InputSource* source);

    // ── Visibility ───────────────────────────────────────────────
    [[nodiscard]] bool isVisible() const noexcept { return m_visible.load(std::memory_order_relaxed); }
    void setVisible(bool v);

    [[nodiscard]] bool isSolo() const noexcept { return m_solo.load(std::memory_order_relaxed); }
    void setSolo(bool s);

    [[nodiscard]] bool isLocked() const noexcept { return m_locked.load(std::memory_order_relaxed); }
    void setLocked(bool l);

    // ── Blend ────────────────────────────────────────────────────
    [[nodiscard]] float opacity() const noexcept { return m_opacity.load(std::memory_order_relaxed); }
    void setOpacity(float o);

    [[nodiscard]] BlendMode blendMode() const noexcept {
        return static_cast<BlendMode>(m_blendMode.load(std::memory_order_relaxed));
    }
    void setBlendMode(BlendMode mode);

    // ── Transform ────────────────────────────────────────────────
    [[nodiscard]] LayerTransform transform() const;
    void setTransform(const LayerTransform& t);

    /// Convenience: move to normalized position
    void setPosition(float x, float y);
    /// Convenience: set uniform scale
    void setScale(float sx, float sy);
    /// Convenience: set rotation in degrees
    void setRotation(float degrees);
    /// Convenience: set crop (all edges)
    void setCrop(float left, float top, float right, float bottom);

    // ── Z-order (managed by Scene) ───────────────────────────────
    [[nodiscard]] int zOrder() const noexcept { return m_zOrder.load(std::memory_order_relaxed); }
    void setZOrder(int z);

    // ── Tint / Color overlay ─────────────────────────────────────
    [[nodiscard]] QColor tintColor() const;
    void setTintColor(const QColor& color);

    // ── Effect chain ─────────────────────────────────────────────
    [[nodiscard]] effects::EffectChain* effectChain() const noexcept { return m_effectChain.get(); }

signals:
    void propertyChanged(const QString& layerId, const QString& propertyName);
    void visibilityChanged(const QString& layerId, bool visible);
    void transformChanged(const QString& layerId);

private:
    QString                      m_id;         ///< Unique layer ID (uuid)
    QString                      m_name;       ///< Display name
    QString                      m_sourceId;   ///< ID of the bound InputSource
    video::InputSource*          m_source;      ///< Non-owning pointer

    std::atomic<bool>            m_visible{true};
    std::atomic<bool>            m_solo{false};
    std::atomic<bool>            m_locked{false};
    std::atomic<float>           m_opacity{1.0f};
    std::atomic<int>             m_blendMode{0};  // BlendMode::Normal
    std::atomic<int>             m_zOrder{0};

    mutable QMutex               m_transformMutex;
    LayerTransform               m_transform;

    mutable QMutex               m_tintMutex;
    QColor                       m_tintColor{Qt::white};

    mutable QMutex               m_sourceMutex;
    mutable QMutex               m_nameMutex;

    std::unique_ptr<effects::EffectChain> m_effectChain;

    static inline std::atomic<int> s_nextLayerId{1};
};

} // namespace compositing
