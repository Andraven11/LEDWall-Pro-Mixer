#include "core/error_recovery_manager.h"
#include "core/logger.h"
#include "gpu/gpu_manager.h"
#include "video/video_engine.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dxgi1_4.h>
#include <wrl/client.h>
#endif

namespace core {

// ══════════════════════════════════════════════════════════════════════════════
//  ErrorRecoveryManager
// ══════════════════════════════════════════════════════════════════════════════

ErrorRecoveryManager::ErrorRecoveryManager(QObject* parent)
    : QObject(parent) {}

ErrorRecoveryManager::~ErrorRecoveryManager() {
    shutdown();
}

bool ErrorRecoveryManager::initialize() {
    if (m_initialized) return true;
    Logger::info("ErrorRecoveryManager initialised");
    m_initialized = true;
    return true;
}

void ErrorRecoveryManager::shutdown() {
    if (!m_initialized) return;
    m_initialized = false;
    Logger::info("ErrorRecoveryManager shut down");
}

// ── Subsystem references ─────────────────────────────────────────────────────

void ErrorRecoveryManager::setGPUManager(std::shared_ptr<gpu::GPUManager> gpuMgr) {
    m_gpuManager = std::move(gpuMgr);
}

void ErrorRecoveryManager::setVideoEngine(std::shared_ptr<video::VideoEngine> engine) {
    m_videoEngine = std::move(engine);
}

// ── Error reporting ──────────────────────────────────────────────────────────

namespace {
const char* subsystemName(ErrorRecoveryManager::Subsystem s) {
    switch (s) {
    case ErrorRecoveryManager::Subsystem::GPU:       return "GPU";
    case ErrorRecoveryManager::Subsystem::Decoder:   return "Decoder";
    case ErrorRecoveryManager::Subsystem::Display:   return "Display";
    case ErrorRecoveryManager::Subsystem::AI:        return "AI";
    case ErrorRecoveryManager::Subsystem::Audio:     return "Audio";
    case ErrorRecoveryManager::Subsystem::Recording: return "Recording";
    }
    return "Unknown";
}
const char* severityName(ErrorRecoveryManager::Severity s) {
    switch (s) {
    case ErrorRecoveryManager::Severity::Transient: return "Transient";
    case ErrorRecoveryManager::Severity::Degraded:  return "Degraded";
    case ErrorRecoveryManager::Severity::Fatal:     return "Fatal";
    }
    return "Unknown";
}
} // namespace

ErrorRecoveryManager::Strategy
ErrorRecoveryManager::reportError(Subsystem sub, Severity sev, const QString& description) {
    Strategy strat;
    bool ok;
    bool shouldEmitFatal = false;
    bool shouldEmitSWFallback = false;
    QString fatalMsg;

    {
        QMutexLocker locker(&m_mutex);
        m_totalErrors++;
        int idx = static_cast<int>(sub);
        auto& state = m_subsystems[idx];

        Logger::warn(QStringLiteral("[Recovery] %1 %2: %3")
                         .arg(subsystemName(sub))
                         .arg(severityName(sev))
                         .arg(description));

        strat = chooseStrategy(sub, sev);
        ok = executeRecovery(sub, strat, shouldEmitFatal, fatalMsg, shouldEmitSWFallback);

        // Track timing
        if (!state.timerStarted) {
            state.lastErrorTimer.start();
            state.timerStarted = true;
        } else {
            state.lastErrorTimer.restart();
        }
    }

    // Emit ALL signals OUTSIDE the lock to prevent deadlock if slots call back
    emit recoveryAttempted(sub, strat, ok);
    if (shouldEmitSWFallback)
        emit swFallbackActivated(true);
    if (shouldEmitFatal)
        emit fatalError(fatalMsg);
    updateHealthState();

    return strat;
}

// ── Strategy selection ───────────────────────────────────────────────────────

ErrorRecoveryManager::Strategy
ErrorRecoveryManager::chooseStrategy(Subsystem sub, Severity sev) {
    int idx = static_cast<int>(sub);
    auto& state = m_subsystems[idx];

    switch (sev) {
    case Severity::Transient:
        state.transientCount++;
        // Escalate if too many transient errors
        if (state.transientCount >= m_transientThreshold) {
            state.transientCount = 0;
            return (sub == Subsystem::GPU) ? Strategy::FallbackSW
                                           : Strategy::RestartSubsystem;
        }
        return Strategy::Ignore;

    case Severity::Degraded:
        state.retryCount++;
        if (state.retryCount > m_maxRetries) {
            state.degraded = true;
            return Strategy::FallbackSW;
        }
        return Strategy::Retry;

    case Severity::Fatal:
        state.degraded = true;
        if (sub == Subsystem::GPU || sub == Subsystem::Decoder)
            return Strategy::FallbackSW;
        return Strategy::GracefulStop;
    }

    return Strategy::Ignore;
}

// ── Strategy execution ───────────────────────────────────────────────────────

bool ErrorRecoveryManager::executeRecovery(Subsystem sub, Strategy strat,
                                             bool& shouldEmitFatal,
                                             QString& fatalMsg,
                                             bool& shouldEmitSWFallback) {
    shouldEmitFatal = false;
    shouldEmitSWFallback = false;

    switch (strat) {
    case Strategy::Ignore:
        return true;

    case Strategy::Retry:
        Logger::info(QStringLiteral("[Recovery] Retrying subsystem %1").arg(static_cast<int>(sub)));
        if (sub == Subsystem::GPU) return tryGPURecovery();
        if (sub == Subsystem::Decoder) return tryDecoderRecovery();
        return false;

    case Strategy::FallbackSW:
        Logger::warn(QStringLiteral("[Recovery] Falling back to software for subsystem %1").arg(static_cast<int>(sub)));
        // For GPU/Decoder: disable HW acceleration
        if (sub == Subsystem::GPU || sub == Subsystem::Decoder) {
            m_swFallbackActive = true;
            Logger::info("[Recovery] HW acceleration disabled — using software path");
            // Defer signal emission to caller (outside mutex) to prevent deadlock
            shouldEmitSWFallback = true;
            return true;
        }
        return true;

    case Strategy::RestartSubsystem:
        Logger::warn(QStringLiteral("[Recovery] Restarting subsystem %1").arg(static_cast<int>(sub)));
        if (sub == Subsystem::GPU) return tryGPURecovery();
        if (sub == Subsystem::Decoder) return tryDecoderRecovery();
        return false;

    case Strategy::GracefulStop:
        Logger::error(QStringLiteral("[Recovery] Graceful stop for subsystem %1").arg(static_cast<int>(sub)));
        // Defer signal emission to caller (outside mutex) to prevent deadlock
        shouldEmitFatal = true;
        fatalMsg = QStringLiteral("Subsystem %1 has failed and cannot recover")
                       .arg(static_cast<int>(sub));
        return false;
    }
    return false;
}

// ── GPU recovery ─────────────────────────────────────────────────────────────

bool ErrorRecoveryManager::tryGPURecovery() {
    if (!m_gpuManager) return false;

    Logger::info("[Recovery] Attempting GPU re-initialisation");
    m_gpuManager->shutdown();
    if (m_gpuManager->initialize()) {
        Logger::info("[Recovery] GPU recovery successful");
        m_subsystems[static_cast<int>(Subsystem::GPU)].retryCount = 0;
        m_subsystems[static_cast<int>(Subsystem::GPU)].degraded = false;
        return true;
    }
    Logger::error("[Recovery] GPU recovery failed");
    return false;
}

bool ErrorRecoveryManager::tryDecoderRecovery() {
    if (!m_videoEngine) return false;

    Logger::info("[Recovery] Video engine recovery — reinitializing");
    m_videoEngine->shutdown();
    if (!m_videoEngine->initialize()) {
        Logger::error("[Recovery] Video engine recovery failed — initialize() returned false");
        return false;
    }
    m_subsystems[static_cast<int>(Subsystem::Decoder)].retryCount = 0;
    m_subsystems[static_cast<int>(Subsystem::Decoder)].degraded = false;
    Logger::info("[Recovery] Video engine reinitialised");
    return true;
}

// ── GPU device health (DXGI) ─────────────────────────────────────────────────

bool ErrorRecoveryManager::checkGPUDeviceHealth() {
#ifdef _WIN32
    Microsoft::WRL::ComPtr<IDXGIFactory4> factory;
    HRESULT hr = CreateDXGIFactory1(IID_PPV_ARGS(&factory));
    if (FAILED(hr)) {
        reportError(Subsystem::GPU, Severity::Fatal, "DXGI factory creation failed");
        return false;
    }

    Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
    hr = factory->EnumAdapters1(0, &adapter);
    if (FAILED(hr)) {
        reportError(Subsystem::GPU, Severity::Fatal, "No GPU adapters found");
        return false;
    }

    // Check for device removal (driver crash / TDR)
    DXGI_ADAPTER_DESC1 desc{};
    hr = adapter->GetDesc1(&desc);
    if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) {
        reportError(Subsystem::GPU, Severity::Fatal, "GPU device removed or reset (driver crash)");
        return false;
    }

