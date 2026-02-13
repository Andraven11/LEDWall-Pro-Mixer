#include "audio/eq_effect.h"
#include <QJsonArray>
#include <cmath>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace audio {

EqEffect::EqEffect()
{
    // Default bands: Low Shelf 80Hz, Peaking 250Hz, Peaking 1kHz, Peaking 4kHz
    m_bands[0].frequency.store(80.0f, std::memory_order_relaxed);
    m_bands[0].type.store(static_cast<int>(FilterType::LowShelf), std::memory_order_relaxed);
    m_bands[0].gain.store(0.0f, std::memory_order_relaxed);
    m_bands[0].q.store(0.707f, std::memory_order_relaxed);

    m_bands[1].frequency.store(250.0f, std::memory_order_relaxed);
    m_bands[1].type.store(static_cast<int>(FilterType::Peaking), std::memory_order_relaxed);
    m_bands[1].gain.store(0.0f, std::memory_order_relaxed);
    m_bands[1].q.store(1.0f, std::memory_order_relaxed);

    m_bands[2].frequency.store(1000.0f, std::memory_order_relaxed);
    m_bands[2].type.store(static_cast<int>(FilterType::Peaking), std::memory_order_relaxed);
    m_bands[2].gain.store(0.0f, std::memory_order_relaxed);
    m_bands[2].q.store(1.0f, std::memory_order_relaxed);

    m_bands[3].frequency.store(4000.0f, std::memory_order_relaxed);
    m_bands[3].type.store(static_cast<int>(FilterType::HighShelf), std::memory_order_relaxed);
    m_bands[3].gain.store(0.0f, std::memory_order_relaxed);
    m_bands[3].q.store(0.707f, std::memory_order_relaxed);
}

void EqEffect::computeCoefficients(int bandIdx, int sampleRate)
{
    const Band& b = m_bands[bandIdx];
    float freq = b.frequency.load(std::memory_order_relaxed);
    float gainDb = b.gain.load(std::memory_order_relaxed);
    float Q = b.q.load(std::memory_order_relaxed);
    auto type = static_cast<FilterType>(b.type.load(std::memory_order_relaxed));

    // Clamp
    freq = std::clamp(freq, 20.0f, static_cast<float>(sampleRate) * 0.499f);
    Q = std::max(Q, 0.1f);

    float A = std::pow(10.0f, gainDb / 40.0f);
    float w0 = 2.0f * static_cast<float>(M_PI) * freq / static_cast<float>(sampleRate);
    float sinW0 = std::sin(w0);
    float cosW0 = std::cos(w0);
    float alpha = sinW0 / (2.0f * Q);

    BiquadCoeffs& c = m_coeffs[bandIdx];

    switch (type) {
    case FilterType::Peaking:
        c.b0 = 1.0f + alpha * A;
        c.b1 = -2.0f * cosW0;
        c.b2 = 1.0f - alpha * A;
        c.a0 = 1.0f + alpha / A;
        c.a1 = -2.0f * cosW0;
        c.a2 = 1.0f - alpha / A;
        break;

    case FilterType::LowShelf: {
        float sqrtA = std::sqrt(A);
        float twoSqrtAAlpha = 2.0f * sqrtA * alpha;
        c.b0 = A * ((A + 1.0f) - (A - 1.0f) * cosW0 + twoSqrtAAlpha);
        c.b1 = 2.0f * A * ((A - 1.0f) - (A + 1.0f) * cosW0);
        c.b2 = A * ((A + 1.0f) - (A - 1.0f) * cosW0 - twoSqrtAAlpha);
        c.a0 = (A + 1.0f) + (A - 1.0f) * cosW0 + twoSqrtAAlpha;
        c.a1 = -2.0f * ((A - 1.0f) + (A + 1.0f) * cosW0);
        c.a2 = (A + 1.0f) + (A - 1.0f) * cosW0 - twoSqrtAAlpha;
        break;
    }

    case FilterType::HighShelf: {
        float sqrtA = std::sqrt(A);
        float twoSqrtAAlpha = 2.0f * sqrtA * alpha;
        c.b0 = A * ((A + 1.0f) + (A - 1.0f) * cosW0 + twoSqrtAAlpha);
        c.b1 = -2.0f * A * ((A - 1.0f) + (A + 1.0f) * cosW0);
        c.b2 = A * ((A + 1.0f) + (A - 1.0f) * cosW0 - twoSqrtAAlpha);
        c.a0 = (A + 1.0f) - (A - 1.0f) * cosW0 + twoSqrtAAlpha;
        c.a1 = 2.0f * ((A - 1.0f) - (A + 1.0f) * cosW0);
        c.a2 = (A + 1.0f) - (A - 1.0f) * cosW0 - twoSqrtAAlpha;
        break;
    }

    case FilterType::LowPass:
        c.b0 = (1.0f - cosW0) / 2.0f;
        c.b1 = 1.0f - cosW0;
        c.b2 = (1.0f - cosW0) / 2.0f;
        c.a0 = 1.0f + alpha;
        c.a1 = -2.0f * cosW0;
        c.a2 = 1.0f - alpha;
        break;

    case FilterType::HighPass:
        c.b0 = (1.0f + cosW0) / 2.0f;
        c.b1 = -(1.0f + cosW0);
        c.b2 = (1.0f + cosW0) / 2.0f;
        c.a0 = 1.0f + alpha;
        c.a1 = -2.0f * cosW0;
        c.a2 = 1.0f - alpha;
        break;
    }

    // Normalize
    if (c.a0 != 0.0f) {
        c.b0 /= c.a0;
        c.b1 /= c.a0;
        c.b2 /= c.a0;
        c.a1 /= c.a0;
        c.a2 /= c.a0;
        c.a0 = 1.0f;
    }
}

