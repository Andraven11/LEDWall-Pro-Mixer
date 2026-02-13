#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  AdaptiveQualityController — Runtime quality adaptation for hyper-stability
//
//  Monitors real-time performance metrics (FPS, VRAM, CPU, GPU temperature)
//  and progressively degrades visual quality to maintain stable output.
//
//  Philosophy: "Non rompere hardware" — never force sustained 100% load.
//  It is better to reduce effect quality than to stutter or drop audio.
//
//  Quality Levels (descending):
//    Ultra  → Full effects, maximum texture quality, all post-processing
//    High   → Disable non-essential effects (motion blur, AI upscale)
//    Medium → Reduce texture quality, skip blur/sharpen, limit transitions
//    Low    → Disable all effects except chroma key, reduce resolution
//    Minimal→ 50% resolution, no effects, skip compositing layers
//
//  Thresholds are configurable and derived from PerformanceMonitor alerts.
//
//  ARCHITECTURE:
//    PerformanceMonitor → [metrics] → AdaptiveQualityController → [quality signals]
//      → Compositor (reduce effects)
//      → VideoDecoder (reduce threads, resolution)
//      → OutputRouter (reduce output quality)
//
//  Thread safety: All state protected by QMutex. Signals emitted outside locks.
// ═══════════════════════════════════════════════════════════════════════════════

#include <QObject>
#include <QTimer>
#include <QMutex>
#include <QElapsedTimer>

#include <atomic>

namespace core {

class PerformanceMonitor;

/// Quality level — ordinal, lower = worse quality but more stable
enum class QualityLevel {
    Ultra   = 4,
    High    = 3,
    Medium  = 2,
    Low     = 1,
    Minimal = 0
};

/// Detailed quality settings derived from the current QualityLevel
struct QualitySettings {
    QualityLevel level = QualityLevel::Ultra;

    // Effects
    bool enableMotionBlur       = true;
    bool enableAIEffects        = true;
    bool enableBlurSharpen      = true;
    bool enableColorGrading     = true;
    bool enableChromaKey        = true;  ///< Always enabled unless Minimal
    bool enableUtilityEffects   = true;  ///< Crop, border, shadow, deinterlace
    int  maxActiveEffects       = 16;    ///< Per-layer limit

    // Textures
    float textureScaleFactor    = 1.0f;  ///< 1.0 = native, 0.5 = half-res
    int   maxTexturePoolMB      = 512;

    // Compositing
    int   maxActiveLayers       = 32;
    bool  enableTransitionEffects = true;
    bool  enablePIPAnimations   = true;

    // Decode
    int   decodeThreads         = 4;     ///< 0 = auto
    bool  preferHardwareDecode  = true;

    // Output
    float outputScaleFactor     = 1.0f;  ///< Applied to all outputs
    bool  enableMultiView       = true;
};

/// Thresholds that trigger quality changes
struct AdaptiveThresholds {
    // FPS-based (relative to target)
    double fpsWarning          = 55.0;   ///< Below this → consider downgrade
    double fpsCritical         = 45.0;   ///< Below this → force downgrade
    double fpsRecovery         = 58.0;   ///< Above this for N seconds → consider upgrade

    // VRAM
    double vramWarningPct      = 80.0;
    double vramCriticalPct     = 90.0;
    double vramRecoveryPct     = 70.0;

    // CPU
    double cpuWarningPct       = 85.0;
    double cpuCriticalPct      = 95.0;
    double cpuRecoveryPct      = 70.0;

    // GPU temperature (°C)
    double gpuTempWarning      = 78.0;
    double gpuTempCritical     = 85.0;
    double gpuTempRecovery     = 72.0;

    // Timing
    int    downgradeDelayMs    = 2000;   ///< How long metrics must exceed warning before downgrade
    int    upgradeDelayMs      = 10000;  ///< How long metrics must be ok before upgrade
    int    evaluationIntervalMs = 500;   ///< How often to check metrics
};

class AdaptiveQualityController : public QObject {
    Q_OBJECT

public:
    explicit AdaptiveQualityController(QObject* parent = nullptr);
    ~AdaptiveQualityController() override;

    // ── Lifecycle ──
    bool initialize();
    void shutdown();
    [[nodiscard]] bool isInitialized() const noexcept { return m_initialized; }

    // ── Dependencies ──
    void setPerformanceMonitor(PerformanceMonitor* monitor);

    // ── Control ──
    void setEnabled(bool enabled);
    [[nodiscard]] bool isEnabled() const noexcept { return m_enabled.load(std::memory_order_relaxed); }

    /// Force a specific quality level (disables automatic adaptation until re-enabled)
    void forceQualityLevel(QualityLevel level);

    /// Re-enable automatic adaptation after a forced override
    void enableAutoAdaptation();

    // ── Query ──
    [[nodiscard]] QualityLevel currentLevel() const;
    [[nodiscard]] QualitySettings currentSettings() const;
    [[nodiscard]] const AdaptiveThresholds& thresholds() const { return m_thresholds; }

    // ── Configuration ──
    void setThresholds(const AdaptiveThresholds& t) { m_thresholds = t; }
    void setTargetFPS(double fps) { m_targetFPS = fps; }

    // ── GPU temperature injection (from ThermalMonitor) ──
    void updateGPUTemperature(double tempCelsius);

    /// Human-readable status string
    [[nodiscard]] QString statusSummary() const;

signals:
    /// Emitted when quality level changes (up or down)
    void qualityLevelChanged(core::QualityLevel newLevel, core::QualityLevel oldLevel);

    /// Emitted with full settings whenever they change
    void qualitySettingsChanged(const core::QualitySettings& settings);

    /// Emitted when thermal throttling activates or deactivates
    void thermalThrottleChanged(bool active);

    /// Advisory: quality cannot degrade further and metrics are still bad
    void performanceCritical(const QString& reason);

private slots:
    void evaluate();

private:
    QualitySettings buildSettings(QualityLevel level) const;
    void applyLevel(QualityLevel newLevel);
    bool shouldDowngrade(double fps, double vramPct, double cpuPct, double gpuTemp) const;
    bool shouldUpgrade(double fps, double vramPct, double cpuPct, double gpuTemp) const;

    static QString levelName(QualityLevel l);

    bool m_initialized = false;
    std::atomic<bool> m_enabled{true};
    bool m_autoAdaptation = true;

    PerformanceMonitor* m_perfMonitor = nullptr;
    QTimer* m_evalTimer = nullptr;

    mutable QMutex m_mutex;
    QualityLevel    m_currentLevel = QualityLevel::Ultra;
    QualitySettings m_currentSettings;
    AdaptiveThresholds m_thresholds;

    double m_targetFPS = 60.0;

    // Thermal
    std::atomic<double> m_gpuTemp{0.0};
    bool m_thermalThrottleActive = false;

    // Hysteresis tracking
    QElapsedTimer m_downgradeTimer;
    QElapsedTimer m_upgradeTimer;
    bool m_downgradeTimerRunning = false;
    bool m_upgradeTimerRunning   = false;
};

} // namespace core
