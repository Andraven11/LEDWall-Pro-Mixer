#include "audio/audio_mixer.h"
#include "audio/audio_channel.h"
#include "audio/audio_backend.h"
#include "core/logger.h"

#include <QElapsedTimer>
#include <QJsonArray>
#include <QStringList>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <chrono>

namespace audio {

// ── Construction / Destruction ───────────────────────────────────

AudioMixer::AudioMixer(QObject* parent)
    : QObject(parent)
    , m_backend(std::make_unique<AudioBackend>(this))
    , m_outputFormat{kDefaultSampleRate, kDefaultChannels, SampleFormat::Float32}
{
}

AudioMixer::~AudioMixer() {
    shutdown();
}

// ── Initialize / Shutdown ────────────────────────────────────────

bool AudioMixer::initialize() {
    if (m_initialized) return true;

    if (!m_backend->initialize()) {
        core::Logger::error("AudioMixer: backend initialization failed");
        return false;
    }

    m_backend->setFormat(m_outputFormat);

    // Set render callback
    m_backend->setRenderCallback(
        [this](float* dest, int frames, int channels) {
            renderCallback(dest, frames, channels);
        });

    // Pre-allocate mix buffers — sized for worst-case backend request (8192 frames
    // at stereo = 16384 floats ≈ 64 KB). This avoids heap allocation on the RT thread.
    static constexpr int kMaxExpectedFrames = 8192;
    const int maxSamples = kMaxExpectedFrames * kDefaultChannels;
    m_channelBuffer.resize(static_cast<size_t>(maxSamples), 0.0f);

    m_initialized = true;
    core::Logger::info("AudioMixer: initialized");
    return true;
}

void AudioMixer::shutdown() {
    if (!m_initialized) return;

    stop();
    m_backend->shutdown();

    {
        QMutexLocker lock(&m_channelMutex);
        m_channels.clear();
    }

    m_initialized = false;
    core::Logger::info("AudioMixer: shutdown");
}

// ── Channel management ──────────────────────────────────────────

AudioChannel* AudioMixer::addChannel(const QString& name, const QString& sourceId) {
    QMutexLocker lock(&m_channelMutex);

    // Check for duplicates
    for (const auto& ch : m_channels) {
        if (ch->sourceId() == sourceId) {
            core::Logger::warn(QStringLiteral("AudioMixer: channel for source '%1' already exists").arg(sourceId));
            return ch.get();
        }
    }

    auto channel = std::make_unique<AudioChannel>(name, sourceId, this);
    AudioChannel* raw = channel.get();
    m_channels.push_back(std::move(channel));

    lock.unlock();

    core::Logger::info(QStringLiteral("AudioMixer: added channel '%1' (source=%2)").arg(name, sourceId));
    emit channelAdded(sourceId, name);
    return raw;
}

bool AudioMixer::removeChannel(const QString& sourceId) {
    QMutexLocker lock(&m_channelMutex);

    auto it = std::find_if(m_channels.begin(), m_channels.end(),
        [&](const auto& ch) { return ch->sourceId() == sourceId; });

    if (it == m_channels.end()) return false;

    m_channels.erase(it);
    lock.unlock();

    updateSoloState();
    core::Logger::info(QStringLiteral("AudioMixer: removed channel for source '%1'").arg(sourceId));
    emit channelRemoved(sourceId);
    return true;
}

AudioChannel* AudioMixer::channel(const QString& sourceId) const {
    QMutexLocker lock(&m_channelMutex);
    for (const auto& ch : m_channels) {
        if (ch->sourceId() == sourceId) return ch.get();
    }
    return nullptr;
}

std::vector<AudioChannel*> AudioMixer::channels() const {
    QMutexLocker lock(&m_channelMutex);
    std::vector<AudioChannel*> result;
    result.reserve(m_channels.size());
    for (const auto& ch : m_channels) result.push_back(ch.get());
    return result;
}

int AudioMixer::channelCount() const {
    QMutexLocker lock(&m_channelMutex);
    return static_cast<int>(m_channels.size());
}

// ── Master bus ───────────────────────────────────────────────────

void AudioMixer::setMasterVolume(float linear) {
    const float clamped = std::clamp(linear, 0.0f, 1.0f);
    m_masterVolume.store(clamped, std::memory_order_relaxed);
    emit masterVolumeChanged(clamped);
}

int AudioMixer::masterVolumePercent() const noexcept {
    return static_cast<int>(m_masterVolume.load(std::memory_order_relaxed) * 100.0f + 0.5f);
}

void AudioMixer::setMasterVolumePercent(int percent) {
    setMasterVolume(static_cast<float>(std::clamp(percent, 0, 100)) / 100.0f);
}

void AudioMixer::setMasterMuted(bool muted) {
    m_masterMuted.store(muted, std::memory_order_relaxed);
    emit masterMuteChanged(muted);
}

// ── Audio follows video ──────────────────────────────────────────

void AudioMixer::setAudioFollowsVideo(bool enabled) {
    m_afv.store(enabled, std::memory_order_relaxed);
}

void AudioMixer::setTransitionProgress(float progress) {
    m_transitionProgress.store(std::clamp(progress, 0.0f, 1.0f), std::memory_order_relaxed);
}

void AudioMixer::setProgramSources(const QStringList& sourceIds) {
    QMutexLocker lock(&m_afvMutex);
    m_pgmSources = sourceIds;
}

void AudioMixer::setPreviewSources(const QStringList& sourceIds) {
    QMutexLocker lock(&m_afvMutex);
    m_pvwSources = sourceIds;
}

// ── Playback control ─────────────────────────────────────────────

bool AudioMixer::start() {
    if (!m_initialized) return false;
    return m_backend->start();
}

void AudioMixer::stop() {
    m_backend->stop();
}

bool AudioMixer::isPlaying() const {
    return m_backend->isPlaying();
}

// ── Format ───────────────────────────────────────────────────────

void AudioMixer::setOutputFormat(const AudioFormat& format) {
    m_outputFormat = format;
    if (m_backend) m_backend->setFormat(format);
}

// ── Solo state ───────────────────────────────────────────────────

void AudioMixer::updateSoloState() {
    QMutexLocker lock(&m_channelMutex);

    bool anySolo = false;
    for (const auto& ch : m_channels) {
        if (ch->isSolo()) { anySolo = true; break; }
    }

    for (const auto& ch : m_channels) {
        ch->setAnySoloActive(anySolo);
    }
}

// ── Render callback (audio thread — HOT PATH) ───────────────────

void AudioMixer::renderCallback(float* dest, int frames, int channels) {
    // Clear destination
    const int totalSamples = frames * channels;
    std::memset(dest, 0, static_cast<size_t>(totalSamples) * sizeof(float));

    // Timing for VU meter decay
    auto now = std::chrono::high_resolution_clock::now().time_since_epoch();
    const int64_t nowNs = std::chrono::duration_cast<std::chrono::nanoseconds>(now).count();
    const double deltaTime = m_lastMixTimeNs > 0
        ? static_cast<double>(nowNs - m_lastMixTimeNs) / 1'000'000'000.0
        : 1.0 / 60.0;
    m_lastMixTimeNs = nowNs;

    // Master mute
    if (m_masterMuted.load(std::memory_order_relaxed)) {
        // Still need to consume from channel buffers to prevent backup
        // Try-lock: never block the RT thread — skip if we can't acquire
        if (m_channelMutex.tryLock()) {
            for (const auto& ch : m_channels) {
                ch->buffer().skip(frames);
            }
            m_channelMutex.unlock();
        }
        return;
    }

    const float masterVol = m_masterVolume.load(std::memory_order_relaxed);

    // AFV state
    const bool afvActive = m_afv.load(std::memory_order_relaxed);
    const float transProgress = m_transitionProgress.load(std::memory_order_relaxed);

    QStringList pgmSources, pvwSources;
    bool afvDataAcquired = false;
    if (afvActive && transProgress > 0.001f && transProgress < 0.999f) {
        // Try-lock: never block the RT thread — skip AFV processing if lock contended
        if (m_afvMutex.tryLock()) {
            pgmSources = m_pgmSources;
            pvwSources = m_pvwSources;
            afvDataAcquired = true;
            m_afvMutex.unlock();
        }
    }

    // Guard: buffer was pre-allocated in initialize() to worst-case size.
    // If the backend ever requests more, log an error instead of heap-allocating
    // on the RT thread.
    if (Q_UNLIKELY(static_cast<int>(m_channelBuffer.size()) < totalSamples)) {
        core::Logger::error(QStringLiteral("AudioMixer: RT buffer too small (%1 < %2) — skipping mix")
                                .arg(m_channelBuffer.size()).arg(totalSamples));
        return;
    }

    // Mix all channels — try-lock: never block the RT audio thread.
    // If we can't acquire the lock, fill with silence and return.
    if (!m_channelMutex.tryLock()) {
        std::memset(dest, 0, static_cast<size_t>(totalSamples) * sizeof(float));
        return;
    }
    {
        for (const auto& ch : m_channels) {
            if (!ch->isActive()) {
                ch->buffer().skip(frames);
                ch->updateMetering(0.0f, 0.0f, 0.0f, 0.0f, deltaTime);
                continue;
            }

            // Read from channel buffer
            const int read = ch->buffer().read(m_channelBuffer.data(), frames);
            if (read < frames) {
                // Pad with silence if not enough data
                std::memset(m_channelBuffer.data() + read * channels, 0,
                           static_cast<size_t>((frames - read) * channels) * sizeof(float));
            }

            // Apply per-channel audio effect chain (EQ → Compressor → Limiter → Delay)
            if (auto* fx = ch->effectChain(); fx && fx->isEnabled()) {
                fx->process(m_channelBuffer.data(), frames, channels, kDefaultSampleRate);
            }

            // Get channel parameters
            const float vol = ch->volume();
            const float pan = ch->pan();
            const PanGains panGains = equalPowerPan(pan);

            // Compute AFV gain modifier
            float afvGain = 1.0f;
            if (afvDataAcquired && afvActive && transProgress > 0.001f && transProgress < 0.999f) {
                const QString& srcId = ch->sourceId();
                const bool isPgm = pgmSources.contains(srcId);
                const bool isPvw = pvwSources.contains(srcId);

                if (isPgm && !isPvw) {
                    afvGain = 1.0f - transProgress; // Fade out with transition
                } else if (isPvw && !isPgm) {
                    afvGain = transProgress;        // Fade in with transition
                }
                // If in both or neither, keep at 1.0
            }

            const float effectiveVol = vol * afvGain;

            // Mix into destination with volume and pan
            float rmsAccL = 0.0f, rmsAccR = 0.0f;
            float peakL = 0.0f, peakR = 0.0f;

            if (channels >= 2) {
                // Stereo mixing with pan
                for (int i = 0; i < frames; ++i) {
                    const int idx = i * channels;
                    const float sampleL = m_channelBuffer[idx] * effectiveVol * panGains.left;
                    const float sampleR = m_channelBuffer[idx + 1] * effectiveVol * panGains.right;

                    dest[idx]     += sampleL;
                    dest[idx + 1] += sampleR;

                    rmsAccL += sampleL * sampleL;
                    rmsAccR += sampleR * sampleR;
                    peakL = std::max(peakL, std::abs(sampleL));
                    peakR = std::max(peakR, std::abs(sampleR));
                }
            } else {
                // Mono mixing
                for (int i = 0; i < frames; ++i) {
                    const float sample = m_channelBuffer[i] * effectiveVol;
                    dest[i] += sample;
                    rmsAccL += sample * sample;
                    peakL = std::max(peakL, std::abs(sample));
                }
                rmsAccR = rmsAccL;
                peakR = peakL;
            }

            // Compute RMS
            const float rmsL = frames > 0 ? std::sqrt(rmsAccL / static_cast<float>(frames)) : 0.0f;
            const float rmsR = frames > 0 ? std::sqrt(rmsAccR / static_cast<float>(frames)) : 0.0f;

            ch->updateMetering(rmsL, rmsR, peakL, peakR, deltaTime);
        }
    }
    m_channelMutex.unlock();

    // Apply master volume and compute master metering
    float masterRmsAccL = 0.0f, masterRmsAccR = 0.0f;
    float masterPeakL = 0.0f, masterPeakR = 0.0f;

    if (channels >= 2) {
        for (int i = 0; i < frames; ++i) {
            const int idx = i * channels;
            dest[idx]     = clampSample(dest[idx] * masterVol);
            dest[idx + 1] = clampSample(dest[idx + 1] * masterVol);

            masterRmsAccL += dest[idx] * dest[idx];
            masterRmsAccR += dest[idx + 1] * dest[idx + 1];
            masterPeakL = std::max(masterPeakL, std::abs(dest[idx]));
            masterPeakR = std::max(masterPeakR, std::abs(dest[idx + 1]));
        }
    } else {
        for (int i = 0; i < frames; ++i) {
            dest[i] = clampSample(dest[i] * masterVol);
            masterRmsAccL += dest[i] * dest[i];
            masterPeakL = std::max(masterPeakL, std::abs(dest[i]));
        }
        masterRmsAccR = masterRmsAccL;
        masterPeakR = masterPeakL;
    }

    // Master RMS
    const float mRmsL = frames > 0 ? std::sqrt(masterRmsAccL / static_cast<float>(frames)) : 0.0f;
    const float mRmsR = frames > 0 ? std::sqrt(masterRmsAccR / static_cast<float>(frames)) : 0.0f;

    m_masterVuLeft.store(linearToDb(mRmsL), std::memory_order_relaxed);
    m_masterVuRight.store(linearToDb(mRmsR), std::memory_order_relaxed);

    // Master peak hold
    const float mPeakDbL = linearToDb(masterPeakL);
    const float mPeakDbR = linearToDb(masterPeakR);
    const float dt = static_cast<float>(deltaTime);

    if (mPeakDbL >= m_masterPeakLeftHeld) {
        m_masterPeakLeftHeld = mPeakDbL;
        m_masterPeakHoldLTimer = kPeakHoldTimeSec;
    } else {
        m_masterPeakHoldLTimer -= dt;
        if (m_masterPeakHoldLTimer <= 0.0f) {
            m_masterPeakLeftHeld -= kVUFalloffDbPerSec * dt;
            m_masterPeakLeftHeld = std::max(m_masterPeakLeftHeld, kSilenceThresholdDb);
        }
    }
    m_masterPeakLeft.store(m_masterPeakLeftHeld, std::memory_order_relaxed);

    if (mPeakDbR >= m_masterPeakRightHeld) {
        m_masterPeakRightHeld = mPeakDbR;
        m_masterPeakHoldRTimer = kPeakHoldTimeSec;
    } else {
        m_masterPeakHoldRTimer -= dt;
        if (m_masterPeakHoldRTimer <= 0.0f) {
            m_masterPeakRightHeld -= kVUFalloffDbPerSec * dt;
            m_masterPeakRightHeld = std::max(m_masterPeakRightHeld, kSilenceThresholdDb);
        }
    }
    m_masterPeakRight.store(m_masterPeakRightHeld, std::memory_order_relaxed);

    // Clipping
    if (mPeakDbL > kClippingThresholdDb || mPeakDbR > kClippingThresholdDb) {
        m_masterClipping.store(true, std::memory_order_relaxed);
    }
}

// ── Serialization ────────────────────────────────────────────────

QJsonObject AudioMixer::toJson() const {
    QJsonObject json;
    json[QStringLiteral("masterVolume")] = static_cast<double>(m_masterVolume.load(std::memory_order_relaxed));
    json[QStringLiteral("masterMuted")] = m_masterMuted.load(std::memory_order_relaxed);
    json[QStringLiteral("audioFollowsVideo")] = m_afv.load(std::memory_order_relaxed);

    QJsonArray channelsArr;
    {
        QMutexLocker lock(&m_channelMutex);
        for (const auto& ch : m_channels) {
            QJsonObject chJson;
            chJson[QStringLiteral("name")] = ch->name();
            chJson[QStringLiteral("sourceId")] = ch->sourceId();
            chJson[QStringLiteral("volume")] = static_cast<double>(ch->volume());
            chJson[QStringLiteral("pan")] = static_cast<double>(ch->pan());
            chJson[QStringLiteral("muted")] = ch->isMuted();
            chJson[QStringLiteral("solo")] = ch->isSolo();
            channelsArr.append(chJson);
        }
    }
    json[QStringLiteral("channels")] = channelsArr;

    return json;
}

bool AudioMixer::fromJson(const QJsonObject& json) {
    if (json.contains(QStringLiteral("masterVolume"))) {
        setMasterVolume(static_cast<float>(json[QStringLiteral("masterVolume")].toDouble(1.0)));
    }
    if (json.contains(QStringLiteral("masterMuted"))) {
        setMasterMuted(json[QStringLiteral("masterMuted")].toBool(false));
    }
    if (json.contains(QStringLiteral("audioFollowsVideo"))) {
        setAudioFollowsVideo(json[QStringLiteral("audioFollowsVideo")].toBool(true));
    }

    if (json.contains(QStringLiteral("channels"))) {
        const auto arr = json[QStringLiteral("channels")].toArray();
        for (const auto& val : arr) {
            const auto chJson = val.toObject();
            const QString sourceId = chJson[QStringLiteral("sourceId")].toString();
            const QString name = chJson[QStringLiteral("name")].toString();

            AudioChannel* ch = channel(sourceId);
            if (!ch) {
                ch = addChannel(name, sourceId);
            }
            if (ch) {
                ch->setVolume(static_cast<float>(chJson[QStringLiteral("volume")].toDouble(0.8)));
                ch->setPan(static_cast<float>(chJson[QStringLiteral("pan")].toDouble(0.0)));
                ch->setMuted(chJson[QStringLiteral("muted")].toBool(false));
                ch->setSolo(chJson[QStringLiteral("solo")].toBool(false));
            }
        }
        updateSoloState();
    }

    return true;
}

} // namespace audio