float EqEffect::processBiquad(float input, BiquadCoeffs& c, BiquadState& s)
{
    float output = c.b0 * input + c.b1 * s.x1 + c.b2 * s.x2
                   - c.a1 * s.y1 - c.a2 * s.y2;

    s.x2 = s.x1;
    s.x1 = input;
    s.y2 = s.y1;
    s.y1 = output;

    return output;
}

void EqEffect::process(float* data, int frames, int channels, int sampleRate)
{
    int numBands = m_activeBands.load(std::memory_order_relaxed);
    if (numBands <= 0 || channels <= 0)
        return;

    int chCount = std::min(channels, kMaxChannels);

    // Recompute coefficients if sample rate or any band parameter changed
    for (int b = 0; b < numBands; ++b) {
        const float freq = m_bands[b].frequency.load(std::memory_order_relaxed);
        const float gain = m_bands[b].gain.load(std::memory_order_relaxed);
        const float q    = m_bands[b].q.load(std::memory_order_relaxed);
        const int   type = m_bands[b].type.load(std::memory_order_relaxed);

        if (sampleRate != m_lastSampleRate
            || freq != m_lastBandParams[b].frequency
            || gain != m_lastBandParams[b].gain
            || q    != m_lastBandParams[b].q
            || type != m_lastBandParams[b].type) {
            computeCoefficients(b, sampleRate);
            m_lastBandParams[b] = {freq, gain, q, type};
        }
    }
    m_lastSampleRate = sampleRate;

    // Process each frame
    for (int f = 0; f < frames; ++f) {
        for (int ch = 0; ch < chCount; ++ch) {
            float sample = data[f * channels + ch];

            // Cascade through active bands
            for (int b = 0; b < numBands; ++b) {
                if (m_bands[b].enabled.load(std::memory_order_relaxed)) {
                    sample = processBiquad(sample, m_coeffs[b], m_state[b][ch]);
                }
            }

            data[f * channels + ch] = sample;
        }
    }
}

void EqEffect::reset()
{
    m_state = {};
    m_lastBandParams = {};
    m_lastSampleRate = 0;
}

QJsonObject EqEffect::toJson() const
{
    QJsonObject obj;
    obj["enabled"] = isEnabled();

    int numBands = m_activeBands.load(std::memory_order_relaxed);
    obj["activeBands"] = numBands;

    QJsonArray bandsArr;
    for (int i = 0; i < numBands; ++i) {
        QJsonObject b;
        b["frequency"] = static_cast<double>(m_bands[i].frequency.load(std::memory_order_relaxed));
        b["gain"] = static_cast<double>(m_bands[i].gain.load(std::memory_order_relaxed));
        b["q"] = static_cast<double>(m_bands[i].q.load(std::memory_order_relaxed));
        b["type"] = m_bands[i].type.load(std::memory_order_relaxed);
        b["enabled"] = m_bands[i].enabled.load(std::memory_order_relaxed);
        bandsArr.append(b);
    }
    obj["bands"] = bandsArr;
    return obj;
}

void EqEffect::fromJson(const QJsonObject& obj)
{
    setEnabled(obj.value("enabled").toBool(true));

    int numBands = obj.value("activeBands").toInt(4);
    m_activeBands.store(std::min(numBands, kMaxBands), std::memory_order_relaxed);

    QJsonArray bandsArr = obj.value("bands").toArray();
    for (int i = 0; i < std::min(static_cast<int>(bandsArr.size()), kMaxBands); ++i) {
        QJsonObject b = bandsArr[i].toObject();
        m_bands[i].frequency.store(static_cast<float>(b.value("frequency").toDouble(1000.0)),
                                   std::memory_order_relaxed);
        m_bands[i].gain.store(static_cast<float>(b.value("gain").toDouble(0.0)),
                              std::memory_order_relaxed);
        m_bands[i].q.store(static_cast<float>(b.value("q").toDouble(1.0)),
                           std::memory_order_relaxed);
        m_bands[i].type.store(b.value("type").toInt(0), std::memory_order_relaxed);
        m_bands[i].enabled.store(b.value("enabled").toBool(true), std::memory_order_relaxed);
    }
    m_lastSampleRate = 0; // force recompute
}

} // namespace audio
