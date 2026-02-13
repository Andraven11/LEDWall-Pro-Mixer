#pragma once

#include <QObject>
#include <QString>
#include <QTimer>
#include <QElapsedTimer>
#include <QMutex>

#include <vector>
#include <deque>
#include <atomic>
#include <memory>

namespace gpu { class GPUManager; }

namespace core {

// ══════════════════════════════════════════════════════════════════════════════
//  Metrics Structures
// ══════════════════════════════════════════════════════════════════════════════

struct SystemMetrics {
    // CPU
    double cpuUsagePercent  = 0.0;
    int    cpuCoreCount     = 0;

    // System memory
    quint64 totalMemoryMB       = 0;
    quint64 usedMemoryMB        = 0;
    double  memoryUsagePercent  = 0.0;

    // GPU memory (primary adapter via DXGI)
    quint64 gpuTotalVRAM_MB     = 0;
    quint64 gpuUsedVRAM_MB      = 0;
    double  gpuVRAMPercent      = 0.0;
    QString gpuName;

    // Process
    double processMemoryMB      = 0.0;

    qint64 timestampMs = 0;  // ms since epoch
};

struct ApplicationMetrics {
    // Video
    double currentFPS           = 0.0;
    double targetFPS            = 60.0;
    double averageFPS           = 0.0;
    int    droppedFrames        = 0;
    int    totalFramesProcessed = 0;

    // Latency
    double videoLatencyMs       = 0.0;
    double renderLatencyMs      = 0.0;
    double totalLatencyMs       = 0.0;

    // Memory breakdown
    quint64 textureMemoryMB     = 0;
    quint64 videoBufferMemoryMB = 0;

    // AI
    double aiLatencyMs          = 0.0;
    double aiFPS                = 0.0;
    int    aiModelsLoaded       = 0;

    // Scoring
    double performanceScore     = 100.0; // 0–100

    qint64 timestampMs = 0;
};

// ══════════════════════════════════════════════════════════════════════════════
//  Performance Alert
// ══════════════════════════════════════════════════════════════════════════════

struct PerformanceAlert {
    enum class Severity { Info, Warning, Critical };
    enum class Category { CPU, Memory, GPU, FrameDrop, Latency };

    Severity severity   = Severity::Info;
    Category category   = Category::CPU;
    QString  message;
    QString  details;
    qint64   timestampMs = 0;
    bool     acknowledged = false;
};

// ══════════════════════════════════════════════════════════════════════════════
//  Thresholds
// ══════════════════════════════════════════════════════════════════════════════

struct PerformanceThresholds {
    double cpuWarningPct        = 80.0;
    double cpuCriticalPct       = 95.0;
    double memWarningPct        = 85.0;
    double memCriticalPct       = 95.0;
    double vramWarningPct       = 85.0;
    double vramCriticalPct      = 95.0;
    double fpsWarning           = 25.0;
    double fpsCritical          = 15.0;
    double latencyWarningMs     = 50.0;
    double latencyCriticalMs    = 100.0;
    int    droppedFrameWarning  = 10;
    int    droppedFrameCritical = 50;
};

// ══════════════════════════════════════════════════════════════════════════════
//  PerformanceMonitor — Unified system + application monitoring
// ══════════════════════════════════════════════════════════════════════════════

class PerformanceMonitor : public QObject {
    Q_OBJECT

public:
    explicit PerformanceMonitor(QObject* parent = nullptr);
    ~PerformanceMonitor() override;

    // ── Lifecycle ──
    bool initialize();
    void shutdown();
    [[nodiscard]] bool isInitialized() const noexcept { return m_initialized; }

    // ── Monitoring control ──
    void startMonitoring(int intervalMs = 1000);
    void stopMonitoring();
    [[nodiscard]] bool isMonitoring() const noexcept { return m_monitoring; }

    // ── GPU reference ──
    void setGPUManager(std::shared_ptr<gpu::GPUManager> gpuMgr);

    // ── Current metrics ──
    [[nodiscard]] SystemMetrics      systemMetrics()      const;
    [[nodiscard]] ApplicationMetrics applicationMetrics() const;

    // ── History ──
    [[nodiscard]] std::vector<SystemMetrics>      systemHistory(int maxSamples = 60)      const;
    [[nodiscard]] std::vector<ApplicationMetrics>  applicationHistory(int maxSamples = 60) const;

    // ── Application metrics recording ──
    void recordFrameProcessed(double processingTimeMs);
    void recordFrameDropped();
    void recordLatency(double videoMs, double renderMs);
    void recordAIMetrics(double latencyMs, double fps, int modelsLoaded);
    void resetAppStats();

    // ── Thresholds & Alerts ──
    void setThresholds(const PerformanceThresholds& t) { m_thresholds = t; }
    [[nodiscard]] const PerformanceThresholds& thresholds() const { return m_thresholds; }
    [[nodiscard]] std::vector<PerformanceAlert> activeAlerts() const;
    void acknowledgeAlert(int index);
    void clearAlerts();

    // ── Export ──
    bool exportToCSV(const QString& filePath, int maxSamples = 300) const;

signals:
    void systemMetricsUpdated(const core::SystemMetrics& metrics);
    void applicationMetricsUpdated(const core::ApplicationMetrics& metrics);
    void alertRaised(const core::PerformanceAlert& alert);

private slots:
    void onTimerTick();

private:
    void collectSystemMetrics();
    void collectCPUUsage();
    void collectMemoryUsage();
    void collectGPUMemoryUsage();
    void collectProcessMetrics();
    void updateApplicationMetrics();
    void checkThresholds();
    void addAlert(PerformanceAlert::Severity sev, PerformanceAlert::Category cat,
                  const QString& msg, const QString& details = {});

    bool m_initialized = false;
    bool m_monitoring  = false;

    std::shared_ptr<gpu::GPUManager> m_gpuManager;
    QTimer* m_timer = nullptr;

    // System metrics
    mutable QMutex          m_sysMutex;
    SystemMetrics           m_sysMetrics;
    std::deque<SystemMetrics> m_sysHistory;

    // Application metrics
    mutable QMutex          m_appMutex;
    ApplicationMetrics      m_appMetrics;
    std::deque<ApplicationMetrics> m_appHistory;

    // Frame timing
    QElapsedTimer           m_fpsTimer;
    std::atomic<int>        m_fpsFrameCount{0};
    std::atomic<double>     m_totalProcessingTime{0.0};
    std::atomic<int>        m_totalFrames{0};
    std::atomic<int>        m_droppedFrames{0};

    // CPU usage tracking (Windows: GetSystemTimes delta)
    quint64 m_prevIdleTime   = 0;
    quint64 m_prevKernelTime = 0;
    quint64 m_prevUserTime   = 0;
    bool    m_cpuTimesInitialized = false;

    // Alerts
    mutable QMutex                   m_alertMutex;
    std::vector<PerformanceAlert>    m_alerts;
    PerformanceThresholds            m_thresholds;
    qint64 m_lastAlertTimeMs = 0;
    static constexpr int kMaxHistorySamples = 300;
    static constexpr qint64 kAlertCooldownMs = 5000;
};

} // namespace core