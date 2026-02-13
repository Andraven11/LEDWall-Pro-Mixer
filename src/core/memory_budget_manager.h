#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  MemoryBudgetManager — RAM-aware buffer & pool sizing
//
//  Queries total physical RAM at init and derives recommended sizes for:
//    • Decode frame queues
//    • Texture pool budget
//    • Recording/streaming frame queues
//    • Maximum simultaneous 4K layers
//
//  Tier system (mirrors GPUTier logic but based on system RAM):
//    Minimal  — < 8 GB
//    Low      — 8–16 GB
//    Medium   — 16–32 GB
//    High     — 32–64 GB
//    Ultra    — ≥ 64 GB
//
//  Thread safety: read-only after initialize(). No locks required.
// ═══════════════════════════════════════════════════════════════════════════════

#include <QObject>
#include <QString>
#include <cstdint>

namespace core {

/// RAM-tier classification
enum class RAMTier {
    Minimal = 0,  ///< < 8 GB
    Low     = 1,  ///< 8–16 GB
    Medium  = 2,  ///< 16–32 GB
    High    = 3,  ///< 32–64 GB
    Ultra   = 4   ///< ≥ 64 GB
};

/// Recommended buffer/pool sizes derived from available RAM
struct MemoryBudget {
    RAMTier  tier = RAMTier::Minimal;

    // Frame queues
    int      decodeQueueFrames      = 2;   ///< Per-source decode queue depth
    int      recordQueueFrames      = 10;  ///< Recording engine frame queue
    int      streamQueueFrames      = 8;   ///< Stream output frame queue
    int      captureQueueFrames     = 2;   ///< Capture device / NDI queue

    // Texture / GPU upload
    int      texturePoolBudgetMB    = 128; ///< Max RAM for texture staging buffers
    int      pboStagingBuffers      = 2;   ///< PBO ring buffer count

    // Compositing
    int      maxSimultaneousLayers  = 8;   ///< Recommended active layers
    int      maxInputSources        = 8;   ///< Recommended input sources

    // Process budget
    uint64_t processRamBudgetMB     = 2048; ///< Soft ceiling for this process
    uint64_t totalPhysicalMB        = 0;    ///< Total physical RAM detected
    uint64_t availablePhysicalMB    = 0;    ///< Available at init time
};

class MemoryBudgetManager : public QObject {
    Q_OBJECT

public:
    explicit MemoryBudgetManager(QObject* parent = nullptr);
    ~MemoryBudgetManager() override = default;

    /// Query system RAM and compute budget. Safe to call multiple times.
    bool initialize();

    [[nodiscard]] bool isInitialized() const noexcept { return m_initialized; }

    /// The computed budget (read-only after initialize).
    [[nodiscard]] const MemoryBudget& budget() const noexcept { return m_budget; }

    /// Tier classification.
    [[nodiscard]] RAMTier tier() const noexcept { return m_budget.tier; }

    /// Human-readable tier name.
    [[nodiscard]] static QString tierName(RAMTier t);

    /// Human-readable summary for logging.
    [[nodiscard]] QString summary() const;

signals:
    /// Emitted once after initialize() computed the budget.
    void budgetComputed(const core::MemoryBudget& budget);

private:
    void computeBudget(uint64_t totalMB, uint64_t availableMB);

    MemoryBudget m_budget;
    bool m_initialized = false;
};

} // namespace core
