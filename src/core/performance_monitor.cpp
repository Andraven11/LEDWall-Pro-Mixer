#include "core/performance_monitor.h"
#include "core/logger.h"
#include "gpu/gpu_manager.h"

#include <QDateTime>
#include <QFile>
#include <QTextStream>
#include <QMutexLocker>

#include <algorithm>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#include <dxgi1_4.h>
#include <wrl/client.h>
#endif

namespace core {

// ══════════════════════════════════════════════════════════════════════════════
//  PerformanceMonitor
// ══════════════════════════════════════════════════════════════════════════════

PerformanceMonitor::PerformanceMonitor(QObject* parent)
    : QObject(parent)
    , m_timer(new QTimer(this))
{
    m_timer->setTimerType(Qt::CoarseTimer);
    connect(m_timer, &QTimer::timeout, this, &PerformanceMonitor::onTimerTick);
}

PerformanceMonitor::~PerformanceMonitor() {
    shutdown();
}

// ── Lifecycle ────────────────────────────────────────────────────────────────

bool PerformanceMonitor::initialize() {
    if (m_initialized) return true;

    Logger::info("PerformanceMonitor initialising");

    // Prime the CPU delta counters on first call
    collectCPUUsage();
    m_fpsTimer.start();

    // Detect CPU core count
#ifdef _WIN32
    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    m_sysMetrics.cpuCoreCount = static_cast<int>(si.dwNumberOfProcessors);
#else
    m_sysMetrics.cpuCoreCount = 1;
#endif

    m_initialized = true;
    Logger::info("PerformanceMonitor ready");
    return true;
}

void PerformanceMonitor::shutdown() {
    if (!m_initialized) return;
    stopMonitoring();
    m_initialized = false;
    Logger::info("PerformanceMonitor shut down");
}

// ── Monitoring control ───────────────────────────────────────────────────────

void PerformanceMonitor::startMonitoring(int intervalMs) {
    if (m_monitoring) return;
    m_monitoring = true;
    m_timer->start(intervalMs);
    Logger::info(QStringLiteral("Performance monitoring started (%1 ms interval)").arg(intervalMs));
}

void PerformanceMonitor::stopMonitoring() {
    if (!m_monitoring) return;
    m_timer->stop();
    m_monitoring = false;
}

// ── GPU manager reference ────────────────────────────────────────────────────

void PerformanceMonitor::setGPUManager(std::shared_ptr<gpu::GPUManager> gpuMgr) {
    m_gpuManager = std::move(gpuMgr);
}

// ── Current metrics ──────────────────────────────────────────────────────────

SystemMetrics PerformanceMonitor::systemMetrics() const {
    QMutexLocker lk(&m_sysMutex);
    return m_sysMetrics;
}

ApplicationMetrics PerformanceMonitor::applicationMetrics() const {
    QMutexLocker lk(&m_appMutex);
    return m_appMetrics;
}

// ── History ──────────────────────────────────────────────────────────────────

std::vector<SystemMetrics> PerformanceMonitor::systemHistory(int maxSamples) const {
    QMutexLocker lk(&m_sysMutex);
    int count = std::min(maxSamples, static_cast<int>(m_sysHistory.size()));
    return {m_sysHistory.end() - count, m_sysHistory.end()};
}

std::vector<ApplicationMetrics> PerformanceMonitor::applicationHistory(int maxSamples) const {
    QMutexLocker lk(&m_appMutex);
    int count = std::min(maxSamples, static_cast<int>(m_appHistory.size()));
    return {m_appHistory.end() - count, m_appHistory.end()};
}

// ── Application metrics recording ────────────────────────────────────────────

void PerformanceMonitor::recordFrameProcessed(double processingTimeMs) {
    m_totalFrames.fetch_add(1, std::memory_order_relaxed);
    m_fpsFrameCount.fetch_add(1, std::memory_order_relaxed);
    // Atomic double: load-add-store (acceptable for metrics — no contention)
    double prev = m_totalProcessingTime.load(std::memory_order_relaxed);
    while (!m_totalProcessingTime.compare_exchange_weak(
               prev, prev + processingTimeMs, std::memory_order_relaxed)) {}
}

void PerformanceMonitor::recordFrameDropped() {
    m_droppedFrames.fetch_add(1, std::memory_order_relaxed);
}

void PerformanceMonitor::recordLatency(double videoMs, double renderMs) {
    QMutexLocker lk(&m_appMutex);
    m_appMetrics.videoLatencyMs  = videoMs;
    m_appMetrics.renderLatencyMs = renderMs;
    m_appMetrics.totalLatencyMs  = videoMs + renderMs;
}

void PerformanceMonitor::recordAIMetrics(double latencyMs, double fps, int modelsLoaded) {
    QMutexLocker lk(&m_appMutex);
    m_appMetrics.aiLatencyMs     = latencyMs;
    m_appMetrics.aiFPS           = fps;
    m_appMetrics.aiModelsLoaded  = modelsLoaded;
}

void PerformanceMonitor::resetAppStats() {
    QMutexLocker lk(&m_appMutex);
    m_appMetrics = ApplicationMetrics{};
    m_totalFrames.store(0, std::memory_order_relaxed);
    m_droppedFrames.store(0, std::memory_order_relaxed);
    m_fpsFrameCount.store(0, std::memory_order_relaxed);
    m_totalProcessingTime.store(0.0, std::memory_order_relaxed);
    m_fpsTimer.restart();
}

// ── Alerts ───────────────────────────────────────────────────────────────────

std::vector<PerformanceAlert> PerformanceMonitor::activeAlerts() const {
    QMutexLocker lk(&m_alertMutex);
    std::vector<PerformanceAlert> active;
    for (const auto& a : m_alerts) {
        if (!a.acknowledged) active.push_back(a);
    }
    return active;
}

void PerformanceMonitor::acknowledgeAlert(int index) {
    QMutexLocker lk(&m_alertMutex);
    if (index >= 0 && index < static_cast<int>(m_alerts.size())) {
        m_alerts[index].acknowledged = true;
    }
}

void PerformanceMonitor::clearAlerts() {
    QMutexLocker lk(&m_alertMutex);
    m_alerts.clear();
}

// ── CSV export ───────────────────────────────────────────────────────────────

bool PerformanceMonitor::exportToCSV(const QString& filePath, int maxSamples) const {
    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
        return false;

    QTextStream out(&file);
    out << "Timestamp,CPU%,RAM_Used_MB,RAM_Total_MB,VRAM_Used_MB,VRAM_Total_MB,"
           "FPS,Dropped,VideoLatency,RenderLatency,PerfScore\n";

    auto sysH = systemHistory(maxSamples);
    auto appH = applicationHistory(maxSamples);
    int rows = std::min(static_cast<int>(sysH.size()), static_cast<int>(appH.size()));
    for (int i = 0; i < rows; ++i) {
        const auto& s = sysH[i];
        const auto& a = appH[i];
        out << s.timestampMs << ','
            << s.cpuUsagePercent << ','
            << s.usedMemoryMB << ',' << s.totalMemoryMB << ','
            << s.gpuUsedVRAM_MB << ',' << s.gpuTotalVRAM_MB << ','
            << a.currentFPS << ',' << a.droppedFrames << ','
            << a.videoLatencyMs << ',' << a.renderLatencyMs << ','
            << a.performanceScore << '\n';
    }
    file.close();
    Logger::info(QStringLiteral("Performance data exported to %1 (%2 rows)").arg(filePath).arg(rows));
    return true;
}

// ══════════════════════════════════════════════════════════════════════════════
//  PRIVATE — tick / collection
// ══════════════════════════════════════════════════════════════════════════════

void PerformanceMonitor::onTimerTick() {
    collectSystemMetrics();
    updateApplicationMetrics();
    checkThresholds();

    // Take snapshot copies outside lock, then emit (avoids deadlock
    // if a slot calls back into systemMetrics() / applicationMetrics())
    SystemMetrics      sysCopy;
    ApplicationMetrics appCopy;
    {
        QMutexLocker lk(&m_sysMutex);
        sysCopy = m_sysMetrics;
    }
    {
        QMutexLocker lk(&m_appMutex);
        appCopy = m_appMetrics;
    }
    emit systemMetricsUpdated(sysCopy);
    emit applicationMetricsUpdated(appCopy);
}

void PerformanceMonitor::collectSystemMetrics() {
    collectCPUUsage();
    collectMemoryUsage();
    collectGPUMemoryUsage();
    collectProcessMetrics();

    QMutexLocker lk(&m_sysMutex);
    m_sysMetrics.timestampMs = QDateTime::currentMSecsSinceEpoch();
    m_sysHistory.push_back(m_sysMetrics);
    while (static_cast<int>(m_sysHistory.size()) > kMaxHistorySamples)
        m_sysHistory.pop_front();
}

// ── CPU usage via GetSystemTimes delta ───────────────────────────────────────

void PerformanceMonitor::collectCPUUsage() {
#ifdef _WIN32
    FILETIME idle, kernel, user;
    if (!GetSystemTimes(&idle, &kernel, &user)) return;

    auto toU64 = [](const FILETIME& ft) -> quint64 {
        return (static_cast<quint64>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
    };

    quint64 idleT   = toU64(idle);
    quint64 kernelT = toU64(kernel);
    quint64 userT   = toU64(user);

    if (m_cpuTimesInitialized) {
        quint64 idleDelta   = idleT   - m_prevIdleTime;
        quint64 kernelDelta = kernelT - m_prevKernelTime;
        quint64 userDelta   = userT   - m_prevUserTime;
        quint64 totalDelta  = kernelDelta + userDelta;
        if (totalDelta > 0) {
            double usage = 100.0 * (1.0 - static_cast<double>(idleDelta) / static_cast<double>(totalDelta));
            QMutexLocker lk(&m_sysMutex);
            m_sysMetrics.cpuUsagePercent = std::max(0.0, std::min(100.0, usage));
        }
    }

    m_prevIdleTime   = idleT;
    m_prevKernelTime = kernelT;
    m_prevUserTime   = userT;
    m_cpuTimesInitialized = true;
#endif
}

// ── Memory via GlobalMemoryStatusEx ──────────────────────────────────────────

void PerformanceMonitor::collectMemoryUsage() {
#ifdef _WIN32
    MEMORYSTATUSEX memInfo{};
    memInfo.dwLength = sizeof(memInfo);
    if (GlobalMemoryStatusEx(&memInfo)) {
        QMutexLocker lk(&m_sysMutex);
        m_sysMetrics.totalMemoryMB      = memInfo.ullTotalPhys / (1024ULL * 1024ULL);
        m_sysMetrics.usedMemoryMB       = (memInfo.ullTotalPhys - memInfo.ullAvailPhys) / (1024ULL * 1024ULL);
        m_sysMetrics.memoryUsagePercent  = static_cast<double>(memInfo.dwMemoryLoad);
    }
#endif
}

// ── GPU VRAM via DXGI QueryVideoMemoryInfo ───────────────────────────────────

void PerformanceMonitor::collectGPUMemoryUsage() {
#ifdef _WIN32
    if (m_gpuManager && m_gpuManager->isInitialized()) {
        QMutexLocker lk(&m_sysMutex);
        auto adapter = m_gpuManager->primaryAdapter();
        m_sysMetrics.gpuName          = adapter.name;
        m_sysMetrics.gpuTotalVRAM_MB  = adapter.dedicatedVideoMemoryMB;
    }

    // Query runtime VRAM usage via DXGI 1.4 (IDXGIAdapter3).
    // A fresh factory is created each tick (1 Hz). Caching the COM
    // pointer across calls risks stale references after driver resets.
    Microsoft::WRL::ComPtr<IDXGIFactory4> factory;
    HRESULT hr = CreateDXGIFactory1(IID_PPV_ARGS(&factory));
    if (FAILED(hr)) return;

    Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter1;
    hr = factory->EnumAdapters1(0, &adapter1);
    if (FAILED(hr)) return;

    Microsoft::WRL::ComPtr<IDXGIAdapter3> adapter3;
    hr = adapter1.As(&adapter3);
    if (FAILED(hr)) return;

    DXGI_QUERY_VIDEO_MEMORY_INFO memInfo{};
    hr = adapter3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &memInfo);
    if (SUCCEEDED(hr)) {
        quint64 usedMB  = memInfo.CurrentUsage / (1024ULL * 1024ULL);
        quint64 totalMB = memInfo.Budget / (1024ULL * 1024ULL);
        QMutexLocker lk(&m_sysMutex);
        m_sysMetrics.gpuUsedVRAM_MB  = usedMB;
        if (totalMB > 0) {
            m_sysMetrics.gpuTotalVRAM_MB = totalMB;
        }
        m_sysMetrics.gpuVRAMPercent = (m_sysMetrics.gpuTotalVRAM_MB > 0)
            ? 100.0 * static_cast<double>(m_sysMetrics.gpuUsedVRAM_MB) / static_cast<double>(m_sysMetrics.gpuTotalVRAM_MB)
            : 0.0;
    }
#endif
}

// ── Process memory via GetProcessMemoryInfo ──────────────────────────────────

void PerformanceMonitor::collectProcessMetrics() {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS_EX pmc{};
    pmc.cb = sizeof(pmc);
    if (GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof(pmc))) {
        QMutexLocker lk(&m_sysMutex);
        m_sysMetrics.processMemoryMB = static_cast<double>(pmc.PrivateUsage) / (1024.0 * 1024.0);
    }
#endif
}

