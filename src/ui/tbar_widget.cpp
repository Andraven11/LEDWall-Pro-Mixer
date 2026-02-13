#include "ui/tbar_widget.h"
#include "ui/theme.h"
#include "compositing/transition.h"
#include "core/logger.h"

#include <QVBoxLayout>
#include <QHBoxLayout>

namespace ui {

// ═══════════════════════════════════════════════════════════════════════════════
//  Construction
// ═══════════════════════════════════════════════════════════════════════════════

TBarWidget::TBarWidget(QWidget* parent)
    : QWidget(parent) {
    buildUI();
}

void TBarWidget::buildUI() {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(2);

    // ── Title ────────────────────────────────────────────────────
    auto* title = new QLabel(tr("T-BAR"), this);
    title->setAlignment(Qt::AlignCenter);
    title->setStyleSheet(
        QStringLiteral("font-size: 9px; font-weight: bold; color: %1;")
            .arg(Theme::TextMuted));
    root->addWidget(title);

    // ── Slider (vertical, inverted so top=0, bottom=1000) ────────
    m_slider = new QSlider(Qt::Vertical, this);
    m_slider->setRange(0, 1000);
    m_slider->setValue(0);         // Top = no transition
    m_slider->setInvertedAppearance(true);  // Top=0, Bottom=1000
    m_slider->setInvertedControls(true);
    m_slider->setFixedWidth(40);
    m_slider->setToolTip(tr("Manual transition control \u2014 drag to transition between Preview and Program"));

    // Custom styling — groove shows transition progress as red fill
    m_slider->setStyleSheet(
        QStringLiteral(
            "QSlider::groove:vertical {"
            "  background: qlineargradient(y1:0, y2:1, stop:0 %1, stop:1 %2);"
            "  width: 16px; border-radius: 4px; border: 1px solid %3;"
            "}"
            "QSlider::handle:vertical {"
            "  background: %4; border: 2px solid %5;"
            "  height: 14px; margin: 0 -6px; border-radius: 4px;"
            "}"
            "QSlider::sub-page:vertical {"
            "  background: %6; border-radius: 4px;"
            "}"
            "QSlider::add-page:vertical {"
            "  background: %7; border-radius: 4px;"
            "}")
            .arg(Theme::BgDark, Theme::AccentRed, Theme::BorderDark,
                 Theme::TextPrimary, Theme::AccentRed,
                 Theme::BgDark, Theme::AccentRed));

    auto* sliderContainer = new QHBoxLayout();
    sliderContainer->addStretch();
    sliderContainer->addWidget(m_slider);
    sliderContainer->addStretch();
    root->addLayout(sliderContainer, 1);

    connect(m_slider, &QSlider::sliderPressed,  this, &TBarWidget::onSliderPressed);
    connect(m_slider, &QSlider::sliderMoved,    this, &TBarWidget::onSliderMoved);
    connect(m_slider, &QSlider::sliderReleased, this, &TBarWidget::onSliderReleased);

    // ── Progress label ───────────────────────────────────────────
    m_label = new QLabel(tr("0%"), this);
    m_label->setAlignment(Qt::AlignCenter);
    m_label->setStyleSheet(
        QStringLiteral("font-size: 10px; color: %1; font-weight: bold;")
            .arg(Theme::TextMuted));
    root->addWidget(m_label);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Public API
// ═══════════════════════════════════════════════════════════════════════════════

void TBarWidget::setTransitionEngine(compositing::TransitionEngine* engine) {
    m_engine = engine;
}

float TBarWidget::position() const noexcept {
    return m_slider ? (m_slider->value() / 1000.0f) : 0.0f;
}

void TBarWidget::reset() {
    if (m_slider) {
        m_slider->blockSignals(true);
        m_slider->setValue(0);
        m_slider->blockSignals(false);
    }
    m_manualActive = false;
    updateLabel();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Slider interaction
// ═══════════════════════════════════════════════════════════════════════════════

void TBarWidget::onSliderPressed() {
    if (!m_engine) return;

    // Start a manual transition if not already active
    if (!m_engine->isActive()) {
        m_engine->startManualTransition();
        m_manualActive = true;
        core::Logger::info("T-Bar: manual transition started");
    } else if (m_engine->isManual()) {
        m_manualActive = true;
    }
}

void TBarWidget::onSliderMoved(int value) {
    if (!m_engine || !m_manualActive) return;

    float progress = value / 1000.0f;
    m_engine->setManualProgress(progress);
    emit positionChanged(progress);
    updateLabel();
}

void TBarWidget::onSliderReleased() {
    if (!m_engine || !m_manualActive) return;

    float pos = position();

    if (pos >= 0.95f) {
        // Auto-complete: snap to 100%
        m_engine->completeManualTransition();
        m_manualActive = false;
        reset();  // Reset slider for next transition
        emit transitionCompleted();
        core::Logger::info("T-Bar: transition completed (snap forward)");
    } else if (pos <= 0.05f) {
        // Cancel: snap back to 0
        m_engine->cancelManualTransition();
        m_manualActive = false;
        reset();
        core::Logger::info("T-Bar: transition cancelled (snap back)");
    }
    // Between 5%-95%: leave in place, user can continue dragging

    updateLabel();
}

void TBarWidget::updateLabel() {
    if (!m_label) return;
    int pct = static_cast<int>(position() * 100.0f);
    m_label->setText(QStringLiteral("%1%").arg(pct));
}

} // namespace ui
