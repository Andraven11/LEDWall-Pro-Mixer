#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  ThermalMonitor — GPU temperature monitoring and thermal protection
//
//  Reads GPU temperature via NVML (NVIDIA), ADL (AMD), or DXGI fallback.
//  Feeds data into AdaptiveQualityController for thermal throttle decisions.
//
//  "Non rompere hardware" — never let the GPU overheat under our load.
//
//  Supported APIs:
//    • NVML (NVIDIA Management Library) — loaded dynamically from nvml.dll
//    • ADL  (AMD Display Library)       — loaded dynamically from atiadlxx.dll
//    • Fallback: DXGI adapter info (no temperature, but detects device removal)
//
//  Usage:
//    auto thermal = std::make_unique<ThermalMonitor>();
//    thermal->setGPUManager(gpuManager);
//    thermal->initialize();
//    thermal->startMonitoring(2000); // Poll every 2 seconds
//
//    connect(thermal, &ThermalMonitor::temperatureUpdated, ...);
//    connect(thermal, &ThermalMonitor::thermalWarning, ...);
//    connect(thermal, &ThermalMonitor::thermalCritical, ...);
//
//  Thread safety: all state protected by QMutex. Safe to call from any thread.
// ═══════════════════════════════════════════════════════════════════════════════

#include <QObject>
#include <QTimer>
#include <QMutex>
#include <QLibrary>

#include <memory>
#include <atomic>

namespace gpu {
class GPUManager;
enum class GPUVendor;
}

namespace core {

/// GPU thermal state snapshot
struct GPUThermalInfo {
    double  temperatureCelsius  = 0.0;   ///< Current temperature (0 = unavailable)
    double  fanSpeedPercent     = -1.0;  ///< Fan speed % (-1 = unavailable)
    double  powerDrawWatts      = 0.0;   ///< Current power draw (0 = unavailable)
    double  powerLimitWatts     = 0.0;   ///< Power limit (0 = unavailable)
    int     gpuUtilizationPct   = -1;    ///< GPU utilization % (-1 = unavailable)
    int     memUtilizationPct   = -1;    ///< Memory utilization % (-1 = unavailable)
    int     clockCoreMHz        = 0;     ///< Current core clock (0 = unavailable)
    int     clockMemMHz         = 0;     ///< Current memory clock (0 = unavailable)
    bool    throttling          = false; ///< Hardware thermal throttling active
    QString gpuName;
    qint64  timestampMs         = 0;
};

/// Temperature thresholds
struct ThermalThresholds {
    double warningTemp  = 78.0;   ///< °C — emit warning
    double criticalTemp = 85.0;   ///< °C — emit critical, request throttle
    double shutdownTemp = 95.0;   ///< °C — request emergency stop
    double recoveryTemp = 72.0;   ///< °C — below this, clear thermal alert
};

class ThermalMonitor : public QObject {
    Q_OBJECT

public:
    explicit ThermalMonitor(QObject* parent = nullptr);
    ~ThermalMonitor() override;

    // ── Lifecycle ──
    bool initialize();
    void shutdown();
    [[nodiscard]] bool isInitialized() const noexcept { return m_initialized; }

    // ── Dependencies ──
    void setGPUManager(std::shared_ptr<gpu::GPUManager> gpuMgr);

    // ── Monitoring ──
    void startMonitoring(int intervalMs = 2000);
    void stopMonitoring();
    [[nodiscard]] bool isMonitoring() const noexcept { return m_monitoring.load(std::memory_order_relaxed); }

    // ── Query ──
    [[nodiscard]] GPUThermalInfo thermalInfo() const;
    [[nodiscard]] bool isAvailable() const noexcept { return m_available.load(std::memory_order_relaxed); }
    [[nodiscard]] const ThermalThresholds& thresholds() const { return m_thresholds; }

    // ── Configuration ──
    void setThresholds(const ThermalThresholds& t) { m_thresholds = t; }

    /// Human-readable status
    [[nodiscard]] QString statusSummary() const;

signals:
    /// Periodic temperature update
    void temperatureUpdated(double celsius);

