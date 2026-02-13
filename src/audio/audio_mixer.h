#pragma once

#include "audio/audio_types.h"

#include <QObject>
#include <QString>
#include <QStringList>
#include <QMutex>
#include <QJsonObject>

#include <atomic>
#include <memory>
#include <vector>

namespace audio {

class AudioChannel;
class AudioBackend;
class AudioSync;

/**
 * @brief Multi-channel audio mixer with master output bus.
 *
 * Architecture:
 * ┌──────────┐
 * │ Channel 1│──┐
 * │ (vol/pan)│  │
 * ├──────────┤  │    ┌─────────────┐    ┌──────────────┐
 * │ Channel 2│──┼───→│ Mix Engine   │───→│ AudioBackend │───→ 🔊
 * │ (vol/pan)│  │    │ (sum+master) │    │ (WASAPI)     │
 * ├──────────┤  │    └─────────────┘    └──────────────┘
 * │ Channel N│──┘
 * │ (vol/pan)│
 * └──────────┘
 *
 * Features:
 * - Per-channel: volume, pan (constant-power), mute, solo
 * - Master bus: master volume, master mute
 * - Real-time VU metering: RMS + peak + clipping per channel + master
 * - Audio follows video: auto-adjusts channel levels during transitions
 * - Resampling support (via libswresample integration point)
 *
 * Lifecycle:
 *   initialize() → addChannel() → start() → [mixing loop] → stop() → shutdown()
 */
class AudioMixer : public QObject {
    Q_OBJECT

public:
    explicit AudioMixer(QObject* parent = nullptr);
    ~AudioMixer() override;

    // ── Initialize / Shutdown ────────────────────────────────────

    bool initialize();
    void shutdown();
    [[nodiscard]] bool isInitialized() const noexcept { return m_initialized; }

    // ── Channel management ───────────────────────────────────────

    /// Add an audio channel for an input source
    AudioChannel* addChannel(const QString& name, const QString& sourceId);

    /// Remove a channel by source ID
    bool removeChannel(const QString& sourceId);

    /// Get channel by source ID
    [[nodiscard]] AudioChannel* channel(const QString& sourceId) const;

    /// Get all channels
    [[nodiscard]] std::vector<AudioChannel*> channels() const;

    /// Number of channels
    [[nodiscard]] int channelCount() const;

    // ── Master bus ───────────────────────────────────────────────

    /// Master volume (linear 0.0–1.0). Default = 1.0
    [[nodiscard]] float masterVolume() const noexcept { return m_masterVolume.load(std::memory_order_relaxed); }
    void setMasterVolume(float linear);

    /// Master volume as percentage [0–100]
    [[nodiscard]] int masterVolumePercent() const noexcept;
    void setMasterVolumePercent(int percent);

    /// Master mute
    [[nodiscard]] bool isMasterMuted() const noexcept { return m_masterMuted.load(std::memory_order_relaxed); }
    void setMasterMuted(bool muted);

    /// Master VU levels
    [[nodiscard]] float masterVuLeft() const noexcept { return m_masterVuLeft.load(std::memory_order_relaxed); }
    [[nodiscard]] float masterVuRight() const noexcept { return m_masterVuRight.load(std::memory_order_relaxed); }
    [[nodiscard]] float masterPeakLeft() const noexcept { return m_masterPeakLeft.load(std::memory_order_relaxed); }
    [[nodiscard]] float masterPeakRight() const noexcept { return m_masterPeakRight.load(std::memory_order_relaxed); }
    [[nodiscard]] bool isMasterClipping() const noexcept { return m_masterClipping.load(std::memory_order_relaxed); }
    void resetMasterClipping() { m_masterClipping.store(false, std::memory_order_relaxed); }

    // ── Audio follows video ──────────────────────────────────────

    /// Enable/disable "audio follows video" — during transitions,
    /// cross-fades audio between PVW and PGM scenes
    void setAudioFollowsVideo(bool enabled);
    [[nodiscard]] bool audioFollowsVideo() const noexcept { return m_afv.load(std::memory_order_relaxed); }

    /// Set the transition progress for AFV (0.0 = PGM, 1.0 = PVW)
    void setTransitionProgress(float progress);

    /// Set which source IDs belong to PGM and PVW scenes
    void setProgramSources(const QStringList& sourceIds);
    void setPreviewSources(const QStringList& sourceIds);

    // ── Backend access ───────────────────────────────────────────

    [[nodiscard]] AudioBackend* backend() const { return m_backend.get(); }

    // ── Playback control ─────────────────────────────────────────

    bool start();
    void stop();
    [[nodiscard]] bool isPlaying() const;

    // ── Format ───────────────────────────────────────────────────

    [[nodiscard]] AudioFormat outputFormat() const noexcept { return m_outputFormat; }
    void setOutputFormat(const AudioFormat& format);

    // ── Serialization ────────────────────────────────────────────

    [[nodiscard]] QJsonObject toJson() const;
    bool fromJson(const QJsonObject& json);

signals:
    void channelAdded(const QString& sourceId, const QString& name);
    void channelRemoved(const QString& sourceId);
    void masterVolumeChanged(float linear);
    void masterMuteChanged(bool muted);
    void meteringUpdated();  ///< Emitted per mix cycle for UI refresh

private:
    /// Called by AudioBackend's render callback — mixes all channels
    void renderCallback(float* dest, int frames, int channels);

    /// Update solo state across all channels
    void updateSoloState();

    // Subsystems
    std::unique_ptr<AudioBackend>              m_backend;
    AudioFormat                                m_outputFormat;

    // Channels
    std::vector<std::unique_ptr<AudioChannel>> m_channels;
    mutable QMutex                             m_channelMutex;

    // Master bus
    std::atomic<float> m_masterVolume{1.0f};
    std::atomic<bool>  m_masterMuted{false};

    // Master metering
    std::atomic<float> m_masterVuLeft{kSilenceThresholdDb};
    std::atomic<float> m_masterVuRight{kSilenceThresholdDb};
    std::atomic<float> m_masterPeakLeft{kSilenceThresholdDb};
    std::atomic<float> m_masterPeakRight{kSilenceThresholdDb};
    std::atomic<bool>  m_masterClipping{false};

    // Peak hold for master
    float m_masterPeakLeftHeld  = kSilenceThresholdDb;
    float m_masterPeakRightHeld = kSilenceThresholdDb;
    float m_masterPeakHoldLTimer = 0.0f;
    float m_masterPeakHoldRTimer = 0.0f;

    // Audio follows video
    std::atomic<bool>  m_afv{true};
    std::atomic<float> m_transitionProgress{0.0f};
    QStringList        m_pgmSources;
    QStringList        m_pvwSources;
    mutable QMutex     m_afvMutex;

    // Mix buffer (reused per render call)
    std::vector<float> m_channelBuffer;

    // Timing
    int64_t m_lastMixTimeNs = 0;

    bool m_initialized = false;
};

} // namespace audio
