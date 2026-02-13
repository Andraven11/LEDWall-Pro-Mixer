#include "ui/gizmo_overlay_widget.h"
#include "ui/theme.h"
#include "compositing/transform_gizmo.h"
#include "compositing/layer.h"
#include "compositing/scene.h"
#include "compositing/mix_bus.h"
#include "compositing/pip_presets.h"
#include "core/logger.h"

#include <QPainter>
#include <QPen>
#include <QBrush>
#include <QMouseEvent>
#include <QContextMenuEvent>
#include <QMenu>
#include <QAction>
#include <QInputDialog>
#include <QMessageBox>
#include <QApplication>

namespace ui {

// ═══════════════════════════════════════════════════════════════════════════════
//  Construction
// ═══════════════════════════════════════════════════════════════════════════════

GizmoOverlayWidget::GizmoOverlayWidget(QWidget* parent)
    : QWidget(parent) {
    setAttribute(Qt::WA_TransparentForMouseEvents, false);
    setAttribute(Qt::WA_NoSystemBackground, true);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setMouseTracking(true);
}

void GizmoOverlayWidget::setGizmo(compositing::TransformGizmo* gizmo) {
    // Disconnect previous gizmo to avoid double-wiring
    if (m_gizmo) {
        disconnect(m_gizmo, nullptr, this, nullptr);
    }

    m_gizmo = gizmo;
    if (gizmo) {
        connect(gizmo, &compositing::TransformGizmo::transformUpdated,
                this, [this](const QString&) { update(); });
        connect(gizmo, &compositing::TransformGizmo::layerSelectionChanged,
                this, [this](const QString& id) {
                    update();
                    emit layerSelected(id);
                });
    }
}

void GizmoOverlayWidget::setMixBus(compositing::MixBus* mixBus) {
    m_mixBus = mixBus;
}

void GizmoOverlayWidget::setPiPPresetLibrary(compositing::PiPPresetLibrary* library) {
    m_pipLib = library;
}

void GizmoOverlayWidget::refresh() {
    update();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Coordinate conversion
// ═══════════════════════════════════════════════════════════════════════════════

QPointF GizmoOverlayWidget::widgetToNormalized(const QPoint& widgetPos) const {
    const int w = width();
    const int h = height();
    if (w <= 0 || h <= 0) return {};
    return QPointF(
        static_cast<double>(widgetPos.x()) / w,
        static_cast<double>(widgetPos.y()) / h
    );
}

QPoint GizmoOverlayWidget::normalizedToWidget(const QPointF& normPos) const {
    return QPoint(
        static_cast<int>(normPos.x() * width()),
        static_cast<int>(normPos.y() * height())
    );
}

QRect GizmoOverlayWidget::normalizedToWidgetRect(const QRectF& normRect) const {
    return QRect(
        normalizedToWidget(normRect.topLeft()),
        normalizedToWidget(normRect.bottomRight())
    );
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Paint — bounding box + handles
// ═══════════════════════════════════════════════════════════════════════════════

void GizmoOverlayWidget::paintEvent(QPaintEvent*) {
    if (!m_gizmo || !m_gizmo->isActive()) return;

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    drawBoundingBox(painter);
    drawHandles(painter);
    drawRotateHandle(painter);
}

void GizmoOverlayWidget::drawBoundingBox(QPainter& painter) {
    const QRectF normBounds = m_gizmo->layerBounds();
    const QRect screenBounds = normalizedToWidgetRect(normBounds);

    // Dashed white outline
    QPen pen(QColor(255, 255, 255, 200), 1.5, Qt::DashLine);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(screenBounds);

    // Semi-transparent fill to show selection
    painter.fillRect(screenBounds, QColor(33, 150, 243, 20));  // AccentBlue at 8%
}

void GizmoOverlayWidget::drawHandles(QPainter& painter) {
    const auto elements = m_gizmo->elements();

    for (const auto& elem : elements) {
        if (elem.handle == compositing::GizmoHandle::Body ||
            elem.handle == compositing::GizmoHandle::Rotate) {
            continue;  // Body and rotate drawn separately
        }

        QRect screenRect = normalizedToWidgetRect(elem.rect);

        // Scale handles: white filled squares with dark border
        painter.setPen(QPen(QColor(0, 0, 0, 200), 1));
        painter.setBrush(QColor(255, 255, 255, 230));
        painter.drawRect(screenRect);
    }
}

void GizmoOverlayWidget::drawRotateHandle(QPainter& painter) {
    const QPointF normPos = m_gizmo->rotateHandlePos();
    const QPoint screenPos = normalizedToWidget(normPos);

    // Line from top-center to rotate handle
    const QRectF bounds = m_gizmo->layerBounds();
    const QPoint topCenter = normalizedToWidget(QPointF(bounds.center().x(), bounds.top()));
    painter.setPen(QPen(QColor(255, 255, 255, 150), 1, Qt::DotLine));
    painter.drawLine(topCenter, screenPos);

    // Circular rotate handle
    const int radius = static_cast<int>(m_gizmo->handleSize() * width());
    painter.setPen(QPen(QColor(33, 150, 243), 2));  // AccentBlue
    painter.setBrush(QColor(33, 150, 243, 180));
    painter.drawEllipse(screenPos, radius, radius);

    // Rotation arrow icon (simple arc)
    painter.setPen(QPen(Qt::white, 1.5));
    QRect arcRect(screenPos.x() - radius + 2, screenPos.y() - radius + 2,
                  (radius - 2) * 2, (radius - 2) * 2);
    painter.drawArc(arcRect, 30 * 16, 300 * 16);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Mouse interaction
// ═══════════════════════════════════════════════════════════════════════════════

void GizmoOverlayWidget::mousePressEvent(QMouseEvent* event) {
    if (!m_gizmo || event->button() != Qt::LeftButton) {
        event->ignore();
        return;
    }

    m_shiftHeld = event->modifiers().testFlag(Qt::ShiftModifier);
    const QPointF normPos = widgetToNormalized(event->pos());

    auto handle = m_gizmo->hitTest(normPos);

    if (handle == compositing::GizmoHandle::None) {
        // Try to select a layer under cursor from the current scene
        if (m_mixBus) {
            auto* scene = m_mixBus->scene(m_mixBus->programSceneId());
            if (scene) {
                // Hit test against all layers (top to bottom)
                const auto layers = scene->layers();
                compositing::Layer* hitLayer = nullptr;
                for (auto it = layers.rbegin(); it != layers.rend(); ++it) {
                    auto* layer = *it;
                    if (!layer->isVisible()) continue;
                    const auto t = layer->transform();
                    QRectF bounds(t.posX, t.posY, t.scaleX, t.scaleY);
                    if (bounds.contains(normPos)) {
                        hitLayer = layer;
                        break;
                    }
                }

                if (hitLayer) {
                    m_gizmo->setLayer(hitLayer);
                    handle = m_gizmo->hitTest(normPos);
                    if (handle != compositing::GizmoHandle::None) {
                        m_gizmo->beginDrag(handle, normPos);
                    }
                    event->accept();
                    return;
                }
            }
        }

        // Clicked on empty space → deselect
        m_gizmo->setLayer(nullptr);
        update();
        event->ignore();
        return;
    }

    m_gizmo->beginDrag(handle, normPos);
    event->accept();
}

void GizmoOverlayWidget::mouseMoveEvent(QMouseEvent* event) {
    if (!m_gizmo) {
        event->ignore();
        return;
    }

    const QPointF normPos = widgetToNormalized(event->pos());

    if (m_gizmo->isDragging()) {
        bool constrain = event->modifiers().testFlag(Qt::ShiftModifier);
        bool snap = event->modifiers().testFlag(Qt::ControlModifier);
        m_gizmo->updateDrag(normPos, constrain, snap);
        event->accept();
        return;
    }

    // Update cursor shape based on handle under mouse
    auto handle = m_gizmo->hitTest(normPos);
    setCursor(cursorForHandle(handle));
    event->ignore();
}

void GizmoOverlayWidget::mouseReleaseEvent(QMouseEvent* event) {
    if (!m_gizmo || event->button() != Qt::LeftButton) {
        event->ignore();
        return;
    }

    if (m_gizmo->isDragging()) {
        m_gizmo->endDrag();
        event->accept();
        return;
    }

    event->ignore();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Context menu
// ═══════════════════════════════════════════════════════════════════════════════

void GizmoOverlayWidget::contextMenuEvent(QContextMenuEvent* event) {
    showContextMenu(event->globalPos());
    event->accept();
}

void GizmoOverlayWidget::showContextMenu(const QPoint& globalPos) {
    QMenu menu(this);

    auto* layer = m_gizmo ? m_gizmo->layer() : nullptr;

    // ── Layer actions ────────────────────────────────────────────
    if (layer) {
        menu.addAction(QStringLiteral("✎ Rename Layer"), this, [this, layer]() {
            bool ok = false;
            QString name = QInputDialog::getText(this, tr("Rename"),
                                                  tr("New name:"), QLineEdit::Normal,
                                                  layer->name(), &ok);
            if (ok && !name.trimmed().isEmpty()) {
                layer->setName(name.trimmed());
                emit renameRequested(layer->id());
            }
        });

        menu.addAction(QStringLiteral("🗑 Delete Layer"), this, [this, layer]() {
            if (!m_mixBus) return;
            auto* scene = m_mixBus->scene(m_mixBus->programSceneId());
            if (!scene) return;
            auto reply = QMessageBox::question(
                this, tr("Delete Layer"),
                tr("Delete layer '%1'?").arg(layer->name()),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
            if (reply != QMessageBox::Yes) return;
            const QString id = layer->id();
            m_gizmo->setLayer(nullptr);
            scene->removeLayer(id);
            core::Logger::info(QStringLiteral("Deleted layer '%1'").arg(id));
        });

        menu.addAction(QStringLiteral("⧉ Duplicate Layer"), this, [this, layer]() {
            if (!m_mixBus) return;
            auto* scene = m_mixBus->scene(m_mixBus->programSceneId());
            if (!scene) return;
            auto* dup = scene->duplicateLayer(layer->id());
            if (dup) {
                m_gizmo->setLayer(dup);
                core::Logger::info(QStringLiteral("Duplicated layer → '%1'").arg(dup->name()));
            }
        });

        menu.addSeparator();

        // Layer ordering
        menu.addAction(QStringLiteral("⬆ Bring to Front"), this, [this, layer]() {
            if (!m_mixBus) return;
            auto* scene = m_mixBus->scene(m_mixBus->programSceneId());
            if (!scene) return;
            scene->moveLayer(layer->id(), scene->layerCount() - 1);
        });

        menu.addAction(QStringLiteral("⬇ Send to Back"), this, [this, layer]() {
            if (!m_mixBus) return;
            auto* scene = m_mixBus->scene(m_mixBus->programSceneId());
            if (!scene) return;
            scene->moveLayer(layer->id(), 0);
        });

        // Visibility toggles
        menu.addSeparator();
        auto* visAction = menu.addAction(
            layer->isVisible() ? QStringLiteral("👁 Hide") : QStringLiteral("👁 Show"),
            this, [layer]() { layer->setVisible(!layer->isVisible()); });
        Q_UNUSED(visAction)

        auto* lockAction = menu.addAction(
            layer->isLocked() ? QStringLiteral("🔓 Unlock") : QStringLiteral("🔒 Lock"),
            this, [layer]() { layer->setLocked(!layer->isLocked()); });
        Q_UNUSED(lockAction)

        // ── PiP presets submenu ──────────────────────────────────
        if (m_pipLib && m_pipLib->count() > 0) {
            menu.addSeparator();
            auto* pipMenu = menu.addMenu(QStringLiteral("📐 PiP Preset"));

            for (const auto& cat : m_pipLib->categories()) {
                auto* catMenu = pipMenu->addMenu(cat);
                for (const auto& preset : m_pipLib->presetsByCategory(cat)) {
                    catMenu->addAction(preset.name, this, [this, layer, preset]() {
                        layer->setTransform(preset.transform);
                        core::Logger::info(QStringLiteral("Applied PiP preset '%1'").arg(preset.name));
                        update();
                    });
                }
            }
        }

        // Properties / Transform
        menu.addSeparator();
        menu.addAction(QStringLiteral("⚙ Properties"), this, [this, layer]() {
            emit layerPropertiesRequested(layer->id());
        });

        // Reset transform
        menu.addAction(QStringLiteral("↺ Reset Transform"), this, [this, layer]() {
            compositing::LayerTransform t;
            t.reset();
            layer->setTransform(t);
            update();
            core::Logger::info(QStringLiteral("Reset transform for '%1'").arg(layer->name()));
        });
    } else {
        // No layer selected — general actions
        menu.addAction(QStringLiteral("No layer selected"))->setEnabled(false);
    }

    menu.exec(globalPos);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Cursor mapping
// ═══════════════════════════════════════════════════════════════════════════════

Qt::CursorShape GizmoOverlayWidget::cursorForHandle(compositing::GizmoHandle handle) const {
    using GH = compositing::GizmoHandle;
    switch (handle) {
    case GH::Body:          return Qt::SizeAllCursor;
    case GH::TopLeft:       return Qt::SizeFDiagCursor;
    case GH::BottomRight:   return Qt::SizeFDiagCursor;
    case GH::TopRight:      return Qt::SizeBDiagCursor;
    case GH::BottomLeft:    return Qt::SizeBDiagCursor;
    case GH::TopCenter:     return Qt::SizeVerCursor;
    case GH::BottomCenter:  return Qt::SizeVerCursor;
    case GH::MiddleLeft:    return Qt::SizeHorCursor;
    case GH::MiddleRight:   return Qt::SizeHorCursor;
    case GH::Rotate:        return Qt::CrossCursor;
    case GH::None:
    default:                return Qt::ArrowCursor;
    }
}

} // namespace ui