    /// Full thermal info update
    void thermalInfoUpdated(const core::GPUThermalInfo& info);

    /// Temperature exceeded warning threshold
    void thermalWarning(double celsius);

    /// Temperature exceeded critical threshold
    void thermalCritical(double celsius);

    /// EMERGENCY: Temperature exceeded shutdown threshold
    void thermalShutdown(double celsius);

    /// Temperature recovered below recovery threshold
    void thermalRecovered(double celsius);

private slots:
    void onPollTick();

private:
    bool initNVML();
    bool initADL();
    GPUThermalInfo pollNVML();
    GPUThermalInfo pollADL();
    void checkThresholds(const GPUThermalInfo& info);

    bool m_initialized = false;
    std::atomic<bool> m_monitoring{false};
    std::atomic<bool> m_available{false};

    std::shared_ptr<gpu::GPUManager> m_gpuManager;
    QTimer* m_pollTimer = nullptr;

    mutable QMutex   m_mutex;
    GPUThermalInfo   m_lastInfo;
    ThermalThresholds m_thresholds;

    // Alert state machine
    enum class ThermalState { Normal, Warning, Critical, Shutdown };
    ThermalState m_thermalState = ThermalState::Normal;

    // ── NVML dynamic loading ──
    QLibrary m_nvmlLib;
    bool     m_nvmlAvailable = false;

    // NVML function pointers
    using NvmlInit_t           = int (*)();
    using NvmlShutdown_t       = int (*)();
    using NvmlDeviceGetCount_t = int (*)(unsigned int*);
    using NvmlDeviceGetHandleByIndex_t  = int (*)(unsigned int, void**);
    using NvmlDeviceGetTemperature_t    = int (*)(void*, int, unsigned int*);
    using NvmlDeviceGetFanSpeed_t       = int (*)(void*, unsigned int*);
    using NvmlDeviceGetPowerUsage_t     = int (*)(void*, unsigned int*);
    using NvmlDeviceGetEnforcedPowerLimit_t = int (*)(void*, unsigned int*);
    using NvmlDeviceGetUtilizationRates_t   = int (*)(void*, void*);
    using NvmlDeviceGetClockInfo_t          = int (*)(void*, int, unsigned int*);
    using NvmlDeviceGetCurrentClocksThrottleReasons_t = int (*)(void*, unsigned long long*);
    using NvmlDeviceGetName_t               = int (*)(void*, char*, unsigned int);

    NvmlInit_t                      m_nvmlInit = nullptr;
    NvmlShutdown_t                  m_nvmlShutdown = nullptr;
    NvmlDeviceGetCount_t            m_nvmlDeviceGetCount = nullptr;
    NvmlDeviceGetHandleByIndex_t    m_nvmlDeviceGetHandleByIndex = nullptr;
    NvmlDeviceGetTemperature_t      m_nvmlDeviceGetTemperature = nullptr;
    NvmlDeviceGetFanSpeed_t         m_nvmlDeviceGetFanSpeed = nullptr;
    NvmlDeviceGetPowerUsage_t       m_nvmlDeviceGetPowerUsage = nullptr;
    NvmlDeviceGetEnforcedPowerLimit_t m_nvmlDeviceGetEnforcedPowerLimit = nullptr;
    NvmlDeviceGetUtilizationRates_t m_nvmlDeviceGetUtilizationRates = nullptr;
    NvmlDeviceGetClockInfo_t        m_nvmlDeviceGetClockInfo = nullptr;
    NvmlDeviceGetCurrentClocksThrottleReasons_t m_nvmlDeviceGetClocksThrottleReasons = nullptr;
    NvmlDeviceGetName_t             m_nvmlDeviceGetName = nullptr;

    void* m_nvmlDevice = nullptr;  // NVML device handle for primary GPU

    // ── ADL dynamic loading ──
    QLibrary m_adlLib;
    bool     m_adlAvailable = false;
    // ADL function pointers (placeholder — implemented when AMD testing is available)
};

} // namespace core
