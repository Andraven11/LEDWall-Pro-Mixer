#pragma once

#include "audio/audio_effect.h"

#include <QJsonArray>
#include <QMutex>
#include <vector>
#include <memory>

namespace audio {

/**
 * @brief Ordered chain of audio effects applied to a single channel.
 *
 * Processing order: EQ → Compressor → Limiter → Delay (configurable).
 *
 * Thread safety:
 *   - process() is lock-free (reads shared_ptr atomically via snapshot)
 *   - add/remove/reorder use mutex (UI thread only)
 */
class AudioEffectChain {
public:
    AudioEffectChain();
    ~AudioEffectChain();

    /// Process audio through all enabled effects in order. RT-safe.
    void process(float* data, int frames, int channels, int sampleRate);

    /// Add an effect to the end of the chain
    void addEffect(std::shared_ptr<AudioEffect> effect);

    /// Remove effect at index
    void removeEffect(int index);

    /// Number of effects
    [[nodiscard]] int count() const;

    /// Access effect by index (returns nullptr if out of range)
    [[nodiscard]] std::shared_ptr<AudioEffect> effect(int index) const;

    /// Get effect by type name
    [[nodiscard]] std::shared_ptr<AudioEffect> findByType(const QString& typeName) const;

    /// Clear all effects
    void clear();

    /// Enable/disable entire chain
    [[nodiscard]] bool isEnabled() const { return m_enabled.load(std::memory_order_relaxed); }
    void setEnabled(bool enabled) { m_enabled.store(enabled, std::memory_order_relaxed); }

    /// Serialize
    [[nodiscard]] QJsonObject toJson() const;
    void fromJson(const QJsonObject& obj);

    /// Create a default chain with all standard effects (EQ, Compressor, Limiter, Delay)
    static std::unique_ptr<AudioEffectChain> createDefault();

private:
    // Snapshot-based lock-free read: m_effects is copied under lock when modified,
    // process() reads the snapshot without locking.
    std::vector<std::shared_ptr<AudioEffect>> m_effects;
    mutable QMutex m_mutex;
    std::atomic<bool> m_enabled{true};
};

} // namespace audio