// ── Application metrics update ───────────────────────────────────────────────

void PerformanceMonitor::updateApplicationMetrics() {
    QMutexLocker lk(&m_appMutex);

    auto elapsedMs = m_fpsTimer.elapsed();
    if (elapsedMs > 0) {
        const int frameCount = m_fpsFrameCount.exchange(0, std::memory_order_relaxed);
        m_appMetrics.currentFPS = (frameCount * 1000.0) / static_cast<double>(elapsedMs);
    }

    m_appMetrics.totalFramesProcessed = m_totalFrames.load(std::memory_order_relaxed);
    m_appMetrics.droppedFrames        = m_droppedFrames.load(std::memory_order_relaxed);
    m_appMetrics.timestampMs          = QDateTime::currentMSecsSinceEpoch();

    // Rolling average FPS (simple exponential smoothing)
    const double alpha = 0.3;
    m_appMetrics.averageFPS = (m_appMetrics.averageFPS < 1.0)
        ? m_appMetrics.currentFPS
        : m_appMetrics.averageFPS * (1.0 - alpha) + m_appMetrics.currentFPS * alpha;

    // Performance score: weighted combination
    double fpsRatio = std::min(m_appMetrics.currentFPS / std::max(m_appMetrics.targetFPS, 1.0), 1.0);
    double latPenalty = std::min(m_appMetrics.totalLatencyMs / 200.0, 1.0);
    double dropPenalty = std::min(static_cast<double>(m_appMetrics.droppedFrames) / 100.0, 1.0);
    m_appMetrics.performanceScore = std::max(0.0, 100.0 * fpsRatio - 30.0 * latPenalty - 20.0 * dropPenalty);

    // Reset per-interval frame counts (already exchanged above)
    m_totalProcessingTime.store(0.0, std::memory_order_relaxed);
    m_fpsTimer.restart();

    m_appHistory.push_back(m_appMetrics);
    while (static_cast<int>(m_appHistory.size()) > kMaxHistorySamples)
        m_appHistory.pop_front();
}

