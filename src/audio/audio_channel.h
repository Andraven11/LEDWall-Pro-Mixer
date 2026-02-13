#pragma once

#include "audio/audio_types.h"
#include "audio/audio_buffer.h"
#include "audio/audio_effect_chain.h"

#include <QObject>
#include <QString>
#include <QMutex>

#include <atomic>
#include <memory>

namespace audio {

/**
 * @brief A single audio channel in the mixer — represents one input source's audio.
 *
 * Each AudioChannel has:
 * - A ring buffer receiving PCM data from a decoder/source
 * - Volume control (0.0–1.0 linear, displayed as 0–100%)
 * - Pan control (-1.0 left, 0.0 center, +1.0 right)
 * - Mute and Solo flags
 * - Real-time VU metering (RMS + peak per channel)
 *
 * The AudioMixer reads from each channel's buffer and mixes them together.
 * VU metering is computed during the mix process for zero-copy efficiency.
 *
 * Thread safety:
 * - The AudioBuffer is SPSC (decoder writes, mixer reads)
 * - Volume/pan/mute/solo use atomics for lock-free access from UI thread
 * - VU levels use atomics (mixer writes, UI reads)
 */
class AudioChannel : public QObject {
    Q_OBJECT

public:
    explicit AudioChannel(const QString& name, const QString& sourceId,
                          QObject* parent = nullptr);
    ~AudioChannel() override;

    // ── Identity ─────────────────────────────────────────────────

    [[nodiscard]] QString name() const;
    void setName(const QString& name);

    [[nodiscard]] QString sourceId() const { return m_sourceId; }

    // ── Audio buffer (SPSC) ──────────────────────────────────────

    /// Get the ring buffer for this channel (decoder writes into it)
    [[nodiscard]] AudioBuffer& buffer() { return m_buffer; }
    [[nodiscard]] const AudioBuffer& buffer() const { return m_buffer; }

    // ── Volume ───────────────────────────────────────────────────

    /// Volume gain in linear [0.0, 1.0]. Default = 0.8 (≈ -2 dB)
    [[nodiscard]] float volume() const noexcept { return m_volume.load(std::memory_order_relaxed); }
    void setVolume(float linear);

    /// Volume in dB [-96, 0]
    [[nodiscard]] float volumeDb() const noexcept { return linearToDb(volume()); }

    /// Volume as percentage [0, 100]
    [[nodiscard]] int volumePercent() const noexcept { return static_cast<int>(volume() * 100.0f + 0.5f); }
    void setVolumePercent(int percent);

    // ── Pan ──────────────────────────────────────────────────────

    /// Pan position: -1.0 = full left, 0.0 = center, +1.0 = full right
    [[nodiscard]] float pan() const noexcept { return m_pan.load(std::memory_order_relaxed); }
    void setPan(float pan);

    // ── Mute / Solo ──────────────────────────────────────────────

    [[nodiscard]] bool isMuted() const noexcept { return m_muted.load(std::memory_order_relaxed); }
    void setMuted(bool muted);

    [[nodiscard]] bool isSolo() const noexcept { return m_solo.load(std::memory_order_relaxed); }
    void setSolo(bool solo);

    /// Whether this channel is effectively producing audio.
    /// Takes into account mute and global solo state.
    [[nodiscard]] bool isActive() const noexcept;

    /// Called by the mixer to inform this channel whether any channel has solo enabled
    void setAnySoloActive(bool anySolo) { m_anySoloActive.store(anySolo, std::memory_order_relaxed); }

    // ── Effect Chain ─────────────────────────────────────────────

    /// Get the per-channel audio effect chain (EQ, Compressor, Limiter, Delay)
    [[nodiscard]] AudioEffectChain* effectChain() { return m_effectChain.get(); }
    [[nodiscard]] const AudioEffectChain* effectChain() const { return m_effectChain.get(); }

    // ── VU Metering ──────────────────────────────────────────────

    /// RMS level in dB per channel (updated by mixer during mix)
    [[nodiscard]] float vuLevelLeft() const noexcept { return m_vuLeft.load(std::memory_order_relaxed); }
    [[nodiscard]] float vuLevelRight() const noexcept { return m_vuRight.load(std::memory_order_relaxed); }

    /// Peak level in dB per channel (with hold/falloff)
    [[nodiscard]] float peakLevelLeft() const noexcept { return m_peakLeft.load(std::memory_order_relaxed); }
    [[nodiscard]] float peakLevelRight() const noexcept { return m_peakRight.load(std::memory_order_relaxed); }

    /// Whether clipping has been detected since last reset
    [[nodiscard]] bool isClipping() const noexcept { return m_clipping.load(std::memory_order_relaxed); }
    void resetClipping() { m_clipping.store(false, std::memory_order_relaxed); }

    /// Update VU/peak levels (called by the mixer after mixing this channel)
    void updateMetering(float rmsLeft, float rmsRight, float peakL, float peakR,
                        double deltaTimeSec);

signals:
    void volumeChanged(float linear);
    void panChanged(float pan);
    void muteChanged(bool muted);
    void soloChanged(bool solo);
    void nameChanged(const QString& name);

private:
    QString     m_name;
    QString     m_sourceId;
    AudioBuffer m_buffer;
    std::unique_ptr<AudioEffectChain> m_effectChain;

    // Controls (atomic — UI writes, mixer reads)
    std::atomic<float> m_volume{0.8f};
    std::atomic<float> m_pan{0.0f};
    std::atomic<bool>  m_muted{false};
    std::atomic<bool>  m_solo{false};
    std::atomic<bool>  m_anySoloActive{false};

    // Metering (atomic — mixer writes, UI reads)
    std::atomic<float> m_vuLeft{kSilenceThresholdDb};
    std::atomic<float> m_vuRight{kSilenceThresholdDb};
    std::atomic<float> m_peakLeft{kSilenceThresholdDb};
    std::atomic<float> m_peakRight{kSilenceThresholdDb};
    std::atomic<bool>  m_clipping{false};

    // Peak hold timing
    float m_peakHoldLeftTimer  = 0.0f;
    float m_peakHoldRightTimer = 0.0f;
    float m_peakLeftHeld  = kSilenceThresholdDb;
    float m_peakRightHeld = kSilenceThresholdDb;

    mutable QMutex m_nameMutex;
};

} // namespace audio
