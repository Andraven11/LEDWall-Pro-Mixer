#include "audio/delay_effect.h"
#include <QJsonObject>
#include <cmath>
#include <algorithm>

namespace audio {

DelayEffect::DelayEffect()
{
    // Pre-allocate for 48kHz stereo
    ensureBufferSize(48000, 2);
}

void DelayEffect::ensureBufferSize(int sampleRate, int channels)
{
    if (sampleRate == m_lastSampleRate && channels == m_bufferChannels)
        return;

    m_bufferFrames = static_cast<int>(kMaxDelaySeconds * static_cast<float>(sampleRate)) + 1;
    m_bufferChannels = channels;
    m_lastSampleRate = sampleRate;

    // Note: this allocation only happens when sample rate or channel count changes,
    // never during normal RT processing
    m_buffer.assign(static_cast<size_t>(m_bufferFrames) * channels, 0.0f);
    m_writePos = 0;
}

void DelayEffect::reset()
{
    std::fill(m_buffer.begin(), m_buffer.end(), 0.0f);
    m_writePos = 0;
}

void DelayEffect::process(float* data, int frames, int channels, int sampleRate)
{
    if (channels <= 0 || frames <= 0)
        return;

    // Ensure buffer is sized correctly (no-op if already correct)
    ensureBufferSize(sampleRate, channels);

    float delayMs = delayTime.load(std::memory_order_relaxed);
    float fb = std::clamp(feedback.load(std::memory_order_relaxed), 0.0f, 0.95f);
    float wet = std::clamp(wetDry.load(std::memory_order_relaxed), 0.0f, 1.0f);
    float dry = 1.0f - wet;

    // Convert delay time to frames
    int delaySamples = static_cast<int>(delayMs * 0.001f * static_cast<float>(sampleRate));
    delaySamples = std::clamp(delaySamples, 0, m_bufferFrames - 1);

    for (int f = 0; f < frames; ++f) {
        // Compute read position
        int readPos = m_writePos - delaySamples;
        if (readPos < 0)
            readPos += m_bufferFrames;

        for (int ch = 0; ch < channels; ++ch) {
            int wIdx = m_writePos * channels + ch;
            int rIdx = readPos * channels + ch;

            float inputSample = data[f * channels + ch];
            float delayedSample = m_buffer[rIdx];

            // Write input + feedback to buffer
            m_buffer[wIdx] = inputSample + delayedSample * fb;

            // Mix dry + wet
            data[f * channels + ch] = inputSample * dry + delayedSample * wet;
        }

        m_writePos = (m_writePos + 1) % m_bufferFrames;
    }
}

QJsonObject DelayEffect::toJson() const
{
    QJsonObject obj;
    obj["enabled"] = isEnabled();
    obj["delayTime"] = static_cast<double>(delayTime.load(std::memory_order_relaxed));
    obj["feedback"] = static_cast<double>(feedback.load(std::memory_order_relaxed));
    obj["wetDry"] = static_cast<double>(wetDry.load(std::memory_order_relaxed));
    return obj;
}

void DelayEffect::fromJson(const QJsonObject& obj)
{
    setEnabled(obj.value("enabled").toBool(false)); // delay off by default
    delayTime.store(static_cast<float>(obj.value("delayTime").toDouble(250.0)), std::memory_order_relaxed);
    feedback.store(static_cast<float>(obj.value("feedback").toDouble(0.3)), std::memory_order_relaxed);
    wetDry.store(static_cast<float>(obj.value("wetDry").toDouble(0.3)), std::memory_order_relaxed);
}

} // namespace audio
