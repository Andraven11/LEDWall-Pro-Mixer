#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  OutputWindowManager — manages fullscreen output windows for active slots.
//
//  Central coordinator between output slots (MonitorWidget / OutputManagerPage)
//  and FullscreenOutputWindow instances.  One window per active output slot.
//
//  CRITICAL ARCHITECTURE RULE:
//    ┌─────────────────────────────────────────────────────────┐
//    │  Only PROGRAM content is sent to fullscreen outputs.   │
//    │  PREVIEW is NEVER on air — it is strictly local-only.  │
//    │  The PVW monitor renders only in the UI viewport.      │
//    └─────────────────────────────────────────────────────────┘
//
//  Responsibilities:
//    • Create/destroy fullscreen windows per slot
//    • Map output device IDs to physical QScreens
//    • Coordinate identify-all across every active output
//    • Set test patterns globally or per-slot
//    • React to hot-plug: close windows whose screen was removed
//    • Duplicate assignment detection
//    • Apply GPU performance hints (swap interval, render Hz)
//    • Continuous render loop — output always active
// ═══════════════════════════════════════════════════════════════════════════════

#include "display/fullscreen_output_window.h"
#include "display/display_manager.h"

#include <QObject>
#include <QString>
#include <QImage>

#include <map>
#include <vector>
#include <functional>

class QScreen;

namespace gpu { struct PerformanceHints; }

namespace display {

class OutputWindowManager : public QObject {
    Q_OBJECT

public:
    static constexpr int MaxSlots = 8;

    explicit OutputWindowManager(DisplayManager* displayMgr, QObject* parent = nullptr);
    ~OutputWindowManager() override;

    // ── Slot / window management ─────────────────────────────────

    /// Open (or re-open) a fullscreen window for the given slot onto the
    /// screen associated with the given output ID.
    /// Returns true on success.
    bool openOutput(int slotIndex, const QString& outputId);

    /// Close the fullscreen window for the given slot.
    void closeOutput(int slotIndex);

    /// Close all fullscreen windows.
    void closeAll();

    /// Is the given slot currently rendering fullscreen?
    [[nodiscard]] bool isSlotActive(int slotIndex) const;

    /// Get the fullscreen window for a slot (nullptr if not open).
    [[nodiscard]] FullscreenOutputWindow* windowForSlot(int slotIndex) const;

    // ── Program feed (ONLY program — NEVER preview) ──────────────

    /// Feed role — used to validate that only Program content reaches outputs.
    enum class FeedRole { Preview, Program };

    /// Deliver a rendered frame to all active output windows.
    /// REJECTED if role == Preview (preview is NEVER on air).
    /// Returns true if the frame was accepted.
    bool deliverFrame(FeedRole role, const QImage& frame);

    /// Deliver a composited program texture to all active output windows.
    /// This is the primary frame delivery path — zero-copy GPU texture sharing.
    /// The texture must be in a shared OpenGL context group.
    /// @param textureId  OpenGL texture name from Compositor
    /// @param width      texture width in pixels
    /// @param height     texture height in pixels
    /// Returns true if the texture was accepted by at least one window.
    bool deliverProgramTexture(uint32_t textureId, int width, int height);

    /// Deliver a texture to a SPECIFIC output slot (for multi-view, aux buses, etc.).
    /// Does NOT affect other slots.
    /// Returns true if the slot window exists and accepted the texture.
    bool deliverTextureToSlot(int slotIndex, uint32_t textureId, int width, int height);

    // ── Test patterns ────────────────────────────────────────────

    /// Set test pattern on a single slot's window.
    void setTestPattern(int slotIndex, TestPattern pattern);

    /// Set test pattern on ALL active windows.
    void setTestPatternAll(TestPattern pattern);

    // ── Identify ─────────────────────────────────────────────────

    /// Flash identify overlay on a single slot.
    void identifySlot(int slotIndex, int durationMs = 3000);

    /// Flash identify overlay on ALL active output windows.
    void identifyAll(int durationMs = 3000);

    // ── Duplicate detection ──────────────────────────────────────

    /// Check if the given outputId is already assigned to another slot.
    /// Returns the slot index if duplicate, or -1 if free.
    [[nodiscard]] int findDuplicateSlot(int excludeSlot, const QString& outputId) const;

    /// Get the slot assignment map (slotIndex → outputId).
    [[nodiscard]] const std::map<int, QString>& slotAssignments() const { return m_slotAssignments; }

    /// Update slot assignment tracking (called when MonitorWidget combos change).
    void setSlotAssignment(int slotIndex, const QString& outputId);

    /// Clear slot assignment (unassign).
    void clearSlotAssignment(int slotIndex);

    // ── Save / Load ──────────────────────────────────────────────

    /// Save current slot assignments to a JSON file at the given path.
    bool saveSlotConfig(const QString& filePath) const;

    /// Load slot assignments from a JSON file. Returns true on success.
    bool loadSlotConfig(const QString& filePath);

    // ── QScreen lookup ───────────────────────────────────────────

    /// Find the QScreen matching an OutputDevice ID.
    /// Returns nullptr if the output is virtual or not found.
    [[nodiscard]] QScreen* screenForOutputId(const QString& outputId) const;

    // ── GPU Performance ──────────────────────────────────────────

    /// Apply GPU performance hints to all current and future output windows.
    void applyPerformanceHints(const gpu::PerformanceHints& hints);

signals:
    /// Emitted when a duplicate assignment is detected.
    /// @param slotIndex      The new slot trying to use the device
    /// @param existingSlot   The existing slot already using this device
    /// @param outputId       The device ID in conflict
    void duplicateAssignment(int slotIndex, int existingSlot, const QString& outputId);

    /// Emitted when a fullscreen window is opened/closed.
    void outputWindowStateChanged(int slotIndex, bool opened);

    /// Emitted when slot assignments are loaded from file.
    void slotAssignmentsLoaded();

private slots:
    void onOutputsChanged();

private:
    DisplayManager* m_displayMgr = nullptr;

    /// slotIndex → FullscreenOutputWindow*  (owned, parented to this)
    std::map<int, FullscreenOutputWindow*> m_windows;

    /// slotIndex → outputId  (tracks assignments even when window not open)
    std::map<int, QString> m_slotAssignments;

    /// Cached performance hints from GPU manager
    int m_swapInterval   = 0;   ///< 0 = low latency (no VSync)
    int m_renderRefreshHz = 60;  ///< Continuous render refresh rate
};

} // namespace display
