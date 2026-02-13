#include "ui/keyframe_timeline_widget.h"
#include "ui/theme.h"
#include "animation/keyframe_animation.h"
#include "compositing/layer.h"
#include "core/logger.h"

#include <QPainter>
#include <QPen>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QFontMetrics>

namespace ui {

// ═══════════════════════════════════════════════════════════════════════════════
//  Construction
// ═══════════════════════════════════════════════════════════════════════════════

KeyframeTimelineWidget::KeyframeTimelineWidget(QWidget* parent)
    : QWidget(parent) {
    setMinimumHeight(kRulerHeight + kTrackHeight * 2);
    setMaximumHeight(kRulerHeight + kTrackHeight * 12);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    setMouseTracking(true);
    setToolTip(tr("Keyframe timeline \u2014 click to seek, double-click to add keyframe, scroll to zoom"));

    // Dark background
    setAutoFillBackground(true);
    QPalette p = palette();
    p.setColor(QPalette::Window, QColor(Theme::BgDarkest));
    setPalette(p);
}

void KeyframeTimelineWidget::setAnimationEngine(animation::AnimationEngine* engine) {
    if (m_engine) {
        disconnect(m_engine, nullptr, this, nullptr);
    }
    m_engine = engine;
    if (engine) {
        connect(engine, &animation::AnimationEngine::timeChanged,
                this, [this](int64_t) { update(); });
        connect(engine, &animation::AnimationEngine::playbackStateChanged,
                this, [this](bool) { update(); });
    }
    update();
}

void KeyframeTimelineWidget::setLayer(compositing::Layer* layer) {
    if (m_layer == layer) return;
    if (m_layer) {
        disconnect(m_layer, &QObject::destroyed, this, nullptr);
    }
    m_layer = layer;
    if (m_layer) {
        connect(m_layer, &QObject::destroyed, this, [this]() {
            m_layer = nullptr;
            update();
        });
    }
    update();
}

void KeyframeTimelineWidget::setVisibleRange(int64_t startMs, int64_t endMs) {
    m_rangeStartMs = startMs;
    m_rangeEndMs   = std::max(startMs + 100, endMs);
    update();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Coordinate conversion
// ═══════════════════════════════════════════════════════════════════════════════

int KeyframeTimelineWidget::timeToX(int64_t timeMs) const {
    int64_t range = m_rangeEndMs - m_rangeStartMs;
    if (range <= 0) return kLeftMargin;
    double fraction = static_cast<double>(timeMs - m_rangeStartMs) / range;
    return kLeftMargin + static_cast<int>(fraction * (width() - kLeftMargin));
}

int64_t KeyframeTimelineWidget::xToTime(int x) const {
    int availableW = width() - kLeftMargin;
    if (availableW <= 0) return m_rangeStartMs;
    double fraction = static_cast<double>(x - kLeftMargin) / availableW;
    fraction = std::clamp(fraction, 0.0, 1.0);
    return m_rangeStartMs + static_cast<int64_t>(fraction * (m_rangeEndMs - m_rangeStartMs));
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Paint
// ═══════════════════════════════════════════════════════════════════════════════

void KeyframeTimelineWidget::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QRect rulerArea(0, 0, width(), kRulerHeight);
    const QRect tracksArea(0, kRulerHeight, width(), height() - kRulerHeight);

    drawRuler(painter, rulerArea);
    drawTracks(painter, tracksArea);
    drawPlayhead(painter, QRect(0, 0, width(), height()));
}

void KeyframeTimelineWidget::drawRuler(QPainter& painter, const QRect& area) {
    // Background
    painter.fillRect(area, QColor(Theme::BgDark));

    // Border
    painter.setPen(QPen(QColor(Theme::BorderDark), 1));
    painter.drawLine(area.bottomLeft(), area.bottomRight());

    // Time markers
    painter.setPen(QColor(Theme::TextSecondary));
    QFont smallFont = font();
    smallFont.setPointSize(7);
    painter.setFont(smallFont);

    int64_t range = m_rangeEndMs - m_rangeStartMs;
    if (range <= 0) return;

    // Determine tick interval (adaptive)
    int64_t tickInterval = 1000;  // 1 second
    if (range > 30000)      tickInterval = 5000;
    else if (range > 10000) tickInterval = 2000;
    else if (range < 3000)  tickInterval = 500;
    else if (range < 1000)  tickInterval = 100;

    int64_t firstTick = (m_rangeStartMs / tickInterval) * tickInterval;
    for (int64_t t = firstTick; t <= m_rangeEndMs; t += tickInterval) {
        int x = timeToX(t);
        if (x < kLeftMargin) continue;

        // Tick line
        painter.setPen(QColor(Theme::TextMuted));
        painter.drawLine(x, area.bottom() - 6, x, area.bottom());

        // Label
        painter.setPen(QColor(Theme::TextSecondary));
        double secs = static_cast<double>(t) / 1000.0;
        QString label;
        if (secs == std::floor(secs)) {
            label = QStringLiteral("%1s").arg(static_cast<int>(secs));
        } else {
            label = QStringLiteral("%1").arg(secs, 0, 'f', 1);
        }
        painter.drawText(x + 3, area.top() + 14, label);
    }
}

void KeyframeTimelineWidget::drawTracks(QPainter& painter, const QRect& area) {
    if (!m_engine || !m_layer) {
        // No layer selected — draw hint
        painter.setPen(QColor(Theme::TextMuted));
        painter.drawText(area, Qt::AlignCenter,
                         tr("Select a layer for animation"));
        return;
    }

    auto* tl = m_engine->timeline(m_layer->id());
    if (!tl) {
        painter.setPen(QColor(Theme::TextMuted));
        painter.drawText(area, Qt::AlignCenter,
                         tr("No animation \u2014 double-click to add"));
        return;
    }

    // Draw each track as a horizontal row
    int y = area.top();
    QFont labelFont = font();
    labelFont.setPointSize(8);
    painter.setFont(labelFont);

    const auto& tracks = tl->tracks();
    for (const auto& [prop, trk] : tracks) {
        if (trk.isEmpty()) continue;

        const QRect rowRect(0, y, width(), kTrackHeight);

        // Alternate row background
        auto trackIdx = static_cast<int>(prop);
        if (trackIdx % 2 == 0) {
            painter.fillRect(rowRect, QColor(Theme::BgDark));
        }

        // Property label
        painter.setPen(QColor(Theme::TextSecondary));
        painter.drawText(QRect(4, y, kLeftMargin - 8, kTrackHeight),
                         Qt::AlignVCenter | Qt::AlignRight,
                         QString::fromLatin1(animation::animPropertyName(prop)));

        // Keyframe diamonds
        for (const auto& kf : trk.keyframes()) {
            int kx = timeToX(kf.timeMs);
            int ky = y + kTrackHeight / 2;
            bool selected = false;  // TODO: selection state
            drawKeyframeDiamond(painter, kx, ky, kDiamondSize, selected);
        }

        // Separator line
        painter.setPen(QPen(QColor(Theme::BorderDark), 1));
        painter.drawLine(0, y + kTrackHeight - 1, width(), y + kTrackHeight - 1);

        y += kTrackHeight;
    }
}

void KeyframeTimelineWidget::drawPlayhead(QPainter& painter, const QRect& area) {
    if (!m_engine) return;

    int64_t currentTime = m_engine->currentTimeMs();
    int x = timeToX(currentTime);

    if (x < kLeftMargin || x > width()) return;

    // Red vertical line
    painter.setPen(QPen(QColor(Theme::AccentRed), 2));
    painter.drawLine(x, area.top(), x, area.bottom());

    // Small triangle at top
    QPolygon tri;
    tri << QPoint(x - 5, area.top())
        << QPoint(x + 5, area.top())
        << QPoint(x, area.top() + 8);
    painter.setBrush(QColor(Theme::AccentRed));
    painter.setPen(Qt::NoPen);
    painter.drawPolygon(tri);
}

void KeyframeTimelineWidget::drawKeyframeDiamond(QPainter& painter,
                                                  int cx, int cy, int size,
                                                  bool selected) {
    QPolygon diamond;
    diamond << QPoint(cx, cy - size)     // top
            << QPoint(cx + size, cy)     // right
            << QPoint(cx, cy + size)     // bottom
            << QPoint(cx - size, cy);    // left

    if (selected) {
        painter.setPen(QPen(QColor(Theme::AccentBlue), 1.5));
        painter.setBrush(QColor(Theme::AccentBlue));
    } else {
        painter.setPen(QPen(QColor(Theme::AccentYellow), 1));
        painter.setBrush(QColor(255, 193, 7, 200));  // AccentYellow semi-transparent
    }
    painter.drawPolygon(diamond);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Mouse interaction
// ═══════════════════════════════════════════════════════════════════════════════

void KeyframeTimelineWidget::mousePressEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton || !m_engine) {
        event->ignore();
        return;
    }

    const int x = event->pos().x();
    const int y = event->pos().y();

    if (y < kRulerHeight) {
        // Click on ruler → seek
        m_draggingPlayhead = true;
        int64_t t = xToTime(x);
        emit seekRequested(t);
        event->accept();
        return;
    }

    // Click on track area → check for keyframe hit
    if (m_layer && m_engine) {
        auto* tl = m_engine->timeline(m_layer->id());
        if (tl) {
            int trackY = kRulerHeight;
            for (const auto& [prop, trk] : tl->tracks()) {
                if (trk.isEmpty()) { continue; }
                for (const auto& kf : trk.keyframes()) {
                    int kx = timeToX(kf.timeMs);
                    int ky = trackY + kTrackHeight / 2;
                    if (std::abs(x - kx) <= kDiamondSize && std::abs(y - ky) <= kDiamondSize) {
                        m_draggingKeyframe = true;
                        m_dragKeyframeTime = kf.timeMs;
                        m_dragTrackIndex   = static_cast<int>(prop);
                        event->accept();
                        return;
                    }
                }
                trackY += kTrackHeight;
            }
        }
    }

    // Click on empty track area → seek
    m_draggingPlayhead = true;
    int64_t t = xToTime(x);
    emit seekRequested(t);
    event->accept();
}

void KeyframeTimelineWidget::mouseMoveEvent(QMouseEvent* event) {
    if (m_draggingPlayhead) {
        int64_t t = xToTime(event->pos().x());
        emit seekRequested(t);
        event->accept();
        return;
    }

    if (m_draggingKeyframe && m_layer && m_engine) {
        // Retime keyframe — find old value via const ref, then remove+re-add
        auto* tl = m_engine->timeline(m_layer->id());
        if (tl) {
            auto prop = static_cast<animation::AnimProperty>(m_dragTrackIndex);
            auto& trk = tl->track(prop);
            // Snapshot value before removing
            float val = trk.evaluate(m_dragKeyframeTime);
            auto interp = animation::InterpMode::Linear;
            for (const auto& kf : trk.keyframes()) {
                if (kf.timeMs == m_dragKeyframeTime) {
                    val    = kf.value;
                    interp = kf.interp;
                    break;
                }
            }
            int64_t newTime = xToTime(event->pos().x());
            trk.removeKeyframe(m_dragKeyframeTime);
            trk.addKeyframe(newTime, val, interp);
            m_dragKeyframeTime = newTime;
            update();
        }
        event->accept();
        return;
    }

    event->ignore();
}

void KeyframeTimelineWidget::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        m_draggingPlayhead = false;
        m_draggingKeyframe = false;
        m_dragTrackIndex   = -1;
        event->accept();
        return;
    }
    event->ignore();
}

