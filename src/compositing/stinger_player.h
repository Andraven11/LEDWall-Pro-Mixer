#pragma once

#include <QObject>
#include <QString>
#include <QElapsedTimer>

#include <memory>

#include "video/video_frame.h"

namespace video { class VideoDecoder; class HWAccelManager; }

namespace compositing {

/**
 * @brief Plays a stinger video overlay during a Stinger transition.
 *
 * A "stinger" is a short video clip (typically with an alpha channel)
 * used as a transition effect. It is composited on top of the blended
 * PVW/PGM output while the transition runs.
 *
 * The StingerPlayer decodes the stinger file frame-by-frame using the
 * existing VideoDecoder infrastructure. A configurable "cut point"
 * (normalised 0…1 along the stinger's duration) defines the moment
 * at which the PVW → PGM swap should take place — usually where the
 * stinger animation fully obscures the frame.
 *
 * Lifecycle:
 *   setFilePath() → load() → start() → [tick() each render frame] → finished()
 *
 * Ownership: the player owns its VideoDecoder instance.
 */
class StingerPlayer : public QObject {
    Q_OBJECT

public:
    explicit StingerPlayer(QObject* parent = nullptr);
    ~StingerPlayer() override;

    // ── Configuration ────────────────────────────────────────────

    /// Set the path to the stinger video file (with alpha channel).
    void setFilePath(const QString& path);
    [[nodiscard]] QString filePath() const noexcept { return m_filePath; }

    /// Set the HW accel manager for GPU-accelerated decode (optional).
    void setHWAccelManager(video::HWAccelManager* mgr);

    /// Set the normalised cut point [0,1] where PVW→PGM swap should occur.
    void setCutPoint(float point);
    [[nodiscard]] float cutPoint() const noexcept { return m_cutPoint; }

    // ── Playback ─────────────────────────────────────────────────

    /// Pre-load the stinger file (open decoder, read stream info).
    /// Returns true on success.
    bool load();

    /// Start stinger playback from the beginning.
    void start();

    /// Stop and reset (call when transition is cancelled or done).
    void stop();

    /**
     * @brief Advance playback by one render tick.
     *
     * Decodes the next frame from the stinger video. Tracks elapsed
     * time against the stinger duration to compute progress. Emits
     * cutPointReached() once progress passes the cut point, and
     * finished() when playback ends.
     *
     * @return The current stinger frame (owning copy). Invalid if
     *         playback has not started or has finished.
     */
    video::OwnedVideoFrame tick();

    // ── State queries ────────────────────────────────────────────

    /// Whether the stinger file is loaded and ready.
    [[nodiscard]] bool isLoaded() const noexcept { return m_loaded; }

    /// Whether playback is currently running.
    [[nodiscard]] bool isPlaying() const noexcept { return m_playing; }

    /// Current normalised progress [0,1] through the stinger video.
    [[nodiscard]] float progress() const noexcept { return m_progress; }

    /// Whether progress has passed the cut point.
    [[nodiscard]] bool hasReachedCutPoint() const noexcept { return m_cutPointReached; }

    /// Stinger video width/height (valid after load()).
    [[nodiscard]] int width()  const noexcept { return m_width; }
    [[nodiscard]] int height() const noexcept { return m_height; }

    /// Duration of the stinger in seconds.
    [[nodiscard]] double durationSec() const noexcept { return m_durationSec; }

    /// Whether the stinger video has an alpha channel.
    [[nodiscard]] bool hasAlpha() const noexcept { return m_hasAlpha; }

signals:
    /// A new stinger frame has been decoded.
    void frameReady(const video::VideoFrame& frame);

    /// Progress crossed the cut point — time to swap PVW ↔ PGM.
    void cutPointReached();

    /// Stinger playback has finished (reached end of file).
    void finished();

    /// An error occurred during load or playback.
    void errorOccurred(const QString& message);

private:
    void reset();
    static bool detectAlpha(video::PixelFormat fmt);

    // Configuration
    QString  m_filePath;
    float    m_cutPoint = 0.5f;

    // Decoder
    std::unique_ptr<video::VideoDecoder> m_decoder;
    video::HWAccelManager*               m_hwAccelMgr = nullptr;

    // State
    bool     m_loaded          = false;
    bool     m_playing         = false;
    bool     m_cutPointReached = false;
    float    m_progress        = 0.0f;

    // Stream info (cached from decoder)
    int      m_width       = 0;
    int      m_height      = 0;
    double   m_durationSec = 0.0;
    double   m_fps         = 0.0;
    bool     m_hasAlpha    = false;

    // Timing
    QElapsedTimer m_playbackTimer;
    double   m_nextFrameTimeSec = 0.0;  ///< Wall-clock time of next frame decode
};

} // namespace compositing
