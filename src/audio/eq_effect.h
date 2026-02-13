#pragma once

#include "audio/audio_effect.h"
#include <array>
#include <cmath>
#include <vector>

namespace audio {

/**
 * @brief Parametric EQ effect with configurable biquad filter bands.
 *
 * Each band is a second-order IIR (biquad) filter:
 *   y[n] = (b0*x[n] + b1*x[n-1] + b2*x[n-2] - a1*y[n-1] - a2*y[n-2]) / a0
 *
 * Supported filter types per band: LowShelf, HighShelf, Peaking, LowPass, HighPass.
 * All parameters are atomic for lock-free RT access.
 */
class EqEffect : public AudioEffect {
public:
    static constexpr int kMaxBands = 8;

    enum class FilterType : int {
        Peaking = 0,
        LowShelf,
        HighShelf,
        LowPass,
        HighPass
    };

    struct Band {
        std::atomic<float> frequency{1000.0f};  // Hz
        std::atomic<float> gain{0.0f};          // dB (-24 to +24)
        std::atomic<float> q{1.0f};             // Q factor (0.1 to 18)
        std::atomic<int> type{static_cast<int>(FilterType::Peaking)};
        std::atomic<bool> enabled{true};
    };

    EqEffect();
    ~EqEffect() override = default;

    void process(float* data, int frames, int channels, int sampleRate) override;
    void reset() override;

    [[nodiscard]] QString typeName() const override { return QStringLiteral("eq"); }
    [[nodiscard]] QString displayName() const override { return QStringLiteral("Parametric EQ"); }

    [[nodiscard]] QJsonObject toJson() const override;
    void fromJson(const QJsonObject& obj) override;

    /// Access band parameters (0..kMaxBands-1)
    Band& band(int index) { return m_bands[index]; }
    [[nodiscard]] const Band& band(int index) const { return m_bands[index]; }

    /// Number of active bands
    [[nodiscard]] int activeBands() const { return m_activeBands.load(std::memory_order_relaxed); }
    void setActiveBands(int count) { m_activeBands.store(std::min(count, kMaxBands), std::memory_order_relaxed); }

private:
    struct BiquadCoeffs {
        float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f;
        float a0 = 1.0f, a1 = 0.0f, a2 = 0.0f;
    };

    struct BiquadState {
        float x1 = 0.0f, x2 = 0.0f;
        float y1 = 0.0f, y2 = 0.0f;
    };

    void computeCoefficients(int bandIdx, int sampleRate);
    float processBiquad(float input, BiquadCoeffs& c, BiquadState& s);

    std::array<Band, kMaxBands> m_bands;
    std::array<BiquadCoeffs, kMaxBands> m_coeffs;

    // Snapshot of band parameters used to detect changes and recompute coefficients
    struct BandSnapshot {
        float frequency{1000.0f};
        float gain{0.0f};
        float q{1.0f};
        int type{0};
    };
    std::array<BandSnapshot, kMaxBands> m_lastBandParams{};

    // State per band per channel (max 8 bands × 8 channels)
    static constexpr int kMaxChannels = 8;
    std::array<std::array<BiquadState, kMaxChannels>, kMaxBands> m_state{};

    std::atomic<int> m_activeBands{4};  // default 4 bands
    int m_lastSampleRate{0};
};

} // namespace audio
