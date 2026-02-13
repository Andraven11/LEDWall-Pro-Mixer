#pragma once

#include <QObject>
#include <QMutex>

#include <atomic>
#include <cstdint>

namespace audio {

/**
 * @brief Audio/Video synchronization engine.
 *
 * Monitors the relationship between audio playback position and video
 * presentation timestamps. Detects drift and computes corrections to
 * keep audio and video in sync.
 *
 * Strategy:
 * - Maintains a running estimate of the A/V offset (audio_pts - video_pts)
 * - If drift exceeds a threshold, applies a correction:
 *   • Small drift (<50ms): adjust audio playback speed slightly (±2%)
 *   • Medium drift (50–200ms): skip or insert silence frames
 *   • Large drift (>200ms): hard resync (seek audio to video position)
 *
 * The audio mixer uses the correction factor to adjust the resampling rate,
 * effectively speeding up or slowing down audio playback to match video.
 *
 * Usage:
 *   // Each frame:
 *   sync.updateVideoPts(videoPts);
 *   sync.updateAudioPts(audioPts);
 *   float speedFactor = sync.correctionFactor(); // apply to resampler
 */
class AudioSync : public QObject {
    Q_OBJECT

public:
    /// Sync correction method
    enum class CorrectionMode {
        None,           ///< No correction (free-running)
        SpeedAdjust,    ///< Adjust audio playback speed
        FrameSkip,      ///< Drop/duplicate audio samples
        HardResync,     ///< Seek audio to video position
    };

    explicit AudioSync(QObject* parent = nullptr);
    ~AudioSync() override;

    // ── Configuration ────────────────────────────────────────────

    /// Enable/disable A/V sync
    void setEnabled(bool enabled);
    [[nodiscard]] bool isEnabled() const noexcept { return m_enabled.load(std::memory_order_relaxed); }

    /// Set the lip-sync compensation offset (manual trim, in ms)
    void setLipSyncOffsetMs(double offsetMs);
    [[nodiscard]] double lipSyncOffsetMs() const noexcept;

    /// Maximum allowed drift before hard resync (ms)
    void setMaxDriftMs(double ms);
    [[nodiscard]] double maxDriftMs() const noexcept;

    // ── Timestamp updates ────────────────────────────────────────

    /// Update the current video presentation timestamp (seconds)
    void updateVideoPts(double pts);

    /// Update the current audio playback timestamp (seconds)
    void updateAudioPts(double pts);

    // ── Sync status ──────────────────────────────────────────────

    /// Current A/V drift in milliseconds (audio - video).
    /// Positive = audio ahead, Negative = audio behind.
    [[nodiscard]] double currentDriftMs() const noexcept;

    /// Whether sync is currently locked (drift within tolerance)
    [[nodiscard]] bool isSyncLocked() const noexcept;

    /// Current correction mode being applied
    [[nodiscard]] CorrectionMode currentCorrectionMode() const noexcept;

    /**
     * @brief Get the audio speed correction factor.
     *
     * 1.0 = no correction (normal speed)
     * >1.0 = speed up audio (audio is behind video)
     * <1.0 = slow down audio (audio is ahead of video)
     *
     * Typical range: [0.98, 1.02] for smooth speed adjustment.
     */
    [[nodiscard]] float correctionFactor() const noexcept;

    /// Total number of hard resyncs performed
    [[nodiscard]] int64_t resyncCount() const noexcept { return m_resyncCount.load(std::memory_order_relaxed); }

    /// Reset sync state (call when seeking or switching sources)
    void reset();

signals:
    /// Emitted when sync locks or unlocks
    void syncStateChanged(bool locked);

    /// Emitted when a hard resync is triggered
    void hardResyncTriggered(double driftMs);

    /// Emitted periodically with current drift
    void driftUpdated(double driftMs);

    /// Emitted during FrameSkip mode: +N = duplicate N samples, -N = skip N samples
    void frameSkipRequested(int sampleAdjust);

private:
    void computeCorrection();

    // Configuration
    std::atomic<bool>   m_enabled{true};
    std::atomic<double> m_lipSyncOffsetMs{0.0};  ///< Manual lip-sync trim
    std::atomic<double> m_maxDriftMs{200.0};     ///< Hard resync threshold

    // Timestamps (seconds)
    std::atomic<double> m_videoPts{0.0};
    std::atomic<double> m_audioPts{0.0};

    // Drift measurement
    std::atomic<double> m_currentDriftMs{0.0};
    std::atomic<bool>   m_syncLocked{true};

    // Correction
    std::atomic<float>  m_correctionFactor{1.0f};
    std::atomic<CorrectionMode> m_correctionMode{CorrectionMode::None};

    // Statistics
    std::atomic<int64_t> m_resyncCount{0};

    // Drift history for smoothing
    static constexpr int kDriftHistorySize = 16;
    double m_driftHistory[kDriftHistorySize]{};
    int    m_driftHistoryIdx = 0;
    int    m_driftHistorySamples = 0;

    // Thresholds (ms)
    static constexpr double kSyncLockThresholdMs  = 5.0;    ///< Drift < 5ms = locked
    static constexpr double kSpeedAdjustThresholdMs = 20.0;  ///< 20–50ms = speed adjust
    static constexpr double kFrameSkipThresholdMs   = 50.0;  ///< 50–200ms = frame skip
    static constexpr double kMaxSpeedAdjust = 0.02;          ///< ±2% speed range

    mutable QMutex m_mutex;
};

} // namespace audio
