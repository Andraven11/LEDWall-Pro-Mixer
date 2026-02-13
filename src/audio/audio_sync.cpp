#include "audio/audio_sync.h"
#include "core/logger.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace audio {

// ── Construction ─────────────────────────────────────────────────

AudioSync::AudioSync(QObject* parent)
    : QObject(parent)
{
    std::memset(m_driftHistory, 0, sizeof(m_driftHistory));
}

AudioSync::~AudioSync() = default;

// ── Configuration ────────────────────────────────────────────────

void AudioSync::setEnabled(bool enabled) {
    m_enabled.store(enabled, std::memory_order_relaxed);
    if (!enabled) {
        m_correctionFactor.store(1.0f, std::memory_order_relaxed);
        m_correctionMode.store(CorrectionMode::None, std::memory_order_relaxed);
    }
}

void AudioSync::setLipSyncOffsetMs(double offsetMs) {
    m_lipSyncOffsetMs.store(offsetMs, std::memory_order_relaxed);
    core::Logger::info(QStringLiteral("AudioSync: lip-sync offset set to %1 ms").arg(offsetMs, 0, 'f', 1));
}

double AudioSync::lipSyncOffsetMs() const noexcept {
    return m_lipSyncOffsetMs.load(std::memory_order_relaxed);
}

void AudioSync::setMaxDriftMs(double ms) {
    m_maxDriftMs.store(std::max(50.0, ms), std::memory_order_relaxed);
}

double AudioSync::maxDriftMs() const noexcept {
    return m_maxDriftMs.load(std::memory_order_relaxed);
}

// ── Timestamp updates ────────────────────────────────────────────

void AudioSync::updateVideoPts(double pts) {
    m_videoPts.store(pts, std::memory_order_release);
    computeCorrection();
}

void AudioSync::updateAudioPts(double pts) {
    m_audioPts.store(pts, std::memory_order_release);
    computeCorrection();
}

// ── Sync status ──────────────────────────────────────────────────

double AudioSync::currentDriftMs() const noexcept {
    return m_currentDriftMs.load(std::memory_order_relaxed);
}

bool AudioSync::isSyncLocked() const noexcept {
    return m_syncLocked.load(std::memory_order_relaxed);
}

AudioSync::CorrectionMode AudioSync::currentCorrectionMode() const noexcept {
    return m_correctionMode.load(std::memory_order_relaxed);
}

float AudioSync::correctionFactor() const noexcept {
    return m_correctionFactor.load(std::memory_order_relaxed);
}

void AudioSync::reset() {
    QMutexLocker lock(&m_mutex);

    m_videoPts.store(0.0, std::memory_order_relaxed);
    m_audioPts.store(0.0, std::memory_order_relaxed);
    m_currentDriftMs.store(0.0, std::memory_order_relaxed);
    m_syncLocked.store(true, std::memory_order_relaxed);
    m_correctionFactor.store(1.0f, std::memory_order_relaxed);
    m_correctionMode.store(CorrectionMode::None, std::memory_order_relaxed);

    std::memset(m_driftHistory, 0, sizeof(m_driftHistory));
    m_driftHistoryIdx = 0;
    m_driftHistorySamples = 0;

    core::Logger::info("AudioSync: reset");
}

// ── Internal ─────────────────────────────────────────────────────

