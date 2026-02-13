#include "video/input_source.h"
#include "core/logger.h"

#include <QDateTime>

namespace video {

// ─────────────────────────────────────────────────────────────────────────────
// Construction / Destruction
// ─────────────────────────────────────────────────────────────────────────────

InputSource::InputSource(InputSourceType type, QObject* parent)
    : QObject(parent)
    , m_type(type) {}

InputSource::~InputSource() {
    // Subclasses must call close() in their own dtors
}

// ─────────────────────────────────────────────────────────────────────────────
// Default pause / resume
// ─────────────────────────────────────────────────────────────────────────────

void InputSource::pause() {
    auto cur = m_state.load();
    if (cur == InputSourceState::Streaming) {
        setState(InputSourceState::Paused);
    }
}

void InputSource::resume() {
    auto cur = m_state.load();
    if (cur == InputSourceState::Paused) {
        setState(InputSourceState::Streaming);
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// State management
// ─────────────────────────────────────────────────────────────────────────────

void InputSource::setState(InputSourceState s) {
    auto old = m_state.exchange(s);
    if (old != s) {
        core::Logger::info(QStringLiteral("InputSource '%1': %2 → %3")
            .arg(m_name, stateToString(old), stateToString(s)));
        emit stateChanged(s);
    }
}

void InputSource::reportError(const QString& message) {
    core::Logger::error(QStringLiteral("InputSource '%1': %2").arg(m_name, message));
    setState(InputSourceState::Error);
    emit errorOccurred(message);
}

// ─────────────────────────────────────────────────────────────────────────────
// Metrics
// ─────────────────────────────────────────────────────────────────────────────

InputSourceMetrics InputSource::metrics() const {
    QMutexLocker lock(&m_metricsMutex);
    return m_metrics;
}

void InputSource::resetMetrics() {
    QMutexLocker lock(&m_metricsMutex);
    m_metrics = {};
    m_metricsStartTimeMs = QDateTime::currentMSecsSinceEpoch();
    m_lastFrameTimeMs = 0;
    m_firstFrameDelivered.store(false, std::memory_order_release);
}

void InputSource::recordFrameDelivered() {
    bool emitFirst = false;

    {
        QMutexLocker lock(&m_metricsMutex);

        qint64 now = QDateTime::currentMSecsSinceEpoch();

        if (!m_firstFrameDelivered.load(std::memory_order_acquire)) {
            m_firstFrameDelivered.store(true, std::memory_order_release);
            m_metricsStartTimeMs = now;
            m_lastFrameTimeMs = now;
            m_metrics.totalFrames = 1;
            emitFirst = true;
        } else {
            m_metrics.totalFrames++;

            // Compute instantaneous latency (time since last frame)
            if (m_lastFrameTimeMs > 0) {
                m_metrics.latencyMs = static_cast<double>(now - m_lastFrameTimeMs);
            }
            m_lastFrameTimeMs = now;

            // Running FPS
            double elapsedSec = static_cast<double>(now - m_metricsStartTimeMs) / 1000.0;
            if (elapsedSec > 0.1) {
                m_metrics.fps = static_cast<double>(m_metrics.totalFrames) / elapsedSec;
            }
        }
    }

    // Emit OUTSIDE the lock to prevent deadlock if slots read metrics()
    if (emitFirst)
        emit firstFrameReady();
}

void InputSource::recordFrameDropped() {
    QMutexLocker lock(&m_metricsMutex);
    m_metrics.droppedFrames++;
}

// ─────────────────────────────────────────────────────────────────────────────
// String helpers
// ─────────────────────────────────────────────────────────────────────────────

QString InputSource::typeToString(InputSourceType type) {
    switch (type) {
        case InputSourceType::VideoFile:     return QStringLiteral("VideoFile");
        case InputSourceType::CaptureDevice: return QStringLiteral("CaptureDevice");
        case InputSourceType::Image:         return QStringLiteral("Image");
        case InputSourceType::AudioFile:     return QStringLiteral("AudioFile");
        case InputSourceType::PDF:           return QStringLiteral("PDF");
        case InputSourceType::TestPattern:   return QStringLiteral("TestPattern");
        case InputSourceType::Color:         return QStringLiteral("Color");
        case InputSourceType::NDI:           return QStringLiteral("NDI");
        case InputSourceType::DeckLink:      return QStringLiteral("DeckLink");
        case InputSourceType::AJA:           return QStringLiteral("AJA");
    }
    return QStringLiteral("Unknown");
}

QString InputSource::stateToString(InputSourceState state) {
    switch (state) {
        case InputSourceState::Created:   return QStringLiteral("Created");
        case InputSourceState::Opening:   return QStringLiteral("Opening");
        case InputSourceState::Ready:     return QStringLiteral("Ready");
        case InputSourceState::Streaming: return QStringLiteral("Streaming");
        case InputSourceState::Paused:    return QStringLiteral("Paused");
        case InputSourceState::Stopped:   return QStringLiteral("Stopped");
        case InputSourceState::Error:     return QStringLiteral("Error");
        case InputSourceState::Closed:    return QStringLiteral("Closed");
    }
    return QStringLiteral("Unknown");
}

} // namespace video
