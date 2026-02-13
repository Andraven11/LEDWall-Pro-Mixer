#include "audio/compressor_effect.h"
#include <QJsonObject>
#include <cmath>
#include <algorithm>

namespace audio {

CompressorEffect::CompressorEffect()
{
    reset();
}

void CompressorEffect::reset()
{
    std::fill(std::begin(m_envelope), std::end(m_envelope), 0.0f);
    m_gainReduction.store(0.0f, std::memory_order_relaxed);
}

float CompressorEffect::computeGain(float inputLevel_dB) const
{
    float thresh = threshold.load(std::memory_order_relaxed);
    float rat = std::max(ratio.load(std::memory_order_relaxed), 1.0f);
    float knee = kneeWidth.load(std::memory_order_relaxed);

    float outputLevel_dB;

    if (knee <= 0.0f) {
        // Hard knee
        if (inputLevel_dB <= thresh) {
            outputLevel_dB = inputLevel_dB;
        } else {
            outputLevel_dB = thresh + (inputLevel_dB - thresh) / rat;
        }
    } else {
        // Soft knee
        float halfKnee = knee / 2.0f;
        if (inputLevel_dB < (thresh - halfKnee)) {
            outputLevel_dB = inputLevel_dB;
        } else if (inputLevel_dB > (thresh + halfKnee)) {
            outputLevel_dB = thresh + (inputLevel_dB - thresh) / rat;
        } else {
            // Quadratic interpolation in the knee region
            float x = inputLevel_dB - thresh + halfKnee;
            outputLevel_dB = inputLevel_dB + ((1.0f / rat) - 1.0f) * x * x / (2.0f * knee);
        }
    }

    return outputLevel_dB - inputLevel_dB; // gain reduction in dB
}

void CompressorEffect::process(float* data, int frames, int channels, int sampleRate)
{
    if (channels <= 0 || frames <= 0)
        return;

    int chCount = std::min(channels, kMaxChannels);
    float att = attack.load(std::memory_order_relaxed);
    float rel = release.load(std::memory_order_relaxed);
    float makeup = makeupGain.load(std::memory_order_relaxed);

    // Convert attack/release from ms to one-pole coefficients
    float attackCoeff = std::exp(-1.0f / (att * 0.001f * static_cast<float>(sampleRate)));
    float releaseCoeff = std::exp(-1.0f / (rel * 0.001f * static_cast<float>(sampleRate)));

    float makeupLinear = std::pow(10.0f, makeup / 20.0f);
    float peakGR = 0.0f;

    for (int f = 0; f < frames; ++f) {
        // Compute max level across all channels for linked detection
        float maxAbsSample = 0.0f;
        for (int ch = 0; ch < chCount; ++ch) {
            float absSample = std::fabs(data[f * channels + ch]);
            maxAbsSample = std::max(maxAbsSample, absSample);
        }

        // Convert to dB
        float level_dB = (maxAbsSample > 1e-8f)
            ? 20.0f * std::log10(maxAbsSample)
            : -160.0f;

        // Compute desired gain reduction
        float gr_dB = computeGain(level_dB);

        // Smooth envelope (ballistics) — use channel 0 for linked mode
        float& env = m_envelope[0];
        float targetEnv = -gr_dB; // positive value = amount of reduction
        if (targetEnv > env) {
            env = attackCoeff * env + (1.0f - attackCoeff) * targetEnv;
        } else {
            env = releaseCoeff * env + (1.0f - releaseCoeff) * targetEnv;
        }

        // Apply gain reduction
        float gainLinear = std::pow(10.0f, -env / 20.0f) * makeupLinear;

        for (int ch = 0; ch < chCount; ++ch) {
            data[f * channels + ch] *= gainLinear;
        }

        peakGR = std::max(peakGR, env);
    }

    // Update metering
    m_gainReduction.store(peakGR, std::memory_order_relaxed);
}

QJsonObject CompressorEffect::toJson() const
{
    QJsonObject obj;
    obj["enabled"] = isEnabled();
    obj["threshold"] = static_cast<double>(threshold.load(std::memory_order_relaxed));
    obj["ratio"] = static_cast<double>(ratio.load(std::memory_order_relaxed));
    obj["attack"] = static_cast<double>(attack.load(std::memory_order_relaxed));
    obj["release"] = static_cast<double>(release.load(std::memory_order_relaxed));
    obj["makeupGain"] = static_cast<double>(makeupGain.load(std::memory_order_relaxed));
    obj["kneeWidth"] = static_cast<double>(kneeWidth.load(std::memory_order_relaxed));
    return obj;
}

void CompressorEffect::fromJson(const QJsonObject& obj)
{
    setEnabled(obj.value("enabled").toBool(true));
    threshold.store(static_cast<float>(obj.value("threshold").toDouble(-20.0)), std::memory_order_relaxed);
    ratio.store(static_cast<float>(obj.value("ratio").toDouble(4.0)), std::memory_order_relaxed);
    attack.store(static_cast<float>(obj.value("attack").toDouble(10.0)), std::memory_order_relaxed);
    release.store(static_cast<float>(obj.value("release").toDouble(100.0)), std::memory_order_relaxed);
    makeupGain.store(static_cast<float>(obj.value("makeupGain").toDouble(0.0)), std::memory_order_relaxed);
    kneeWidth.store(static_cast<float>(obj.value("kneeWidth").toDouble(6.0)), std::memory_order_relaxed);
}

} // namespace audio
