#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  TBarWidget — Visual T-Bar slider for manual transitions.
//
//  A vertical slider that controls the manual transition progress [0,1].
//  Features:
//    • Custom-painted groove with gradient fill showing transition progress
//    • Handle with tactile feedback
//    • Spring-back behavior (auto-complete at >95%, cancel at <5%)
//    • Label showing progress percentage
// ═══════════════════════════════════════════════════════════════════════════════

#include <QWidget>
#include <QSlider>
#include <QLabel>
#include <QVBoxLayout>

namespace compositing { class TransitionEngine; }

namespace ui {

class TBarWidget : public QWidget {
    Q_OBJECT

public:
    explicit TBarWidget(QWidget* parent = nullptr);
    ~TBarWidget() override = default;

    /// Wire the transition engine for manual control.
    void setTransitionEngine(compositing::TransitionEngine* engine);

    /// Current T-Bar position [0.0, 1.0].
    [[nodiscard]] float position() const noexcept;

    /// Reset the T-Bar to top (0).
    void reset();

signals:
    /// Emitted when user moves the T-Bar (value = 0..1000 mapped to 0..1).
    void positionChanged(float progress);

    /// Emitted when T-Bar reaches the bottom (transition complete).
    void transitionCompleted();

private slots:
    void onSliderPressed();
    void onSliderMoved(int value);
    void onSliderReleased();

private:
    void buildUI();
    void updateLabel();

    compositing::TransitionEngine* m_engine = nullptr;
    QSlider* m_slider = nullptr;
    QLabel*  m_label  = nullptr;
    bool     m_manualActive = false;
};

} // namespace ui
