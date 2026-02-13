#include "audio/audio_channel.h"
#include "core/logger.h"

#include <algorithm>
#include <cmath>

namespace audio {

// ── Construction ─────────────────────────────────────────────────

AudioChannel::AudioChannel(const QString& name, const QString& sourceId,
                           QObject* parent)
    : QObject(parent)
    , m_name(name)
    , m_sourceId(sourceId)
    , m_buffer(8192, kDefaultChannels) // ~170 ms at 48 kHz stereo
    , m_effectChain(AudioEffectChain::createDefault())
{
}

AudioChannel::~AudioChannel() = default;

// ── Identity ─────────────────────────────────────────────────────

QString AudioChannel::name() const {
    QMutexLocker lock(&m_nameMutex);
    return m_name;
}

void AudioChannel::setName(const QString& name) {
    {
        QMutexLocker lock(&m_nameMutex);
        if (m_name == name) return;
        m_name = name;
    }
    emit nameChanged(name);
}

// ── Volume ───────────────────────────────────────────────────────

void AudioChannel::setVolume(float linear) {
    const float clamped = std::clamp(linear, 0.0f, 1.0f);
    const float old = m_volume.exchange(clamped, std::memory_order_relaxed);
    if (std::abs(old - clamped) > 0.001f) {
        emit volumeChanged(clamped);
    }
}

void AudioChannel::setVolumePercent(int percent) {
    setVolume(static_cast<float>(std::clamp(percent, 0, 100)) / 100.0f);
}

// ── Pan ──────────────────────────────────────────────────────────

void AudioChannel::setPan(float pan) {
    const float clamped = std::clamp(pan, -1.0f, 1.0f);
    const float old = m_pan.exchange(clamped, std::memory_order_relaxed);
    if (std::abs(old - clamped) > 0.01f) {
        emit panChanged(clamped);
    }
}

// ── Mute / Solo ──────────────────────────────────────────────────

void AudioChannel::setMuted(bool muted) {
    const bool old = m_muted.exchange(muted, std::memory_order_relaxed);
    if (old != muted) {
        emit muteChanged(muted);
    }
}

void AudioChannel::setSolo(bool solo) {
    const bool old = m_solo.exchange(solo, std::memory_order_relaxed);
    if (old != solo) {
        emit soloChanged(solo);
    }
}

bool AudioChannel::isActive() const noexcept {
    // Muted → not active
    if (m_muted.load(std::memory_order_relaxed)) return false;

    // If any channel has solo, only solo'd channels are active
    if (m_anySoloActive.load(std::memory_order_relaxed)) {
        return m_solo.load(std::memory_order_relaxed);
    }

    return true;
}

// ── VU Metering ──────────────────────────────────────────────────

void AudioChannel::updateMetering(float rmsLeft, float rmsRight,
                                  float peakL, float peakR,
                                  double deltaTimeSec) {
    // Convert to dB
    const float rmsDbL = linearToDb(rmsLeft);
    const float rmsDbR = linearToDb(rmsRight);
    const float peakDbL = linearToDb(peakL);
    const float peakDbR = linearToDb(peakR);

    // Update RMS VU levels
    m_vuLeft.store(rmsDbL, std::memory_order_relaxed);
    m_vuRight.store(rmsDbR, std::memory_order_relaxed);

    // Peak hold with falloff
    const float dt = static_cast<float>(deltaTimeSec);

    // Left peak
    if (peakDbL >= m_peakLeftHeld) {
        m_peakLeftHeld = peakDbL;
        m_peakHoldLeftTimer = kPeakHoldTimeSec;
    } else {
        m_peakHoldLeftTimer -= dt;
        if (m_peakHoldLeftTimer <= 0.0f) {
            m_peakLeftHeld -= kVUFalloffDbPerSec * dt;
            m_peakLeftHeld = std::max(m_peakLeftHeld, kSilenceThresholdDb);
        }
    }
    m_peakLeft.store(m_peakLeftHeld, std::memory_order_relaxed);

    // Right peak
    if (peakDbR >= m_peakRightHeld) {
        m_peakRightHeld = peakDbR;
        m_peakHoldRightTimer = kPeakHoldTimeSec;
    } else {
        m_peakHoldRightTimer -= dt;
        if (m_peakHoldRightTimer <= 0.0f) {
            m_peakRightHeld -= kVUFalloffDbPerSec * dt;
            m_peakRightHeld = std::max(m_peakRightHeld, kSilenceThresholdDb);
        }
    }
    m_peakRight.store(m_peakRightHeld, std::memory_order_relaxed);

    // Clipping detection
    if (peakDbL > kClippingThresholdDb || peakDbR > kClippingThresholdDb) {
        m_clipping.store(true, std::memory_order_relaxed);
    }
}

} // namespace audio
