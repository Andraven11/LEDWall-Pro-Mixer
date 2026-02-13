#pragma once

#include <QObject>
#include <QString>
#include <QTimer>
#include <QElapsedTimer>
#include <QMutex>

#include <memory>

namespace gpu {
class GPUManager;
}

namespace video {
class VideoEngine;
}

namespace core {

// ══════════════════════════════════════════════════════════════════════════════
//  ErrorRecoveryManager — Centralized error recovery & graceful degradation
// ══════════════════════════════════════════════════════════════════════════════

class ErrorRecoveryManager : public QObject {
    Q_OBJECT

public:
    /// Severity of a subsystem fault
    enum class Severity { Transient, Degraded, Fatal };
    Q_ENUM(Severity)

    /// Which subsystem reported the fault
    enum class Subsystem { GPU, Decoder, Display, AI, Audio, Recording };
    Q_ENUM(Subsystem)

    /// Current health state of the application
    enum class HealthState { Healthy, Degraded, Critical };
    Q_ENUM(HealthState)

    /// Recovery strategy applied
    enum class Strategy {
        Ignore,           ///< Transient — suppress single-frame errors
        Retry,            ///< Retry the failed operation (with back-off)
        FallbackSW,       ///< Fall back to software path (e.g. HW→SW decode)
        RestartSubsystem, ///< Shut down + reinitialise subsystem
        GracefulStop      ///< Stop the subsystem cleanly
    };
    Q_ENUM(Strategy)

    explicit ErrorRecoveryManager(QObject* parent = nullptr);
    ~ErrorRecoveryManager() override;

    // ── Lifecycle ──
    bool initialize();
    void shutdown();

    // ── Subsystem references ──
    void setGPUManager(std::shared_ptr<gpu::GPUManager> gpuMgr);
    void setVideoEngine(std::shared_ptr<video::VideoEngine> engine);

    // ── Error reporting ──
    /// Called by subsystems when an error occurs. Returns the strategy chosen.
    Strategy reportError(Subsystem sub, Severity sev, const QString& description);

    // ── Configuration ──
    void setMaxRetries(int n) { m_maxRetries = n; }
    void setTransientThreshold(int count)  { m_transientThreshold = count; }
    void setRetryIntervalMs(int ms)        { m_retryIntervalMs = ms; }

    // ── Query ──
    [[nodiscard]] HealthState healthState() const { QMutexLocker locker(&m_mutex); return m_health; }
    [[nodiscard]] int         errorCount()  const { QMutexLocker locker(&m_mutex); return m_totalErrors; }
    [[nodiscard]] QString     healthSummary() const;

    /// Check GPU device status (DXGI device removed / reset)
    bool checkGPUDeviceHealth();

    /// Returns true if software fallback is active (HW accel disabled due to errors)
    [[nodiscard]] bool isSWFallbackActive() const { QMutexLocker locker(&m_mutex); return m_swFallbackActive; }

signals:
    void swFallbackActivated(bool active);
    void healthChanged(core::ErrorRecoveryManager::HealthState state);
    void recoveryAttempted(core::ErrorRecoveryManager::Subsystem sub,
                           core::ErrorRecoveryManager::Strategy strategy,
                           bool success);
    void fatalError(const QString& message);

private:
    struct SubsystemState {
        int  transientCount = 0;
        int  retryCount     = 0;
        bool degraded       = false;
        QElapsedTimer lastErrorTimer;
        bool timerStarted   = false;
    };

    Strategy chooseStrategy(Subsystem sub, Severity sev);
    bool executeRecovery(Subsystem sub, Strategy strat,
                         bool& shouldEmitFatal, QString& fatalMsg,
                         bool& shouldEmitSWFallback);
    void updateHealthState();

    bool tryGPURecovery();
    bool tryDecoderRecovery();

    std::shared_ptr<gpu::GPUManager>   m_gpuManager;
    std::shared_ptr<video::VideoEngine> m_videoEngine;

    static constexpr int kSubsystemCount = 6;
    SubsystemState m_subsystems[kSubsystemCount]; // indexed by Subsystem enum
    HealthState    m_health = HealthState::Healthy;
    int m_totalErrors       = 0;

    mutable QMutex m_mutex;

    // Configuration
    int m_maxRetries          = 3;
    int m_transientThreshold  = 5;   // transient errors before escalation
    int m_retryIntervalMs     = 2000;

    bool m_initialized = false;
    bool m_swFallbackActive = false;
};

} // namespace core
