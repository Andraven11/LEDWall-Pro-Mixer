#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  OutputRouter — routes composited frames to multiple output targets.
//
//  Central orchestrator between the MixBus (which produces composited
//  frames) and all output destinations:
//    • Physical monitors (via FullscreenOutputWindow / OutputWindowManager)
//    • LED wall panels (via LEDWallMapper)
//    • Virtual outputs (Spout, NDI, Virtual Webcam)
//
//  Responsibilities:
//    • Manage collection of OutputTargets (add/remove/configure)
//    • Route frames based on each target's feed assignment
//    • Apply per-target crop/transform before delivery
//    • Manage LED wall mapper instance
//    • Manage virtual output instances
//    • JSON serialization of entire output routing configuration
//
//  ARCHITECTURE:
//    MixBus::programComposited(frame)
//      → OutputRouter::deliverProgramFrame(frame)
//        → for each OutputTarget with feed=Program:
//            crop/transform → deliver to destination
//
//  Thread safety:
//    • Target list is protected by QMutex.
//    • Frame delivery is called from the render thread.
//    • Configuration changes are from the UI thread.
// ═══════════════════════════════════════════════════════════════════════════════

#include "display/output_target.h"
#include "display/led_wall_mapper.h"
#include "display/virtual_output.h"

#include <QObject>
#include <QString>
#include <QJsonObject>
#include <QReadWriteLock>

#include <vector>
#include <memory>
#include <functional>

namespace display {

class OutputWindowManager;

// ═══════════════════════════════════════════════════════════════════════════════
//  ScopedTargetAccessor — RAII scoped lock for safe target access.
//
//  Holds the OutputRouter's mutex while the accessor is alive, guaranteeing
//  that the returned OutputTarget pointer remains valid.
//
//  Usage:
//    if (auto accessor = router->scopedTarget("out1")) {
//        accessor->setFeed(OutputFeed::Program);
//        accessor->setCrop(crop);
//    } // mutex released here
//
//  This replaces the raw-pointer `target()` method which could return
//  a dangling pointer if `removeTarget()` is called concurrently.
// ═══════════════════════════════════════════════════════════════════════════════
class ScopedTargetAccessor {
public:
    ScopedTargetAccessor() = default;

    /// Construct from already-locked read-write lock (adopts lock ownership)
    ScopedTargetAccessor(QReadWriteLock& rwLock, OutputTarget* target)
        : m_rwLock(&rwLock)
        , m_target(target)
        , m_locked(true) {}

    ~ScopedTargetAccessor() noexcept {
        if (m_locked && m_rwLock) {
            m_rwLock->unlock();
        }
    }

    // Move-only
    ScopedTargetAccessor(ScopedTargetAccessor&& other) noexcept
        : m_rwLock(other.m_rwLock)
        , m_target(other.m_target)
        , m_locked(other.m_locked) {
        other.m_rwLock = nullptr;
        other.m_target = nullptr;
        other.m_locked = false;
    }

    ScopedTargetAccessor& operator=(ScopedTargetAccessor&& other) noexcept {
        if (this != &other) {
            if (m_locked && m_rwLock) m_rwLock->unlock();
            m_rwLock = other.m_rwLock;
            m_target = other.m_target;
            m_locked = other.m_locked;
            other.m_rwLock = nullptr;
            other.m_target = nullptr;
            other.m_locked = false;
        }
        return *this;
    }

    ScopedTargetAccessor(const ScopedTargetAccessor&) = delete;
    ScopedTargetAccessor& operator=(const ScopedTargetAccessor&) = delete;

    /// Check if the accessor holds a valid target
    explicit operator bool() const noexcept { return m_target != nullptr; }

    /// Access the target (valid only while accessor is alive)
    OutputTarget* operator->() const noexcept { return m_target; }
    OutputTarget* get() const noexcept { return m_target; }

private:
    QReadWriteLock* m_rwLock = nullptr;
    OutputTarget*   m_target = nullptr;
    bool            m_locked = false;
};

class OutputRouter : public QObject {
    Q_OBJECT

public:
    explicit OutputRouter(QObject* parent = nullptr);
    ~OutputRouter() override;

    /// Initialize the router. Call after OutputWindowManager is ready.
    bool initialize(OutputWindowManager* windowMgr);

