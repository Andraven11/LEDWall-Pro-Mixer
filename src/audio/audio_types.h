#pragma once

#include <cstdint>
#include <cmath>

namespace audio {

// ── Constants ────────────────────────────────────────────────────

/// Default sample rate for the audio engine (48 kHz broadcast standard)
inline constexpr int kDefaultSampleRate = 48000;

/// Default number of audio channels (stereo)
inline constexpr int kDefaultChannels = 2;

/// Default bits per sample (32-bit float for internal processing)
inline constexpr int kDefaultBitsPerSample = 32;

/// Default buffer size in frames (1024 frames ≈ 21.3 ms at 48 kHz)
inline constexpr int kDefaultBufferFrames = 1024;

/// Maximum number of audio channels supported per bus
inline constexpr int kMaxChannels = 8;

/// VU meter fall-off rate (dB per second)
inline constexpr float kVUFalloffDbPerSec = 26.0f;

/// VU meter peak hold time (seconds)
inline constexpr float kPeakHoldTimeSec = 2.0f;

/// Silence threshold in dB
inline constexpr float kSilenceThresholdDb = -96.0f;

/// Clipping threshold in dB
inline constexpr float kClippingThresholdDb = -0.1f;

// ── Sample format ────────────────────────────────────────────────

enum class SampleFormat {
    Unknown,
    Int16,      ///< Signed 16-bit integer (CD quality)
    Int24,      ///< Signed 24-bit integer (packed)
    Int32,      ///< Signed 32-bit integer
    Float32,    ///< 32-bit IEEE float [-1.0, 1.0] — internal format
    Float64,    ///< 64-bit IEEE float
};

/// Bytes per sample for a given format
[[nodiscard]] inline constexpr int bytesPerSample(SampleFormat fmt) noexcept {
    switch (fmt) {
        case SampleFormat::Int16:   return 2;
        case SampleFormat::Int24:   return 3;
        case SampleFormat::Int32:   return 4;
        case SampleFormat::Float32: return 4;
        case SampleFormat::Float64: return 8;
        default:                    return 0;
    }
}

// ── Audio format descriptor ──────────────────────────────────────

struct AudioFormat {
    int          sampleRate = kDefaultSampleRate;
    int          channels   = kDefaultChannels;
    SampleFormat format     = SampleFormat::Float32;

    /// Bytes per frame (one sample per channel)
    [[nodiscard]] int bytesPerFrame() const noexcept {
        return bytesPerSample(format) * channels;
    }

    /// Bytes per second at this format
    [[nodiscard]] int bytesPerSecond() const noexcept {
        return bytesPerFrame() * sampleRate;
    }

    /// Duration of N frames in seconds
    [[nodiscard]] double framesToSeconds(int64_t frames) const noexcept {
        return sampleRate > 0 ? static_cast<double>(frames) / sampleRate : 0.0;
    }

    /// Number of frames in the given duration
    [[nodiscard]] int64_t secondsToFrames(double seconds) const noexcept {
        return static_cast<int64_t>(seconds * sampleRate);
    }

    [[nodiscard]] bool operator==(const AudioFormat& o) const noexcept {
        return sampleRate == o.sampleRate && channels == o.channels && format == o.format;
    }
    [[nodiscard]] bool operator!=(const AudioFormat& o) const noexcept {
        return !(*this == o);
    }
};

// ── Utility functions ────────────────────────────────────────────

/// Convert linear amplitude to decibels
[[nodiscard]] inline float linearToDb(float linear) noexcept {
    if (linear <= 0.0f) return kSilenceThresholdDb;
    return 20.0f * std::log10(linear);
}

/// Convert decibels to linear amplitude
[[nodiscard]] inline float dbToLinear(float db) noexcept {
    if (db <= kSilenceThresholdDb) return 0.0f;
    return std::pow(10.0f, db / 20.0f);
}

/// Clamp a sample to [-1.0, 1.0]
[[nodiscard]] inline float clampSample(float sample) noexcept {
    if (sample > 1.0f) return 1.0f;
    if (sample < -1.0f) return -1.0f;
    return sample;
}

/// Equal-power pan law: returns {left_gain, right_gain} for pan [-1, 1]
/// Uses constant-power (-3 dB center) pan law
struct PanGains {
    float left;
    float right;
};

[[nodiscard]] inline PanGains equalPowerPan(float pan) noexcept {
    // pan: -1.0 = full left, 0.0 = center, +1.0 = full right
    const float p = (pan + 1.0f) * 0.5f; // map to [0, 1]
    const float angle = p * 1.5707963f;   // π/2
    return { std::cos(angle), std::sin(angle) };
}

} // namespace audio
