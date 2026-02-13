#pragma once

#include "audio/audio_effect.h"
#include <vector>
#include <cmath>

namespace audio {

/**
 * @brief Stereo delay / echo effect.
 *
 * Uses a pre-allocated circular buffer for zero-allocation RT processing.
 * Max delay time: 2 seconds at 48kHz (96000 frames × channels).
 *
 * All parameters are atomic for lock-free RT access.
 */
class DelayEffect : public AudioEffect {
public:
    static constexpr float kMaxDelaySeconds = 2.0f;

    DelayEffect();
    ~DelayEffect() override = default;

    void process(float* data, int frames, int channels, int sampleRate) override;
    void reset() override;

    [[nodiscard]] QString typeName() const override { return QStringLiteral("delay"); }
    [[nodiscard]] QString displayName() const override { return QStringLiteral("Delay"); }

    [[nodiscard]] QJsonObject toJson() const override;
    void fromJson(const QJsonObject& obj) override;

    // Parameters
    std::atomic<float> delayTime{250.0f};   // ms (0 to 2000)
    std::atomic<float> feedback{0.3f};      // 0.0 to 0.95
    std::atomic<float> wetDry{0.3f};        // 0.0 = dry, 1.0 = wet

private:
    void ensureBufferSize(int sampleRate, int channels);

    std::vector<float> m_buffer;  // Pre-allocated circular buffer
    int m_writePos{0};
    int m_bufferFrames{0};
    int m_bufferChannels{0};
    int m_lastSampleRate{0};
};

} // namespace audio