// ── Threshold checking ───────────────────────────────────────────────────────

void PerformanceMonitor::checkThresholds() {
    auto sysSnap = systemMetrics();
    auto appSnap = applicationMetrics();

    // CPU
    if (sysSnap.cpuUsagePercent >= m_thresholds.cpuCriticalPct)
        addAlert(PerformanceAlert::Severity::Critical, PerformanceAlert::Category::CPU,
                 QStringLiteral("CPU usage critical: %1%").arg(sysSnap.cpuUsagePercent, 0, 'f', 1));
    else if (sysSnap.cpuUsagePercent >= m_thresholds.cpuWarningPct)
        addAlert(PerformanceAlert::Severity::Warning, PerformanceAlert::Category::CPU,
                 QStringLiteral("CPU usage high: %1%").arg(sysSnap.cpuUsagePercent, 0, 'f', 1));

    // RAM
    if (sysSnap.memoryUsagePercent >= m_thresholds.memCriticalPct)
        addAlert(PerformanceAlert::Severity::Critical, PerformanceAlert::Category::Memory,
                 QStringLiteral("Memory usage critical: %1%").arg(sysSnap.memoryUsagePercent, 0, 'f', 1));
    else if (sysSnap.memoryUsagePercent >= m_thresholds.memWarningPct)
        addAlert(PerformanceAlert::Severity::Warning, PerformanceAlert::Category::Memory,
                 QStringLiteral("Memory usage high: %1%").arg(sysSnap.memoryUsagePercent, 0, 'f', 1));

    // VRAM
    if (sysSnap.gpuVRAMPercent >= m_thresholds.vramCriticalPct)
        addAlert(PerformanceAlert::Severity::Critical, PerformanceAlert::Category::GPU,
                 QStringLiteral("VRAM usage critical: %1%").arg(sysSnap.gpuVRAMPercent, 0, 'f', 1));
    else if (sysSnap.gpuVRAMPercent >= m_thresholds.vramWarningPct)
        addAlert(PerformanceAlert::Severity::Warning, PerformanceAlert::Category::GPU,
                 QStringLiteral("VRAM usage high: %1%").arg(sysSnap.gpuVRAMPercent, 0, 'f', 1));

    // FPS
    if (appSnap.currentFPS > 0 && appSnap.currentFPS < m_thresholds.fpsCritical)
        addAlert(PerformanceAlert::Severity::Critical, PerformanceAlert::Category::FrameDrop,
                 QStringLiteral("FPS critically low: %1").arg(appSnap.currentFPS, 0, 'f', 1));
    else if (appSnap.currentFPS > 0 && appSnap.currentFPS < m_thresholds.fpsWarning)
        addAlert(PerformanceAlert::Severity::Warning, PerformanceAlert::Category::FrameDrop,
                 QStringLiteral("FPS below target: %1").arg(appSnap.currentFPS, 0, 'f', 1));

    // Latency
    if (appSnap.totalLatencyMs >= m_thresholds.latencyCriticalMs)
        addAlert(PerformanceAlert::Severity::Critical, PerformanceAlert::Category::Latency,
                 QStringLiteral("Latency critical: %1 ms").arg(appSnap.totalLatencyMs, 0, 'f', 1));
    else if (appSnap.totalLatencyMs >= m_thresholds.latencyWarningMs)
        addAlert(PerformanceAlert::Severity::Warning, PerformanceAlert::Category::Latency,
                 QStringLiteral("Latency high: %1 ms").arg(appSnap.totalLatencyMs, 0, 'f', 1));
}

void PerformanceMonitor::addAlert(PerformanceAlert::Severity sev,
                                  PerformanceAlert::Category cat,
                                  const QString& msg,
                                  const QString& details) {
    qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now - m_lastAlertTimeMs < kAlertCooldownMs) return;  // rate-limit
    m_lastAlertTimeMs = now;

    PerformanceAlert alert;
    alert.severity    = sev;
    alert.category    = cat;
    alert.message     = msg;
    alert.details     = details;
    alert.timestampMs = now;

    {
        QMutexLocker lk(&m_alertMutex);
        m_alerts.push_back(alert);
        // Cap alert list
        while (m_alerts.size() > 100)
            m_alerts.erase(m_alerts.begin());
    }

    emit alertRaised(alert);
}

} // namespace core
