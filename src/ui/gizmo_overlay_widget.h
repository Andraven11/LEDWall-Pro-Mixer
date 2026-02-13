#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  GizmoOverlayWidget — Transparent overlay for rendering transform gizmo.
//
//  Sits on top of the VideoViewport to draw selection handles, bounding box,
//  and rotation indicator. Intercepts mouse events for gizmo interaction
//  and passes non-gizmo events through.
//
//  Also provides a right-click context menu for inputs and layers with:
//    • Rename, Delete, Duplicate
//    • PiP preset quick-apply
//    • Layer order controls (Bring Front / Send Back)
//    • Properties shortcut
// ═══════════════════════════════════════════════════════════════════════════════

#include <QWidget>
#include <QPointer>
#include <QMenu>

namespace compositing {
class TransformGizmo;
class Layer;
class Scene;
class MixBus;
class PiPPresetLibrary;
enum class GizmoHandle;
}

namespace ui {

class GizmoOverlayWidget : public QWidget {
    Q_OBJECT

public:
    explicit GizmoOverlayWidget(QWidget* parent = nullptr);
    ~GizmoOverlayWidget() override = default;

    /// Set the gizmo engine for interaction.
    void setGizmo(compositing::TransformGizmo* gizmo);

    /// Set the MixBus for layer/scene access.
    void setMixBus(compositing::MixBus* mixBus);

    /// Set the PiP preset library for context menu.
    void setPiPPresetLibrary(compositing::PiPPresetLibrary* library);

    /// Refresh overlay (e.g., after external layer change).
    void refresh();

signals:
    /// User requested layer properties dialog.
    void layerPropertiesRequested(const QString& layerId);

    /// User requested to rename an input/layer.
    void renameRequested(const QString& layerId);

    /// Layer selection changed (for UI synchronization).
    void layerSelected(const QString& layerId);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;

private:
    QPointF widgetToNormalized(const QPoint& widgetPos) const;
    QPoint  normalizedToWidget(const QPointF& normPos) const;
    QRect   normalizedToWidgetRect(const QRectF& normRect) const;

    void drawBoundingBox(QPainter& painter);
    void drawHandles(QPainter& painter);
    void drawRotateHandle(QPainter& painter);
    void showContextMenu(const QPoint& globalPos);
    Qt::CursorShape cursorForHandle(compositing::GizmoHandle handle) const;

    compositing::TransformGizmo*    m_gizmo    = nullptr;
    compositing::MixBus*            m_mixBus   = nullptr;
    compositing::PiPPresetLibrary*  m_pipLib   = nullptr;

    bool m_shiftHeld = false;  ///< For aspect-ratio constraint
};

} // namespace ui
