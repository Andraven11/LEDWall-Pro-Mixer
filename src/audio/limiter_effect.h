#pragma once

#include "audio/audio_effect.h"
#include <cmath>

namespace audio {

/**
 * @brief Brickwall limiter.
 *
 * Transparent look-ahead limiter that prevents output from exceeding
 * the ceiling threshold. Uses a two-stage design:
 *   1. Gain computation based on peak detection
 *   2. Smoothed gain reduction with attack/release
 *
 * All parameters are atomic for lock-free RT access.
 */
class LimiterEffect : public AudioEffect {
public:
    LimiterEffect();
    ~LimiterEffect() override = default;

    void process(float* data, int frames, int channels, int sampleRate) override;
    void reset() override;

    [[nodiscard]] QString typeName() const override { return QStringLiteral("limiter"); }
    [[nodiscard]] QString displayName() const override { return QStringLiteral("Limiter"); }

    [[nodiscard]] QJsonObject toJson() const override;
    void fromJson(const QJsonObject& obj) override;

    // Parameters
    std::atomic<float> ceiling{-0.3f};    // dBFS (-20 to 0)
    std::atomic<float> release{50.0f};    // ms (1 to 500)

    /// Current gain reduction in dB (for metering)
    [[nodiscard]] float currentGainReduction() const {
        return m_gainReduction.load(std::memory_order_relaxed);
    }

private:
    float m_envelope{0.0f};
    std::atomic<float> m_gainReduction{0.0f};
};

} // namespace audio
