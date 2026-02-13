#include "compositing/transform_gizmo.h"
#include "core/logger.h"

#include <QtMath>
#include <algorithm>
#include <cmath>

namespace compositing {

// ═══════════════════════════════════════════════════════════════════════════════
//  Construction
// ═══════════════════════════════════════════════════════════════════════════════

TransformGizmo::TransformGizmo(QObject* parent)
    : QObject(parent) {}

// ═══════════════════════════════════════════════════════════════════════════════
//  Layer selection
// ═══════════════════════════════════════════════════════════════════════════════

void TransformGizmo::setLayer(Layer* layer) {
    if (m_layer == layer) return;

    if (m_dragging) endDrag();

    m_layer = layer;
    m_activeHandle = GizmoHandle::None;

    const QString layerId = layer ? layer->id() : QString();
    emit layerSelectionChanged(layerId);

    if (layer) {
        core::Logger::debug(QStringLiteral("Gizmo: selected layer '%1'").arg(layer->name()));
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Hit testing
// ═══════════════════════════════════════════════════════════════════════════════

GizmoHandle TransformGizmo::hitTest(const QPointF& pos) const {
    if (!m_layer) return GizmoHandle::None;

    // Check rotation handle first (smallest, highest priority)
    const QPointF rotPos = rotateHandlePos();
    if (handleRect(rotPos).contains(pos)) {
        return GizmoHandle::Rotate;
    }

    // Check scale handles (corners first, then edges)
    const auto elems = elements();
    for (auto it = elems.rbegin(); it != elems.rend(); ++it) {
        if (it->handle != GizmoHandle::Body && it->handle != GizmoHandle::Rotate
            && it->rect.contains(pos)) {
            return it->handle;
        }
    }

    // Check body (move)
    const QRectF bounds = layerBounds();
    if (bounds.contains(pos)) {
        return GizmoHandle::Body;
    }

    return GizmoHandle::None;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Drag interaction
// ═══════════════════════════════════════════════════════════════════════════════

void TransformGizmo::beginDrag(GizmoHandle handle, const QPointF& pos) {
    if (!m_layer || handle == GizmoHandle::None) return;

    // Locked layers cannot be dragged
    if (m_layer->isLocked()) return;

    m_activeHandle = handle;
    m_dragging = true;
    m_dragStart = pos;
    m_dragStartTransform = m_layer->transform();
}

void TransformGizmo::updateDrag(const QPointF& pos, bool constrainAspect,
                                 bool snapToGrid) {
    if (!m_layer || !m_dragging) return;

    QPointF effectivePos = (snapToGrid || m_snapEnabled) ? snapPoint(pos) : pos;
    const QPointF delta = effectivePos - m_dragStart;

    LayerTransform t = m_dragStartTransform;

    switch (m_activeHandle) {
    case GizmoHandle::Body:
        // Move: offset position
        t.posX += static_cast<float>(delta.x());
        t.posY += static_cast<float>(delta.y());
        break;

    case GizmoHandle::BottomRight: {
        // Scale from top-left anchor
        float dsx = static_cast<float>(delta.x());
        float dsy = static_cast<float>(delta.y());
        if (constrainAspect) {
            // Use the larger delta for aspect-locked scaling
            float avg = (dsx + dsy) * 0.5f;
            dsx = avg;
            dsy = avg;
        }
        t.scaleX = std::max(0.01f, m_dragStartTransform.scaleX + dsx);
        t.scaleY = std::max(0.01f, m_dragStartTransform.scaleY + dsy);
        break;
    }
    case GizmoHandle::BottomLeft: {
        float dsx = static_cast<float>(-delta.x());
        float dsy = static_cast<float>(delta.y());
        if (constrainAspect) {
            float avg = (dsx + dsy) * 0.5f;
            dsx = avg;
            dsy = avg;
        }
        t.posX = m_dragStartTransform.posX - (std::max(0.01f, m_dragStartTransform.scaleX + dsx) - m_dragStartTransform.scaleX);
        t.scaleX = std::max(0.01f, m_dragStartTransform.scaleX + dsx);
        t.scaleY = std::max(0.01f, m_dragStartTransform.scaleY + dsy);
        break;
    }
    case GizmoHandle::TopRight: {
        float dsx = static_cast<float>(delta.x());
        float dsy = static_cast<float>(-delta.y());
        if (constrainAspect) {
            float avg = (dsx + dsy) * 0.5f;
            dsx = avg;
            dsy = avg;
        }
        t.posY = m_dragStartTransform.posY - (std::max(0.01f, m_dragStartTransform.scaleY + dsy) - m_dragStartTransform.scaleY);
        t.scaleX = std::max(0.01f, m_dragStartTransform.scaleX + dsx);
        t.scaleY = std::max(0.01f, m_dragStartTransform.scaleY + dsy);
        break;
    }
    case GizmoHandle::TopLeft: {
        float dsx = static_cast<float>(-delta.x());
        float dsy = static_cast<float>(-delta.y());
        if (constrainAspect) {
            float avg = (dsx + dsy) * 0.5f;
            dsx = avg;
            dsy = avg;
        }
        float newScaleX = std::max(0.01f, m_dragStartTransform.scaleX + dsx);
        float newScaleY = std::max(0.01f, m_dragStartTransform.scaleY + dsy);
        t.posX = m_dragStartTransform.posX - (newScaleX - m_dragStartTransform.scaleX);
        t.posY = m_dragStartTransform.posY - (newScaleY - m_dragStartTransform.scaleY);
        t.scaleX = newScaleX;
        t.scaleY = newScaleY;
        break;
    }
    case GizmoHandle::TopCenter: {
        float dsy = static_cast<float>(-delta.y());
        float newScaleY = std::max(0.01f, m_dragStartTransform.scaleY + dsy);
        t.posY = m_dragStartTransform.posY - (newScaleY - m_dragStartTransform.scaleY);
        t.scaleY = newScaleY;
        break;
    }
    case GizmoHandle::BottomCenter: {
        float dsy = static_cast<float>(delta.y());
        t.scaleY = std::max(0.01f, m_dragStartTransform.scaleY + dsy);
        break;
    }
    case GizmoHandle::MiddleLeft: {
        float dsx = static_cast<float>(-delta.x());
        float newScaleX = std::max(0.01f, m_dragStartTransform.scaleX + dsx);
        t.posX = m_dragStartTransform.posX - (newScaleX - m_dragStartTransform.scaleX);
        t.scaleX = newScaleX;
        break;
    }
    case GizmoHandle::MiddleRight: {
        float dsx = static_cast<float>(delta.x());
        t.scaleX = std::max(0.01f, m_dragStartTransform.scaleX + dsx);
        break;
    }
    case GizmoHandle::Rotate: {
        // Rotation: calculate angle from layer center to current mouse position
        const QRectF bounds = layerBounds();
        const QPointF center = bounds.center();
        float startAngle = angleBetween(center, m_dragStart);
        float currentAngle = angleBetween(center, effectivePos);
        float deltaAngle = currentAngle - startAngle;
        t.rotation = m_dragStartTransform.rotation + deltaAngle;
        // Normalize to [-180, 180]
        while (t.rotation > 180.0f) t.rotation -= 360.0f;
        while (t.rotation < -180.0f) t.rotation += 360.0f;
        break;
    }
    case GizmoHandle::None:
        return;
    }

    m_layer->setTransform(t);
    emit transformUpdated(m_layer->id());
}

void TransformGizmo::endDrag() {
    if (!m_dragging) return;

    m_dragging = false;
    const QString layerId = m_layer ? m_layer->id() : QString();
    m_activeHandle = GizmoHandle::None;

    if (!layerId.isEmpty()) {
        emit transformCommitted(layerId);
        core::Logger::debug(QStringLiteral("Gizmo: transform committed for '%1'").arg(layerId));
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Rendering data
// ═══════════════════════════════════════════════════════════════════════════════

QRectF TransformGizmo::layerBounds() const {
    if (!m_layer) return {};

    const auto t = m_layer->transform();
    // Layer bounds: top-left at (posX, posY), size (scaleX, scaleY)
    // Crop reduces the visible area but doesn't affect the bounding box for gizmo
    return QRectF(t.posX, t.posY, t.scaleX, t.scaleY);
}

std::vector<GizmoElement> TransformGizmo::elements() const {
    std::vector<GizmoElement> elems;
    if (!m_layer) return elems;

    const QRectF b = layerBounds();

    // 8 scale handles at corners and edge midpoints
    auto addHandle = [&](GizmoHandle h, const QPointF& center) {
        elems.push_back({h, handleRect(center)});
    };

    addHandle(GizmoHandle::TopLeft,      b.topLeft());
    addHandle(GizmoHandle::TopCenter,    QPointF(b.center().x(), b.top()));
    addHandle(GizmoHandle::TopRight,     b.topRight());
    addHandle(GizmoHandle::MiddleLeft,   QPointF(b.left(), b.center().y()));
    addHandle(GizmoHandle::MiddleRight,  QPointF(b.right(), b.center().y()));
    addHandle(GizmoHandle::BottomLeft,   b.bottomLeft());
    addHandle(GizmoHandle::BottomCenter, QPointF(b.center().x(), b.bottom()));
    addHandle(GizmoHandle::BottomRight,  b.bottomRight());

    // Rotation handle
    addHandle(GizmoHandle::Rotate, rotateHandlePos());

    // Body handle as the bounding rect itself
    elems.push_back({GizmoHandle::Body, b});

    return elems;
}

QPointF TransformGizmo::rotateHandlePos() const {
    if (!m_layer) return {};

    const QRectF b = layerBounds();
    // Place rotation handle above top-center, offset by 3x handle size
    return QPointF(b.center().x(), b.top() - m_handleSize * 3.0);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Utilities
// ═══════════════════════════════════════════════════════════════════════════════

QPointF TransformGizmo::snapPoint(const QPointF& pos) const {
    if (m_snapInterval <= 0.0f) return pos;

    double si = static_cast<double>(m_snapInterval);
    double sx = std::round(pos.x() / si) * si;
    double sy = std::round(pos.y() / si) * si;
    return QPointF(sx, sy);
}

QRectF TransformGizmo::handleRect(const QPointF& center) const {
    double hs = static_cast<double>(m_handleSize);
    return QRectF(center.x() - hs, center.y() - hs, hs * 2.0, hs * 2.0);
}

float TransformGizmo::angleBetween(const QPointF& center, const QPointF& point) const {
    double dx = point.x() - center.x();
    double dy = point.y() - center.y();
    return static_cast<float>(qRadiansToDegrees(std::atan2(dy, dx)));
}

} // namespace compositing
