#include "compositing/layer.h"
#include "effects/effect.h"
#include "video/input_source.h"
#include "core/logger.h"

#include <QUuid>

#include <algorithm>
#include <cmath>

namespace compositing {

// ── BlendMode helpers ────────────────────────────────────────────

const char* blendModeName(BlendMode mode) noexcept {
    switch (mode) {
        case BlendMode::Normal:     return "Normal";
        case BlendMode::Multiply:   return "Multiply";
        case BlendMode::Screen:     return "Screen";
        case BlendMode::Overlay:    return "Overlay";
        case BlendMode::SoftLight:  return "Soft Light";
        case BlendMode::HardLight:  return "Hard Light";
        case BlendMode::ColorDodge: return "Color Dodge";
        case BlendMode::ColorBurn:  return "Color Burn";
        case BlendMode::Darken:     return "Darken";
        case BlendMode::Lighten:    return "Lighten";
        case BlendMode::Difference: return "Difference";
        case BlendMode::Exclusion:  return "Exclusion";
        case BlendMode::Hue:        return "Hue";
        case BlendMode::Saturation: return "Saturation";
        case BlendMode::Color:      return "Color";
        case BlendMode::Luminosity: return "Luminosity";
        case BlendMode::MaskAlpha:     return "Mask (Alpha)";
        case BlendMode::MaskLuminance: return "Mask (Luminance)";
    }
    return "Unknown";
}

// ── LayerTransform ───────────────────────────────────────────────

bool LayerTransform::isIdentity() const noexcept {
    return posX == 0.0f && posY == 0.0f
        && scaleX == 1.0f && scaleY == 1.0f
        && rotation == 0.0f
        && anchorX == 0.5f && anchorY == 0.5f
        && cropLeft == 0.0f && cropRight == 0.0f
        && cropTop == 0.0f && cropBottom == 0.0f;
}

QRectF LayerTransform::visibleRect() const noexcept {
    const float visW = scaleX * (1.0f - cropLeft - cropRight);
    const float visH = scaleY * (1.0f - cropTop  - cropBottom);
    return QRectF(
        static_cast<double>(posX + scaleX * cropLeft),
        static_cast<double>(posY + scaleY * cropTop),
        static_cast<double>(std::max(0.0f, visW)),
        static_cast<double>(std::max(0.0f, visH))
    );
}

void LayerTransform::reset() noexcept {
    *this = LayerTransform{};
}

// ── Layer ────────────────────────────────────────────────────────

Layer::Layer(const QString& sourceId,
             video::InputSource* source,
             QObject* parent)
    : QObject(parent)
    , m_id(QUuid::createUuid().toString(QUuid::WithoutBraces))
    , m_sourceId(sourceId)
    , m_source(source)
{
    // Default name from source display name or id
    if (source) {
        m_name = source->name().isEmpty() ? sourceId : source->name();
    } else {
        m_name = QStringLiteral("Layer %1").arg(s_nextLayerId);
    }
    ++s_nextLayerId;

    // Create per-layer effect chain
    m_effectChain = std::make_unique<effects::EffectChain>(this);
}

Layer::~Layer() = default;

// ── Name ─────────────────────────────────────────────────────────

QString Layer::name() const noexcept {
    QMutexLocker lock(&m_nameMutex);
    return m_name;
}

void Layer::setName(const QString& name) {
    {
        QMutexLocker lock(&m_nameMutex);
        if (m_name == name) return;
        m_name = name;
    }
    emit propertyChanged(m_id, QStringLiteral("name"));
}

// ── Source ────────────────────────────────────────────────────────

QString Layer::sourceId() const {
    QMutexLocker lock(&m_sourceMutex);
    return m_sourceId;
}

video::InputSource* Layer::source() const {
    QMutexLocker lock(&m_sourceMutex);
    return m_source;
}

void Layer::setSource(const QString& sourceId, video::InputSource* source) {
    {
        QMutexLocker lock(&m_sourceMutex);
        m_sourceId = sourceId;
        m_source = source;
    }
    emit propertyChanged(m_id, QStringLiteral("source"));
}

// ── Visibility ───────────────────────────────────────────────────

void Layer::setVisible(bool v) {
    if (m_visible.exchange(v, std::memory_order_relaxed) != v) {
        emit visibilityChanged(m_id, v);
    }
}

void Layer::setSolo(bool s) {
    if (m_solo.exchange(s, std::memory_order_relaxed) != s)
        emit propertyChanged(m_id, QStringLiteral("solo"));
}

void Layer::setLocked(bool l) {
    if (m_locked.exchange(l, std::memory_order_relaxed) != l)
        emit propertyChanged(m_id, QStringLiteral("locked"));
}

// ── Blend ────────────────────────────────────────────────────────

void Layer::setOpacity(float o) {
    const float clamped = std::clamp(o, 0.0f, 1.0f);
    // Use integer bit comparison for exact float equality (no epsilon needed
    // since we only care about identical stored values, not near-equality).
    const float prev = m_opacity.exchange(clamped, std::memory_order_relaxed);
    if (prev != clamped)
        emit propertyChanged(m_id, QStringLiteral("opacity"));
}

void Layer::setBlendMode(BlendMode mode) {
    const int val = static_cast<int>(mode);
    if (m_blendMode.exchange(val, std::memory_order_relaxed) != val)
        emit propertyChanged(m_id, QStringLiteral("blendMode"));
}

// ── Transform ────────────────────────────────────────────────────

LayerTransform Layer::transform() const {
    QMutexLocker lock(&m_transformMutex);
    return m_transform;
}

void Layer::setTransform(const LayerTransform& t) {
    {
        QMutexLocker lock(&m_transformMutex);
        if (m_transform == t) return;
        m_transform = t;
    }
    emit transformChanged(m_id);
}

void Layer::setPosition(float x, float y) {
    {
        QMutexLocker lock(&m_transformMutex);
        m_transform.posX = x;
        m_transform.posY = y;
    }
    emit transformChanged(m_id);
}

void Layer::setScale(float sx, float sy) {
    {
        QMutexLocker lock(&m_transformMutex);
        m_transform.scaleX = sx;
        m_transform.scaleY = sy;
    }
    emit transformChanged(m_id);
}

void Layer::setRotation(float degrees) {
    {
        QMutexLocker lock(&m_transformMutex);
        m_transform.rotation = degrees;
    }
    emit transformChanged(m_id);
}

void Layer::setCrop(float left, float top, float right, float bottom) {
    {
        QMutexLocker lock(&m_transformMutex);
        m_transform.cropLeft   = std::clamp(left, 0.0f, 1.0f);
        m_transform.cropTop    = std::clamp(top, 0.0f, 1.0f);
        m_transform.cropRight  = std::clamp(right, 0.0f, 1.0f);
        m_transform.cropBottom = std::clamp(bottom, 0.0f, 1.0f);
    }
    emit transformChanged(m_id);
}

// ── Z-order ──────────────────────────────────────────────────────

void Layer::setZOrder(int z) {
    m_zOrder.store(z, std::memory_order_relaxed);
    emit propertyChanged(m_id, QStringLiteral("zOrder"));
}

// ── Tint ─────────────────────────────────────────────────────────

QColor Layer::tintColor() const {
    QMutexLocker lock(&m_tintMutex);
    return m_tintColor;
}

void Layer::setTintColor(const QColor& color) {
    {
        QMutexLocker lock(&m_tintMutex);
        if (m_tintColor == color) return;
        m_tintColor = color;
    }
    emit propertyChanged(m_id, QStringLiteral("tintColor"));
}

} // namespace compositing