    /// Shutdown and release all resources.
    void shutdown();

    // ── Output targets ───────────────────────────────────────────

    /// Add an output target. Takes ownership. Returns the target's ID.
    QString addTarget(std::unique_ptr<OutputTarget> target);

    /// Remove a target by ID. Returns true if found and removed.
    bool removeTarget(const QString& targetId);

    /// Get target by ID with scoped lock — safe against concurrent removeTarget().
    /// The returned accessor holds the mutex; target is valid for its lifetime.
    [[nodiscard]] ScopedTargetAccessor scopedTarget(const QString& targetId);

    /// Get target by ID (nullptr if not found). Non-owning.
    /// @deprecated Use scopedTarget() for lifetime safety.
    [[nodiscard]] OutputTarget* target(const QString& targetId) const;

    /// Execute a callable on a target while holding the lock.
    /// Returns false if the target was not found.
    ///
    /// @warning The callback `fn` is invoked with a read lock held.
    /// Do NOT call OutputRouter methods that acquire a write lock (addTarget,
    /// removeTarget) from within `fn` — this will cause a deadlock.
    bool withTarget(const QString& targetId, const std::function<void(OutputTarget&)>& fn);

    /// Get all targets (snapshot).
    [[nodiscard]] std::vector<OutputTarget*> targets() const;

    /// Number of targets.
    [[nodiscard]] int targetCount() const;

    // ── LED wall ─────────────────────────────────────────────────

    /// Get the LED wall mapper. Always available (created at init).
    [[nodiscard]] LEDWallMapper* ledWallMapper() { return m_ledWallMapper.get(); }
    [[nodiscard]] const LEDWallMapper* ledWallMapper() const { return m_ledWallMapper.get(); }

    /// Enable/disable LED wall output mode.
    void setLEDWallEnabled(bool enabled);
    [[nodiscard]] bool isLEDWallEnabled() const noexcept {
        return m_ledWallEnabled.load(std::memory_order_relaxed);
    }

    // ── Virtual outputs ──────────────────────────────────────────

    /// Add a virtual output. Takes ownership.
    void addVirtualOutput(std::unique_ptr<VirtualOutput> output);

    /// Remove a virtual output by name.
    bool removeVirtualOutput(const QString& name);

    /// Get all virtual outputs.
    [[nodiscard]] std::vector<VirtualOutput*> virtualOutputs() const;

    /// Start all enabled virtual outputs.
    void startVirtualOutputs();

    /// Stop all virtual outputs.
    void stopVirtualOutputs();

    // ── Frame delivery ───────────────────────────────────────────

    /// Deliver a composited Program frame to all targets assigned to Program feed.
    /// Called from the render thread (MixBus compose loop).
    /// @param data   RGBA32 pixel data, row-major, top-left origin
    /// @param width  Frame width in pixels
    /// @param height Frame height in pixels
    /// @param stride Row stride in bytes
    void deliverProgramFrame(const unsigned char* data, int width, int height, int stride);

    /// Deliver a Preview frame (routed only to targets with Preview feed — typically none on air).
    void deliverPreviewFrame(const unsigned char* data, int width, int height, int stride);

    // ── Serialization ────────────────────────────────────────────

    [[nodiscard]] QJsonObject toJson() const;
    bool fromJson(const QJsonObject& json);

    /// Save entire routing config to file.
    bool saveConfig(const QString& filePath) const;

    /// Load routing config from file.
    bool loadConfig(const QString& filePath);

signals:
    void targetAdded(const QString& targetId);
    void targetRemoved(const QString& targetId);
    void configurationChanged();

private:
    mutable QReadWriteLock m_mutex;   ///< Read-write lock: read for hot-path delivery, write for config changes

    OutputWindowManager* m_windowMgr = nullptr;
    bool m_initialized = false;

    // Managed output targets
    std::vector<std::unique_ptr<OutputTarget>>  m_targets;

    // LED wall subsystem
    std::unique_ptr<LEDWallMapper> m_ledWallMapper;
    std::atomic<bool>              m_ledWallEnabled{false};

    // Virtual outputs
    std::vector<std::unique_ptr<VirtualOutput>> m_virtualOutputs;
};

} // namespace display
