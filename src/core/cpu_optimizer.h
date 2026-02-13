#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  CPUOptimizer — CPU detection, classification & optimization hints
//
//  Uses CPUID intrinsics (Windows __cpuid / __cpuidex) to detect:
//    • Vendor (Intel / AMD / Other)
//    • Model family & series:
//        Intel: Core i3/i5/i7/i9, Xeon E/W/Scalable
//        AMD:   Ryzen 3/5/7/9, Threadripper, Threadripper PRO, EPYC
//    • SIMD capabilities: SSE4.2, AVX, AVX2, AVX-512, FMA3/FMA4
//    • Cache sizes (L1/L2/L3)
//    • Core/thread topology (physical cores, logical threads, P-/E-cores)
//    • Boost clock detection (via registry)
//
//  The optimizer then derives processing hints:
//    • FFmpeg decode thread count (optimized per architecture)
//    • Compositing worker thread count
//    • SIMD dispatch tier (for future pixel processing)
//    • Memory prefetch strategy
//    • NUMA node awareness (Threadripper/Xeon multi-socket)
//    • Power profile recommendation
//
//  Thread safety: read-only after initialize(). No locks required.
//
//  Copyright © 2025 LEDWall Pro Mixer — All rights reserved.
// ═══════════════════════════════════════════════════════════════════════════════

#include <QObject>
#include <QString>
#include <QStringList>
#include <cstdint>

namespace core {

// ─── Enums ────────────────────────────────────────────────────────────────────

/// CPU Vendor
enum class CPUVendor {
    Unknown = 0,
    Intel,
    AMD
};

/// Intel product family classification
enum class IntelFamily {
    Unknown = 0,
    Core_i3,                ///< Core i3 (4 cores, entry-level)
    Core_i5,                ///< Core i5 (6-10 cores, mid-range)
    Core_i7,                ///< Core i7 (8-16 cores, high-end consumer)
    Core_i9,                ///< Core i9 (16-24 cores, enthusiast)
    Core_Ultra,             ///< Core Ultra (Meteor Lake+, hybrid arch)
    Xeon_E,                 ///< Xeon E (entry workstation)
    Xeon_W,                 ///< Xeon W (workstation, high core count)
    Xeon_Scalable,          ///< Xeon Scalable (server/workstation, multi-socket)
    Pentium,                ///< Pentium / Celeron (low-end)
    Other
};

/// AMD product family classification
enum class AMDFamily {
    Unknown = 0,
    Ryzen_3,                ///< Ryzen 3 (4-6 cores, entry)
    Ryzen_5,                ///< Ryzen 5 (6-8 cores, mid-range)
    Ryzen_7,                ///< Ryzen 7 (8-12 cores, high-end consumer)
    Ryzen_9,                ///< Ryzen 9 (12-16 cores, enthusiast)
    Threadripper,           ///< Threadripper (24-64 cores, HEDT)
    Threadripper_PRO,       ///< Threadripper PRO (32-96 cores, workstation)
    EPYC,                   ///< EPYC (server, 64-128 cores)
    Athlon,                 ///< Athlon (low-end)
    Other
};

/// SIMD dispatch tier (indicates highest available instruction set)
enum class SIMDTier {
    SSE2     = 0,           ///< Baseline x86-64 (always available)
    SSE42    = 1,           ///< SSE4.2 (most modern CPUs since ~2010)
    AVX      = 2,           ///< AVX (Sandy Bridge+ / Bulldozer+)
    AVX2     = 3,           ///< AVX2 + FMA3 (Haswell+ / Excavator+)
    AVX512   = 4            ///< AVX-512 (Skylake-X / Zen 4+)
};

/// Performance tier derived from CPU capabilities
enum class CPUTier {
    Entry    = 0,           ///< ≤4 cores, no AVX2
    Mid      = 1,           ///< 6-8 cores, AVX2
    High     = 2,           ///< 8-16 cores, AVX2
    Ultra    = 3,           ///< 16+ cores, AVX2/AVX-512 (i9/Ryzen 9/Threadripper/Xeon)
    Extreme  = 4            ///< 32+ cores (Threadripper/Xeon Scalable/EPYC)
};

// ─── SIMD Capability Flags ────────────────────────────────────────────────────

struct SIMDCapabilities {
    bool sse2           = false;
    bool sse3           = false;
    bool ssse3          = false;
    bool sse41          = false;
    bool sse42          = false;
    bool avx            = false;
    bool avx2           = false;
    bool avx512f        = false;    ///< AVX-512 Foundation
    bool avx512bw       = false;    ///< AVX-512 Byte/Word
    bool avx512vl       = false;    ///< AVX-512 Vector Length
    bool avx512vnni     = false;    ///< AVX-512 VNNI (AI inference)
    bool fma3           = false;    ///< Fused Multiply-Add (3-operand)
    bool fma4           = false;    ///< FMA4 (AMD-only, Bulldozer)
    bool bmi1           = false;    ///< Bit Manipulation (Haswell+)
    bool bmi2           = false;
    bool popcnt         = false;
    bool aesni          = false;    ///< AES-NI hardware encryption
    bool f16c           = false;    ///< Half-precision float conversion
};

// ─── CPU Information ──────────────────────────────────────────────────────────

struct CPUInfo {
    CPUVendor       vendor        = CPUVendor::Unknown;
    QString         brandString;        ///< Full brand string (e.g. "Intel(R) Core(TM) i9-13900K")
    QString         vendorString;       ///< CPUID vendor (e.g. "GenuineIntel", "AuthenticAMD")
    QString         microarchitecture;  ///< Detected µarch (e.g. "Raptor Lake", "Zen 4")

