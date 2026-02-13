// ═══════════════════════════════════════════════════════════════════════════════
//  HardwareConfigManager — Unified CPU + GPU + RAM hardware profile
// ═══════════════════════════════════════════════════════════════════════════════

#pragma once

#include "core/cpu_optimizer.h"
#include "core/gpu_optimizer.h"

#include <QObject>
#include <QString>

namespace gpu { class GPUManager; }
namespace core { class MemoryBudgetManager; }

namespace core {

// ── Unified performance profile ──────────────────────────────────────────────

enum class HardwareProfileTier {
    Minimal = 0,  ///< Very limited — basic playback only
    Low,          ///< Entry-level — single 1080p stream, few effects
    Medium,       ///< Mainstream — dual 1080p or single 4K, moderate effects
    High,         ///< High-end — multi-4K, many effects, HDR
    Ultra,        ///< Workstation — 8K, unlimited layers, full RT
    Extreme       ///< Server/HEDT — Threadripper/Xeon + Quadro/RTX A-class
};

struct HardwareProfile {
    HardwareProfileTier tier = HardwareProfileTier::Minimal;

    // ── Video pipeline ──
    int  maxDecoderThreads     = 4;     ///< FFmpeg decode thread-pool
    int  maxInputStreams        = 2;     ///< Simultaneous input sources
    int  max4KStreams           = 1;
    int  max8KStreams           = 0;
    bool enable10BitPipeline   = false;
    bool enableHDR             = false;

    // ── Compositing / effects ──
    int  maxCompositorLayers   = 4;
    int  maxLiveEffects        = 2;
    int  compositingWorkers    = 2;     ///< CPU thread count for compositing
    int  effectWorkers         = 1;

    // ── Encoding / recording ──
    int  preferredEncodeCodec  = 0;     ///< 0=H264, 1=H265, 2=AV1
    int  encodingThreads       = 1;
    int  encodeQualityPreset   = 4;
    bool enableHWEncode        = false;

    // ── GPU features ──
    int  texturePoolMB         = 128;
    int  computeDispatchSize   = 128;
    bool useAsyncCompute       = false;
    bool usePersistentMapping  = false;
    bool enableRTEffects       = false;
    bool enableAIUpscaling     = false;
    bool enableOpticalFlow     = false;

    // ── CPU features ──
    SIMDTier simdTier          = SIMDTier::SSE2;
    bool useAVX2Paths          = false;
    bool useAVX512Paths        = false;
    bool useFMAPaths           = false;
    int  optimalAlignment      = 16;
    int  prefetchDistance       = 128;

    // ── Scheduling ──
    bool numaAware             = false;
    bool useThreadAffinity     = false;
    bool reserveECores         = false;
    int  rtPriority            = 0;
    QString recommendedPowerPlan;

    // ── Memory ──
    int  frameQueueDepth       = 3;
    int  processMemoryBudgetMB = 2048;
};

// ═══════════════════════════════════════════════════════════════════════════════
//  HardwareConfigManager
// ═══════════════════════════════════════════════════════════════════════════════

class HardwareConfigManager : public QObject {
    Q_OBJECT

public:
    explicit HardwareConfigManager(QObject* parent = nullptr);

    /// Build the unified profile from component optimizers.
    /// Call after CPUOptimizer, GPUOptimizer, and MemoryBudgetManager are ready.
    bool initialize(const CPUOptimizer*         cpuOpt,
                    const GPUOptimizer*         gpuOpt,
                    const gpu::GPUManager*      gpuMgr,
                    const MemoryBudgetManager*  memMgr);

    [[nodiscard]] bool isInitialized() const noexcept { return m_initialized; }

    /// The computed profile.
    [[nodiscard]] const HardwareProfile& profile() const noexcept { return m_profile; }

    /// The effective tier.
    [[nodiscard]] HardwareProfileTier tier() const noexcept { return m_profile.tier; }

    /// Human-readable summary for logging / UI.
    [[nodiscard]] QString summary() const;

    static QString tierName(HardwareProfileTier t);

signals:
    void profileReady(const HardwareProfile& profile);

private:
    void computeProfile(const CPUOptimizationHints& cpu,
                        const GPUOptimizationHints& gpu,
                        const GPUArchFeatures&      arch,
                        quint64 totalRAM_MB,
                        quint64 vramMB);

    HardwareProfile m_profile;
    bool m_initialized = false;
};

} // namespace core