void AudioSync::computeCorrection() {
    if (!m_enabled.load(std::memory_order_relaxed)) return;

    const double aPts = m_audioPts.load(std::memory_order_acquire);
    const double vPts = m_videoPts.load(std::memory_order_acquire);

    // Raw drift: positive = audio ahead, negative = audio behind
    const double rawDriftMs = (aPts - vPts) * 1000.0 - m_lipSyncOffsetMs.load(std::memory_order_relaxed);

    // Add to drift history for smoothing + compute smoothed drift (moving average)
    double smoothedDrift = 0.0;
    {
        QMutexLocker lock(&m_mutex);
        m_driftHistory[m_driftHistoryIdx] = rawDriftMs;
        m_driftHistoryIdx = (m_driftHistoryIdx + 1) % kDriftHistorySize;
        m_driftHistorySamples = std::min(m_driftHistorySamples + 1, kDriftHistorySize);

        if (m_driftHistorySamples > 0) {
            for (int i = 0; i < m_driftHistorySamples; ++i) {
                smoothedDrift += m_driftHistory[i];
            }
            smoothedDrift /= m_driftHistorySamples;
        }
    }

    m_currentDriftMs.store(smoothedDrift, std::memory_order_relaxed);

    const double absDrift = std::abs(smoothedDrift);
    const bool wasLocked = m_syncLocked.load(std::memory_order_relaxed);

    if (absDrift < kSyncLockThresholdMs) {
        // Sync is locked — no correction needed
        m_correctionFactor.store(1.0f, std::memory_order_relaxed);
        m_correctionMode.store(CorrectionMode::None, std::memory_order_relaxed);

        if (!wasLocked) {
            m_syncLocked.store(true, std::memory_order_relaxed);
            emit syncStateChanged(true);
        }
    } else if (absDrift < kFrameSkipThresholdMs) {
        // Moderate drift — apply speed adjustment
        // Map drift to speed correction: more drift = stronger correction
        // Positive drift (audio ahead) → slow down (factor < 1)
        // Negative drift (audio behind) → speed up (factor > 1)
        const double normalized = std::clamp(smoothedDrift / kFrameSkipThresholdMs, -1.0, 1.0);
        const float correction = static_cast<float>(1.0 - normalized * kMaxSpeedAdjust);

        m_correctionFactor.store(correction, std::memory_order_relaxed);
        m_correctionMode.store(CorrectionMode::SpeedAdjust, std::memory_order_relaxed);

        if (wasLocked && absDrift > kSpeedAdjustThresholdMs) {
            m_syncLocked.store(false, std::memory_order_relaxed);
            emit syncStateChanged(false);
        }
    } else if (absDrift < m_maxDriftMs.load(std::memory_order_relaxed)) {
        // Large drift — frame skip mode
        // Apply a stronger correction factor (up to ±5%) to catch up faster.
        // The audio mixer should skip or duplicate sample blocks proportionally.
        constexpr double kFrameSkipMaxAdjust = 0.05; // 5% — much more aggressive
        const double normalized = std::clamp(smoothedDrift / m_maxDriftMs.load(std::memory_order_relaxed), -1.0, 1.0);
        const float correction = static_cast<float>(1.0 - normalized * kFrameSkipMaxAdjust);

        m_correctionFactor.store(correction, std::memory_order_relaxed);
        m_correctionMode.store(CorrectionMode::FrameSkip, std::memory_order_relaxed);

        // Signal the number of samples to skip/duplicate
        const int samplesToAdjust = static_cast<int>(absDrift * 48.0); // ~48 samples per ms at 48kHz
        emit frameSkipRequested(smoothedDrift > 0 ? -samplesToAdjust : samplesToAdjust);

        if (wasLocked) {
            m_syncLocked.store(false, std::memory_order_relaxed);
            emit syncStateChanged(false);
        }
    } else {
        // Very large drift — hard resync
        m_correctionMode.store(CorrectionMode::HardResync, std::memory_order_relaxed);
        m_correctionFactor.store(1.0f, std::memory_order_relaxed);
        m_resyncCount.fetch_add(1, std::memory_order_relaxed);

        core::Logger::warn(QStringLiteral("AudioSync: hard resync triggered (drift=%1 ms)")
            .arg(smoothedDrift, 0, 'f', 1));

        emit hardResyncTriggered(smoothedDrift);

        // Reset drift history after hard resync
        {
            QMutexLocker lock(&m_mutex);
            std::memset(m_driftHistory, 0, sizeof(m_driftHistory));
            m_driftHistoryIdx = 0;
            m_driftHistorySamples = 0;
        }

        m_syncLocked.store(false, std::memory_order_relaxed);
        emit syncStateChanged(false);
    }

    emit driftUpdated(smoothedDrift);
}

} // namespace audio
