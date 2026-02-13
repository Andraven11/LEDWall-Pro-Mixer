#pragma once

#include <QObject>
#include <QString>
#include <QImage>
#include <QMutex>

#include <atomic>
#include <memory>
#include <functional>

#include "video/video_frame.h"

namespace video {

/// Lifecycle states for an input source
enum class InputSourceState {
    Created,       ///< Constructed but not yet opened
    Opening,       ///< Async open in progress
    Ready,         ///< Open and waiting to stream
    Streaming,     ///< Actively producing frames
    Paused,        ///< Temporarily paused
    Stopped,       ///< Gracefully stopped
    Error,         ///< Unrecoverable error
    Closed,        ///< Released all resources
};

/// Type of input source
enum class InputSourceType {
    VideoFile,        ///< File-based video (any codec)
    CaptureDevice,    ///< USB / PCIe capture card (live)
    Image,            ///< Static image (JPG, PNG, BMP, GIF, TIFF, WebP, TGA, SVG, etc.)
    AudioFile,        ///< Audio-only file (MP3, WAV, FLAC, AAC, OGG, OPUS, etc.)
    PDF,              ///< PDF document (rendered as image pages)
    TestPattern,      ///< Generated test pattern (SMPTE bars, grid, gradient)
    Color,            ///< Solid color source
    NDI,              ///< NDI network input (future)
    DeckLink,         ///< Blackmagic DeckLink SDI/HDMI capture (Phase 26)
    AJA,              ///< AJA Corvid/Kona NTV2 capture (Phase 26)
};

/// Hardware decode acceleration method
enum class HWAccelMethod {
    None,       ///< Software decode
    DXVA2,      ///< DirectX Video Acceleration 2
    D3D11VA,    ///< Direct3D 11 Video Acceleration
    CUDA,       ///< NVIDIA CUDA
    QSV,        ///< Intel Quick Sync Video
    Vulkan,     ///< Vulkan Video decode
    Auto,       ///< Let FFmpeg pick the best
};

/// Performance metrics for a single input source
struct InputSourceMetrics {
    double fps           = 0.0;   ///< Actual frames per second delivered
    double latencyMs     = 0.0;   ///< Current frame latency in milliseconds
    int64_t totalFrames  = 0;     ///< Total frames delivered since start
    int64_t droppedFrames = 0;    ///< Frames dropped due to backpressure
    double bitrateMbps   = 0.0;   ///< Current bitrate in Mbps (files only)
    QString codecName;            ///< Active codec name
    bool hwAccelActive   = false; ///< Whether HW decode is active
};

/**
 * @brief Abstract base class for all input sources.
 *
 * Defines the lifecycle, frame delivery, and metrics interface that all
 * input types must implement. Sources run their decode loop on a dedicated
 * thread managed by InputManager.
 *
 * Lifecycle: Created → Opening → Ready → Streaming → Stopped → Closed
 *                                   ↕ Paused              → Error
 */
class InputSource : public QObject {
    Q_OBJECT

public:
    explicit InputSource(InputSourceType type, QObject* parent = nullptr);
    ~InputSource() override;

    // ── Identity ─────────────────────────────────────────────────
    [[nodiscard]] QString id() const noexcept { return m_id; }
    void setId(const QString& id) { m_id = id; }

    [[nodiscard]] QString name() const noexcept { return m_name; }
    void setName(const QString& name) { m_name = name; }

    [[nodiscard]] InputSourceType type() const noexcept { return m_type; }
    [[nodiscard]] InputSourceState state() const noexcept { return m_state.load(); }

    // ── Lifecycle (must be implemented by subclasses) ────────────
    virtual bool open() = 0;
    virtual void close() = 0;
    virtual bool start() = 0;
    virtual void stop() = 0;
    virtual void pause();
    virtual void resume();

    // ── Frame production ─────────────────────────────────────────
    /// Decode/capture the next frame. Called by InputManager on decode thread.
    /// Returns an invalid frame on EOF / error / no data yet.
    [[nodiscard]] virtual VideoFrame nextFrame() = 0;

    /// Whether this source loops at end-of-stream (files yes, capture no)
    [[nodiscard]] virtual bool isLooping() const { return false; }
    virtual void setLooping(bool /*loop*/) {}

    // ── Seek (file sources only) ─────────────────────────────────
    [[nodiscard]] virtual bool canSeek() const { return false; }
    virtual bool seekTo(double /*seconds*/) { return false; }

    // ── Stream info ──────────────────────────────────────────────
    [[nodiscard]] virtual int width() const = 0;
    [[nodiscard]] virtual int height() const = 0;
    [[nodiscard]] virtual double fps() const = 0;
    [[nodiscard]] virtual double durationSeconds() const { return 0.0; }
    [[nodiscard]] virtual QString codecName() const { return {}; }
    [[nodiscard]] virtual bool isLive() const { return false; }

    // ── Metrics ──────────────────────────────────────────────────
    [[nodiscard]] InputSourceMetrics metrics() const;
    void resetMetrics();

    // ── Thumbnail ────────────────────────────────────────────────
    [[nodiscard]] virtual QImage thumbnail() const { return m_thumbnail; }

    // ── Type helpers ─────────────────────────────────────────────
    static QString typeToString(InputSourceType type);
    static QString stateToString(InputSourceState state);

signals:
    void stateChanged(InputSourceState newState);
    void errorOccurred(const QString& message);
    void firstFrameReady();
    void endOfStream();
    void metricsUpdated(const InputSourceMetrics& metrics);

protected:
    void setState(InputSourceState s);
    void reportError(const QString& message);

    /// Called by subclasses after each frame for metrics tracking
    void recordFrameDelivered();
    void recordFrameDropped();

    InputSourceType m_type;
    QString m_id;
    QString m_name;
    std::atomic<InputSourceState> m_state{InputSourceState::Created};
    QImage m_thumbnail;

    // Metrics (thread-safe via atomic + mutex)
    mutable QMutex m_metricsMutex;
    InputSourceMetrics m_metrics;
    qint64 m_metricsStartTimeMs = 0;
    qint64 m_lastFrameTimeMs = 0;
    std::atomic<bool> m_firstFrameDelivered{false};
};

} // namespace video
