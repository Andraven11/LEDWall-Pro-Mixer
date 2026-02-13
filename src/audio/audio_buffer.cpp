#include "audio/audio_buffer.h"

#include <algorithm>

namespace audio {

// ── Construction ─────────────────────────────────────────────────

AudioBuffer::AudioBuffer(int capacityFrames, int channels)
    : m_capacityFrames(nextPowerOfTwo(std::max(64, capacityFrames)))
    , m_channels(std::max(1, channels))
    , m_capacitySamples(m_capacityFrames * m_channels)
    , m_data(static_cast<size_t>(m_capacitySamples), 0.0f)
{
}

AudioBuffer::AudioBuffer(AudioBuffer&& other) noexcept
    : m_data(std::move(other.m_data))
    , m_capacityFrames(other.m_capacityFrames)
    , m_channels(other.m_channels)
    , m_capacitySamples(other.m_capacitySamples)
    , m_writePos(other.m_writePos.load(std::memory_order_relaxed))
    , m_readPos(other.m_readPos.load(std::memory_order_relaxed))
{
    other.m_capacityFrames = 0;
    other.m_channels = 0;
    other.m_capacitySamples = 0;
}

AudioBuffer& AudioBuffer::operator=(AudioBuffer&& other) noexcept {
    if (this != &other) {
        m_data = std::move(other.m_data);
        m_capacityFrames = other.m_capacityFrames;
        m_channels = other.m_channels;
        m_capacitySamples = other.m_capacitySamples;
        m_writePos.store(other.m_writePos.load(std::memory_order_relaxed), std::memory_order_relaxed);
        m_readPos.store(other.m_readPos.load(std::memory_order_relaxed), std::memory_order_relaxed);
        other.m_capacityFrames = 0;
        other.m_channels = 0;
        other.m_capacitySamples = 0;
    }
    return *this;
}

// ── Producer API ─────────────────────────────────────────────────

int AudioBuffer::write(const float* data, int frames) {
    if (frames <= 0 || !data) return 0;

    const int avail = availableWrite();
    const int toWrite = std::min(frames, avail);
    if (toWrite == 0) return 0;

    const int wp = m_writePos.load(std::memory_order_relaxed);
    const int samples = toWrite * m_channels;

    // Write may wrap around the ring buffer
    const int firstChunk = std::min(samples, m_capacitySamples - wp);
    std::memcpy(m_data.data() + wp, data, static_cast<size_t>(firstChunk) * sizeof(float));

    if (firstChunk < samples) {
        // Wrap around
        std::memcpy(m_data.data(), data + firstChunk,
                    static_cast<size_t>(samples - firstChunk) * sizeof(float));
    }

    // Release: ensure data is visible before advancing write position
    m_writePos.store((wp + samples) % m_capacitySamples, std::memory_order_release);
    return toWrite;
}

int AudioBuffer::writeSilence(int frames) {
    if (frames <= 0) return 0;

    const int avail = availableWrite();
    const int toWrite = std::min(frames, avail);
    if (toWrite == 0) return 0;

    const int wp = m_writePos.load(std::memory_order_relaxed);
    const int samples = toWrite * m_channels;

    const int firstChunk = std::min(samples, m_capacitySamples - wp);
    std::memset(m_data.data() + wp, 0, static_cast<size_t>(firstChunk) * sizeof(float));

    if (firstChunk < samples) {
        std::memset(m_data.data(), 0, static_cast<size_t>(samples - firstChunk) * sizeof(float));
    }

    m_writePos.store((wp + samples) % m_capacitySamples, std::memory_order_release);
    return toWrite;
}

// ── Consumer API ─────────────────────────────────────────────────

int AudioBuffer::read(float* dest, int frames) {
    if (frames <= 0 || !dest) return 0;

    const int avail = availableRead();
    const int toRead = std::min(frames, avail);
    if (toRead == 0) return 0;

    const int rp = m_readPos.load(std::memory_order_relaxed);
    const int samples = toRead * m_channels;

    const int firstChunk = std::min(samples, m_capacitySamples - rp);
    std::memcpy(dest, m_data.data() + rp, static_cast<size_t>(firstChunk) * sizeof(float));

    if (firstChunk < samples) {
        std::memcpy(dest + firstChunk, m_data.data(),
                    static_cast<size_t>(samples - firstChunk) * sizeof(float));
    }

    // Release: ensure read is complete before advancing read position
    m_readPos.store((rp + samples) % m_capacitySamples, std::memory_order_release);
    return toRead;
}

int AudioBuffer::peek(float* dest, int frames) const {
    if (frames <= 0 || !dest) return 0;

    const int avail = availableRead();
    const int toRead = std::min(frames, avail);
    if (toRead == 0) return 0;

    const int rp = m_readPos.load(std::memory_order_acquire);
    const int samples = toRead * m_channels;

    const int firstChunk = std::min(samples, m_capacitySamples - rp);
    std::memcpy(dest, m_data.data() + rp, static_cast<size_t>(firstChunk) * sizeof(float));

    if (firstChunk < samples) {
        std::memcpy(dest + firstChunk, m_data.data(),
                    static_cast<size_t>(samples - firstChunk) * sizeof(float));
    }

    // Do not advance read position
    return toRead;
}

int AudioBuffer::skip(int frames) {
    if (frames <= 0) return 0;

    const int avail = availableRead();
    const int toSkip = std::min(frames, avail);
    if (toSkip == 0) return 0;

    const int rp = m_readPos.load(std::memory_order_relaxed);
    const int samples = toSkip * m_channels;

    m_readPos.store((rp + samples) % m_capacitySamples, std::memory_order_release);
    return toSkip;
}

// ── State queries ────────────────────────────────────────────────

int AudioBuffer::availableRead() const noexcept {
    const int wp = m_writePos.load(std::memory_order_acquire);
    const int rp = m_readPos.load(std::memory_order_acquire);
    const int samples = (wp - rp + m_capacitySamples) % m_capacitySamples;
    return samples / m_channels;
}

int AudioBuffer::availableWrite() const noexcept {
    // Reserve one frame to distinguish full from empty
    return m_capacityFrames - 1 - availableRead();
}

void AudioBuffer::reset() {
    m_writePos.store(0, std::memory_order_relaxed);
    m_readPos.store(0, std::memory_order_relaxed);
}

// ── Helpers ──────────────────────────────────────────────────────

int AudioBuffer::nextPowerOfTwo(int v) noexcept {
    v--;
    v |= v >> 1;
    v |= v >> 2;
    v |= v >> 4;
    v |= v >> 8;
    v |= v >> 16;
    v++;
    return v;
}

} // namespace audio
