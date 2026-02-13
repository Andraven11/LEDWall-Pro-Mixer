#include "core/memory_budget_manager.h"
#include "core/logger.h"

#ifdef Q_OS_WIN
#include <windows.h>
#elif defined(Q_OS_LINUX)
#include <unistd.h>
#elif defined(Q_OS_MACOS)
#include <sys/types.h>
#include <sys/sysctl.h>
#endif

namespace core {

MemoryBudgetManager::MemoryBudgetManager(QObject* parent)
    : QObject(parent) {}

bool MemoryBudgetManager::initialize() {
    if (m_initialized) return true;

    uint64_t totalMB     = 0;
    uint64_t availableMB = 0;

#ifdef Q_OS_WIN
    MEMORYSTATUSEX memInfo{};
    memInfo.dwLength = sizeof(memInfo);
    if (GlobalMemoryStatusEx(&memInfo)) {
        totalMB     = memInfo.ullTotalPhys / (1024ULL * 1024ULL);
        availableMB = memInfo.ullAvailPhys / (1024ULL * 1024ULL);
    } else {
        Logger::warn("MemoryBudgetManager: GlobalMemoryStatusEx failed — using conservative defaults");
        totalMB     = 8192;  // Conservative fallback
        availableMB = 4096;
    }
#elif defined(Q_OS_LINUX)
    const long pages     = sysconf(_SC_PHYS_PAGES);
    const long pageSize  = sysconf(_SC_PAGE_SIZE);
    const long availPages = sysconf(_SC_AVPHYS_PAGES);
    if (pages > 0 && pageSize > 0) {
        totalMB     = static_cast<uint64_t>(pages) * static_cast<uint64_t>(pageSize) / (1024ULL * 1024ULL);
        availableMB = (availPages > 0)
            ? static_cast<uint64_t>(availPages) * static_cast<uint64_t>(pageSize) / (1024ULL * 1024ULL)
            : totalMB / 2;
    } else {
        Logger::warn("MemoryBudgetManager: sysconf failed — using conservative defaults");
        totalMB     = 8192;
        availableMB = 4096;
    }
#elif defined(Q_OS_MACOS)
    int64_t memSize = 0;
    size_t len = sizeof(memSize);
    if (sysctlbyname("hw.memsize", &memSize, &len, nullptr, 0) == 0 && memSize > 0) {
        totalMB     = static_cast<uint64_t>(memSize) / (1024ULL * 1024ULL);
        availableMB = totalMB / 2;  // macOS doesn't expose free pages easily
    } else {
        Logger::warn("MemoryBudgetManager: sysctl failed — using conservative defaults");
        totalMB     = 8192;
        availableMB = 4096;
    }
#else
    Logger::warn("MemoryBudgetManager: unsupported platform — using conservative defaults");
    totalMB     = 8192;
    availableMB = 4096;
#endif

    computeBudget(totalMB, availableMB);

    m_initialized = true;
    emit budgetComputed(m_budget);
    return true;
}

void MemoryBudgetManager::computeBudget(uint64_t totalMB, uint64_t availableMB) {
    m_budget.totalPhysicalMB    = totalMB;
    m_budget.availablePhysicalMB = availableMB;

    // ── Tier classification ──────────────────────────────────────
    if (totalMB >= 65536) {        // ≥ 64 GB
        m_budget.tier = RAMTier::Ultra;
    } else if (totalMB >= 32768) { // 32–64 GB
        m_budget.tier = RAMTier::High;
    } else if (totalMB >= 16384) { // 16–32 GB
        m_budget.tier = RAMTier::Medium;
    } else if (totalMB >= 8192) {  // 8–16 GB
        m_budget.tier = RAMTier::Low;
    } else {                       // < 8 GB
        m_budget.tier = RAMTier::Minimal;
    }

    // ── Derive budgets per tier ──────────────────────────────────
    switch (m_budget.tier) {
    case RAMTier::Ultra:
        m_budget.decodeQueueFrames     = 6;
        m_budget.recordQueueFrames     = 30;
        m_budget.streamQueueFrames     = 15;
        m_budget.captureQueueFrames    = 4;
        m_budget.texturePoolBudgetMB   = 1024;
        m_budget.pboStagingBuffers     = 4;
        m_budget.maxSimultaneousLayers = 32;
        m_budget.maxInputSources       = 32;
        m_budget.processRamBudgetMB    = 16384;
        break;

    case RAMTier::High:
        m_budget.decodeQueueFrames     = 4;
        m_budget.recordQueueFrames     = 20;
        m_budget.streamQueueFrames     = 12;
        m_budget.captureQueueFrames    = 3;
        m_budget.texturePoolBudgetMB   = 768;
        m_budget.pboStagingBuffers     = 3;
        m_budget.maxSimultaneousLayers = 24;
        m_budget.maxInputSources       = 24;
        m_budget.processRamBudgetMB    = 8192;
        break;

    case RAMTier::Medium:
        m_budget.decodeQueueFrames     = 3;
        m_budget.recordQueueFrames     = 15;
        m_budget.streamQueueFrames     = 10;
        m_budget.captureQueueFrames    = 3;
        m_budget.texturePoolBudgetMB   = 512;
        m_budget.pboStagingBuffers     = 3;
        m_budget.maxSimultaneousLayers = 16;
        m_budget.maxInputSources       = 16;
        m_budget.processRamBudgetMB    = 4096;
        break;

    case RAMTier::Low:
        m_budget.decodeQueueFrames     = 2;
        m_budget.recordQueueFrames     = 10;
        m_budget.streamQueueFrames     = 8;
        m_budget.captureQueueFrames    = 2;
        m_budget.texturePoolBudgetMB   = 256;
        m_budget.pboStagingBuffers     = 2;
        m_budget.maxSimultaneousLayers = 10;
        m_budget.maxInputSources       = 10;
        m_budget.processRamBudgetMB    = 2048;
        break;

    case RAMTier::Minimal:
        m_budget.decodeQueueFrames     = 2;
        m_budget.recordQueueFrames     = 5;
        m_budget.streamQueueFrames     = 4;
        m_budget.captureQueueFrames    = 2;
        m_budget.texturePoolBudgetMB   = 128;
        m_budget.pboStagingBuffers     = 2;
        m_budget.maxSimultaneousLayers = 6;
        m_budget.maxInputSources       = 6;
        m_budget.processRamBudgetMB    = 1024;
        break;
    }

    // ── Safety clamp: never exceed ~50% of total physical RAM ────
    const uint64_t halfTotal = totalMB / 2;
    if (m_budget.processRamBudgetMB > halfTotal) {
        m_budget.processRamBudgetMB = halfTotal;
    }
}

QString MemoryBudgetManager::tierName(RAMTier t) {
    switch (t) {
    case RAMTier::Minimal:  return QStringLiteral("Minimal (<8 GB)");
    case RAMTier::Low:      return QStringLiteral("Low (8-16 GB)");
    case RAMTier::Medium:   return QStringLiteral("Medium (16-32 GB)");
    case RAMTier::High:     return QStringLiteral("High (32-64 GB)");
    case RAMTier::Ultra:    return QStringLiteral("Ultra (>64 GB)");
    }
    return QStringLiteral("Unknown");
}

QString MemoryBudgetManager::summary() const {
    return QStringLiteral(
        "MemoryBudget: %1 MB total, %2 MB available, tier=%3 — "
        "decodeQ=%4, recordQ=%5, streamQ=%6, captureQ=%7, "
        "texPool=%8 MB, layers=%9, sources=%10, processBudget=%11 MB")
        .arg(m_budget.totalPhysicalMB)
        .arg(m_budget.availablePhysicalMB)
        .arg(tierName(m_budget.tier))
        .arg(m_budget.decodeQueueFrames)
        .arg(m_budget.recordQueueFrames)
        .arg(m_budget.streamQueueFrames)
        .arg(m_budget.captureQueueFrames)
        .arg(m_budget.texturePoolBudgetMB)
        .arg(m_budget.maxSimultaneousLayers)
        .arg(m_budget.maxInputSources)
        .arg(m_budget.processRamBudgetMB);
}

} // namespace core
