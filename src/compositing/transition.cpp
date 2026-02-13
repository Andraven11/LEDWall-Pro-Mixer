#include "compositing/transition.h"
#include "core/logger.h"

#include <cmath>
#include <algorithm>

namespace compositing {

// ── Helpers ──────────────────────────────────────────────────────

const char* transitionTypeName(TransitionType type) noexcept {
    switch (type) {
        case TransitionType::Cut:          return "Cut";
        case TransitionType::Dissolve:     return "Dissolve";
        case TransitionType::WipeLeft:     return "Wipe Left";
        case TransitionType::WipeRight:    return "Wipe Right";
        case TransitionType::WipeUp:       return "Wipe Up";
        case TransitionType::WipeDown:     return "Wipe Down";
        case TransitionType::WipeDiagonal: return "Wipe Diagonal";
        case TransitionType::SlideLeft:    return "Slide Left";
        case TransitionType::SlideRight:   return "Slide Right";
        case TransitionType::SlideUp:      return "Slide Up";
        case TransitionType::SlideDown:    return "Slide Down";
        case TransitionType::PushLeft:     return "Push Left";
        case TransitionType::PushRight:    return "Push Right";
        case TransitionType::ZoomIn:       return "Zoom In";
        case TransitionType::ZoomOut:      return "Zoom Out";
        case TransitionType::Stinger:      return "Stinger";
    }
    return "Unknown";
}

float applyEasing(float t, EasingCurve curve) noexcept {
    t = std::clamp(t, 0.0f, 1.0f);

    switch (curve) {
        case EasingCurve::Linear:
            return t;

        case EasingCurve::EaseIn:
            return t * t;

        case EasingCurve::EaseOut:
            return t * (2.0f - t);

        case EasingCurve::EaseInOut:
            return t < 0.5f
                ? 2.0f * t * t
                : -1.0f + (4.0f - 2.0f * t) * t;

        case EasingCurve::Smooth:
            // Hermite smooth-step: 3t² - 2t³
            return t * t * (3.0f - 2.0f * t);
    }
    return t;
}

// ── TransitionEngine ─────────────────────────────────────────────

TransitionEngine::TransitionEngine(QObject* parent)
    : QObject(parent)
{
}

TransitionEngine::~TransitionEngine() = default;

// ── Configuration ────────────────────────────────────────────────

void TransitionEngine::setDefaultConfig(const TransitionConfig& config) {
    m_defaultConfig = config;
    emit configChanged();
}

void TransitionEngine::setTransitionType(TransitionType type) {
    m_defaultConfig.type = type;
    emit configChanged();
}

void TransitionEngine::setDurationMs(int ms) {
    m_defaultConfig.durationMs = std::max(0, ms);
    emit configChanged();
}

void TransitionEngine::setEasingCurve(EasingCurve curve) {
    m_defaultConfig.easing = curve;
    emit configChanged();
}

// ── Auto-transition ──────────────────────────────────────────────

void TransitionEngine::startAutoTransition() {
    startAutoTransition(m_defaultConfig);
}

void TransitionEngine::startAutoTransition(const TransitionConfig& config) {
    if (m_active) {
        core::Logger::warn("TransitionEngine: transition already active, ignoring start");
        return;
    }

    m_activeConfig = config;
    m_active = true;
    m_manual = false;
    m_manualProgress = 0.0f;

    m_timer.start();
    m_startTimeNs = m_timer.nsecsElapsed();

    core::Logger::info(QStringLiteral("TransitionEngine: started auto %1 (%2 ms)")
        .arg(transitionTypeName(config.type))
        .arg(config.durationMs));

    emit started();

    // If duration is 0 (cut), complete immediately
    if (config.durationMs <= 0) {
        finish();
    }
}

void TransitionEngine::cut() {
    TransitionConfig cutConfig;
    cutConfig.type = TransitionType::Cut;
    cutConfig.durationMs = 0;
    startAutoTransition(cutConfig);
}

// ── Manual (T-Bar) ───────────────────────────────────────────────

void TransitionEngine::startManualTransition() {
    if (m_active) {
        core::Logger::warn("TransitionEngine: transition already active, ignoring manual start");
        return;
    }

    m_activeConfig = m_defaultConfig;
    m_active = true;
    m_manual = true;
    m_manualProgress = 0.0f;

    core::Logger::info("TransitionEngine: started manual (T-Bar)");
    emit started();
}

void TransitionEngine::setManualProgress(float progress) {
    if (!m_active || !m_manual) return;

    m_manualProgress = std::clamp(progress, 0.0f, 1.0f);
    emit progressChanged(this->progress());

    // Auto-complete if T-bar reaches the end
    if (m_manualProgress >= 1.0f) {
        finish();
    }
}

void TransitionEngine::completeManualTransition() {
    if (!m_active || !m_manual) return;
    m_manualProgress = 1.0f;
    finish();
}

void TransitionEngine::cancelManualTransition() {
    if (!m_active || !m_manual) return;

    m_active = false;
    m_manual = false;
    m_manualProgress = 0.0f;

    core::Logger::info("TransitionEngine: manual transition cancelled");
    emit cancelled();
}

// ── Progress ─────────────────────────────────────────────────────

float TransitionEngine::rawProgress() const noexcept {
    if (!m_active) return 0.0f;

    if (m_manual) {
        return m_manualProgress;
    }

    // Auto: compute from elapsed time
    if (m_activeConfig.durationMs <= 0) return 1.0f;

    const int64_t elapsedNs = m_timer.nsecsElapsed() - m_startTimeNs;
    const double elapsedMs = static_cast<double>(elapsedNs) / 1'000'000.0;
    const float linear = static_cast<float>(
        std::clamp(elapsedMs / m_activeConfig.durationMs, 0.0, 1.0));

    return m_activeConfig.reverse ? (1.0f - linear) : linear;
}

float TransitionEngine::progress() const noexcept {
    return applyEasing(rawProgress(), m_activeConfig.easing);
}

float TransitionEngine::tick() {
    if (!m_active) return 0.0f;

    // Check if auto-transition has completed
    if (!m_manual && rawProgress() >= 1.0f) {
        finish();  // finish() emits progressChanged(1.0f) + completed()
        return 1.0f;
    }

    const float p = progress();
    emit progressChanged(p);

    return p;
}

// ── Internal ─────────────────────────────────────────────────────

void TransitionEngine::finish() {
    m_active = false;
    m_manual = false;

    core::Logger::info(QStringLiteral("TransitionEngine: completed (%1)")
        .arg(transitionTypeName(m_activeConfig.type)));

    emit progressChanged(1.0f);

    // Defer completed() signal to avoid re-entrant state mutation if a slot
    // immediately starts a new transition within the same call stack.
    QMetaObject::invokeMethod(this, &TransitionEngine::completed, Qt::QueuedConnection);
}

} // namespace compositing
