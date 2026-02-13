// ═══════════════════════════════════════════════════════════════════════════════
//  HardwareConfigManager — Unified hardware profile computation
// ═══════════════════════════════════════════════════════════════════════════════

#include "core/hardware_config_manager.h"
#include "core/logger.h"
#include "core/memory_budget_manager.h"
#include "gpu/gpu_manager.h"

#include <algorithm>

namespace core {

HardwareConfigManager::HardwareConfigManager(QObject* parent)
    : QObject(parent)
{
}

bool HardwareConfigManager::initialize(const CPUOptimizer*        cpuOpt,
                                       const GPUOptimizer*        gpuOpt,
                                       const gpu::GPUManager*     gpuMgr,
                                       const MemoryBudgetManager* memMgr)
{
    if (m_initialized) return true;
    if (!cpuOpt || !gpuOpt || !gpuMgr || !memMgr) {
        Logger::warn("HardwareConfigManager: one or more sub-system pointers are null");
        return false;
    }
    if (!cpuOpt->isInitialized() || !gpuOpt->isInitialized() ||
        !gpuMgr->isInitialized() || !memMgr->isInitialized()) {
        Logger::warn("HardwareConfigManager: one or more sub-systems not initialized — using conservative defaults");
    }

    Logger::info("HardwareConfigManager: computing unified hardware profile...");

    const auto& memBudget = memMgr->budget();
    const auto  primary   = gpuMgr->primaryAdapter();

    computeProfile(cpuOpt->hints(),
                   gpuOpt->optimizationHints(),
                   gpuOpt->archFeatures(),
                   memBudget.totalPhysicalMB,
                   primary.dedicatedVideoMemoryMB);

    m_initialized = true;
    Logger::info(summary());
    emit profileReady(m_profile);
    return true;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Profile Computation
// ═══════════════════════════════════════════════════════════════════════════════

void HardwareConfigManager::computeProfile(
    const CPUOptimizationHints& cpu,
    const GPUOptimizationHints& gpu,
    const GPUArchFeatures&      arch,
    quint64 totalRAM_MB,
    quint64 vramMB)
{
    auto& p = m_profile;

    // ── Determine composite tier ──
    // Weighted: CPU 35%, GPU 40%, RAM 25%
    int cpuScore = static_cast<int>(cpu.tier) * 25;   // 0–100 (Entry=0, Extreme=100)
    int gpuScore = 0;
    if (vramMB >= 16384)       gpuScore = 100;
    else if (vramMB >= 8192)   gpuScore = 75;
    else if (vramMB >= 4096)   gpuScore = 50;
    else if (vramMB >= 2048)   gpuScore = 25;

    int ramScore = 0;
    if (totalRAM_MB >= 65536)  ramScore = 100;
    else if (totalRAM_MB >= 32768) ramScore = 75;
    else if (totalRAM_MB >= 16384) ramScore = 50;
    else if (totalRAM_MB >= 8192)  ramScore = 25;

    int composite = (cpuScore * 35 + gpuScore * 40 + ramScore * 25) / 100;

    if (composite >= 85)
        p.tier = HardwareProfileTier::Extreme;
    else if (composite >= 65)
        p.tier = HardwareProfileTier::Ultra;
    else if (composite >= 45)
        p.tier = HardwareProfileTier::High;
    else if (composite >= 25)
        p.tier = HardwareProfileTier::Medium;
    else if (composite >= 10)
        p.tier = HardwareProfileTier::Low;
    else
        p.tier = HardwareProfileTier::Minimal;

    // ── Video pipeline — take the best hint from CPU and GPU ──
    p.maxDecoderThreads   = cpu.ffmpegDecodeThreads;
    p.max4KStreams        = gpu.max4KDecodeStreams;
    p.max8KStreams        = gpu.max8KDecodeStreams;
    p.enable10BitPipeline = gpu.enableHDROutput;
    p.enableHDR           = gpu.enableHDROutput && (vramMB >= 4096);

    // Input streams: limited by both GPU decode capacity and CPU threads
    p.maxInputStreams = std::min(gpu.max4KDecodeStreams + gpu.max8KDecodeStreams,
                                cpu.ffmpegDecodeThreads);
    p.maxInputStreams = std::max(2, p.maxInputStreams);

    // ── Compositing / effects ──
    p.maxCompositorLayers = gpu.maxCompositorLayers;
    p.maxLiveEffects      = gpu.maxLiveEffects;
    p.compositingWorkers  = cpu.compositingWorkers;
    p.effectWorkers       = cpu.effectProcessingThreads;

    // ── Encoding / recording ──
    p.preferredEncodeCodec = gpu.preferredEncodeCodec;
    p.encodingThreads      = cpu.recordingThreads;
    p.encodeQualityPreset  = gpu.encodeQualityPreset;
    p.enableHWEncode       = (arch.hwH264Encode || arch.hwH265Encode || arch.hwAV1Encode);

    // ── GPU features ──
    p.texturePoolMB       = gpu.texturePoolMB;
    p.computeDispatchSize = gpu.computeDispatchSize;
    p.useAsyncCompute     = gpu.useAsyncCompute;
    p.usePersistentMapping = gpu.usePersistentMapping;
    p.enableRTEffects     = gpu.enableRTEffects;
    p.enableAIUpscaling   = gpu.enableAIUpscaling;
    p.enableOpticalFlow   = gpu.enableOpticalFlow;

    // ── CPU features ──
    p.simdTier         = cpu.simdTier;
    p.useAVX2Paths     = cpu.useAVX2Paths;
    p.useAVX512Paths   = cpu.useAVX512Paths;
    p.useFMAPaths      = cpu.useFMA;
    p.optimalAlignment = cpu.optimalAlignment;
    p.prefetchDistance  = cpu.prefetchDistanceBytes;

    // ── Scheduling ──
    p.numaAware         = cpu.numaAware;
    p.useThreadAffinity = cpu.useThreadAffinity;
    p.reserveECores     = cpu.reserveECores;
    p.rtPriority        = cpu.rtThreadPriority;
    p.recommendedPowerPlan = cpu.recommendedPowerPlan;

    // ── Memory ──
    // Frame queue depth: balance between latency and throughput
    switch (p.tier) {
    case HardwareProfileTier::Extreme:
    case HardwareProfileTier::Ultra:
        p.frameQueueDepth      = 6;
        p.processMemoryBudgetMB = static_cast<int>(std::min(totalRAM_MB * 3 / 4, quint64(16384)));
        break;
    case HardwareProfileTier::High:
        p.frameQueueDepth      = 5;
        p.processMemoryBudgetMB = static_cast<int>(std::min(totalRAM_MB * 2 / 3, quint64(12288)));
        break;
    case HardwareProfileTier::Medium:
        p.frameQueueDepth      = 4;
        p.processMemoryBudgetMB = static_cast<int>(std::min(totalRAM_MB / 2, quint64(8192)));
        break;
    case HardwareProfileTier::Low:
        p.frameQueueDepth      = 3;
        p.processMemoryBudgetMB = static_cast<int>(std::min(totalRAM_MB / 3, quint64(4096)));
        break;
    default:
        p.frameQueueDepth      = 2;
        p.processMemoryBudgetMB = 2048;
        break;
    }

    // ── Cross-optimization: hybrid encode pipeline ──
    // If CPU has AVX-512 + GPU has HW AV1 encode → prefer AV1 with high quality
    if (cpu.useAVX512Paths && arch.hwAV1Encode) {
        p.preferredEncodeCodec = 2;   // AV1
        p.encodeQualityPreset  = std::min(10, p.encodeQualityPreset + 1);
        Logger::info("HardwareConfigManager: AVX-512 + HW AV1 encode → AV1 hybrid pipeline enabled");
    }

    // Threadripper + Pro GPU → maximize workstation settings
    if (cpu.tier == CPUTier::Extreme && vramMB >= 16384) {
        p.maxCompositorLayers = std::max(p.maxCompositorLayers, 32);
        p.maxLiveEffects      = std::max(p.maxLiveEffects, 16);
        Logger::info("HardwareConfigManager: HEDT/Workstation combo → maximum layers & effects");
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Summary & Tier Name
// ═══════════════════════════════════════════════════════════════════════════════

QString HardwareConfigManager::tierName(HardwareProfileTier t)
{
    switch (t) {
    case HardwareProfileTier::Extreme: return QStringLiteral("Extreme");
    case HardwareProfileTier::Ultra:   return QStringLiteral("Ultra");
    case HardwareProfileTier::High:    return QStringLiteral("High");
    case HardwareProfileTier::Medium:  return QStringLiteral("Medium");
    case HardwareProfileTier::Low:     return QStringLiteral("Low");
    default:                           return QStringLiteral("Minimal");
    }
}

QString HardwareConfigManager::summary() const
{
    const auto& p = m_profile;

    return QStringLiteral(
        "HW Profile: Tier=%1 | Decode=%2T, In=%3, 4K=%4, 8K=%5 | "
        "Comp=%6 layers, %7 workers | FX=%8 live, %9 workers | "
        "Encode=%10 (codec=%11, q=%12, HW=%13) | "
        "TexPool=%14MB, Dispatch=%15 | SIMD=%16, AVX2=%17, AVX512=%18 | "
        "RT=%19, AI=%20, OptFlow=%21 | FrameQ=%22, MemBudget=%23MB | "
        "Power=%24 %25%26")
        .arg(tierName(p.tier))
        .arg(p.maxDecoderThreads).arg(p.maxInputStreams)
        .arg(p.max4KStreams).arg(p.max8KStreams)
        .arg(p.maxCompositorLayers).arg(p.compositingWorkers)
        .arg(p.maxLiveEffects).arg(p.effectWorkers)
        .arg(p.encodingThreads)
        .arg(p.preferredEncodeCodec == 0 ? "H264" : p.preferredEncodeCodec == 1 ? "H265" : "AV1")
        .arg(p.encodeQualityPreset)
        .arg(p.enableHWEncode ? "Y" : "N")
        .arg(p.texturePoolMB).arg(p.computeDispatchSize)
        .arg(CPUOptimizer::simdTierName(p.simdTier))
        .arg(p.useAVX2Paths ? "Y" : "N")
        .arg(p.useAVX512Paths ? "Y" : "N")
        .arg(p.enableRTEffects ? "Y" : "N")
        .arg(p.enableAIUpscaling ? "Y" : "N")
        .arg(p.enableOpticalFlow ? "Y" : "N")
        .arg(p.frameQueueDepth).arg(p.processMemoryBudgetMB)
        .arg(p.recommendedPowerPlan)
        .arg(p.numaAware ? " | NUMA" : "")
        .arg(p.useThreadAffinity ? " | ThreadAffinity" : "");
}

} // namespace core
