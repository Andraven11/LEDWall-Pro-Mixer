#pragma once

#include <QObject>
#include <QTimer>
#include <QDateTime>
#include <atomic>

namespace core {

/// Monitors the compositing pipeline heartbeat and detects freezes.
///
/// Call `notifyHeartbeat()` each time a frame is produced. If no heartbeat
/// arrives within the configured timeout (default 5 seconds), the watchdog
/// emits `freezeDetected`. When frames resume, `freezeRecovered` is emitted.
///
/// Thread safety: `notifyHeartbeat()` is lock-free and safe to call from any
/// thread (e.g. render thread via Qt::DirectConnection).  All complex state
/// logic runs in `checkHeartbeat()` on the QTimer thread.
///
/// Typical wiring:
///   connect(mixBus, &MixBus::programFrameReady, watchdog, &ApplicationWatchdog::notifyHeartbeat);
///   connect(watchdog, &ApplicationWatchdog::freezeDetected, ...);
class ApplicationWatchdog : public QObject {
    Q_OBJECT

public:
    explicit ApplicationWatchdog(QObject* parent = nullptr);
    ~ApplicationWatchdog() override;

    /// Start monitoring.  \p intervalMs is the check period (default 1 000 ms).
    void startMonitoring(int intervalMs = 1000);

    /// Stop the watchdog timer.
    void stopMonitoring();

    /// Set the heartbeat timeout threshold in milliseconds (default 5 000).
    void setTimeoutThresholdMs(int ms);
    [[nodiscard]] int timeoutThresholdMs() const { return m_timeoutThresholdMs; }

    /// True while the watchdog considers the pipeline frozen.
    [[nodiscard]] bool isFrozen() const { return m_frozen.load(std::memory_order_relaxed); }

    /// Human-readable status summary.
    [[nodiscard]] QString statusSummary() const;

public slots:
    /// Called on every render tick / frame produced.  Lock-free, thread-safe.
    void notifyHeartbeat();

signals:
    /// Emitted once when no heartbeat has been received for timeoutThresholdMs.
    void freezeDetected(qint64 elapsedSinceLastHeartbeatMs);

    /// Emitted when a heartbeat resumes after a freeze.
    void freezeRecovered(qint64 freezeDurationMs);

private slots:
    void checkHeartbeat();

private:
    QTimer                 m_timer;
    int                    m_timeoutThresholdMs = 5000;
    std::atomic<bool>      m_frozen{false};
    qint64                 m_freezeStartMs = 0;     ///< Only accessed from timer thread
    std::atomic<qint64>    m_lastHeartbeatMs{0};    ///< Wall-clock ms of last heartbeat
    std::atomic<qint64>    m_totalHeartbeats{0};    ///< Monotonic heartbeat counter
};

} // namespace core