    return SUCCEEDED(hr);
#else
    return true;
#endif
}

// ── Health state ─────────────────────────────────────────────────────────────

void ErrorRecoveryManager::updateHealthState() {
    HealthState newHealth;
    {
        QMutexLocker locker(&m_mutex);
        HealthState prev = m_health;

        int degradedCount = 0;
        bool hasFatal = false;
        for (int i = 0; i < kSubsystemCount; ++i) {
            if (m_subsystems[i].degraded) {
                degradedCount++;
                if (i == static_cast<int>(Subsystem::GPU) ||
                    i == static_cast<int>(Subsystem::Decoder))
                    hasFatal = true;
            }
        }

        if (hasFatal || degradedCount >= 3)
            m_health = HealthState::Critical;
        else if (degradedCount > 0)
            m_health = HealthState::Degraded;
        else
            m_health = HealthState::Healthy;

        if (m_health == prev) return; // no change
        newHealth = m_health;
    }
    // Emit OUTSIDE the lock to prevent deadlock if slots call healthState()
    emit healthChanged(newHealth);
}

QString ErrorRecoveryManager::healthSummary() const {
    QMutexLocker locker(&m_mutex);
    switch (m_health) {
    case HealthState::Healthy:  return QStringLiteral("Healthy");
    case HealthState::Degraded: return QStringLiteral("Degraded");
    case HealthState::Critical: return QStringLiteral("Critical");
    }
    return QStringLiteral("Unknown");
}

} // namespace core
