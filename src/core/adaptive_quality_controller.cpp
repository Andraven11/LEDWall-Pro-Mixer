#include "core/adaptive_quality_controller.h"
#include "core/performance_monitor.h"
#include "core/logger.h"

#include <QMutexLocker>

namespace core {

// ═══════════════════════════════════════════════════════════════════════════════
//  Construction / Destruction
// ═══════════════════════════════════════════════════════════════════════════════

AdaptiveQualityController::AdaptiveQualityController(QObject* parent)
    : QObject(parent)
    , m_currentSettings(buildSettings(QualityLevel::Ultra)) {
}

AdaptiveQualityController::~AdaptiveQualityController() {
    shutdown();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Lifecycle
// ═══════════════════════════════════════════════════════════════════════════════

bool AdaptiveQualityController::initialize() {
    if (m_initialized) {
        return true;
    }

    m_evalTimer = new QTimer(this);
    m_evalTimer->setTimerType(Qt::PreciseTimer);
    connect(m_evalTimer, &QTimer::timeout, this, &AdaptiveQualityController::evaluate);

    m_currentLevel = QualityLevel::Ultra;
    m_currentSettings = buildSettings(m_currentLevel);
    m_thermalThrottleActive = false;
    m_downgradeTimerRunning = false;
    m_upgradeTimerRunning   = false;

    m_initialized = true;

    Logger::info(QStringLiteral("AdaptiveQualityController initialized — starting at %1")
        .arg(levelName(m_currentLevel)));

    // Start evaluation timer
    m_evalTimer->start(m_thresholds.evaluationIntervalMs);

    return true;
}

void AdaptiveQualityController::shutdown() {
    if (!m_initialized) {
        return;
    }

    if (m_evalTimer) {
        m_evalTimer->stop();
    }

    m_initialized = false;
    Logger::info("AdaptiveQualityController shutdown");
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Dependencies
// ═══════════════════════════════════════════════════════════════════════════════

void AdaptiveQualityController::setPerformanceMonitor(PerformanceMonitor* monitor) {
    m_perfMonitor = monitor;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Control
// ═══════════════════════════════════════════════════════════════════════════════

void AdaptiveQualityController::setEnabled(bool enabled) {
    m_enabled.store(enabled, std::memory_order_relaxed);

    if (enabled && m_evalTimer && !m_evalTimer->isActive()) {
        m_evalTimer->start(m_thresholds.evaluationIntervalMs);
    } else if (!enabled && m_evalTimer) {
        m_evalTimer->stop();
    }

    Logger::info(QStringLiteral("AdaptiveQualityController %1")
        .arg(enabled ? QStringLiteral("enabled") : QStringLiteral("disabled")));
}

void AdaptiveQualityController::forceQualityLevel(QualityLevel level) {
    QMutexLocker locker(&m_mutex);
    m_autoAdaptation = false;
    locker.unlock();

    applyLevel(level);
    Logger::info(QStringLiteral("Quality level forced to %1 (auto-adaptation disabled)")
        .arg(levelName(level)));
}

void AdaptiveQualityController::enableAutoAdaptation() {
    QMutexLocker locker(&m_mutex);
    m_autoAdaptation = true;
    m_downgradeTimerRunning = false;
    m_upgradeTimerRunning   = false;
    Logger::info("Auto-adaptation re-enabled");
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Query
// ═══════════════════════════════════════════════════════════════════════════════

QualityLevel AdaptiveQualityController::currentLevel() const {
    QMutexLocker locker(&m_mutex);
    return m_currentLevel;
}

QualitySettings AdaptiveQualityController::currentSettings() const {
    QMutexLocker locker(&m_mutex);
    return m_currentSettings;
}

void AdaptiveQualityController::updateGPUTemperature(double tempCelsius) {
    m_gpuTemp.store(tempCelsius, std::memory_order_relaxed);
}

QString AdaptiveQualityController::statusSummary() const {
    QMutexLocker locker(&m_mutex);
    const double temp = m_gpuTemp.load(std::memory_order_relaxed);
    return QStringLiteral("Quality: %1 | Thermal throttle: %2 | GPU temp: %3°C | Auto: %4")
        .arg(levelName(m_currentLevel))
        .arg(m_thermalThrottleActive ? QStringLiteral("ON") : QStringLiteral("off"))
        .arg(temp, 0, 'f', 1)
        .arg(m_autoAdaptation ? QStringLiteral("yes") : QStringLiteral("no"));
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Evaluation (called periodically)
// ═══════════════════════════════════════════════════════════════════════════════

void AdaptiveQualityController::evaluate() {
    if (!m_enabled.load(std::memory_order_relaxed) || !m_perfMonitor) {
        return;
    }

    // Gather current metrics
    const auto sysMet  = m_perfMonitor->systemMetrics();
    const auto appMet  = m_perfMonitor->applicationMetrics();
    const double fps     = appMet.currentFPS;
    const double vramPct = sysMet.gpuVRAMPercent;
    const double cpuPct  = sysMet.cpuUsagePercent;
    const double gpuTemp = m_gpuTemp.load(std::memory_order_relaxed);

    QMutexLocker locker(&m_mutex);

    if (!m_autoAdaptation) {
        return; // Manual override active
    }

    // ── Thermal throttle check (highest priority) ──
    const bool wasThermal = m_thermalThrottleActive;
    if (gpuTemp > 0.0) { // 0 means no data
        if (gpuTemp >= m_thresholds.gpuTempCritical) {
            m_thermalThrottleActive = true;
        } else if (gpuTemp <= m_thresholds.gpuTempRecovery) {
            m_thermalThrottleActive = false;
        }
    }

    if (m_thermalThrottleActive != wasThermal) {
        locker.unlock();
        emit thermalThrottleChanged(m_thermalThrottleActive);
        locker.relock();

        if (m_thermalThrottleActive) {
            Logger::warn(QStringLiteral("Thermal throttle ACTIVATED — GPU temp: %1°C")
                .arg(gpuTemp, 0, 'f', 1));
        } else {
            Logger::info(QStringLiteral("Thermal throttle deactivated — GPU temp: %1°C")
                .arg(gpuTemp, 0, 'f', 1));
        }
    }

    // ── Thermal forced downgrade ──
    if (m_thermalThrottleActive && m_currentLevel > QualityLevel::Low) {
        QualityLevel target = static_cast<QualityLevel>(
            static_cast<int>(m_currentLevel) - 1);
        locker.unlock();
        applyLevel(target);
        return;
    }

    // ── Normal FPS/VRAM/CPU adaptive logic ──

    if (shouldDowngrade(fps, vramPct, cpuPct, gpuTemp)) {
        if (!m_downgradeTimerRunning) {
            m_downgradeTimer.start();
            m_downgradeTimerRunning = true;
        }

        if (m_downgradeTimer.elapsed() >= m_thresholds.downgradeDelayMs) {
            m_downgradeTimerRunning = false;
            m_upgradeTimerRunning   = false;

            if (m_currentLevel == QualityLevel::Minimal) {
                // Already at minimum — emit critical warning
                locker.unlock();
                emit performanceCritical(
                    QStringLiteral("Performance critical: FPS=%1, VRAM=%2%, CPU=%3%, GPU=%4°C — "
                                   "already at minimum quality")
                    .arg(fps, 0, 'f', 1).arg(vramPct, 0, 'f', 1)
                    .arg(cpuPct, 0, 'f', 1).arg(gpuTemp, 0, 'f', 1));
                return;
            }

            QualityLevel target = static_cast<QualityLevel>(
                static_cast<int>(m_currentLevel) - 1);
            locker.unlock();
            applyLevel(target);
            return;
        }
    } else {
        m_downgradeTimerRunning = false;

        if (shouldUpgrade(fps, vramPct, cpuPct, gpuTemp)) {
            if (!m_upgradeTimerRunning) {
                m_upgradeTimer.start();
                m_upgradeTimerRunning = true;
            }

            if (m_upgradeTimer.elapsed() >= m_thresholds.upgradeDelayMs) {
                m_upgradeTimerRunning = false;

                if (m_currentLevel < QualityLevel::Ultra) {
                    QualityLevel target = static_cast<QualityLevel>(
                        static_cast<int>(m_currentLevel) + 1);
                    locker.unlock();
                    applyLevel(target);
                    return;
                }
            }
        } else {
            m_upgradeTimerRunning = false;
        }
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Decision Logic
// ═══════════════════════════════════════════════════════════════════════════════

bool AdaptiveQualityController::shouldDowngrade(
    double fps, double vramPct, double cpuPct, double gpuTemp) const
{
    // Any critical threshold → immediate downgrade consideration
    if (fps > 0.0 && fps < m_thresholds.fpsCritical) return true;
    if (vramPct > m_thresholds.vramCriticalPct)        return true;
    if (cpuPct > m_thresholds.cpuCriticalPct)          return true;
    if (gpuTemp > m_thresholds.gpuTempCritical)        return true;

    // Any warning threshold → start downgrade timer
    if (fps > 0.0 && fps < m_thresholds.fpsWarning)   return true;
    if (vramPct > m_thresholds.vramWarningPct)          return true;
    if (cpuPct > m_thresholds.cpuWarningPct)            return true;
    if (gpuTemp > m_thresholds.gpuTempWarning)          return true;

    return false;
}

bool AdaptiveQualityController::shouldUpgrade(
    double fps, double vramPct, double cpuPct, double gpuTemp) const
{
    // All metrics must be within recovery zone for upgrade
    const bool fpsOk   = (fps <= 0.0) || (fps >= m_thresholds.fpsRecovery);
    const bool vramOk  = (vramPct < m_thresholds.vramRecoveryPct);
    const bool cpuOk   = (cpuPct < m_thresholds.cpuRecoveryPct);
    const bool tempOk  = (gpuTemp <= 0.0) || (gpuTemp < m_thresholds.gpuTempRecovery);

    return fpsOk && vramOk && cpuOk && tempOk;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Apply Quality Level
// ═══════════════════════════════════════════════════════════════════════════════

void AdaptiveQualityController::applyLevel(QualityLevel newLevel) {
    QualityLevel oldLevel;
    QualitySettings newSettings;

    {
        QMutexLocker locker(&m_mutex);
        if (newLevel == m_currentLevel) {
            return;
        }
        oldLevel = m_currentLevel;
        m_currentLevel = newLevel;
        m_currentSettings = buildSettings(newLevel);
        newSettings = m_currentSettings;
    }

    const bool downgrade = (newLevel < oldLevel);
    Logger::info(QStringLiteral("Quality %1: %2 → %3")
        .arg(downgrade ? QStringLiteral("DOWNGRADE") : QStringLiteral("upgrade"))
        .arg(levelName(oldLevel))
        .arg(levelName(newLevel)));

    emit qualityLevelChanged(newLevel, oldLevel);
    emit qualitySettingsChanged(newSettings);
}

QualitySettings AdaptiveQualityController::buildSettings(QualityLevel level) const {
    QualitySettings s;
    s.level = level;

    switch (level) {
    case QualityLevel::Ultra:
        s.enableMotionBlur       = true;
        s.enableAIEffects        = true;
        s.enableBlurSharpen      = true;
        s.enableColorGrading     = true;
        s.enableChromaKey        = true;
        s.enableUtilityEffects   = true;
        s.maxActiveEffects       = 16;
        s.textureScaleFactor     = 1.0f;
        s.maxTexturePoolMB       = 512;
        s.maxActiveLayers        = 32;
        s.enableTransitionEffects = true;
        s.enablePIPAnimations    = true;
        s.decodeThreads          = 4;
        s.preferHardwareDecode   = true;
        s.outputScaleFactor      = 1.0f;
        s.enableMultiView        = true;
        break;

    case QualityLevel::High:
        s.enableMotionBlur       = false;  // Expensive, disable first
        s.enableAIEffects        = false;  // AI processing is heavy
        s.enableBlurSharpen      = true;
        s.enableColorGrading     = true;
        s.enableChromaKey        = true;
        s.enableUtilityEffects   = true;
        s.maxActiveEffects       = 12;
        s.textureScaleFactor     = 1.0f;
        s.maxTexturePoolMB       = 384;
        s.maxActiveLayers        = 24;
        s.enableTransitionEffects = true;
        s.enablePIPAnimations    = true;
        s.decodeThreads          = 3;
        s.preferHardwareDecode   = true;
        s.outputScaleFactor      = 1.0f;
        s.enableMultiView        = true;
        break;

    case QualityLevel::Medium:
        s.enableMotionBlur       = false;
        s.enableAIEffects        = false;
        s.enableBlurSharpen      = false;
        s.enableColorGrading     = true;
        s.enableChromaKey        = true;
        s.enableUtilityEffects   = true;
        s.maxActiveEffects       = 8;
        s.textureScaleFactor     = 0.75f;
        s.maxTexturePoolMB       = 256;
        s.maxActiveLayers        = 16;
        s.enableTransitionEffects = true;
        s.enablePIPAnimations    = false;
        s.decodeThreads          = 2;
        s.preferHardwareDecode   = true;
        s.outputScaleFactor      = 1.0f;
        s.enableMultiView        = true;
        break;

    case QualityLevel::Low:
        s.enableMotionBlur       = false;
        s.enableAIEffects        = false;
        s.enableBlurSharpen      = false;
        s.enableColorGrading     = false;
        s.enableChromaKey        = true;  // Keep chroma key (production-critical)
        s.enableUtilityEffects   = false;
        s.maxActiveEffects       = 4;
        s.textureScaleFactor     = 0.5f;
        s.maxTexturePoolMB       = 128;
        s.maxActiveLayers        = 8;
        s.enableTransitionEffects = false;
        s.enablePIPAnimations    = false;
        s.decodeThreads          = 2;
        s.preferHardwareDecode   = true;
        s.outputScaleFactor      = 0.75f;
        s.enableMultiView        = false;
        break;

    case QualityLevel::Minimal:
        s.enableMotionBlur       = false;
        s.enableAIEffects        = false;
        s.enableBlurSharpen      = false;
        s.enableColorGrading     = false;
        s.enableChromaKey        = false;
        s.enableUtilityEffects   = false;
        s.maxActiveEffects       = 0;
        s.textureScaleFactor     = 0.5f;
        s.maxTexturePoolMB       = 64;
        s.maxActiveLayers        = 4;
        s.enableTransitionEffects = false;
        s.enablePIPAnimations    = false;
        s.decodeThreads          = 1;
        s.preferHardwareDecode   = true;
        s.outputScaleFactor      = 0.5f;
        s.enableMultiView        = false;
        break;
    }

    return s;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Utilities
// ═══════════════════════════════════════════════════════════════════════════════

QString AdaptiveQualityController::levelName(QualityLevel l) {
    switch (l) {
    case QualityLevel::Ultra:   return QStringLiteral("Ultra");
    case QualityLevel::High:    return QStringLiteral("High");
    case QualityLevel::Medium:  return QStringLiteral("Medium");
    case QualityLevel::Low:     return QStringLiteral("Low");
    case QualityLevel::Minimal: return QStringLiteral("Minimal");
    }
    return QStringLiteral("Unknown");
}

} // namespace core
