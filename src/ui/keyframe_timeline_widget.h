#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  KeyframeTimelineWidget — Visual timeline editor for keyframe animation.
//
//  A compact horizontal bar that displays:
//    • Time ruler (milliseconds or seconds)
//    • Diamond-shaped keyframe markers per track
//    • Playhead indicator (vertical red line)
//    • Playback controls (Play/Pause/Stop)
//    • Click to position playhead, double-click to add keyframe
//    • Drag keyframes horizontally to retime
//
//  Sits below the viewport area in the Mixer page.
// ═══════════════════════════════════════════════════════════════════════════════

#include <QWidget>
#include <QPointer>

namespace animation {
class AnimationEngine;
class KeyframeTimeline;
enum class AnimProperty;
}

namespace compositing {
class Layer;
}

namespace ui {

class KeyframeTimelineWidget : public QWidget {
    Q_OBJECT

public:
    explicit KeyframeTimelineWidget(QWidget* parent = nullptr);
    ~KeyframeTimelineWidget() override = default;

    /// Set the animation engine.
    void setAnimationEngine(animation::AnimationEngine* engine);

    /// Set the currently selected layer (to show its keyframes).
    void setLayer(compositing::Layer* layer);

    /// Visible time range [startMs, endMs].
    void setVisibleRange(int64_t startMs, int64_t endMs);

signals:
    void playbackRequested();
    void pauseRequested();
    void stopRequested();
    void seekRequested(int64_t timeMs);
    void keyframeAdded(const QString& layerId, int property, int64_t timeMs);
    void keyframeRemoved(const QString& layerId, int property, int64_t timeMs);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

private:
    // Coordinate conversion
    int timeToX(int64_t timeMs) const;
    int64_t xToTime(int x) const;

    // Drawing helpers
    void drawRuler(QPainter& painter, const QRect& area);
    void drawTracks(QPainter& painter, const QRect& area);
    void drawPlayhead(QPainter& painter, const QRect& area);
    void drawKeyframeDiamond(QPainter& painter, int cx, int cy, int size, bool selected);

    // Layout
    static constexpr int kRulerHeight    = 24;
    static constexpr int kTrackHeight    = 22;
    static constexpr int kDiamondSize    = 8;
    static constexpr int kLeftMargin     = 90;  ///< Space for property labels

    animation::AnimationEngine*  m_engine = nullptr;
    compositing::Layer*          m_layer  = nullptr;

    // Visible range
    int64_t m_rangeStartMs = 0;
    int64_t m_rangeEndMs   = 10000;  ///< 10 seconds default

    // Interaction state
    bool    m_draggingPlayhead = false;
    bool    m_draggingKeyframe = false;
    int     m_dragTrackIndex   = -1;
    int64_t m_dragKeyframeTime = 0;
};

} // namespace ui
