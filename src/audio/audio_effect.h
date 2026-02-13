#pragma once

#include <QString>
#include <QJsonObject>
#include <atomic>
#include <cstdint>

namespace audio {

/**
 * @brief Base class for real-time audio DSP effects.
 *
 * All effects process interleaved float audio in-place.
 * Parameter changes use atomics — safe to call from UI while mixer reads on RT thread.
 * No heap allocation allowed in process().
 */
class AudioEffect {
public:
    virtual ~AudioEffect() = default;

    /// Effect type identifier
    [[nodiscard]] virtual QString typeName() const = 0;

    /// Display name for UI
    [[nodiscard]] virtual QString displayName() const = 0;

    /// Process audio in-place. Called on RT thread — must be lock-free.
    /// @param data      Interleaved float samples [L0, R0, L1, R1, ...]
    /// @param frames    Number of audio frames
    /// @param channels  Number of channels per frame (typically 2)
    /// @param sampleRate Sample rate in Hz (typically 48000)
    virtual void process(float* data, int frames, int channels, int sampleRate) = 0;

    /// Reset internal state (e.g., filter history, delay lines)
    virtual void reset() = 0;

    /// Serialize parameters to JSON
    [[nodiscard]] virtual QJsonObject toJson() const = 0;

    /// Deserialize parameters from JSON
    virtual void fromJson(const QJsonObject& obj) = 0;

    /// Whether this effect is enabled (bypassed when disabled)
    [[nodiscard]] bool isEnabled() const { return m_enabled.load(std::memory_order_relaxed); }
    void setEnabled(bool enabled) { m_enabled.store(enabled, std::memory_order_relaxed); }

protected:
    std::atomic<bool> m_enabled{true};
};

} // namespace audio