    // Model identification
    IntelFamily     intelFamily   = IntelFamily::Unknown;
    AMDFamily       amdFamily     = AMDFamily::Unknown;

    // Topology
    int             physicalCores = 0;
    int             logicalCores  = 0;
    int             performanceCores = 0;  ///< P-cores (Intel hybrid arch)
    int             efficiencyCores  = 0;  ///< E-cores (Intel hybrid arch)
    bool            isHybridArch  = false; ///< Intel 12th gen+ with P/E cores
    int             numaNodes     = 1;     ///< NUMA node count (usually 1 on desktop)

    // SIMD
    SIMDCapabilities simd;
    SIMDTier         simdTier     = SIMDTier::SSE2;

    // Cache (KB)
    int             l1CacheKB     = 0;
    int             l2CacheKB     = 0;
    int             l3CacheMB     = 0;

    // Clock
    int             baseClockMHz  = 0;
    int             boostClockMHz = 0;

    // Tier
    CPUTier         tier          = CPUTier::Entry;
};

// ─── CPU Optimization Hints ──────────────────────────────────────────────────

struct CPUOptimizationHints {
    CPUTier     tier = CPUTier::Entry;

    // Threading
    int         ffmpegDecodeThreads     = 2;   ///< Optimal FFmpeg decode thread count
    int         compositingWorkers      = 2;   ///< Parallel compositing workers
    int         effectProcessingThreads = 1;   ///< Effect/filter processing threads
    int         recordingThreads        = 1;   ///< Recording encoder threads
    int         totalReservedThreads    = 4;   ///< Total threads budget for the app

    // SIMD
    SIMDTier    simdTier        = SIMDTier::SSE2;
    bool        useAVX2Paths    = false;   ///< Enable AVX2-optimized code paths
    bool        useAVX512Paths  = false;   ///< Enable AVX-512-optimized code paths
    bool        useFMA          = false;   ///< Enable FMA instructions

    // Memory
    int         prefetchDistanceBytes = 128; ///< L2 prefetch distance hint
    int         optimalAlignment      = 16;  ///< Memory alignment (16=SSE, 32=AVX, 64=AVX-512)
    bool        numaAware             = false; ///< Use NUMA-local allocations

    // Scheduling
    bool        useThreadAffinity     = false; ///< Pin RT threads to specific cores
    bool        reserveECores         = false; ///< Reserve E-cores for OS (Intel hybrid)
    int         rtThreadPriority      = 0;     ///< 0=normal, 1=above-normal, 2=high

    // Power management
    QString     recommendedPowerPlan;  ///< "High performance" / "Balanced" / "Ultimate"
};

// ═══════════════════════════════════════════════════════════════════════════════
//  CPUOptimizer
// ═══════════════════════════════════════════════════════════════════════════════

class CPUOptimizer : public QObject {
    Q_OBJECT

public:
    explicit CPUOptimizer(QObject* parent = nullptr);
    ~CPUOptimizer() override = default;

    /// Detect CPU and compute optimization hints.
    bool initialize();

    [[nodiscard]] bool isInitialized() const noexcept { return m_initialized; }

    /// Detected CPU info.
    [[nodiscard]] const CPUInfo& cpuInfo() const noexcept { return m_cpuInfo; }

    /// Optimization hints derived from CPU capabilities.
    [[nodiscard]] const CPUOptimizationHints& hints() const noexcept { return m_hints; }

    /// Human-readable summary for logging.
    [[nodiscard]] QString summary() const;

    /// Name helpers
    [[nodiscard]] static QString vendorName(CPUVendor v);
    [[nodiscard]] static QString intelFamilyName(IntelFamily f);
    [[nodiscard]] static QString amdFamilyName(AMDFamily f);
    [[nodiscard]] static QString simdTierName(SIMDTier t);
    [[nodiscard]] static QString cpuTierName(CPUTier t);

signals:
    void initialized(const core::CPUInfo& info);

private:
    void detectCPUID();
    void detectTopology();
    void detectCacheInfo();
    void detectClockSpeed();
    void classifyProcessor();
    void computeOptimizationHints();

    CPUInfo               m_cpuInfo;
    CPUOptimizationHints  m_hints;
    bool                  m_initialized = false;
};

} // namespace core
