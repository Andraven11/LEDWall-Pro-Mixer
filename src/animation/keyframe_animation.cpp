#include "animation/keyframe_animation.h"
#include "compositing/layer.h"
#include "core/logger.h"

#include <algorithm>
#include <cmath>

namespace animation {

// ═══════════════════════════════════════════════════════════════════════════════
//  Name helpers
// ═══════════════════════════════════════════════════════════════════════════════

const char* animPropertyName(AnimProperty prop) noexcept {
    switch (prop) {
    case AnimProperty::PosX:       return "posX";
    case AnimProperty::PosY:       return "posY";
    case AnimProperty::ScaleX:     return "scaleX";
    case AnimProperty::ScaleY:     return "scaleY";
    case AnimProperty::Rotation:   return "rotation";
    case AnimProperty::Opacity:    return "opacity";
    case AnimProperty::CropLeft:   return "cropLeft";
    case AnimProperty::CropRight:  return "cropRight";
    case AnimProperty::CropTop:    return "cropTop";
    case AnimProperty::CropBottom: return "cropBottom";
    }
    return "unknown";
}

const char* interpModeName(InterpMode mode) noexcept {
    switch (mode) {
    case InterpMode::Linear:    return "Linear";
    case InterpMode::EaseIn:    return "EaseIn";
    case InterpMode::EaseOut:   return "EaseOut";
    case InterpMode::EaseInOut: return "EaseInOut";
    case InterpMode::Hold:      return "Hold";
    }
    return "unknown";
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Keyframe JSON
// ═══════════════════════════════════════════════════════════════════════════════

QJsonObject Keyframe::toJson() const {
    QJsonObject obj;
    obj["time"]   = static_cast<double>(timeMs);
    obj["value"]  = static_cast<double>(value);
    obj["interp"] = static_cast<int>(interp);
    return obj;
}

Keyframe Keyframe::fromJson(const QJsonObject& json) {
    Keyframe kf;
    kf.timeMs = static_cast<int64_t>(json.value("time").toDouble(0));
    kf.value  = static_cast<float>(json.value("value").toDouble(0));
    kf.interp = static_cast<InterpMode>(json.value("interp").toInt(0));
    return kf;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  KeyframeTrack
// ═══════════════════════════════════════════════════════════════════════════════

KeyframeTrack::KeyframeTrack(AnimProperty property)
    : m_property(property) {}

void KeyframeTrack::addKeyframe(int64_t timeMs, float value, InterpMode interp) {
    // Replace existing keyframe at same time, or insert in sorted order
    auto it = std::lower_bound(m_keyframes.begin(), m_keyframes.end(), Keyframe{timeMs, 0, {}});
    if (it != m_keyframes.end() && it->timeMs == timeMs) {
        it->value  = value;
        it->interp = interp;
    } else {
        m_keyframes.insert(it, Keyframe{timeMs, value, interp});
    }
}

bool KeyframeTrack::removeKeyframe(int64_t timeMs, int64_t toleranceMs) {
    auto it = std::min_element(m_keyframes.begin(), m_keyframes.end(),
                               [timeMs](const Keyframe& a, const Keyframe& b) {
                                   return std::abs(a.timeMs - timeMs) < std::abs(b.timeMs - timeMs);
                               });
    if (it == m_keyframes.end()) return false;
    if (std::abs(it->timeMs - timeMs) > toleranceMs) return false;
    m_keyframes.erase(it);
    return true;
}

void KeyframeTrack::clear() {
    m_keyframes.clear();
}

float KeyframeTrack::evaluate(int64_t timeMs, float defaultValue) const {
    if (m_keyframes.empty()) return defaultValue;
    if (m_keyframes.size() == 1) return m_keyframes[0].value;

    // Before first keyframe → hold first value
    if (timeMs <= m_keyframes.front().timeMs) return m_keyframes.front().value;

    // After last keyframe → hold last value
    if (timeMs >= m_keyframes.back().timeMs) return m_keyframes.back().value;

    // Find surrounding keyframes
    Keyframe search{timeMs, 0, {}};
    auto upper = std::upper_bound(m_keyframes.begin(), m_keyframes.end(), search);
    auto lower = upper - 1;

    if (lower->interp == InterpMode::Hold) {
        return lower->value;
    }

    // Calculate interpolation factor
    float duration = static_cast<float>(upper->timeMs - lower->timeMs);
    float t = (duration > 0.0f)
                  ? static_cast<float>(timeMs - lower->timeMs) / duration
                  : 0.0f;

    t = applyInterp(t, lower->interp);

    return lower->value + (upper->value - lower->value) * t;
}

int64_t KeyframeTrack::startTime() const {
    return m_keyframes.empty() ? 0 : m_keyframes.front().timeMs;
}

int64_t KeyframeTrack::endTime() const {
    return m_keyframes.empty() ? 0 : m_keyframes.back().timeMs;
}

float KeyframeTrack::applyInterp(float t, InterpMode mode) const {
    switch (mode) {
    case InterpMode::Linear:
        return t;
    case InterpMode::EaseIn:
        return t * t;
    case InterpMode::EaseOut:
        return t * (2.0f - t);
    case InterpMode::EaseInOut: {
        // Smooth S-curve (cubic Hermite)
        return t * t * (3.0f - 2.0f * t);
    }
    case InterpMode::Hold:
        return 0.0f;  // Handled above
    }
    return t;
}

QJsonObject KeyframeTrack::toJson() const {
    QJsonObject obj;
    obj["property"] = static_cast<int>(m_property);
    QJsonArray arr;
    for (const auto& kf : m_keyframes) {
        arr.append(kf.toJson());
    }
    obj["keyframes"] = arr;
    return obj;
}

KeyframeTrack KeyframeTrack::fromJson(const QJsonObject& json) {
    auto prop = static_cast<AnimProperty>(json.value("property").toInt(0));
    KeyframeTrack track(prop);
    const auto arr = json.value("keyframes").toArray();
    for (const auto& val : arr) {
        auto kf = Keyframe::fromJson(val.toObject());
        track.m_keyframes.push_back(kf);
    }
    // Ensure sorted
    std::sort(track.m_keyframes.begin(), track.m_keyframes.end());
    return track;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  KeyframeTimeline
// ═══════════════════════════════════════════════════════════════════════════════

KeyframeTimeline::KeyframeTimeline(const QString& layerId, QObject* parent)
    : QObject(parent)
    , m_layerId(layerId) {}

void KeyframeTimeline::setEnabled(bool enabled) {
    if (m_enabled == enabled) return;
    m_enabled = enabled;
    emit enabledChanged(enabled);
}

KeyframeTrack& KeyframeTimeline::track(AnimProperty property) {
    auto it = m_tracks.find(property);
    if (it == m_tracks.end()) {
        auto [inserted, _] = m_tracks.emplace(property, KeyframeTrack(property));
        return inserted->second;
    }
    return it->second;
}

bool KeyframeTimeline::hasTrack(AnimProperty property) const {
    return m_tracks.contains(property);
}

bool KeyframeTimeline::removeTrack(AnimProperty property) {
    return m_tracks.erase(property) > 0;
}

int64_t KeyframeTimeline::durationMs() const {
    int64_t maxEnd = 0;
    for (const auto& [_, trk] : m_tracks) {
        maxEnd = std::max(maxEnd, trk.endTime());
    }
    return maxEnd;
}

compositing::LayerTransform KeyframeTimeline::evaluateTransform(
    int64_t timeMs,
    const compositing::LayerTransform& base) const {
    compositing::LayerTransform t = base;

    auto evalIfExists = [&](AnimProperty prop, float& target) {
        auto it = m_tracks.find(prop);
        if (it != m_tracks.end() && !it->second.isEmpty()) {
            target = it->second.evaluate(timeMs, target);
        }
    };

    evalIfExists(AnimProperty::PosX,       t.posX);
    evalIfExists(AnimProperty::PosY,       t.posY);
    evalIfExists(AnimProperty::ScaleX,     t.scaleX);
    evalIfExists(AnimProperty::ScaleY,     t.scaleY);
    evalIfExists(AnimProperty::Rotation,   t.rotation);
    evalIfExists(AnimProperty::CropLeft,   t.cropLeft);
    evalIfExists(AnimProperty::CropRight,  t.cropRight);
    evalIfExists(AnimProperty::CropTop,    t.cropTop);
    evalIfExists(AnimProperty::CropBottom, t.cropBottom);

    return t;
}

float KeyframeTimeline::evaluateOpacity(int64_t timeMs, float baseOpacity) const {
    auto it = m_tracks.find(AnimProperty::Opacity);
    if (it != m_tracks.end() && !it->second.isEmpty()) {
        return it->second.evaluate(timeMs, baseOpacity);
    }
    return baseOpacity;
}

void KeyframeTimeline::applyToLayer(compositing::Layer* layer, int64_t timeMs) const {
    if (!layer || !m_enabled) return;

    const auto baseTransform = layer->transform();
    const float baseOpacity  = layer->opacity();

    auto newTransform = evaluateTransform(timeMs, baseTransform);
    float newOpacity  = evaluateOpacity(timeMs, baseOpacity);

    if (!(newTransform == baseTransform)) {
        layer->setTransform(newTransform);
    }
    if (std::abs(newOpacity - baseOpacity) > 0.001f) {
        layer->setOpacity(newOpacity);
    }
}

int KeyframeTimeline::totalKeyframeCount() const {
    int total = 0;
    for (const auto& [_, trk] : m_tracks) {
        total += trk.count();
    }
    return total;
}

QJsonObject KeyframeTimeline::toJson() const {
    QJsonObject obj;
    obj["layerId"]  = m_layerId;
    obj["enabled"]  = m_enabled;
    obj["looping"]  = m_looping;

    QJsonArray tracks;
    for (const auto& [_, trk] : m_tracks) {
        if (!trk.isEmpty()) {
            tracks.append(trk.toJson());
        }
    }
    obj["tracks"] = tracks;
    return obj;
}

KeyframeTimeline* KeyframeTimeline::fromJson(const QJsonObject& json, QObject* parent) {
    auto layerId = json.value("layerId").toString();
    if (layerId.isEmpty()) return nullptr;

    auto* tl = new KeyframeTimeline(layerId, parent);
    tl->m_enabled = json.value("enabled").toBool(true);
    tl->m_looping = json.value("looping").toBool(false);

    const auto tracks = json.value("tracks").toArray();
    for (const auto& val : tracks) {
        auto trk = KeyframeTrack::fromJson(val.toObject());
        tl->m_tracks.emplace(trk.property(), std::move(trk));
    }
    return tl;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  AnimationEngine
// ═══════════════════════════════════════════════════════════════════════════════

AnimationEngine::AnimationEngine(QObject* parent)
    : QObject(parent) {}

void AnimationEngine::addTimeline(KeyframeTimeline* timeline) {
    if (!timeline) return;
    const auto& id = timeline->layerId();

    // Remove existing timeline for this layer
    auto it = m_timelines.find(id);
    if (it != m_timelines.end()) {
        delete it->second;
        m_timelines.erase(it);
    }

    timeline->setParent(this);
    m_timelines[id] = timeline;

    core::Logger::debug(QStringLiteral("Animation: timeline added for layer '%1'").arg(id));
}

bool AnimationEngine::removeTimeline(const QString& layerId) {
    auto it = m_timelines.find(layerId);
    if (it == m_timelines.end()) return false;

    delete it->second;
    m_timelines.erase(it);
    return true;
}

KeyframeTimeline* AnimationEngine::timeline(const QString& layerId) const {
    auto it = m_timelines.find(layerId);
    return (it != m_timelines.end()) ? it->second : nullptr;
}

void AnimationEngine::seekTo(int64_t timeMs) {
    m_currentTimeMs = std::max(int64_t(0), timeMs);

    // Sync per-timeline clocks to the seek position
    for (auto& [_, tl] : m_timelines) {
        if (!tl->isEnabled()) continue;
        const int64_t dur = tl->durationMs();
        if (dur > 0 && tl->isLooping()) {
            tl->setCurrentTimeMs(timeMs % dur);
        } else {
            tl->setCurrentTimeMs(std::min(timeMs, dur > 0 ? dur : timeMs));
        }
    }

    emit timeChanged(m_currentTimeMs);
}

int64_t AnimationEngine::totalDurationMs() const {
    int64_t maxDur = 0;
    for (const auto& [_, tl] : m_timelines) {
        if (tl->isEnabled()) {
            maxDur = std::max(maxDur, tl->durationMs());
        }
    }
    return maxDur;
}

void AnimationEngine::tick(int64_t deltaMs,
                            const std::vector<compositing::Layer*>& layers) {
    if (!m_playing || deltaMs <= 0) return;

    // Advance the global clock (for UI timeline display)
    m_currentTimeMs += deltaMs;

    // Track whether ALL enabled non-looping timelines have finished.
    // If no timelines are enabled, we keep playing (don't auto-stop).
    bool allFinished = true;
    bool anyEnabled  = false;

    // Advance each timeline's per-timeline clock independently
    for (auto& [_, tl] : m_timelines) {
        if (!tl->isEnabled()) continue;
        anyEnabled = true;

        const int64_t dur = tl->durationMs();
        int64_t tlTime = tl->currentTimeMs() + deltaMs;

        if (dur > 0 && tlTime > dur) {
            if (tl->isLooping()) {
                tlTime = tlTime % dur;  // Wrap at this timeline's own duration
            } else {
                tlTime = dur;           // Clamp at end
            }
        }

        tl->setCurrentTimeMs(tlTime);

        // A timeline is "not finished" if it's looping or hasn't reached its end
        if (tl->isLooping() || (dur > 0 && tlTime < dur) || dur == 0) {
            allFinished = false;
        }
    }

    // Stop playback only when all enabled non-looping timelines have finished
    if (anyEnabled && allFinished) {
        m_playing = false;
        emit playbackStateChanged(false);
        emit playbackFinished();
    }

    // Apply each timeline at its own per-timeline time
    for (auto* layer : layers) {
        if (!layer) continue;
        auto it = m_timelines.find(layer->id());
        if (it != m_timelines.end() && it->second->isEnabled()) {
            it->second->applyToLayer(layer, it->second->currentTimeMs());
        }
    }

    emit timeChanged(m_currentTimeMs);
}

void AnimationEngine::play() {
    if (m_playing) return;
    m_playing = true;
    emit playbackStateChanged(true);
    core::Logger::debug(QStringLiteral("Animation: playback started at %1 ms").arg(m_currentTimeMs));
}

void AnimationEngine::pause() {
    if (!m_playing) return;
    m_playing = false;
    emit playbackStateChanged(false);
}

void AnimationEngine::stop() {
    m_playing = false;
    m_currentTimeMs = 0;

    // Reset all per-timeline clocks
    for (auto& [_, tl] : m_timelines) {
        tl->setCurrentTimeMs(0);
    }

    emit playbackStateChanged(false);
    emit timeChanged(0);
}

QJsonObject AnimationEngine::toJson() const {
    QJsonObject obj;
    QJsonArray arr;
    for (const auto& [_, tl] : m_timelines) {
        arr.append(tl->toJson());
    }
    obj["timelines"] = arr;
    obj["version"]   = 1;
    return obj;
}

void AnimationEngine::loadFromJson(const QJsonObject& json) {
    // Clear existing
    for (auto& [_, tl] : m_timelines) {
        delete tl;
    }
    m_timelines.clear();
    m_currentTimeMs = 0;
    m_playing = false;

    const auto arr = json.value("timelines").toArray();
    for (const auto& val : arr) {
        auto* tl = KeyframeTimeline::fromJson(val.toObject(), this);
        if (tl) {
            m_timelines[tl->layerId()] = tl;
        }
    }

    if (!arr.isEmpty()) {
        core::Logger::info(QStringLiteral("Animation: loaded %1 timeline(s)").arg(arr.size()));
    }
}

} // namespace animation