void KeyframeTimelineWidget::mouseDoubleClickEvent(QMouseEvent* event) {
    if (!m_engine || !m_layer || event->button() != Qt::LeftButton) {
        event->ignore();
        return;
    }

    int64_t t = xToTime(event->pos().x());
    if (t < 0) { event->ignore(); return; }

    // Determine which track row was double-clicked
    int y = event->pos().y();
    if (y < kRulerHeight) { event->ignore(); return; }

    auto* tl = m_engine->timeline(m_layer->id());

    // If no timeline exists, create one with a PosX track as default
    if (!tl) {
        tl = new animation::KeyframeTimeline(m_layer->id(), m_engine);
        m_engine->addTimeline(tl);
    }

    // Find which track we're on
    int trackY = kRulerHeight;
    const auto& tracks = tl->tracks();
    for (const auto& [prop, trk] : tracks) {
        if (trk.isEmpty()) continue;
        if (y >= trackY && y < trackY + kTrackHeight) {
            // Add keyframe on this track at current layer value
            float currentVal = 0.0f;
            const auto xform = m_layer->transform();
            switch (prop) {
            case animation::AnimProperty::PosX:       currentVal = xform.posX; break;
            case animation::AnimProperty::PosY:       currentVal = xform.posY; break;
            case animation::AnimProperty::ScaleX:     currentVal = xform.scaleX; break;
            case animation::AnimProperty::ScaleY:     currentVal = xform.scaleY; break;
            case animation::AnimProperty::Rotation:   currentVal = xform.rotation; break;
            case animation::AnimProperty::Opacity:    currentVal = m_layer->opacity(); break;
            case animation::AnimProperty::CropLeft:   currentVal = xform.cropLeft; break;
            case animation::AnimProperty::CropRight:  currentVal = xform.cropRight; break;
            case animation::AnimProperty::CropTop:    currentVal = xform.cropTop; break;
            case animation::AnimProperty::CropBottom: currentVal = xform.cropBottom; break;
            }

            tl->track(prop).addKeyframe(t, currentVal);
            emit keyframeAdded(m_layer->id(), static_cast<int>(prop), t);
            update();
            event->accept();
            return;
        }
        trackY += kTrackHeight;
    }

    // If clicked below existing tracks, add a default PosX keyframe
    // (will create track if needed)
    auto& trk = tl->track(animation::AnimProperty::PosX);
    float val = m_layer->transform().posX;
    trk.addKeyframe(t, val);
    emit keyframeAdded(m_layer->id(), static_cast<int>(animation::AnimProperty::PosX), t);
    update();
    event->accept();
}

void KeyframeTimelineWidget::wheelEvent(QWheelEvent* event) {
    // Zoom in/out on the time range
    int delta = event->angleDelta().y();
    int64_t range = m_rangeEndMs - m_rangeStartMs;

    if (delta > 0) {
        // Zoom in
        int64_t shrink = range / 8;
        m_rangeStartMs += shrink;
        m_rangeEndMs   -= shrink;
    } else {
        // Zoom out
        int64_t expand = range / 4;
        m_rangeStartMs = std::max(int64_t(0), m_rangeStartMs - expand);
        m_rangeEndMs  += expand;
    }

    if (m_rangeEndMs - m_rangeStartMs < 200) {
        m_rangeEndMs = m_rangeStartMs + 200;  // minimum 200ms visible
    }

    update();
    event->accept();
}

} // namespace ui
