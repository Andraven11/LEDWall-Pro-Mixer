#include "core/application_watchdog.h"

#include "core/logger.h"

namespace core {

ApplicationWatchdog::ApplicationWatchdog(QObject* parent)
    : QObject(parent) {
    m_timer.setTimerType(Qt::CoarseTimer);
    connect(&m_timer, &QTimer::timeout, this, &ApplicationWatchdog::checkHeartbeat);
}

ApplicationWatchdog::~ApplicationWatchdog() {
    stopMonitoring();
}

void ApplicationWatchdog::startMonitoring(int intervalMs) {
    m_lastHeartbeatMs.store(0, std::memory_order_relaxed);
    m_frozen.store(false, std::memory_order_relaxed);
    m_freezeStartMs = 0;
    m_totalHeartbeats.store(0, std::memory_order_relaxed);
    m_timer.start(intervalMs);
    Logger::info(QStringLiteral("ApplicationWatchdog started (check every %1 ms, timeout %2 ms)")
        .arg(intervalMs).arg(m_timeoutThresholdMs));
}

void ApplicationWatchdog::stopMonitoring() {
    m_timer.stop();
}

void ApplicationWatchdog::setTimeoutThresholdMs(int ms) {
    m_timeoutThresholdMs = qMax(500, ms);
}

void ApplicationWatchdog::notifyHeartbeat() {
    // Lock-free — safe to call from any thread (e.g. render thread).
    m_lastHeartbeatMs.store(QDateTime::currentMSecsSinceEpoch(), std::memory_order_release);
    m_totalHeartbeats.fetch_add(1, std::memory_order_relaxed);
}

void ApplicationWatchdog::checkHeartbeat() {
    const qint64 lastBeat = m_lastHeartbeatMs.load(std::memory_order_acquire);
    if (lastBeat == 0) return;  // No heartbeat received yet — pipeline not started

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const qint64 elapsed = now - lastBeat;

    if (elapsed > m_timeoutThresholdMs) {
        if (!m_frozen.load(std::memory_order_relaxed)) {
            m_frozen.store(true, std::memory_order_relaxed);
            m_freezeStartMs = now;
            Logger::error(QStringLiteral("ApplicationWatchdog: FREEZE DETECTED — no heartbeat for %1 ms")
                .arg(elapsed));
            emit freezeDetected(elapsed);
        }
    } else if (m_frozen.load(std::memory_order_relaxed)) {
        // Heartbeat resumed — freeze recovered
        const qint64 freezeDuration = now - m_freezeStartMs;
        m_frozen.store(false, std::memory_order_relaxed);
        Logger::info(QStringLiteral("ApplicationWatchdog: pipeline recovered after %1 ms freeze")
            .arg(freezeDuration));
        emit freezeRecovered(freezeDuration);
    }
}

QString ApplicationWatchdog::statusSummary() const {
    return QStringLiteral("ApplicationWatchdog: timeout=%1ms frozen=%2 heartbeats=%3")
        .arg(m_timeoutThresholdMs)
        .arg(m_frozen.load(std::memory_order_relaxed) ? QStringLiteral("YES") : QStringLiteral("no"))
        .arg(m_totalHeartbeats.load(std::memory_order_relaxed));
}

} // namespace core
