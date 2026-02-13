#include "core/thermal_monitor.h"
#include "core/logger.h"
#include "gpu/gpu_manager.h"

#include <QMutexLocker>
#include <QDateTime>

namespace core {

// ═══════════════════════════════════════════════════════════════════════════════
//  NVML Constants (from nvml.h — we load dynamically so no header dependency)
// ═══════════════════════════════════════════════════════════════════════════════
namespace {
constexpr int NVML_SUCCESS                  = 0;
constexpr int NVML_TEMPERATURE_GPU          = 0;  // NVML_TEMPERATURE_GPU
constexpr int NVML_CLOCK_GRAPHICS           = 0;  // NVML_CLOCK_GRAPHICS
constexpr int NVML_CLOCK_MEM               = 2;  // NVML_CLOCK_MEM

// Throttle reason bitmask
constexpr unsigned long long NVML_THROTTLE_THERMAL_SLOWDOWN   = 0x0000000000000020LL;
constexpr unsigned long long NVML_THROTTLE_THERMAL_SOFTWARE   = 0x0000000000000040LL;
constexpr unsigned long long NVML_THROTTLE_POWER_BRAKE        = 0x0000000000000080LL;
constexpr unsigned long long NVML_THROTTLE_HW_SLOWDOWN        = 0x0000000000000008LL;

// Utilization struct layout
struct NvmlUtilization {
    unsigned int gpu;
    unsigned int memory;
};
} // namespace

// ═══════════════════════════════════════════════════════════════════════════════
//  Construction / Destruction
// ═══════════════════════════════════════════════════════════════════════════════

ThermalMonitor::ThermalMonitor(QObject* parent)
    : QObject(parent) {
}

ThermalMonitor::~ThermalMonitor() {
    shutdown();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Lifecycle
// ═══════════════════════════════════════════════════════════════════════════════

bool ThermalMonitor::initialize() {
    if (m_initialized) {
        return true;
    }

    m_pollTimer = new QTimer(this);
    m_pollTimer->setTimerType(Qt::CoarseTimer);
    connect(m_pollTimer, &QTimer::timeout, this, &ThermalMonitor::onPollTick);

    // Try NVML first (NVIDIA), then ADL (AMD)
    if (m_gpuManager && m_gpuManager->isNVIDIA()) {
        m_available = initNVML();
        if (m_available) {
            Logger::info("ThermalMonitor: NVML initialized — NVIDIA GPU temperature monitoring active");
        }
    }

    if (!m_available && m_gpuManager && m_gpuManager->isAMD()) {
        m_available = initADL();
        if (m_available) {
            Logger::info("ThermalMonitor: ADL initialized — AMD GPU temperature monitoring active");
        }
    }

    if (!m_available) {
        Logger::info("ThermalMonitor: No GPU thermal API available — temperature monitoring disabled");
    }

    m_thermalState = ThermalState::Normal;
    m_initialized = true;
    return true;
}

void ThermalMonitor::shutdown() {
    if (!m_initialized) {
        return;
    }

    stopMonitoring();

    // Shutdown NVML
    if (m_nvmlAvailable && m_nvmlShutdown) {
        m_nvmlShutdown();
        m_nvmlAvailable = false;
    }

    if (m_nvmlLib.isLoaded()) {
        m_nvmlLib.unload();
    }

    if (m_adlLib.isLoaded()) {
        m_adlLib.unload();
    }

    m_available = false;
    m_initialized = false;
    Logger::info("ThermalMonitor shutdown");
}

void ThermalMonitor::setGPUManager(std::shared_ptr<gpu::GPUManager> gpuMgr) {
    m_gpuManager = std::move(gpuMgr);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Monitoring Control
// ═══════════════════════════════════════════════════════════════════════════════

void ThermalMonitor::startMonitoring(int intervalMs) {
    if (!m_initialized || !m_available) {
        return;
    }

    m_pollTimer->start(intervalMs);
    m_monitoring = true;
    Logger::info(QStringLiteral("ThermalMonitor: polling every %1ms").arg(intervalMs));
}

void ThermalMonitor::stopMonitoring() {
    if (m_pollTimer) {
        m_pollTimer->stop();
    }
    m_monitoring = false;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Query
// ═══════════════════════════════════════════════════════════════════════════════

GPUThermalInfo ThermalMonitor::thermalInfo() const {
    QMutexLocker locker(&m_mutex);
    return m_lastInfo;
}

QString ThermalMonitor::statusSummary() const {
    QMutexLocker locker(&m_mutex);
    if (!m_available) {
        return QStringLiteral("ThermalMonitor: unavailable (no supported GPU API)");
    }

    return QStringLiteral("GPU: %1 | Temp: %2°C | Fan: %3%% | Power: %4/%5W | Util: %6%%")
        .arg(m_lastInfo.gpuName)
        .arg(m_lastInfo.temperatureCelsius, 0, 'f', 0)
        .arg(m_lastInfo.fanSpeedPercent >= 0 ? QString::number(m_lastInfo.fanSpeedPercent, 'f', 0) : QStringLiteral("N/A"))
        .arg(m_lastInfo.powerDrawWatts, 0, 'f', 1)
        .arg(m_lastInfo.powerLimitWatts, 0, 'f', 1)
        .arg(m_lastInfo.gpuUtilizationPct >= 0 ? QString::number(m_lastInfo.gpuUtilizationPct) : QStringLiteral("N/A"));
}

// ═══════════════════════════════════════════════════════════════════════════════
//  NVML Initialization (Dynamic Loading)
// ═══════════════════════════════════════════════════════════════════════════════

bool ThermalMonitor::initNVML() {
    // Try system NVML first, then CUDA toolkit path
    const QStringList nvmlPaths = {
        QStringLiteral("nvml"),
        QStringLiteral("C:/Program Files/NVIDIA Corporation/NVSMI/nvml.dll"),
        QStringLiteral("C:/Windows/System32/nvml.dll")
    };

    for (const auto& path : nvmlPaths) {
        m_nvmlLib.setFileName(path);
        if (m_nvmlLib.load()) {
            break;
        }
    }

    if (!m_nvmlLib.isLoaded()) {
        Logger::debug("ThermalMonitor: nvml.dll not found");
        return false;
    }

    // Resolve function pointers
    m_nvmlInit = reinterpret_cast<NvmlInit_t>(m_nvmlLib.resolve("nvmlInit_v2"));
    if (!m_nvmlInit) {
        m_nvmlInit = reinterpret_cast<NvmlInit_t>(m_nvmlLib.resolve("nvmlInit"));
    }

    m_nvmlShutdown               = reinterpret_cast<NvmlShutdown_t>(m_nvmlLib.resolve("nvmlShutdown"));
    m_nvmlDeviceGetCount         = reinterpret_cast<NvmlDeviceGetCount_t>(m_nvmlLib.resolve("nvmlDeviceGetCount_v2"));
    m_nvmlDeviceGetHandleByIndex = reinterpret_cast<NvmlDeviceGetHandleByIndex_t>(m_nvmlLib.resolve("nvmlDeviceGetHandleByIndex_v2"));
    m_nvmlDeviceGetTemperature   = reinterpret_cast<NvmlDeviceGetTemperature_t>(m_nvmlLib.resolve("nvmlDeviceGetTemperature"));
    m_nvmlDeviceGetFanSpeed      = reinterpret_cast<NvmlDeviceGetFanSpeed_t>(m_nvmlLib.resolve("nvmlDeviceGetFanSpeed"));
    m_nvmlDeviceGetPowerUsage    = reinterpret_cast<NvmlDeviceGetPowerUsage_t>(m_nvmlLib.resolve("nvmlDeviceGetPowerUsage"));
    m_nvmlDeviceGetEnforcedPowerLimit = reinterpret_cast<NvmlDeviceGetEnforcedPowerLimit_t>(m_nvmlLib.resolve("nvmlDeviceGetEnforcedPowerLimit"));
    m_nvmlDeviceGetUtilizationRates  = reinterpret_cast<NvmlDeviceGetUtilizationRates_t>(m_nvmlLib.resolve("nvmlDeviceGetUtilizationRates"));
    m_nvmlDeviceGetClockInfo    = reinterpret_cast<NvmlDeviceGetClockInfo_t>(m_nvmlLib.resolve("nvmlDeviceGetClockInfo"));
    m_nvmlDeviceGetClocksThrottleReasons = reinterpret_cast<NvmlDeviceGetCurrentClocksThrottleReasons_t>(m_nvmlLib.resolve("nvmlDeviceGetCurrentClocksThrottleReasons"));
    m_nvmlDeviceGetName         = reinterpret_cast<NvmlDeviceGetName_t>(m_nvmlLib.resolve("nvmlDeviceGetName"));

    if (!m_nvmlInit || !m_nvmlShutdown || !m_nvmlDeviceGetCount ||
        !m_nvmlDeviceGetHandleByIndex || !m_nvmlDeviceGetTemperature) {
        Logger::debug("ThermalMonitor: NVML loaded but critical functions missing");
        m_nvmlLib.unload();
        return false;
    }

    // Initialize NVML
    if (m_nvmlInit() != NVML_SUCCESS) {
        Logger::warn("ThermalMonitor: nvmlInit() failed");
        m_nvmlLib.unload();
        return false;
    }

    // Get device count and handle for primary GPU
    unsigned int deviceCount = 0;
    if (m_nvmlDeviceGetCount(&deviceCount) != NVML_SUCCESS || deviceCount == 0) {
        Logger::warn("ThermalMonitor: No NVML devices found");
        m_nvmlShutdown();
        m_nvmlLib.unload();
        return false;
    }

    // Use device 0 (primary) — could be improved to match GPUManager's primary adapter
    if (m_nvmlDeviceGetHandleByIndex(0, &m_nvmlDevice) != NVML_SUCCESS) {
        Logger::warn("ThermalMonitor: Failed to get NVML device handle");
        m_nvmlShutdown();
        m_nvmlLib.unload();
        return false;
    }

    // Read device name
    if (m_nvmlDeviceGetName) {
        char name[128] = {};
        if (m_nvmlDeviceGetName(m_nvmlDevice, name, sizeof(name)) == NVML_SUCCESS) {
            Logger::info(QStringLiteral("ThermalMonitor: NVML device: %1").arg(QString::fromLatin1(name)));
        }
    }

    m_nvmlAvailable = true;
    return true;
}

bool ThermalMonitor::initADL() {
    // ADL (AMD Display Library) dynamic loading
    // Placeholder: full implementation when AMD test hardware is available
    m_adlLib.setFileName(QStringLiteral("atiadlxx"));
    if (!m_adlLib.load()) {
        Logger::debug("ThermalMonitor: atiadlxx.dll not found (AMD ADL unavailable)");
        return false;
    }

    // TODO: Resolve ADL_Main_Control_Create, ADL2_OverdriveN_Temperature_Get, etc.
    Logger::info("ThermalMonitor: ADL loaded — AMD thermal monitoring (stub, not yet implemented)");
    m_adlAvailable = false; // Mark false until fully implemented
    m_adlLib.unload();
    return false;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Polling
// ═══════════════════════════════════════════════════════════════════════════════

void ThermalMonitor::onPollTick() {
    if (!m_available) {
        return;
    }

    GPUThermalInfo info;

    if (m_nvmlAvailable) {
        info = pollNVML();
    } else if (m_adlAvailable) {
        info = pollADL();
    }

    info.timestampMs = QDateTime::currentMSecsSinceEpoch();

    {
        QMutexLocker locker(&m_mutex);
        m_lastInfo = info;
    }

    emit temperatureUpdated(info.temperatureCelsius);
    emit thermalInfoUpdated(info);

    checkThresholds(info);
}

GPUThermalInfo ThermalMonitor::pollNVML() {
    GPUThermalInfo info;

    if (!m_nvmlDevice) {
        return info;
    }

    // Temperature
    unsigned int temp = 0;
    if (m_nvmlDeviceGetTemperature(m_nvmlDevice, NVML_TEMPERATURE_GPU, &temp) == NVML_SUCCESS) {
        info.temperatureCelsius = static_cast<double>(temp);
    }

    // Fan speed
    if (m_nvmlDeviceGetFanSpeed) {
        unsigned int fan = 0;
        if (m_nvmlDeviceGetFanSpeed(m_nvmlDevice, &fan) == NVML_SUCCESS) {
            info.fanSpeedPercent = static_cast<double>(fan);
        }
    }

    // Power usage (milliwatts → watts)
    if (m_nvmlDeviceGetPowerUsage) {
        unsigned int powerMW = 0;
        if (m_nvmlDeviceGetPowerUsage(m_nvmlDevice, &powerMW) == NVML_SUCCESS) {
            info.powerDrawWatts = static_cast<double>(powerMW) / 1000.0;
        }
    }

    // Power limit (milliwatts → watts)
    if (m_nvmlDeviceGetEnforcedPowerLimit) {
        unsigned int limitMW = 0;
        if (m_nvmlDeviceGetEnforcedPowerLimit(m_nvmlDevice, &limitMW) == NVML_SUCCESS) {
            info.powerLimitWatts = static_cast<double>(limitMW) / 1000.0;
        }
    }

    // Utilization rates
    if (m_nvmlDeviceGetUtilizationRates) {
        NvmlUtilization util = {};
        if (m_nvmlDeviceGetUtilizationRates(m_nvmlDevice, &util) == NVML_SUCCESS) {
            info.gpuUtilizationPct = static_cast<int>(util.gpu);
            info.memUtilizationPct = static_cast<int>(util.memory);
        }
    }

    // Clock speeds
    if (m_nvmlDeviceGetClockInfo) {
        unsigned int clock = 0;
        if (m_nvmlDeviceGetClockInfo(m_nvmlDevice, NVML_CLOCK_GRAPHICS, &clock) == NVML_SUCCESS) {
            info.clockCoreMHz = static_cast<int>(clock);
        }
        if (m_nvmlDeviceGetClockInfo(m_nvmlDevice, NVML_CLOCK_MEM, &clock) == NVML_SUCCESS) {
            info.clockMemMHz = static_cast<int>(clock);
        }
    }

    // Throttle detection
    if (m_nvmlDeviceGetClocksThrottleReasons) {
        unsigned long long reasons = 0;
        if (m_nvmlDeviceGetClocksThrottleReasons(m_nvmlDevice, &reasons) == NVML_SUCCESS) {
            info.throttling = (reasons & (NVML_THROTTLE_THERMAL_SLOWDOWN |
                                          NVML_THROTTLE_THERMAL_SOFTWARE |
                                          NVML_THROTTLE_POWER_BRAKE |
                                          NVML_THROTTLE_HW_SLOWDOWN)) != 0;
        }
    }

    // GPU name
    if (m_nvmlDeviceGetName) {
        char name[128] = {};
        if (m_nvmlDeviceGetName(m_nvmlDevice, name, sizeof(name)) == NVML_SUCCESS) {
            info.gpuName = QString::fromLatin1(name);
        }
    }

    return info;
}

GPUThermalInfo ThermalMonitor::pollADL() {
    // Stub — AMD thermal polling not yet implemented
    return {};
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Threshold Checks
// ═══════════════════════════════════════════════════════════════════════════════

void ThermalMonitor::checkThresholds(const GPUThermalInfo& info) {
    const double temp = info.temperatureCelsius;
    if (temp <= 0.0) {
        return; // No valid temperature data
    }

    ThermalState newState = m_thermalState;

    if (temp >= m_thresholds.shutdownTemp) {
        newState = ThermalState::Shutdown;
    } else if (temp >= m_thresholds.criticalTemp) {
        newState = ThermalState::Critical;
    } else if (temp >= m_thresholds.warningTemp) {
        newState = ThermalState::Warning;
    } else if (temp <= m_thresholds.recoveryTemp) {
        newState = ThermalState::Normal;
    }
    // else: in hysteresis zone, keep current state

    if (newState == m_thermalState) {
        return; // No state change
    }

    const ThermalState prevState = m_thermalState;
    m_thermalState = newState;

    switch (newState) {
    case ThermalState::Shutdown:
        Logger::error(QStringLiteral("THERMAL EMERGENCY: GPU temperature %1°C exceeds shutdown threshold %2°C")
            .arg(temp, 0, 'f', 1).arg(m_thresholds.shutdownTemp, 0, 'f', 0));
        emit thermalShutdown(temp);
        break;

    case ThermalState::Critical:
        Logger::warn(QStringLiteral("THERMAL CRITICAL: GPU temperature %1°C exceeds critical threshold %2°C")
            .arg(temp, 0, 'f', 1).arg(m_thresholds.criticalTemp, 0, 'f', 0));
        emit thermalCritical(temp);
        break;

    case ThermalState::Warning:
        Logger::warn(QStringLiteral("THERMAL WARNING: GPU temperature %1°C exceeds warning threshold %2°C")
            .arg(temp, 0, 'f', 1).arg(m_thresholds.warningTemp, 0, 'f', 0));
        emit thermalWarning(temp);
        break;

    case ThermalState::Normal:
        if (prevState != ThermalState::Normal) {
            Logger::info(QStringLiteral("Thermal recovered: GPU temperature %1°C (below %2°C recovery threshold)")
                .arg(temp, 0, 'f', 1).arg(m_thresholds.recoveryTemp, 0, 'f', 0));
            emit thermalRecovered(temp);
        }
        break;
    }
}

} // namespace core
