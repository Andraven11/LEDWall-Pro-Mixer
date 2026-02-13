#pragma once

#include "audio/audio_types.h"

#include <atomic>
#include <cstdint>
#include <cstring>
#include <vector>

#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable: 4324) // structure padded due to alignas — intentional
#endif

namespace audio {

/**
 * @brief Lock-free single-producer single-consumer ring buffer for audio data.
 *
 * Designed for real-time audio threading:
 * - Producer (decode thread) writes PCM samples
 * - Consumer (audio backend / mixer thread) reads samples
 * - No mutexes — uses atomic read/write indices with acquire/release ordering
 *
 * All data is stored as contiguous float samples in interleaved format:
 *   [L0, R0, L1, R1, L2, R2, ...]
 *
 * The capacity is always a power-of-two for efficient modular arithmetic.
 */
class AudioBuffer {
public:
    /// Construct a ring buffer with given capacity in frames.
    /// @param capacityFrames  Number of audio frames (rounded up to power-of-two)
    /// @param channels        Number of interleaved channels per frame
    explicit AudioBuffer(int capacityFrames = 8192, int channels = kDefaultChannels);
    ~AudioBuffer() = default;

    // Non-copyable, movable
    AudioBuffer(const AudioBuffer&) = delete;
    AudioBuffer& operator=(const AudioBuffer&) = delete;
    AudioBuffer(AudioBuffer&&) noexcept;
    AudioBuffer& operator=(AudioBuffer&&) noexcept;

    // ── Producer API (single writer thread) ──────────────────────

    /**
     * @brief Write interleaved float samples into the buffer.
     * @param data    Pointer to interleaved float samples
     * @param frames  Number of frames to write
     * @return Number of frames actually written (may be less if buffer is full)
     */
    int write(const float* data, int frames);

    /**
     * @brief Write silence (zeros) into the buffer.
     * @param frames  Number of silent frames to write
     * @return Number of frames actually written
     */
    int writeSilence(int frames);

    // ── Consumer API (single reader thread) ──────────────────────

    /**
     * @brief Read interleaved float samples from the buffer.
     * @param dest    Destination buffer for interleaved float samples
     * @param frames  Number of frames to read
     * @return Number of frames actually read (may be less if buffer has insufficient data)
     */
    int read(float* dest, int frames);

    /**
     * @brief Peek at samples without consuming them.
     * @param dest    Destination buffer
     * @param frames  Number of frames to peek
     * @return Number of frames actually peeked
     */
    int peek(float* dest, int frames) const;

    /**
     * @brief Skip/discard frames without reading them.
     * @param frames  Number of frames to skip
     * @return Number of frames actually skipped
     */
    int skip(int frames);

    // ── State queries (thread-safe) ──────────────────────────────

    /// Number of frames available for reading
    [[nodiscard]] int availableRead() const noexcept;

    /// Number of frames available for writing
    [[nodiscard]] int availableWrite() const noexcept;

    /// Total capacity in frames
    [[nodiscard]] int capacity() const noexcept { return m_capacityFrames; }

    /// Number of channels
    [[nodiscard]] int channels() const noexcept { return m_channels; }

    /// Whether the buffer is empty
    [[nodiscard]] bool isEmpty() const noexcept { return availableRead() == 0; }

    /// Whether the buffer is full
    [[nodiscard]] bool isFull() const noexcept { return availableWrite() == 0; }

    /// Reset the buffer (clear all data). NOT thread-safe — call only when idle.
    void reset();

private:
    /// Round up to next power of two
    static int nextPowerOfTwo(int v) noexcept;

    int                   m_capacityFrames; ///< Capacity in frames (power-of-two)
    int                   m_channels;       ///< Channels per frame
    int                   m_capacitySamples;///< Total sample slots (frames × channels)
    std::vector<float>    m_data;           ///< Interleaved sample storage

    // Atomic indices (in samples, not frames)
    alignas(64) std::atomic<int> m_writePos{0};
    alignas(64) std::atomic<int> m_readPos{0};
};

} // namespace audio

#ifdef _MSC_VER
#pragma warning(pop)
#endif
