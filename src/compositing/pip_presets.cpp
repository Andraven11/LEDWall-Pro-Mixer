#include "compositing/pip_presets.h"
#include "animation/keyframe_animation.h"
#include "core/logger.h"

#include <QJsonArray>
#include <algorithm>
#include <cmath>

namespace compositing {

// ═══════════════════════════════════════════════════════════════════════════════
//  PiP Transition helpers
// ═══════════════════════════════════════════════════════════════════════════════

const char* pipTransitionTypeName(PiPTransitionType type) noexcept {
    switch (type) {
    case PiPTransitionType::None:    return "None";
    case PiPTransitionType::FlyIn:   return "Fly In";
    case PiPTransitionType::FlyOut:  return "Fly Out";
    case PiPTransitionType::Bounce:  return "Bounce";
    case PiPTransitionType::Resize:  return "Resize";
    case PiPTransitionType::FadeIn:  return "Fade In";
    }
    return "Unknown";
}

QJsonObject PiPTransitionParams::toJson() const {
    QJsonObject obj;
    obj["type"]       = static_cast<int>(type);
    obj["dir"]        = static_cast<int>(dir);
    obj["durationMs"] = durationMs;
    obj["easeInOut"]  = easeInOut;
    return obj;
}

PiPTransitionParams PiPTransitionParams::fromJson(const QJsonObject& json) {
    PiPTransitionParams p;
    p.type       = static_cast<PiPTransitionType>(json.value("type").toInt(0));
    p.dir        = static_cast<PiPTransitionDir>(json.value("dir").toInt(0));
    p.durationMs = json.value("durationMs").toInt(400);
    p.easeInOut  = json.value("easeInOut").toBool(true);
    return p;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  PiPDecoration JSON
// ═══════════════════════════════════════════════════════════════════════════════

QJsonObject PiPDecoration::toJson() const {
    QJsonObject obj;
    obj["hasBorder"]    = hasBorder;
    obj["borderWidth"]  = static_cast<double>(borderWidth);
    obj["borderColor"]  = borderColor.name(QColor::HexArgb);
    obj["hasShadow"]    = hasShadow;
    obj["shadowOffset"] = static_cast<double>(shadowOffset);
    obj["shadowBlur"]   = static_cast<double>(shadowBlur);
    obj["shadowColor"]  = shadowColor.name(QColor::HexArgb);
    obj["cornerRadius"] = static_cast<double>(cornerRadius);
    return obj;
}

PiPDecoration PiPDecoration::fromJson(const QJsonObject& json) {
    PiPDecoration d;
    d.hasBorder    = json.value("hasBorder").toBool(false);
    d.borderWidth  = static_cast<float>(json.value("borderWidth").toDouble(0.003));
    d.borderColor  = QColor(json.value("borderColor").toString("#c8ffffff"));
    d.hasShadow    = json.value("hasShadow").toBool(false);
    d.shadowOffset = static_cast<float>(json.value("shadowOffset").toDouble(0.005));
    d.shadowBlur   = static_cast<float>(json.value("shadowBlur").toDouble(0.01));
    d.shadowColor  = QColor(json.value("shadowColor").toString("#80000000"));
    d.cornerRadius = static_cast<float>(json.value("cornerRadius").toDouble(0.0));
    return d;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  PiPPreset JSON
// ═══════════════════════════════════════════════════════════════════════════════

QJsonObject PiPPreset::toJson() const {
    QJsonObject obj;
    obj["name"]     = name;
    obj["category"] = category;
    obj["builtIn"]  = isBuiltIn;

    // Serialize transform inline
    QJsonObject tObj;
    tObj["posX"]       = static_cast<double>(transform.posX);
    tObj["posY"]       = static_cast<double>(transform.posY);
    tObj["scaleX"]     = static_cast<double>(transform.scaleX);
    tObj["scaleY"]     = static_cast<double>(transform.scaleY);
    tObj["rotation"]   = static_cast<double>(transform.rotation);
    tObj["anchorX"]    = static_cast<double>(transform.anchorX);
    tObj["anchorY"]    = static_cast<double>(transform.anchorY);
    tObj["cropLeft"]   = static_cast<double>(transform.cropLeft);
    tObj["cropRight"]  = static_cast<double>(transform.cropRight);
    tObj["cropTop"]    = static_cast<double>(transform.cropTop);
    tObj["cropBottom"] = static_cast<double>(transform.cropBottom);
    obj["transform"] = tObj;

    obj["decoration"] = decoration.toJson();
    obj["transition"] = transition.toJson();
    return obj;
}

PiPPreset PiPPreset::fromJson(const QJsonObject& json) {
    PiPPreset p;
    p.name      = json.value("name").toString();
    p.category  = json.value("category").toString();
    p.isBuiltIn = json.value("builtIn").toBool(false);

    const auto tObj = json.value("transform").toObject();
    p.transform.posX       = static_cast<float>(tObj.value("posX").toDouble(0.0));
    p.transform.posY       = static_cast<float>(tObj.value("posY").toDouble(0.0));
    p.transform.scaleX     = static_cast<float>(tObj.value("scaleX").toDouble(1.0));
    p.transform.scaleY     = static_cast<float>(tObj.value("scaleY").toDouble(1.0));
    p.transform.rotation   = static_cast<float>(tObj.value("rotation").toDouble(0.0));
    p.transform.anchorX    = static_cast<float>(tObj.value("anchorX").toDouble(0.5));
    p.transform.anchorY    = static_cast<float>(tObj.value("anchorY").toDouble(0.5));
    p.transform.cropLeft   = static_cast<float>(tObj.value("cropLeft").toDouble(0.0));
    p.transform.cropRight  = static_cast<float>(tObj.value("cropRight").toDouble(0.0));
    p.transform.cropTop    = static_cast<float>(tObj.value("cropTop").toDouble(0.0));
    p.transform.cropBottom = static_cast<float>(tObj.value("cropBottom").toDouble(0.0));

    p.decoration = PiPDecoration::fromJson(json.value("decoration").toObject());
    p.transition = PiPTransitionParams::fromJson(json.value("transition").toObject());
    return p;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  PiPPresetLibrary
// ═══════════════════════════════════════════════════════════════════════════════

PiPPresetLibrary::PiPPresetLibrary() {
    createBuiltInPresets();
}

void PiPPresetLibrary::createBuiltInPresets() {
    m_presets.clear();

    // Padding from edges
    constexpr float pad = 0.02f;

    // ── Corner presets (3 sizes × 4 corners = 12) ────────────────
    struct CornerDef {
        const char* suffix;
        float x;
        float y;
    };
    struct SizeDef {
        const char* prefix;
        float w;
        float h;
    };

    const SizeDef sizes[] = {
        {"Small",    0.20f, 0.20f},
        {"Medium",   0.30f, 0.30f},
        {"Large",    0.40f, 0.40f},
    };

    const CornerDef corners[] = {
        {"Top-Left",             pad,         pad},
        {"Top-Right",            1.0f - pad,  pad},
        {"Bottom-Left",          pad,         1.0f - pad},
        {"Bottom-Right",         1.0f - pad,  1.0f - pad},
    };

    PiPDecoration cornerDecor;
    cornerDecor.hasBorder   = true;
    cornerDecor.borderWidth = 0.003f;
    cornerDecor.borderColor = QColor(255, 255, 255, 200);
    cornerDecor.hasShadow   = true;
    cornerDecor.shadowOffset = 0.004f;
    cornerDecor.shadowBlur  = 0.008f;

    for (const auto& sz : sizes) {
        for (const auto& c : corners) {
            PiPPreset p;
            p.name = QStringLiteral("%1 — %2").arg(c.suffix, sz.prefix);
            p.category = QStringLiteral("Corner");
            p.isBuiltIn = true;

            // Compute position so the PiP is within the corner
            float fx = c.x;
            float fy = c.y;
            // If right-aligned, offset left by width
            if (fx > 0.5f) fx -= sz.w;
            // If bottom-aligned, offset up by height
            if (fy > 0.5f) fy -= sz.h;

            p.transform.posX   = fx;
            p.transform.posY   = fy;
            p.transform.scaleX = sz.w;
            p.transform.scaleY = sz.h;
            p.decoration = cornerDecor;

            m_presets.push_back(std::move(p));
        }
    }

    // ── Split-screen presets ─────────────────────────────────────
    {
        PiPPreset left;
        left.name = QStringLiteral("Split Left");
        left.category = QStringLiteral("Split");
        left.transform.posX = 0.0f;
        left.transform.posY = 0.0f;
        left.transform.scaleX = 0.5f;
        left.transform.scaleY = 1.0f;
        m_presets.push_back(std::move(left));

        PiPPreset right;
        right.name = QStringLiteral("Split Right");
        right.category = QStringLiteral("Split");
        right.transform.posX = 0.5f;
        right.transform.posY = 0.0f;
        right.transform.scaleX = 0.5f;
        right.transform.scaleY = 1.0f;
        m_presets.push_back(std::move(right));

        PiPPreset top;
        top.name = QStringLiteral("Split Top");
        top.category = QStringLiteral("Split");
        top.transform.posX = 0.0f;
        top.transform.posY = 0.0f;
        top.transform.scaleX = 1.0f;
        top.transform.scaleY = 0.5f;
        m_presets.push_back(std::move(top));

        PiPPreset bottom;
        bottom.name = QStringLiteral("Split Bottom");
        bottom.category = QStringLiteral("Split");
        bottom.transform.posX = 0.0f;
        bottom.transform.posY = 0.5f;
        bottom.transform.scaleX = 1.0f;
        bottom.transform.scaleY = 0.5f;
        m_presets.push_back(std::move(bottom));
    }

    // ── Grid 2×2 ─────────────────────────────────────────────────
    {
        const float gs = 0.5f;  // grid cell size
        const QString cat = QStringLiteral("Grid");
        const char* names[] = {"Grid 2×2 — A", "Grid 2×2 — B",
                               "Grid 2×2 — C", "Grid 2×2 — D"};
        float positions[][2] = {{0.0f, 0.0f}, {0.5f, 0.0f},
                                {0.0f, 0.5f}, {0.5f, 0.5f}};
        for (int i = 0; i < 4; ++i) {
            PiPPreset p;
            p.name = QString::fromLatin1(names[i]);
            p.category = cat;
            p.transform.posX = positions[i][0];
            p.transform.posY = positions[i][1];
            p.transform.scaleX = gs;
            p.transform.scaleY = gs;
            m_presets.push_back(std::move(p));
        }
    }

    // ── Grid 3×3 ─────────────────────────────────────────────────
    {
        const float gs = 1.0f / 3.0f;
        const QString cat = QStringLiteral("Grid");
        int idx = 0;
        for (int row = 0; row < 3; ++row) {
            for (int col = 0; col < 3; ++col) {
                PiPPreset p;
                p.name = QStringLiteral("Grid 3×3 — %1").arg(QChar('A' + idx));
                p.category = cat;
                p.transform.posX = col * gs;
                p.transform.posY = row * gs;
                p.transform.scaleX = gs;
                p.transform.scaleY = gs;
                ++idx;
                m_presets.push_back(std::move(p));
            }
        }
    }

    // ── Full-screen ──────────────────────────────────────────────
    {
        PiPPreset fs;
        fs.name = QStringLiteral("Full Screen");
        fs.category = QStringLiteral("Base");
        // Default identity transform
        m_presets.push_back(std::move(fs));
    }

    // ── Center thirds ────────────────────────────────────────────
    {
        PiPPreset center;
        center.name = QStringLiteral("Center (1/3)");
        center.category = QStringLiteral("Base");
        center.transform.posX   = 1.0f / 3.0f;
        center.transform.posY   = 1.0f / 3.0f;
        center.transform.scaleX = 1.0f / 3.0f;
        center.transform.scaleY = 1.0f / 3.0f;
        center.decoration.hasBorder = true;
        center.decoration.borderWidth = 0.002f;
        m_presets.push_back(std::move(center));
    }

    core::Logger::info(QStringLiteral("PiP preset library: %1 built-in presets loaded")
                           .arg(m_presets.size()));
}

std::vector<PiPPreset> PiPPresetLibrary::presetsByCategory(const QString& category) const {
    std::vector<PiPPreset> result;
    for (const auto& p : m_presets) {
        if (p.category == category) {
            result.push_back(p);
        }
    }
    return result;
}

std::vector<QString> PiPPresetLibrary::categories() const {
    std::vector<QString> cats;
    for (const auto& p : m_presets) {
        if (std::find(cats.begin(), cats.end(), p.category) == cats.end()) {
            cats.push_back(p.category);
        }
    }
    return cats;
}

const PiPPreset* PiPPresetLibrary::findPreset(const QString& name) const {
    for (const auto& p : m_presets) {
        if (p.name == name) return &p;
    }
    return nullptr;
}

void PiPPresetLibrary::addUserPreset(const PiPPreset& preset) {
    PiPPreset p = preset;
    p.isBuiltIn = false;
    m_presets.push_back(std::move(p));
    core::Logger::info(QStringLiteral("PiP preset added: '%1'").arg(preset.name));
}

bool PiPPresetLibrary::removeUserPreset(const QString& name) {
    auto it = std::find_if(m_presets.begin(), m_presets.end(),
                           [&](const PiPPreset& p) { return p.name == name && !p.isBuiltIn; });
    if (it == m_presets.end()) return false;

    m_presets.erase(it);
    core::Logger::info(QStringLiteral("PiP preset removed: '%1'").arg(name));
    return true;
}

QJsonObject PiPPresetLibrary::toJson() const {
    QJsonObject obj;
    QJsonArray arr;
    for (const auto& p : m_presets) {
        if (!p.isBuiltIn) {
            arr.append(p.toJson());
        }
    }
    obj["userPresets"] = arr;
    obj["version"] = 1;
    return obj;
}

void PiPPresetLibrary::loadFromJson(const QJsonObject& json) {
    // Rebuild built-in presets
    createBuiltInPresets();

    // Load user presets
    const auto arr = json.value("userPresets").toArray();
    for (const auto& val : arr) {
        auto preset = PiPPreset::fromJson(val.toObject());
        preset.isBuiltIn = false;
        m_presets.push_back(std::move(preset));
    }

    if (!arr.isEmpty()) {
        core::Logger::info(QStringLiteral("PiP: loaded %1 user preset(s)").arg(arr.size()));
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Animated preset application
// ═══════════════════════════════════════════════════════════════════════════════

std::unique_ptr<animation::KeyframeTimeline> PiPPresetLibrary::applyPresetAnimated(
    Layer* layer, const PiPPreset& preset) const
{
    if (!layer) return nullptr;

    const auto& tp = preset.transition;

    // Instant — just set the transform directly (legacy behavior)
    if (tp.type == PiPTransitionType::None) {
        layer->setTransform(preset.transform);
        return nullptr;
    }

    const LayerTransform from = layer->transform();
    const LayerTransform& to = preset.transform;
    const int dur = std::max(tp.durationMs, 50);  // clamp minimum
    const auto interpMode = tp.easeInOut ? animation::InterpMode::EaseInOut
                                         : animation::InterpMode::Linear;

    // Determine off-screen start/end position for Fly transitions.
    // The reference transform determines direction inference and offsets:
    //   FlyIn/Bounce → use 'to' (target);  FlyOut → use 'from' (current).
    auto offScreenPos = [](const LayerTransform& ref, PiPTransitionDir dir)
        -> std::pair<float, float>
    {
        PiPTransitionDir d = dir;
        if (d == PiPTransitionDir::Auto) {
            const float cx = ref.posX + ref.scaleX * 0.5f;
            const float cy = ref.posY + ref.scaleY * 0.5f;
            if (cx < 0.25f)      d = PiPTransitionDir::Left;
            else if (cx > 0.75f) d = PiPTransitionDir::Right;
            else if (cy < 0.25f) d = PiPTransitionDir::Top;
            else                 d = PiPTransitionDir::Bottom;
        }
        switch (d) {
        case PiPTransitionDir::Left:   return {-ref.scaleX - 0.05f, ref.posY};
        case PiPTransitionDir::Right:  return {1.0f + 0.05f, ref.posY};
        case PiPTransitionDir::Top:    return {ref.posX, -ref.scaleY - 0.05f};
        case PiPTransitionDir::Bottom: return {ref.posX, 1.0f + 0.05f};
        default:                       return {-ref.scaleX - 0.05f, ref.posY};
        }
    };

    // Build the start and end transforms based on transition type
    LayerTransform startT = from;
    LayerTransform endT   = to;
    float startOpacity = layer->opacity();
    float endOpacity   = layer->opacity();

    switch (tp.type) {
    case PiPTransitionType::FlyIn: {
        auto [ox, oy] = offScreenPos(to, tp.dir);
        startT = to;            // target scale/rotation, but off-screen position
        startT.posX = ox;
        startT.posY = oy;
        break;
    }
    case PiPTransitionType::FlyOut: {
        auto [ox, oy] = offScreenPos(from, tp.dir);  // use current transform for exit direction
        startT = from;          // current position
        endT = from;            // same scale, but off-screen
        endT.posX = ox;
        endT.posY = oy;
        break;
    }
    case PiPTransitionType::Bounce: {
        // Same as FlyIn, but with EaseOut for overshoot feel
        auto [ox, oy] = offScreenPos(to, tp.dir);
        startT = to;
        startT.posX = ox;
        startT.posY = oy;
        break;
    }
    case PiPTransitionType::Resize:
        // Simply interpolate from current to target
        startT = from;
        endT   = to;
        break;
    case PiPTransitionType::FadeIn:
        startT = to;           // snap to target position
        startOpacity = 0.0f;
        endOpacity = 1.0f;
        break;
    default:
        break;
    }

    // Build keyframe timeline
    auto tl = std::make_unique<animation::KeyframeTimeline>(layer->id());
    tl->setLooping(false);

    // Bounce uses EaseOut for the "overshoot" feel
    const auto actualInterp = (tp.type == PiPTransitionType::Bounce)
                                  ? animation::InterpMode::EaseOut
                                  : interpMode;

    auto addPropAnim = [&](animation::AnimProperty prop, float startVal, float endVal) {
        auto& track = tl->track(prop);
        track.addKeyframe(0,   startVal, actualInterp);
        track.addKeyframe(dur, endVal,   animation::InterpMode::Hold);
    };

    addPropAnim(animation::AnimProperty::PosX,    startT.posX,   endT.posX);
    addPropAnim(animation::AnimProperty::PosY,    startT.posY,   endT.posY);
    addPropAnim(animation::AnimProperty::ScaleX,  startT.scaleX, endT.scaleX);
    addPropAnim(animation::AnimProperty::ScaleY,  startT.scaleY, endT.scaleY);
    addPropAnim(animation::AnimProperty::Rotation, startT.rotation, endT.rotation);

    // Opacity animation for FadeIn
    if (tp.type == PiPTransitionType::FadeIn) {
        addPropAnim(animation::AnimProperty::Opacity, startOpacity, endOpacity);
    }

    // Apply the starting state immediately so the first frame is correct
    layer->setTransform(startT);
    if (tp.type == PiPTransitionType::FadeIn) {
        layer->setOpacity(startOpacity);
    }

    core::Logger::info(QStringLiteral("PiP: animated preset '%1' (%2, %3ms)")
                           .arg(preset.name, pipTransitionTypeName(tp.type))
                           .arg(dur));

    return tl;  // Caller takes ownership, adds to AnimationEngine for playback
}

} // namespace compositing
