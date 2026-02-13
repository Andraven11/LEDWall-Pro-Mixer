#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  KeyframeAnimation — Property animation system for layers.
//
//  A keyframe-based animation engine that interpolates layer properties over
//  time.  Each animatable property has its own KeyframeTrack with independent
//  keyframes.  A KeyframeTimeline groups tracks per-layer and drives playback.
//
//  Supported properties (each a separate track):
//    • posX, posY         — position
//    • scaleX, scaleY     — scale
//    • rotation           — rotation (degrees)
//    • opacity            — alpha [0,1]
//    • cropLeft/Right/Top/Bottom — crop edges
//
//  Interpolation modes:
//    • Linear     — straight line between keyframes
//    • EaseIn     — slow start, fast end
//    • EaseOut    — fast start, slow end
//    • EaseInOut  — smooth S-curve
//    • Hold       — no interpolation, snap at keyframe
//
//  Usage:
//    1. Create a KeyframeTimeline for a layer
//    2. Add keyframes to tracks via addKeyframe()
//    3. Call evaluate(timeMs) to get interpolated values
//    4. Apply to layer via applyToLayer()
// ═══════════════════════════════════════════════════════════════════════════════

#include <QObject>
#include <QString>
#include <QJsonObject>
#include <QJsonArray>

#include <vector>
#include <map>
#include <optional>

namespace compositing {
class Layer;
struct LayerTransform;
}

namespace animation {

// ─────────────────────────────────────────────────────────────────────────────
//  Enums
// ─────────────────────────────────────────────────────────────────────────────

/// Animatable layer properties.
enum class AnimProperty {
    PosX,
    PosY,
    ScaleX,
    ScaleY,
    Rotation,
    Opacity,
    CropLeft,
    CropRight,
    CropTop,
    CropBottom,
};

/// How to interpolate between two keyframes.
enum class InterpMode {
    Linear,
    EaseIn,
    EaseOut,
    EaseInOut,
    Hold,       ///< No interpolation — holds previous value until next keyframe
};

/// Returns a human-readable name for the property.
[[nodiscard]] const char* animPropertyName(AnimProperty prop) noexcept;

/// Returns a human-readable name for the interpolation mode.
[[nodiscard]] const char* interpModeName(InterpMode mode) noexcept;

// ─────────────────────────────────────────────────────────────────────────────
//  Keyframe
// ─────────────────────────────────────────────────────────────────────────────

/// A single keyframe: a value at a specific time.
struct Keyframe {
    int64_t     timeMs  = 0;                ///< Absolute time in milliseconds
    float       value   = 0.0f;             ///< Property value at this time
    InterpMode  interp  = InterpMode::Linear; ///< How to interpolate TO the next keyframe

    bool operator<(const Keyframe& other) const noexcept {
        return timeMs < other.timeMs;
    }
    bool operator==(const Keyframe& other) const noexcept {
        return timeMs == other.timeMs;
    }

    [[nodiscard]] QJsonObject toJson() const;
    static Keyframe fromJson(const QJsonObject& json);
};

// ─────────────────────────────────────────────────────────────────────────────
//  KeyframeTrack
// ─────────────────────────────────────────────────────────────────────────────

/// A sequence of keyframes for a single property.
/// Keyframes are always kept sorted by time.
class KeyframeTrack {
public:
    explicit KeyframeTrack(AnimProperty property = AnimProperty::PosX);
    ~KeyframeTrack() = default;

    /// The property this track animates.
    [[nodiscard]] AnimProperty property() const noexcept { return m_property; }

    /// Number of keyframes.
    [[nodiscard]] int count() const { return static_cast<int>(m_keyframes.size()); }

    /// Whether the track has no keyframes.
    [[nodiscard]] bool isEmpty() const noexcept { return m_keyframes.empty(); }

    /// All keyframes (sorted by time).
    [[nodiscard]] const std::vector<Keyframe>& keyframes() const noexcept { return m_keyframes; }

    /// Add or replace a keyframe at the given time.
    void addKeyframe(int64_t timeMs, float value, InterpMode interp = InterpMode::Linear);

    /// Remove the keyframe closest to timeMs (within tolerance).
    bool removeKeyframe(int64_t timeMs, int64_t toleranceMs = 50);

    /// Remove all keyframes.
    void clear();

    /// Get the interpolated value at the given time.
    /// If no keyframes exist, returns defaultValue.
    [[nodiscard]] float evaluate(int64_t timeMs, float defaultValue = 0.0f) const;

    /// Time range of this track [firstKeyframe, lastKeyframe].
    [[nodiscard]] int64_t startTime() const;
    [[nodiscard]] int64_t endTime() const;

    // ── Serialization ────────────────────────────────────────────
    [[nodiscard]] QJsonObject toJson() const;
    static KeyframeTrack fromJson(const QJsonObject& json);

private:
    /// Apply easing function.
    [[nodiscard]] float applyInterp(float t, InterpMode mode) const;

