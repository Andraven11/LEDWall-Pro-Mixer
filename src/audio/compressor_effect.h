#pragma once

#include "audio/audio_effect.h"
#include <cmath>

namespace audio {

/**
 * @brief Dynamic range compressor.
 *
 * Feed-forward design with RMS-based level detection,
 * soft-knee compression, and makeup gain.
 *
 * All parameters are atomic for lock-free RT access.
 */
class CompressorEffect : public AudioEffect {
public:
    CompressorEffect();
    ~CompressorEffect() override = default;

    void process(float* data, int frames, int channels, int sampleRate) override;
    void reset() override;

    [[nodiscard]] QString typeName() const override { return QStringLiteral("compressor"); }
    [[nodiscard]] QString displayName() const override { return QStringLiteral("Compressor"); }

    [[nodiscard]] QJsonObject toJson() const override;
    void fromJson(const QJsonObject& obj) override;

    // Parameters (all dB or time values)
    std::atomic<float> threshold{-20.0f};   // dB (-60 to 0)
    std::atomic<float> ratio{4.0f};         // ratio (1:1 to 20:1)
    std::atomic<float> attack{10.0f};       // ms (0.1 to 200)
    std::atomic<float> release{100.0f};     // ms (10 to 2000)
    std::atomic<float> makeupGain{0.0f};    // dB (0 to 40)
    std::atomic<float> kneeWidth{6.0f};     // dB (0 to 20, 0=hard knee)

    /// Current gain reduction in dB (for metering, read from UI thread)
    [[nodiscard]] float currentGainReduction() const {
        return m_gainReduction.load(std::memory_order_relaxed);
    }

private:
    float computeGain(float inputLevel_dB) const;

    // Envelope state per channel
    static constexpr int kMaxChannels = 8;
    float m_envelope[kMaxChannels]{};

    // Metering
    std::atomic<float> m_gainReduction{0.0f};
};

} // namespace audio
