// ═══════════════════════════════════════════════════════════════════════════════
//  CPUOptimizer — CPUID-based CPU detection & optimization
// ═══════════════════════════════════════════════════════════════════════════════

#include "core/cpu_optimizer.h"
#include "core/logger.h"

#ifdef _WIN32
#include <Windows.h>
#include <intrin.h>   // __cpuid, __cpuidex
#pragma comment(lib, "advapi32.lib")
#else
#include <cpuid.h>
#endif

#include <algorithm>
#include <array>
#include <cstring>
#include <vector>

namespace core {

// ═══════════════════════════════════════════════════════════════════════════════
//  Helpers — portable CPUID
// ═══════════════════════════════════════════════════════════════════════════════

namespace {

struct CPUIDResult {
    uint32_t eax = 0, ebx = 0, ecx = 0, edx = 0;
};

CPUIDResult cpuid(uint32_t leaf, uint32_t subleaf = 0)
{
    CPUIDResult r;
#ifdef _WIN32
    int regs[4] = {};
    __cpuidex(regs, static_cast<int>(leaf), static_cast<int>(subleaf));
    r.eax = static_cast<uint32_t>(regs[0]);
    r.ebx = static_cast<uint32_t>(regs[1]);
    r.ecx = static_cast<uint32_t>(regs[2]);
    r.edx = static_cast<uint32_t>(regs[3]);
#else
    __cpuid_count(leaf, subleaf, r.eax, r.ebx, r.ecx, r.edx);
#endif
    return r;
}

/// Check a single bit in a register value
constexpr bool bit(uint32_t val, int pos) { return (val >> pos) & 1u; }

} // anonymous namespace

// ═══════════════════════════════════════════════════════════════════════════════
//  Construction & Initialize
// ═══════════════════════════════════════════════════════════════════════════════

CPUOptimizer::CPUOptimizer(QObject* parent)
    : QObject(parent)
{
}

bool CPUOptimizer::initialize()
{
    if (m_initialized) return true;

    Logger::info("CPUOptimizer: detecting CPU capabilities via CPUID...");

    detectCPUID();
    detectTopology();
    detectCacheInfo();
    detectClockSpeed();
    classifyProcessor();
    computeOptimizationHints();

    m_initialized = true;

    Logger::info(summary());
    emit initialized(m_cpuInfo);
    return true;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  CPUID Detection
// ═══════════════════════════════════════════════════════════════════════════════

void CPUOptimizer::detectCPUID()
{
    // ── Leaf 0: Vendor string ──
    auto r0 = cpuid(0);
    char vendor[13] = {};
    std::memcpy(vendor + 0, &r0.ebx, 4);
    std::memcpy(vendor + 4, &r0.edx, 4);
    std::memcpy(vendor + 8, &r0.ecx, 4);
    m_cpuInfo.vendorString = QString::fromLatin1(vendor, 12);

    if (m_cpuInfo.vendorString == QLatin1String("GenuineIntel")) {
        m_cpuInfo.vendor = CPUVendor::Intel;
    } else if (m_cpuInfo.vendorString == QLatin1String("AuthenticAMD")) {
        m_cpuInfo.vendor = CPUVendor::AMD;
    } else {
        m_cpuInfo.vendor = CPUVendor::Unknown;
    }

    const uint32_t maxLeaf = r0.eax;

    // ── Leaf 1: Feature flags ──
    if (maxLeaf >= 1) {
        auto r1 = cpuid(1);
        auto& s = m_cpuInfo.simd;

        // ECX features
        s.sse3    = bit(r1.ecx, 0);
        s.ssse3   = bit(r1.ecx, 9);
        s.fma3    = bit(r1.ecx, 12);
        s.sse41   = bit(r1.ecx, 19);
        s.sse42   = bit(r1.ecx, 20);
        s.popcnt  = bit(r1.ecx, 23);
        s.aesni   = bit(r1.ecx, 25);
        s.avx     = bit(r1.ecx, 28);
        s.f16c    = bit(r1.ecx, 29);

        // EDX features
        s.sse2    = bit(r1.edx, 26);
    }

    // ── Leaf 7: Extended features ──
    if (maxLeaf >= 7) {
        auto r7 = cpuid(7, 0);
        auto& s = m_cpuInfo.simd;

        s.bmi1     = bit(r7.ebx, 3);
        s.avx2     = bit(r7.ebx, 5);
        s.bmi2     = bit(r7.ebx, 8);
        s.avx512f  = bit(r7.ebx, 16);
        s.avx512bw = bit(r7.ebx, 30);
        s.avx512vl = bit(r7.ebx, 31);

        // ECX sub-leaf 0
        s.avx512vnni = bit(r7.ecx, 11);
    }

    // ── Determine SIMD tier ──
    {
        auto& s = m_cpuInfo.simd;
        if (s.avx512f && s.avx512bw && s.avx512vl)
            m_cpuInfo.simdTier = SIMDTier::AVX512;
        else if (s.avx2 && s.fma3)
            m_cpuInfo.simdTier = SIMDTier::AVX2;
        else if (s.avx)
            m_cpuInfo.simdTier = SIMDTier::AVX;
        else if (s.sse42)
            m_cpuInfo.simdTier = SIMDTier::SSE42;
        else
            m_cpuInfo.simdTier = SIMDTier::SSE2;
    }

    // ── Extended CPUID: Brand string (leaf 0x80000002–0x80000004) ──
    auto rExt = cpuid(0x80000000);
    uint32_t maxExtLeaf = rExt.eax;

    if (maxExtLeaf >= 0x80000004) {
        char brand[49] = {};
        for (uint32_t i = 0; i < 3; ++i) {
            auto rb = cpuid(0x80000002 + i);
            std::memcpy(brand + i * 16 + 0, &rb.eax, 4);
            std::memcpy(brand + i * 16 + 4, &rb.ebx, 4);
            std::memcpy(brand + i * 16 + 8, &rb.ecx, 4);
            std::memcpy(brand + i * 16 + 12, &rb.edx, 4);
        }
        m_cpuInfo.brandString = QString::fromLatin1(brand).trimmed();
    }

    // ── AMD-specific: FMA4 (leaf 0x80000001) ──
    if (m_cpuInfo.vendor == CPUVendor::AMD && maxExtLeaf >= 0x80000001) {
        auto rAmd = cpuid(0x80000001);
        m_cpuInfo.simd.fma4 = bit(rAmd.ecx, 16);
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Topology Detection
// ═══════════════════════════════════════════════════════════════════════════════

void CPUOptimizer::detectTopology()
{
#ifdef _WIN32
    // Use GetLogicalProcessorInformationEx for accurate P/E-core detection
    DWORD bufferSize = 0;
    GetLogicalProcessorInformationEx(RelationProcessorCore, nullptr, &bufferSize);

    std::vector<char> buffer(bufferSize);
    if (GetLogicalProcessorInformationEx(RelationProcessorCore,
            reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buffer.data()),
            &bufferSize)) {

        int physCores = 0;
        int pCores = 0;
        int eCores = 0;

        auto* ptr = reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buffer.data());
        auto* end = reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buffer.data() + bufferSize);

        while (ptr < end) {
            if (ptr->Relationship == RelationProcessorCore) {
                ++physCores;
                // EfficiencyClass == 0 → E-core, 1 → P-core (Intel hybrid)
                if (ptr->Processor.EfficiencyClass >= 1) {
                    ++pCores;
                } else {
                    ++eCores;
                }
            }
            ptr = reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(
                reinterpret_cast<char*>(ptr) + ptr->Size);
        }

        m_cpuInfo.physicalCores = physCores;

        // Intel hybrid detection: if pCores != physCores, there are E-cores
        if (pCores > 0 && eCores > 0 && pCores != physCores) {
            m_cpuInfo.isHybridArch = true;
            m_cpuInfo.performanceCores = pCores;
            m_cpuInfo.efficiencyCores  = eCores;
        } else {
            m_cpuInfo.performanceCores = physCores;
            m_cpuInfo.efficiencyCores  = 0;
        }
    }

    // Logical cores via GetSystemInfo
    SYSTEM_INFO sysInfo = {};
    GetSystemInfo(&sysInfo);
    m_cpuInfo.logicalCores = static_cast<int>(sysInfo.dwNumberOfProcessors);

    // Fallback: if GetLogicalProcessorInformationEx gave 0 physical cores
    if (m_cpuInfo.physicalCores == 0) {
        // Heuristic: if HT/SMT is present, physical = logical / 2
        m_cpuInfo.physicalCores = std::max(1, m_cpuInfo.logicalCores / 2);
        m_cpuInfo.performanceCores = m_cpuInfo.physicalCores;
    }

    // NUMA node count
    ULONG highestNode = 0;
    if (GetNumaHighestNodeNumber(&highestNode)) {
        m_cpuInfo.numaNodes = static_cast<int>(highestNode + 1);
    }
#else
    // Non-Windows fallback
    m_cpuInfo.physicalCores = 4;
    m_cpuInfo.logicalCores  = 8;
    m_cpuInfo.performanceCores = 4;
#endif
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Cache Detection
// ═══════════════════════════════════════════════════════════════════════════════

void CPUOptimizer::detectCacheInfo()
{
    // ── Leaf 4 (Intel) or Leaf 0x8000001D (AMD): Deterministic Cache Parameters ──
    for (uint32_t subLeaf = 0; subLeaf < 16; ++subLeaf) {
        auto rc = cpuid(4, subLeaf);
        uint32_t cacheType = rc.eax & 0x1F;
        if (cacheType == 0) break; // no more caches

        uint32_t level = (rc.eax >> 5) & 0x7;
        uint32_t ways  = ((rc.ebx >> 22) & 0x3FF) + 1;
        uint32_t parts = ((rc.ebx >> 12) & 0x3FF) + 1;
        uint32_t lineSize = (rc.ebx & 0xFFF) + 1;
        uint32_t sets  = rc.ecx + 1;

        uint64_t sizeBytes = static_cast<uint64_t>(ways) * parts * lineSize * sets;

        if (level == 1 && (cacheType == 1 || cacheType == 3)) { // data or unified
            m_cpuInfo.l1CacheKB = static_cast<int>(sizeBytes / 1024);
        } else if (level == 2) {
            m_cpuInfo.l2CacheKB = static_cast<int>(sizeBytes / 1024);
        } else if (level == 3) {
            m_cpuInfo.l3CacheMB = static_cast<int>(sizeBytes / (1024 * 1024));
        }
    }

    // Fallback for AMD if leaf 4 didn't provide data
    if (m_cpuInfo.l3CacheMB == 0 && m_cpuInfo.vendor == CPUVendor::AMD) {
        auto rAmd = cpuid(0x80000006);
        uint32_t l2 = (rAmd.ecx >> 16) & 0xFFFF;  // in KB
        uint32_t l3 = ((rAmd.edx >> 18) & 0x3FFF) * 512;  // in KB
        if (l2 > 0 && m_cpuInfo.l2CacheKB == 0) m_cpuInfo.l2CacheKB = static_cast<int>(l2);
        if (l3 > 0) m_cpuInfo.l3CacheMB = static_cast<int>(l3 / 1024);
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Clock Speed Detection
// ═══════════════════════════════════════════════════════════════════════════════

void CPUOptimizer::detectClockSpeed()
{
#ifdef _WIN32
    // Read from Windows registry (populated by BIOS/firmware)
    HKEY cpuKey = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
                      L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
                      0, KEY_READ, &cpuKey) == ERROR_SUCCESS) {
        DWORD mhz = 0;
        DWORD size = sizeof(mhz);
        if (RegQueryValueExW(cpuKey, L"~MHz", nullptr, nullptr,
                             reinterpret_cast<LPBYTE>(&mhz), &size) == ERROR_SUCCESS) {
            m_cpuInfo.baseClockMHz = static_cast<int>(mhz);
        }
        RegCloseKey(cpuKey);
    }

    // Attempt boost clock from brand string parsing
    // e.g. "Intel(R) Core(TM) i9-13900K @ 3.00GHz" → base 3000 MHz
    // Actual boost is higher; estimate from known SKUs
    const QString& brand = m_cpuInfo.brandString;
    int atPos = brand.indexOf(QLatin1Char('@'));
    if (atPos >= 0) {
        QString freq = brand.mid(atPos + 1).trimmed();
        freq.remove(QLatin1String("GHz"), Qt::CaseInsensitive);
        bool ok = false;
        double ghz = freq.trimmed().toDouble(&ok);
        if (ok && ghz > 0) {
            int baseMHz = static_cast<int>(ghz * 1000);
            if (baseMHz > m_cpuInfo.baseClockMHz)
                m_cpuInfo.baseClockMHz = baseMHz;
        }
    }

    // Estimate boost: typically 1.3x–1.8x base for modern CPUs
    if (m_cpuInfo.baseClockMHz > 0 && m_cpuInfo.boostClockMHz == 0) {
        double boostMultiplier = 1.4; // conservative default
        if (m_cpuInfo.vendor == CPUVendor::Intel) {
            boostMultiplier = 1.5; // Intel Turbo Boost
        } else if (m_cpuInfo.vendor == CPUVendor::AMD) {
            boostMultiplier = 1.3; // AMD PBO
        }
        m_cpuInfo.boostClockMHz = static_cast<int>(m_cpuInfo.baseClockMHz * boostMultiplier);
    }
#endif
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Processor Classification
// ═══════════════════════════════════════════════════════════════════════════════

void CPUOptimizer::classifyProcessor()
{
    const QString brand = m_cpuInfo.brandString.toUpper();

    // ── Intel classification ──
    if (m_cpuInfo.vendor == CPUVendor::Intel) {
        if (brand.contains(QLatin1String("XEON"))) {
            if (brand.contains(QLatin1String(" W-")) || brand.contains(QLatin1String(" W ")))
                m_cpuInfo.intelFamily = IntelFamily::Xeon_W;
            else if (brand.contains(QLatin1String(" E-")) || brand.contains(QLatin1String(" E ")))
                m_cpuInfo.intelFamily = IntelFamily::Xeon_E;
            else
                m_cpuInfo.intelFamily = IntelFamily::Xeon_Scalable;

            // Detect microarchitecture from model number patterns
            if (brand.contains(QLatin1String("W9-")) || brand.contains(QLatin1String("W7-")))
                m_cpuInfo.microarchitecture = QStringLiteral("Sapphire Rapids");
            else if (brand.contains(QLatin1String("W-33")) || brand.contains(QLatin1String("W-32")))
                m_cpuInfo.microarchitecture = QStringLiteral("Ice Lake");
            else if (brand.contains(QLatin1String("W-22")) || brand.contains(QLatin1String("W-21")))
                m_cpuInfo.microarchitecture = QStringLiteral("Cascade Lake");

        } else if (brand.contains(QLatin1String("CORE")) && brand.contains(QLatin1String("ULTRA"))) {
            m_cpuInfo.intelFamily = IntelFamily::Core_Ultra;
            m_cpuInfo.microarchitecture = QStringLiteral("Meteor Lake");

        } else if (brand.contains(QLatin1String("I9-")) || brand.contains(QLatin1String("I9 "))) {
            m_cpuInfo.intelFamily = IntelFamily::Core_i9;
            if (brand.contains(QLatin1String("14")))
                m_cpuInfo.microarchitecture = QStringLiteral("Raptor Lake Refresh");
            else if (brand.contains(QLatin1String("13")))
                m_cpuInfo.microarchitecture = QStringLiteral("Raptor Lake");
            else if (brand.contains(QLatin1String("12")))
                m_cpuInfo.microarchitecture = QStringLiteral("Alder Lake");
            else if (brand.contains(QLatin1String("11")))
                m_cpuInfo.microarchitecture = QStringLiteral("Rocket Lake");
            else if (brand.contains(QLatin1String("10")))
                m_cpuInfo.microarchitecture = QStringLiteral("Comet Lake");

        } else if (brand.contains(QLatin1String("I7-")) || brand.contains(QLatin1String("I7 "))) {
            m_cpuInfo.intelFamily = IntelFamily::Core_i7;
            if (brand.contains(QLatin1String("14")))
                m_cpuInfo.microarchitecture = QStringLiteral("Raptor Lake Refresh");
            else if (brand.contains(QLatin1String("13")))
                m_cpuInfo.microarchitecture = QStringLiteral("Raptor Lake");
            else if (brand.contains(QLatin1String("12")))
                m_cpuInfo.microarchitecture = QStringLiteral("Alder Lake");

        } else if (brand.contains(QLatin1String("I5-")) || brand.contains(QLatin1String("I5 "))) {
            m_cpuInfo.intelFamily = IntelFamily::Core_i5;

        } else if (brand.contains(QLatin1String("I3-")) || brand.contains(QLatin1String("I3 "))) {
            m_cpuInfo.intelFamily = IntelFamily::Core_i3;

        } else if (brand.contains(QLatin1String("PENTIUM")) || brand.contains(QLatin1String("CELERON"))) {
            m_cpuInfo.intelFamily = IntelFamily::Pentium;

        } else {
            m_cpuInfo.intelFamily = IntelFamily::Other;
        }
    }

    // ── AMD classification ──
    if (m_cpuInfo.vendor == CPUVendor::AMD) {
        if (brand.contains(QLatin1String("THREADRIPPER PRO"))) {
            m_cpuInfo.amdFamily = AMDFamily::Threadripper_PRO;
            if (brand.contains(QLatin1String("7")))
                m_cpuInfo.microarchitecture = QStringLiteral("Zen 4 (Storm Peak)");
            else if (brand.contains(QLatin1String("5")))
                m_cpuInfo.microarchitecture = QStringLiteral("Zen 3 (Chagall)");
            else
                m_cpuInfo.microarchitecture = QStringLiteral("Zen 2 (Castle Peak)");

        } else if (brand.contains(QLatin1String("THREADRIPPER"))) {
            m_cpuInfo.amdFamily = AMDFamily::Threadripper;
            if (brand.contains(QLatin1String("79")))
                m_cpuInfo.microarchitecture = QStringLiteral("Zen 4 (Storm Peak)");
            else if (brand.contains(QLatin1String("59")))
                m_cpuInfo.microarchitecture = QStringLiteral("Zen 3 (Chagall)");
            else if (brand.contains(QLatin1String("39")))
                m_cpuInfo.microarchitecture = QStringLiteral("Zen 2 (Castle Peak)");
            else
                m_cpuInfo.microarchitecture = QStringLiteral("Zen (Whitehaven)");

        } else if (brand.contains(QLatin1String("EPYC"))) {
            m_cpuInfo.amdFamily = AMDFamily::EPYC;
            m_cpuInfo.microarchitecture = QStringLiteral("EPYC (Server)");

        } else if (brand.contains(QLatin1String("RYZEN 9"))) {
            m_cpuInfo.amdFamily = AMDFamily::Ryzen_9;
            // Match "9 X" pattern (e.g. "RYZEN 9 9950X" → "9 9") to detect generation
            if (brand.contains(QLatin1String("9 9")))
                m_cpuInfo.microarchitecture = QStringLiteral("Zen 5 (Granite Ridge)");
            else if (brand.contains(QLatin1String("9 7")))
                m_cpuInfo.microarchitecture = QStringLiteral("Zen 4 (Raphael)");
            else if (brand.contains(QLatin1String("9 5")))
                m_cpuInfo.microarchitecture = QStringLiteral("Zen 3 (Vermeer)");
            else if (brand.contains(QLatin1String("9 3")))
                m_cpuInfo.microarchitecture = QStringLiteral("Zen 2 (Matisse)");

        } else if (brand.contains(QLatin1String("RYZEN 7"))) {
            m_cpuInfo.amdFamily = AMDFamily::Ryzen_7;
            if (brand.contains(QLatin1String("78")))
                m_cpuInfo.microarchitecture = QStringLiteral("Zen 4 (Raphael)");
            else if (brand.contains(QLatin1String("58")))
                m_cpuInfo.microarchitecture = QStringLiteral("Zen 3 (Vermeer)");

        } else if (brand.contains(QLatin1String("RYZEN 5"))) {
            m_cpuInfo.amdFamily = AMDFamily::Ryzen_5;

        } else if (brand.contains(QLatin1String("RYZEN 3"))) {
            m_cpuInfo.amdFamily = AMDFamily::Ryzen_3;

        } else if (brand.contains(QLatin1String("ATHLON"))) {
            m_cpuInfo.amdFamily = AMDFamily::Athlon;

        } else {
            m_cpuInfo.amdFamily = AMDFamily::Other;
        }
    }

    // ── CPU Tier classification ──
    const int cores = m_cpuInfo.physicalCores;
    const bool hasAvx2 = m_cpuInfo.simd.avx2;
    const bool hasAvx512 = m_cpuInfo.simd.avx512f;

    if (cores >= 32) {
        m_cpuInfo.tier = CPUTier::Extreme;
    } else if (cores >= 16 || (cores >= 12 && (hasAvx512 || hasAvx2))) {
        m_cpuInfo.tier = CPUTier::Ultra;
    } else if (cores >= 8 && hasAvx2) {
        m_cpuInfo.tier = CPUTier::High;
    } else if (cores >= 6 && hasAvx2) {
        m_cpuInfo.tier = CPUTier::Mid;
    } else {
        m_cpuInfo.tier = CPUTier::Entry;
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Compute Optimization Hints
// ═══════════════════════════════════════════════════════════════════════════════

void CPUOptimizer::computeOptimizationHints()
{
    auto& h = m_hints;
    const auto& cpu = m_cpuInfo;

    h.tier     = cpu.tier;
    h.simdTier = cpu.simdTier;

    // ── SIMD dispatch settings ──
    h.useAVX2Paths   = cpu.simd.avx2 && cpu.simd.fma3;
    h.useAVX512Paths = cpu.simd.avx512f && cpu.simd.avx512bw && cpu.simd.avx512vl;
    h.useFMA         = cpu.simd.fma3;

    // ── Memory alignment ──
    if (h.useAVX512Paths) {
        h.optimalAlignment = 64;
        h.prefetchDistanceBytes = 256;
    } else if (h.useAVX2Paths) {
        h.optimalAlignment = 32;
        h.prefetchDistanceBytes = 192;
    } else {
        h.optimalAlignment = 16;
        h.prefetchDistanceBytes = 128;
    }

    // ── NUMA ──
    h.numaAware = (cpu.numaNodes > 1);

    // ── Thread budgets per tier ──
    const int availCores = cpu.isHybridArch ? cpu.performanceCores : cpu.physicalCores;
    const int logicalThreads = cpu.logicalCores;

    switch (cpu.tier) {
    case CPUTier::Extreme:   // 32+ cores: Threadripper / Xeon Scalable / EPYC
        h.ffmpegDecodeThreads     = std::min(16, availCores / 2);
        h.compositingWorkers      = std::min(12, availCores / 3);
        h.effectProcessingThreads = std::min(8,  availCores / 4);
        h.recordingThreads        = std::min(8,  availCores / 4);
        h.totalReservedThreads    = std::min(48, logicalThreads - 4);
        h.rtThreadPriority        = 2; // High
        h.recommendedPowerPlan    = QStringLiteral("Ultimate Performance");
        break;

    case CPUTier::Ultra:     // 16-31 cores: i9 / Ryzen 9 / Threadripper entry
        h.ffmpegDecodeThreads     = std::min(12, availCores / 2);
        h.compositingWorkers      = std::min(8,  availCores / 3);
        h.effectProcessingThreads = std::min(6,  availCores / 3);
        h.recordingThreads        = std::min(4,  availCores / 4);
        h.totalReservedThreads    = std::min(32, logicalThreads - 4);
        h.rtThreadPriority        = 2;
        h.recommendedPowerPlan    = QStringLiteral("High Performance");
        break;

    case CPUTier::High:      // 8-16 cores: i7 / Ryzen 7
        h.ffmpegDecodeThreads     = std::min(8, availCores);
        h.compositingWorkers      = std::min(6, availCores - 2);
        h.effectProcessingThreads = std::min(4, availCores / 2);
        h.recordingThreads        = 2;
        h.totalReservedThreads    = std::min(16, logicalThreads - 2);
        h.rtThreadPriority        = 1; // Above normal
        h.recommendedPowerPlan    = QStringLiteral("High Performance");
        break;

    case CPUTier::Mid:       // 6-8 cores: i5 / Ryzen 5
        h.ffmpegDecodeThreads     = std::min(6, availCores);
        h.compositingWorkers      = std::min(4, availCores - 2);
        h.effectProcessingThreads = 2;
        h.recordingThreads        = 1;
        h.totalReservedThreads    = std::min(10, logicalThreads - 2);
        h.rtThreadPriority        = 1;
        h.recommendedPowerPlan    = QStringLiteral("Balanced");
        break;

    case CPUTier::Entry:     // ≤4 cores: i3 / Ryzen 3
    default:
        h.ffmpegDecodeThreads     = std::min(4, availCores);
        h.compositingWorkers      = 2;
        h.effectProcessingThreads = 1;
        h.recordingThreads        = 1;
        h.totalReservedThreads    = std::min(6, logicalThreads - 1);
        h.rtThreadPriority        = 0;
        h.recommendedPowerPlan    = QStringLiteral("Balanced");
        break;
    }

    // ── Intel Hybrid architecture (12th gen+): reserve E-cores for OS/background ──
    if (cpu.isHybridArch) {
        h.useThreadAffinity = true;
        h.reserveECores     = true;
        Logger::info(QStringLiteral("CPUOptimizer: Intel hybrid arch detected — "
                     "P-cores=%1, E-cores=%2 — RT threads pinned to P-cores")
                     .arg(cpu.performanceCores).arg(cpu.efficiencyCores));
    }

    // ── Vendor-specific tuning ──
    if (cpu.vendor == CPUVendor::AMD) {
        // AMD Zen: excellent multi-thread scaling, CCX-aware scheduling benefits
        // Slight bump to compositing workers due to strong MT performance
        if (cpu.amdFamily == AMDFamily::Threadripper ||
            cpu.amdFamily == AMDFamily::Threadripper_PRO) {
            h.numaAware = true;  // Threadripper always NUMA-aware
            h.compositingWorkers = std::min(h.compositingWorkers + 2, availCores / 2);
            Logger::info("CPUOptimizer: AMD Threadripper — enabling NUMA-aware allocation");
        }
    }

    if (cpu.vendor == CPUVendor::Intel) {
        // Xeon: high memory bandwidth, large L3, excellent AVX-512 throughput
        if (cpu.intelFamily == IntelFamily::Xeon_W ||
            cpu.intelFamily == IntelFamily::Xeon_Scalable) {
            h.numaAware = true;
            // Xeon has wider AVX-512 execution units; prefer 512-bit paths
            if (cpu.simd.avx512f) {
                Logger::info("CPUOptimizer: Intel Xeon with AVX-512 — "
                             "enabling 512-bit processing paths");
            }
        }
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Name Helpers
// ═══════════════════════════════════════════════════════════════════════════════

QString CPUOptimizer::vendorName(CPUVendor v)
{
    switch (v) {
    case CPUVendor::Intel:   return QStringLiteral("Intel");
    case CPUVendor::AMD:     return QStringLiteral("AMD");
    default:                 return QStringLiteral("Unknown");
    }
}

QString CPUOptimizer::intelFamilyName(IntelFamily f)
{
    switch (f) {
    case IntelFamily::Core_i3:       return QStringLiteral("Core i3");
    case IntelFamily::Core_i5:       return QStringLiteral("Core i5");
    case IntelFamily::Core_i7:       return QStringLiteral("Core i7");
    case IntelFamily::Core_i9:       return QStringLiteral("Core i9");
    case IntelFamily::Core_Ultra:    return QStringLiteral("Core Ultra");
    case IntelFamily::Xeon_E:        return QStringLiteral("Xeon E");
    case IntelFamily::Xeon_W:        return QStringLiteral("Xeon W");
    case IntelFamily::Xeon_Scalable: return QStringLiteral("Xeon Scalable");
    case IntelFamily::Pentium:       return QStringLiteral("Pentium/Celeron");
    case IntelFamily::Other:         return QStringLiteral("Intel (Other)");
    default:                         return QStringLiteral("Unknown");
    }
}

QString CPUOptimizer::amdFamilyName(AMDFamily f)
{
    switch (f) {
    case AMDFamily::Ryzen_3:          return QStringLiteral("Ryzen 3");
    case AMDFamily::Ryzen_5:          return QStringLiteral("Ryzen 5");
    case AMDFamily::Ryzen_7:          return QStringLiteral("Ryzen 7");
    case AMDFamily::Ryzen_9:          return QStringLiteral("Ryzen 9");
    case AMDFamily::Threadripper:     return QStringLiteral("Threadripper");
    case AMDFamily::Threadripper_PRO: return QStringLiteral("Threadripper PRO");
    case AMDFamily::EPYC:            return QStringLiteral("EPYC");
    case AMDFamily::Athlon:          return QStringLiteral("Athlon");
    case AMDFamily::Other:           return QStringLiteral("AMD (Other)");
    default:                         return QStringLiteral("Unknown");
    }
}

QString CPUOptimizer::simdTierName(SIMDTier t)
{
    switch (t) {
    case SIMDTier::AVX512: return QStringLiteral("AVX-512");
    case SIMDTier::AVX2:   return QStringLiteral("AVX2 + FMA3");
    case SIMDTier::AVX:    return QStringLiteral("AVX");
    case SIMDTier::SSE42:  return QStringLiteral("SSE4.2");
    default:               return QStringLiteral("SSE2 (baseline)");
    }
}

QString CPUOptimizer::cpuTierName(CPUTier t)
{
    switch (t) {
    case CPUTier::Extreme: return QStringLiteral("Extreme");
    case CPUTier::Ultra:   return QStringLiteral("Ultra");
    case CPUTier::High:    return QStringLiteral("High");
    case CPUTier::Mid:     return QStringLiteral("Mid");
    default:               return QStringLiteral("Entry");
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Summary
// ═══════════════════════════════════════════════════════════════════════════════

QString CPUOptimizer::summary() const
{
    const auto& cpu = m_cpuInfo;
    const auto& h = m_hints;

    QString family;
    if (cpu.vendor == CPUVendor::Intel)
        family = intelFamilyName(cpu.intelFamily);
    else if (cpu.vendor == CPUVendor::AMD)
        family = amdFamilyName(cpu.amdFamily);
    else
        family = QStringLiteral("Generic");

    return QStringLiteral(
        "CPU: %1 | %2 %3 | %4C/%5T%6 | L3=%7 MB | SIMD=%8 | "
        "Tier=%9 | Threads: decode=%10, comp=%11, fx=%12, rec=%13 | "
        "Alignment=%14B | Power=%15%16")
        .arg(cpu.brandString)
        .arg(vendorName(cpu.vendor), family)
        .arg(cpu.physicalCores).arg(cpu.logicalCores)
        .arg(cpu.isHybridArch
             ? QStringLiteral(" (P=%1+E=%2)").arg(cpu.performanceCores).arg(cpu.efficiencyCores)
             : QString())
        .arg(cpu.l3CacheMB)
        .arg(simdTierName(cpu.simdTier))
        .arg(cpuTierName(h.tier))
        .arg(h.ffmpegDecodeThreads).arg(h.compositingWorkers)
        .arg(h.effectProcessingThreads).arg(h.recordingThreads)
        .arg(h.optimalAlignment)
        .arg(h.recommendedPowerPlan)
        .arg(h.numaAware ? QStringLiteral(" | NUMA=%1 nodes").arg(cpu.numaNodes) : QString());
}

} // namespace core