    AnimProperty           m_property;
    std::vector<Keyframe>  m_keyframes;  ///< Sorted by timeMs
};

// ─────────────────────────────────────────────────────────────────────────────
//  KeyframeTimeline
// ─────────────────────────────────────────────────────────────────────────────

/// Groups all keyframe tracks for a single layer.
/// Evaluates all tracks at a given time and can apply results to a Layer.
class KeyframeTimeline : public QObject {
    Q_OBJECT

public:
    explicit KeyframeTimeline(const QString& layerId, QObject* parent = nullptr);
    ~KeyframeTimeline() override = default;

    /// The layer this timeline belongs to.
    [[nodiscard]] QString layerId() const { return m_layerId; }

    /// Whether this timeline is enabled (will be evaluated during playback).
    [[nodiscard]] bool isEnabled() const noexcept { return m_enabled; }
    void setEnabled(bool enabled);

    /// Whether this timeline is looping.
    [[nodiscard]] bool isLooping() const noexcept { return m_looping; }
    void setLooping(bool loop) { m_looping = loop; }

    /// Current per-timeline elapsed time (managed by AnimationEngine).
    [[nodiscard]] int64_t currentTimeMs() const noexcept { return m_currentTimeMs; }
    void setCurrentTimeMs(int64_t ms) { m_currentTimeMs = ms; }

    /// Get or create a track for the given property.
    KeyframeTrack& track(AnimProperty property);

    /// Check if a track exists for the given property.
    [[nodiscard]] bool hasTrack(AnimProperty property) const;

    /// Remove a track for the given property.
    bool removeTrack(AnimProperty property);

    /// All tracks.
    [[nodiscard]] const std::map<AnimProperty, KeyframeTrack>& tracks() const noexcept {
        return m_tracks;
    }

    /// Total duration of this timeline (max endTime across all tracks).
    [[nodiscard]] int64_t durationMs() const;

    /// Evaluate all tracks at the given time and return a transform snapshot.
    /// Properties without tracks are filled from the baseTransform.
    [[nodiscard]] compositing::LayerTransform evaluateTransform(
        int64_t timeMs,
        const compositing::LayerTransform& baseTransform) const;

    /// Evaluate opacity at the given time.
    /// Returns baseOpacity if no opacity track exists.
    [[nodiscard]] float evaluateOpacity(int64_t timeMs, float baseOpacity) const;

    /// Apply evaluated values to the layer.
    void applyToLayer(compositing::Layer* layer, int64_t timeMs) const;

    /// Number of total keyframes across all tracks.
    [[nodiscard]] int totalKeyframeCount() const;

    // ── Serialization ────────────────────────────────────────────
    [[nodiscard]] QJsonObject toJson() const;
    static KeyframeTimeline* fromJson(const QJsonObject& json, QObject* parent = nullptr);

signals:
    void enabledChanged(bool enabled);
    void trackChanged(int property);     ///< AnimProperty as int
    void durationChanged(int64_t durationMs);

private:
    QString                              m_layerId;
    bool                                 m_enabled = true;
    bool                                 m_looping = false;
    std::map<AnimProperty, KeyframeTrack> m_tracks;
    int64_t                              m_currentTimeMs = 0; ///< Per-timeline clock
};

// ─────────────────────────────────────────────────────────────────────────────
//  AnimationEngine
// ─────────────────────────────────────────────────────────────────────────────

/// Manages all keyframe timelines and drives animation playback.
class AnimationEngine : public QObject {
    Q_OBJECT

public:
    explicit AnimationEngine(QObject* parent = nullptr);
    ~AnimationEngine() override = default;

    /// Add a timeline for a layer. Takes ownership.
    void addTimeline(KeyframeTimeline* timeline);

    /// Remove and delete the timeline for a layer.
    bool removeTimeline(const QString& layerId);

    /// Get timeline for a layer (or nullptr).
    [[nodiscard]] KeyframeTimeline* timeline(const QString& layerId) const;

    /// All timelines.
    [[nodiscard]] const std::map<QString, KeyframeTimeline*>& timelines() const noexcept {
        return m_timelines;
    }

    /// Whether animation playback is running.
    [[nodiscard]] bool isPlaying() const noexcept { return m_playing; }

    /// Current playback time.
    [[nodiscard]] int64_t currentTimeMs() const noexcept { return m_currentTimeMs; }

    /// Set current time without playing.
    void seekTo(int64_t timeMs);

    /// Max duration across all timelines.
    [[nodiscard]] int64_t totalDurationMs() const;

    /// Called per render frame to advance animation and apply to layers.
    /// deltaMs is the time since last tick.
    void tick(int64_t deltaMs, const std::vector<compositing::Layer*>& layers);

public slots:
    void play();
    void pause();
    void stop();

signals:
    void playbackStateChanged(bool playing);
    void timeChanged(int64_t timeMs);
    void playbackFinished();

    // ── Serialization ────────────────────────────────────────────
public:
    [[nodiscard]] QJsonObject toJson() const;
    void loadFromJson(const QJsonObject& json);

private:
    std::map<QString, KeyframeTimeline*>  m_timelines; ///< Owned, keyed by layerId
    bool     m_playing       = false;
    int64_t  m_currentTimeMs = 0;
};

} // namespace animation
