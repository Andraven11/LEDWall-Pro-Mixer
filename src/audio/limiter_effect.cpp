#include "audio/limiter_effect.h"
#include <QJsonObject>
#include <cmath>
#include <algorithm>

namespace audio {

LimiterEffect::LimiterEffect()
{
    reset();
}

void LimiterEffect::reset()
{
    m_envelope = 0.0f;
    m_gainReduction.store(0.0f, std::memory_order_relaxed);
}

void LimiterEffect::process(float* data, int frames, int channels, int sampleRate)
{
    if (channels <= 0 || frames <= 0)
        return;

    float ceilDb = ceiling.load(std::memory_order_relaxed);
    float relMs = release.load(std::memory_order_relaxed);

    float ceilLinear = std::pow(10.0f, ceilDb / 20.0f);
    // Very fast attack (~0.1ms), configurable release
    float attackCoeff = std::exp(-1.0f / (0.0001f * static_cast<float>(sampleRate)));
    float releaseCoeff = std::exp(-1.0f / (relMs * 0.001f * static_cast<float>(sampleRate)));

    float peakGR = 0.0f;

    for (int f = 0; f < frames; ++f) {
        // Peak detection across all channels
        float peak = 0.0f;
        for (int ch = 0; ch < channels; ++ch) {
            peak = std::max(peak, std::fabs(data[f * channels + ch]));
        }

        // Compute required gain reduction
        float targetGR = 0.0f;
        if (peak > ceilLinear && peak > 1e-8f) {
            targetGR = 20.0f * std::log10(peak / ceilLinear);
        }

        // Envelope follower
        if (targetGR > m_envelope) {
            m_envelope = attackCoeff * m_envelope + (1.0f - attackCoeff) * targetGR;
        } else {
            m_envelope = releaseCoeff * m_envelope + (1.0f - releaseCoeff) * targetGR;
        }

        // Apply gain
        float gainLinear = (m_envelope > 0.001f)
            ? std::pow(10.0f, -m_envelope / 20.0f)
            : 1.0f;

        for (int ch = 0; ch < channels; ++ch) {
            data[f * channels + ch] *= gainLinear;
        }

        peakGR = std::max(peakGR, m_envelope);
    }

    m_gainReduction.store(peakGR, std::memory_order_relaxed);
}

QJsonObject LimiterEffect::toJson() const
{
    QJsonObject obj;
    obj["enabled"] = isEnabled();
    obj["ceiling"] = static_cast<double>(ceiling.load(std::memory_order_relaxed));
    obj["release"] = static_cast<double>(release.load(std::memory_order_relaxed));
    return obj;
}

void LimiterEffect::fromJson(const QJsonObject& obj)
{
    setEnabled(obj.value("enabled").toBool(true));
    ceiling.store(static_cast<float>(obj.value("ceiling").toDouble(-0.3)), std::memory_order_relaxed);
    release.store(static_cast<float>(obj.value("release").toDouble(50.0)), std::memory_order_relaxed);
}

} // namespace audio
