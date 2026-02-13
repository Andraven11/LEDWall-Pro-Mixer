#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  TransformGizmo — Interactive 2D gizmo for layer manipulation.
//
//  Renders move/scale/rotate handles over a selected layer in the viewport.
//  All coordinates are normalized [0,1] relative to the composition canvas.
//
//  Features:
//    • Move handle: click inside layer body → drag to reposition
//    • Scale handles: 8 corner/edge anchors → drag to resize
//    • Rotate handle: circular icon above top-center → drag to rotate
//    • Visual feedback: dashed bounding box, colored handles, pivot indicator
//    • Snapping: optional snap-to-grid, snap-to-center
//    • Aspect-ratio lock (Shift key)
// ═══════════════════════════════════════════════════════════════════════════════

#include <QObject>
#include <QPointF>
#include <QRectF>
#include <QSizeF>

#include <optional>

#include "compositing/layer.h"

namespace compositing {

/// Which interactive handle the user is interacting with.
enum class GizmoHandle {
    None,
    Body,           ///< Dragging the layer body (move)
    TopLeft,
    TopCenter,
    TopRight,
    MiddleLeft,
    MiddleRight,
    BottomLeft,
    BottomCenter,
    BottomRight,
    Rotate,         ///< Rotation handle (above top-center)
};

/// A rendered gizmo element with screen-space rectangle for hit testing.
struct GizmoElement {
    GizmoHandle handle = GizmoHandle::None;
    QRectF      rect;       ///< Normalized [0,1] bounding rect
};

/**
 * @brief Interactive transform gizmo for layer manipulation.
 *
 * Usage:
 *   1. setLayer(layer) → activate gizmo on a layer
 *   2. hitTest(pos) → determine which handle is under the cursor
 *   3. beginDrag(handle, pos) → start interaction
 *   4. updateDrag(pos) → update transform during drag
 *   5. endDrag() → finalize
 *
 * The gizmo modifies the Layer's LayerTransform in real-time.
 */
class TransformGizmo : public QObject {
    Q_OBJECT

public:
    explicit TransformGizmo(QObject* parent = nullptr);
    ~TransformGizmo() override = default;

    // ── Layer selection ──────────────────────────────────────────
    /// Set the layer to show handles on. Pass nullptr to deselect.
    void setLayer(Layer* layer);

    /// Currently selected layer.
    [[nodiscard]] Layer* layer() const noexcept { return m_layer; }

    /// Whether a layer is selected and gizmo is active.
    [[nodiscard]] bool isActive() const noexcept { return m_layer != nullptr; }

    // ── Interaction ──────────────────────────────────────────────
    /// Hit-test a normalized position against gizmo handles.
    /// Returns the handle under the given point, or GizmoHandle::None.
    [[nodiscard]] GizmoHandle hitTest(const QPointF& normalizedPos) const;

    /// Begin a drag interaction on the given handle.
    void beginDrag(GizmoHandle handle, const QPointF& normalizedPos);

    /// Update the drag (called on mouse move).
    void updateDrag(const QPointF& normalizedPos, bool constrainAspect = false,
                    bool snapToGrid = false);

    /// End the current drag.
    void endDrag();

    /// Whether a drag operation is in progress.
    [[nodiscard]] bool isDragging() const noexcept { return m_dragging; }

    /// Current active handle during drag.
    [[nodiscard]] GizmoHandle activeHandle() const noexcept { return m_activeHandle; }

    /// Transform captured at the start of the current/last drag (for undo).
    [[nodiscard]] const LayerTransform& dragStartTransform() const noexcept { return m_dragStartTransform; }

    // ── Configuration ────────────────────────────────────────────
    /// Size of scale handles in normalized coordinates.
    void setHandleSize(float size) { m_handleSize = size; }
    [[nodiscard]] float handleSize() const noexcept { return m_handleSize; }

    /// Enable/disable grid snapping.
    void setSnapEnabled(bool enable) { m_snapEnabled = enable; }
    [[nodiscard]] bool isSnapEnabled() const noexcept { return m_snapEnabled; }

    /// Grid snap interval (normalized). E.g. 0.05 = 5% of canvas.
    void setSnapInterval(float interval) { m_snapInterval = interval; }
    [[nodiscard]] float snapInterval() const noexcept { return m_snapInterval; }

    // ── Rendering data ───────────────────────────────────────────
    /// Get the bounding rectangle of the selected layer (for overlay rendering).
    [[nodiscard]] QRectF layerBounds() const;

    /// Get all gizmo handle elements for rendering.
    [[nodiscard]] std::vector<GizmoElement> elements() const;

    /// Rotation handle position (above top-center).
    [[nodiscard]] QPointF rotateHandlePos() const;

signals:
    /// Emitted when the layer's transform changes during interaction.
    void transformUpdated(const QString& layerId);

    /// Emitted when the drag operation completes (for undo tracking).
    void transformCommitted(const QString& layerId);

    /// Emitted when the selected layer changes.
    void layerSelectionChanged(const QString& layerId);

private:
    QPointF snapPoint(const QPointF& pos) const;
    QRectF  handleRect(const QPointF& center) const;
    float   angleBetween(const QPointF& center, const QPointF& point) const;

    Layer*      m_layer = nullptr;
    GizmoHandle m_activeHandle = GizmoHandle::None;
    bool        m_dragging = false;

    // Drag state
    QPointF     m_dragStart;            ///< Normalized start position
    LayerTransform m_dragStartTransform;///< Transform at drag begin

    // Configuration
    float       m_handleSize   = 0.015f; ///< Handle size in normalized coords
    bool        m_snapEnabled  = false;
    float       m_snapInterval = 0.05f;  ///< 5% of canvas
};

} // namespace compositing
