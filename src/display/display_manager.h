#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  DisplayManager — detects physical outputs, manages Virtual & NDI outputs.
//
//  Design principles (KEYPOINT — must never crash):
//    • All public methods are safe to call from the UI thread.
//    • The output list is always consistent — reads never see a half-update.
//    • Hot-plug detection via QGuiApplication::screenAdded/Removed.
//    • Virtual outputs are always available for testing.
//    • NDI output slots are pre-allocated (actual protocol TBD).
//    • Every mutation emits outputsChanged() so the UI can refresh.
//    • No raw pointers — all OutputDevice are value types.
// ═══════════════════════════════════════════════════════════════════════════════

#include "display/output_device.h"

#include <QObject>
#include <QString>
#include <QSize>
#include <QMutex>
#include <QTimer>

#include <vector>
#include <optional>
#include <map>

class QScreen;

namespace display {

/// Cached user configuration for a physical screen (survives unplug/replug).
struct ScreenConfig {
    int     width     = 0;
    int     height    = 0;
    int     refreshHz = 0;
    QString customName;
};

class DisplayManager : public QObject {
    Q_OBJECT

public:
    explicit DisplayManager(QObject* parent = nullptr);
    ~DisplayManager() override;

    /// Initialise display detection and create default virtual/NDI slots.
    bool initialize();
    void shutdown();

    // ── Read access (thread-safe, returns copies) ────────────────

    /// Snapshot of all current outputs (physical + virtual + NDI).
    [[nodiscard]] std::vector<OutputDevice> outputs() const;

    /// Only connected outputs.
    [[nodiscard]] std::vector<OutputDevice> connectedOutputs() const;

    /// Number of connected outputs.
    [[nodiscard]] int connectedCount() const;

    /// Total number of outputs (including disconnected NDI slots).
    [[nodiscard]] int totalCount() const;

    /// For legacy compat.
    [[nodiscard]] int displayCount() const { return connectedCount(); }

    /// Find output by stable id, returns nullopt if not found.
    [[nodiscard]] std::optional<OutputDevice> outputById(const QString& id) const;

    /// Find output by list index.
    [[nodiscard]] std::optional<OutputDevice> outputAt(int index) const;

    // ── Mutators (thread-safe, emit outputsChanged) ──────────────

    /// Apply a custom resolution & refresh rate to an output.
    bool applyResolution(const QString& id, int width, int height, int hz);

    /// Rename an output.
    bool renameOutput(const QString& id, const QString& newName);

    /// Add a new virtual output.  Returns its id, or empty on failure.
    QString addVirtualOutput(const QString& name, int width = 1920, int height = 1080, int hz = 60);

    /// Remove a virtual output by id.  Cannot remove physical outputs.
    bool removeVirtualOutput(const QString& id);

    /// Add a new NDI output slot.
    QString addNDIOutput(const QString& name, int width = 1920, int height = 1080, int hz = 60);

    /// Remove an NDI output by id.
    bool removeNDIOutput(const QString& id);

signals:
    /// Emitted whenever the set of outputs changes (add, remove, hotplug, rename, resolution).
    void outputsChanged();

private slots:
    void onScreenAdded(QScreen* screen);
    void onScreenRemoved(QScreen* screen);
    void processHotPlug();

private:
    /// Build a stable ID for a physical screen from its native name.
    static QString stablePhysicalId(const QString& screenName);

    void scanPhysicalScreens();
    ConnectionKind guessConnectionKind(const QString& screenName) const;

    /// Save user-applied config for a physical screen (keyed by screen name).
    void cacheConfig(const QString& screenName, const ScreenConfig& cfg);

    /// Retrieve cached config for a screen, if any.
    std::optional<ScreenConfig> cachedConfig(const QString& screenName) const;

    mutable QMutex m_mutex;          // protects m_outputs
    std::vector<OutputDevice> m_outputs;
    int m_nextVirtualId = 0;
    int m_nextNdiId     = 0;
    bool m_initialized  = false;

    // ── Hot-plug debounce ────────────────────────────────────────
    QTimer m_hotplugTimer;

    // ── Persistent config cache (survives unplug/replug) ─────────
    // Key = QScreen::name() (e.g. "\\.\DISPLAY1", "HDMI-1")
    std::map<QString, ScreenConfig> m_configCache;
};

} // namespace display