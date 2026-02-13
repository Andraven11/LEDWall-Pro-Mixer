#pragma once

#include <QObject>
#include <QString>
#include <QColor>
#include <QMutex>
#include <QThread>
#include <QHash>

#include <memory>
#include <vector>

namespace gpu { class GPUManager; struct PerformanceHints; }

namespace video {

class InputSource;
class FileInputSource;
class CaptureDeviceSource;
class ImageInputSource;
class AudioInputSource;
class ColorInputSource;
class TestPatternSource;
class CodecManager;
class CaptureDeviceManager;
class HWAccelManager;
class NDIManager;
struct CaptureDeviceInfo;
struct InputSourceMetrics;

/**
 * @brief Central orchestrator for all input sources.
 *
 * Manages the lifecycle of all input sources (file, capture, test pattern, etc.),
 * provides thread-safe access, and coordinates with CodecManager,
 * CaptureDeviceManager, and HWAccelManager.
 *
 * Features:
 * - Add/remove sources at runtime
 * - Thread-safe source access
 * - CodecManager integration (codec enumeration, HW accel)
 * - CaptureDeviceManager integration (device enumeration, hot-plug)
 * - HWAccelManager integration (GPU-accelerated decode)
 * - Device profiles (Blackmagic, Elgato, Roland, Focusrite, Behringer)
 * - Auto-restart on source error (resilience)
 * - Per-source metrics tracking
 *
 * Sources are owned by InputManager and destroyed on removal.
 */
class InputManager : public QObject {
    Q_OBJECT

public:
    explicit InputManager(QObject* parent = nullptr);
    ~InputManager() override;

    /// Initialize sub-managers (CodecManager, CaptureDeviceManager, HWAccelManager)
    bool initialize();

    /// Initialize with GPU manager for HW-accelerated decode
    bool initialize(gpu::GPUManager* gpuManager);

    /// Shutdown all sources and sub-managers
    void shutdown();

    [[nodiscard]] bool isInitialized() const noexcept { return m_initialized; }

    /// Override the default max input sources (from MemoryBudgetManager)
    void setMaxSources(int max);

    // ── Source management ────────────────────────────────────────
    /// Add a video file source. Returns the source ID, or empty on failure.
    QString addFileSource(const QString& filePath, const QString& displayName = {});

    /// Add a capture device source. Returns the source ID, or empty on failure.
    QString addCaptureSource(const QString& deviceName, const QString& displayName = {},
                             int width = 0, int height = 0, double fps = 0.0);

    /// Add an image source (JPG, PNG, BMP, GIF, etc.). Returns the source ID, or empty on failure.
    QString addImageSource(const QString& filePath, const QString& displayName = {});

    /// Add an audio-only source (MP3, WAV, FLAC, etc.). Returns the source ID, or empty on failure.
    QString addAudioSource(const QString& filePath, const QString& displayName = {});

    /// Add a solid color source. Returns the source ID.
    QString addColorSource(const QColor& color, const QString& displayName = {},
                           int width = 1920, int height = 1080);

    /// Add a test pattern source. Returns the source ID.
    QString addTestPatternSource(int pattern = 0, const QString& displayName = {},
                                 int width = 1920, int height = 1080);

    /// Add an NDI network source. Returns the source ID, or empty on failure.
    /// Requires NDIManager to have been set via setNDIManager().
    QString addNDISource(const QString& sourceName, const QString& sourceUrl = {},
                         const QString& displayName = {});

    /// Set the NDI manager for creating NDI sources.
    void setNDIManager(NDIManager* ndiManager);

    /// Remove a source by ID
    void removeSource(const QString& id);

    /// Get a source by ID (thread-safe — returns raw pointer, valid while InputManager alive)
    [[nodiscard]] InputSource* source(const QString& id) const;

    /// Get all source IDs
    [[nodiscard]] QStringList sourceIds() const;

    /// Number of active sources
    [[nodiscard]] int sourceCount() const;

    // ── Sub-managers ─────────────────────────────────────────────
    [[nodiscard]] CodecManager* codecManager() const { return m_codecManager.get(); }
    [[nodiscard]] CaptureDeviceManager* captureDeviceManager() const { return m_captureDeviceMgr.get(); }
    [[nodiscard]] HWAccelManager* hwAccelManager() const { return m_hwAccelMgr.get(); }

    // ── Codec operations ─────────────────────────────────────────
    /// Trigger a codec re-scan (for "Update Codecs" button)
    void rescanCodecs();

    /// Get available capture devices
    [[nodiscard]] QVector<CaptureDeviceInfo> availableCaptureDevices() const;

signals:
    /// Emitted when a source is added
    void sourceAdded(const QString& id, const QString& name);

    /// Emitted when a source is removed
    void sourceRemoved(const QString& id);

    /// Emitted when a source encounters an error
    void sourceError(const QString& id, const QString& message);

    /// Emitted when a source starts streaming its first frame
    void sourceReady(const QString& id);

    /// Emitted when the codec report is updated
    void codecsUpdated();

    /// Emitted when capture devices change
    void captureDevicesChanged();

private slots:
    void onSourceStateChanged();
    void onSourceError(const QString& message);
    void onSourceFirstFrame();
    void onCaptureDevicesChanged();

private:
    QString generateSourceId();
    bool isAtSourceLimit() const;

    static constexpr int kDefaultMaxSources = 32;
    int m_maxSources = kDefaultMaxSources;
    mutable QMutex m_mutex;
    QHash<QString, std::shared_ptr<InputSource>> m_sources;
    std::unique_ptr<CodecManager> m_codecManager;
    std::unique_ptr<CaptureDeviceManager> m_captureDeviceMgr;
    std::unique_ptr<HWAccelManager> m_hwAccelMgr;
    gpu::GPUManager* m_gpuManager = nullptr;  ///< Not owned
    NDIManager* m_ndiManager = nullptr;        ///< Not owned

    int m_nextId = 1;
    bool m_initialized = false;
};

} // namespace video
