#include "effects/effect.h"
#include "core/logger.h"

#include <QUuid>
#include <QJsonArray>
#include <QRegularExpression>
#include <algorithm>

namespace effects {

// ── effectTypeName ────────────────────────────────────────────────────────────

const char* effectTypeName(EffectType type) noexcept {
    switch (type) {
    case EffectType::ChromaKey:       return "ChromaKey";
    case EffectType::LumaKey:         return "LumaKey";
    case EffectType::GaussianBlur:    return "GaussianBlur";
    case EffectType::BoxBlur:         return "BoxBlur";
    case EffectType::MotionBlur:      return "MotionBlur";
    case EffectType::Sharpen:         return "Sharpen";
    case EffectType::ColorGrading:    return "ColorGrading";
    case EffectType::LUT:             return "LUT";
    case EffectType::ColorCorrection: return "ColorCorrection";
    case EffectType::Crop:            return "Crop";
    case EffectType::Border:          return "Border";
    case EffectType::Shadow:          return "Shadow";
    case EffectType::Deinterlace:     return "Deinterlace";
    case EffectType::AIUpscale:       return "AIUpscale";
    case EffectType::AIDenoise:       return "AIDenoise";
    case EffectType::AIBackgroundRemoval: return "AIBackgroundRemoval";
    case EffectType::Custom:          return "Custom";
    }
    return "Unknown";
}

// ══════════════════════════════════════════════════════════════════════════════
//  Effect
// ══════════════════════════════════════════════════════════════════════════════

Effect::Effect(EffectType type, const QString& name, QObject* parent)
    : QObject(parent)
    , m_id(QStringLiteral("fx_%1").arg(s_nextId++))
    , m_name(name)
    , m_type(type)
{
}

Effect::~Effect() = default;

void Effect::setEnabled(bool e) {
    if (m_enabled == e) return;
    m_enabled = e;
    emit enabledChanged(m_id, e);
    emit effectChanged(m_id);
}

QVariant Effect::getParam(const QString& name) const {
    for (const auto& p : m_params) {
        if (p.name == name) return p.value;
    }
    return {};
}

bool Effect::setParam(const QString& name, const QVariant& value) {
    for (auto& p : m_params) {
        if (p.name == name) {
            if (p.value == value) return true;
            p.value = value;
            emit paramChanged(m_id, name, value);
            emit effectChanged(m_id);
            return true;
        }
    }
    core::Logger::warn(QStringLiteral("Effect '%1': unknown param '%2'")
                       .arg(m_name, name));
    return false;
}

void Effect::resetParams() {
    for (auto& p : m_params) {
        p.value = p.defaultValue;
    }
    emit effectChanged(m_id);
}

void Effect::setUniforms(std::function<void(const QString&, const QVariant&)> setUniform) const {
    for (const auto& p : m_params) {
        if (!p.value.isNull()) {
            setUniform(p.name, p.value);
        }
    }
}

QJsonObject Effect::toJson() const {
    QJsonObject obj;
    obj["id"]      = m_id;
    obj["name"]    = m_name;
    obj["type"]    = static_cast<int>(m_type);
    obj["enabled"] = m_enabled;

    QJsonObject params;
    for (const auto& p : m_params) {
        switch (p.type) {
        case ParamType::Float:
            params[p.name] = p.value.toDouble();
            break;
        case ParamType::Int:
        case ParamType::Enum:
            params[p.name] = p.value.toInt();
            break;
        case ParamType::Bool:
            params[p.name] = p.value.toBool();
            break;
        case ParamType::Color: {
            const QColor c = p.value.value<QColor>();
            params[p.name] = c.name(QColor::HexArgb);
            break;
        }
        case ParamType::FloatVec2: {
            const auto list = p.value.toList();
            QJsonArray arr;
            for (const auto& v : list) arr.append(v.toDouble());
            params[p.name] = arr;
            break;
        }
        case ParamType::FloatVec3: {
            const auto list = p.value.toList();
            QJsonArray arr;
            for (const auto& v : list) arr.append(v.toDouble());
            params[p.name] = arr;
            break;
        }
        }
    }
    obj["params"] = params;
    return obj;
}

bool Effect::fromJson(const QJsonObject& obj) {
    // Restore original ID if present (avoids collision on reload)
    if (obj.contains("id")) {
        m_id = obj.value("id").toString(m_id);
        // Update counter to avoid future collisions
        static QRegularExpression re("fx_(\\d+)");
        auto match = re.match(m_id);
        if (match.hasMatch()) {
            int num = match.captured(1).toInt();
            int expected = num + 1;
            int current = s_nextId.load();
            while (expected > current && !s_nextId.compare_exchange_weak(current, expected)) {}
        }
    }
    m_enabled = obj.value("enabled").toBool(true);

    const auto params = obj.value("params").toObject();
    for (auto& p : m_params) {
        if (!params.contains(p.name)) continue;
        const auto jval = params.value(p.name);

        switch (p.type) {
        case ParamType::Float:
            p.value = jval.toDouble(p.defaultValue.toDouble());
            break;
        case ParamType::Int:
        case ParamType::Enum:
            p.value = jval.toInt(p.defaultValue.toInt());
            break;
        case ParamType::Bool:
            p.value = jval.toBool(p.defaultValue.toBool());
            break;
        case ParamType::Color:
            p.value = QColor(jval.toString());
            break;
        case ParamType::FloatVec2:
        case ParamType::FloatVec3: {
            const auto arr = jval.toArray();
            QVariantList list;
            for (const auto& v : arr) list.append(v.toDouble());
            p.value = list;
            break;
        }
        }
    }
    emit effectChanged(m_id);
    return true;
}

// ── Protected helpers ─────────────────────────────────────────────────────────

void Effect::addParam(const ParamDef& param) {
    m_params.push_back(param);
}

void Effect::addFloatParam(const QString& name, const QString& display,
                           float defaultVal, float minVal, float maxVal,
                           float step, const QString& group) {
    ParamDef p;
    p.name         = name;
    p.displayName  = display;
    p.type         = ParamType::Float;
    p.value        = static_cast<double>(defaultVal);
    p.defaultValue = static_cast<double>(defaultVal);
    p.minVal       = minVal;
    p.maxVal       = maxVal;
    p.step         = step;
    p.group        = group;
    m_params.push_back(p);
}

void Effect::addIntParam(const QString& name, const QString& display,
                         int defaultVal, int minVal, int maxVal,
                         const QString& group) {
    ParamDef p;
    p.name         = name;
    p.displayName  = display;
    p.type         = ParamType::Int;
    p.value        = defaultVal;
    p.defaultValue = defaultVal;
    p.minVal       = static_cast<float>(minVal);
    p.maxVal       = static_cast<float>(maxVal);
    p.step         = 1.0f;
    p.group        = group;
    m_params.push_back(p);
}

void Effect::addBoolParam(const QString& name, const QString& display,
                          bool defaultVal, const QString& group) {
    ParamDef p;
    p.name         = name;
    p.displayName  = display;
    p.type         = ParamType::Bool;
    p.value        = defaultVal;
    p.defaultValue = defaultVal;
    p.group        = group;
    m_params.push_back(p);
}

void Effect::addColorParam(const QString& name, const QString& display,
                           const QColor& defaultVal, const QString& group) {
    ParamDef p;
    p.name         = name;
    p.displayName  = display;
    p.type         = ParamType::Color;
    p.value        = defaultVal;
    p.defaultValue = defaultVal;
    p.group        = group;
    m_params.push_back(p);
}

void Effect::addEnumParam(const QString& name, const QString& display,
                          int defaultVal, const QStringList& labels,
                          const QString& group) {
    ParamDef p;
    p.name         = name;
    p.displayName  = display;
    p.type         = ParamType::Enum;
    p.value        = defaultVal;
    p.defaultValue = defaultVal;
    p.enumLabels   = labels;
    p.group        = group;
    m_params.push_back(p);
}

// ══════════════════════════════════════════════════════════════════════════════
//  EffectChain
// ══════════════════════════════════════════════════════════════════════════════

EffectChain::EffectChain(QObject* parent)
    : QObject(parent)
{
}

EffectChain::~EffectChain() = default;

void EffectChain::addEffect(std::unique_ptr<Effect> effect) {
    int idx;
    {
        QMutexLocker lock(&m_mutex);
        idx = static_cast<int>(m_effects.size());
        connect(effect.get(), &Effect::effectChanged, this, &EffectChain::chainChanged);
        m_effects.push_back(std::move(effect));
    }
    emit effectAdded(idx);
    emit chainChanged();
}

void EffectChain::insertEffect(int index, std::unique_ptr<Effect> effect) {
    {
        QMutexLocker lock(&m_mutex);
        if (index < 0 || index > static_cast<int>(m_effects.size()))
            index = static_cast<int>(m_effects.size());

        connect(effect.get(), &Effect::effectChanged, this, &EffectChain::chainChanged);
        m_effects.insert(m_effects.begin() + index, std::move(effect));
    }
    emit effectAdded(index);
    emit chainChanged();
}

std::unique_ptr<Effect> EffectChain::removeEffect(int index) {
    std::unique_ptr<Effect> effect;
    {
        QMutexLocker lock(&m_mutex);
        if (index < 0 || index >= static_cast<int>(m_effects.size()))
            return nullptr;

        effect = std::move(m_effects[index]);
        disconnect(effect.get(), nullptr, this, nullptr);
        m_effects.erase(m_effects.begin() + index);
    }
    emit effectRemoved(index);
    emit chainChanged();
    return effect;
}

void EffectChain::moveEffect(int fromIndex, int toIndex) {
    {
        QMutexLocker lock(&m_mutex);
        if (fromIndex < 0 || fromIndex >= static_cast<int>(m_effects.size())) return;
        if (toIndex < 0 || toIndex >= static_cast<int>(m_effects.size())) return;
        if (fromIndex == toIndex) return;

        auto effect = std::move(m_effects[fromIndex]);
        m_effects.erase(m_effects.begin() + fromIndex);
        const int adjustedTo = (toIndex > fromIndex) ? toIndex - 1 : toIndex;
        m_effects.insert(m_effects.begin() + adjustedTo, std::move(effect));
    }
    emit effectMoved(fromIndex, toIndex);
    emit chainChanged();
}

void EffectChain::clear() {
    {
        QMutexLocker lock(&m_mutex);
        m_effects.clear();
    }
    emit chainChanged();
}

int EffectChain::effectCount() const noexcept {
    QMutexLocker lock(&m_mutex);
    return static_cast<int>(m_effects.size());
}

Effect* EffectChain::effectAt(int index) const {
    QMutexLocker lock(&m_mutex);
    if (index < 0 || index >= static_cast<int>(m_effects.size()))
        return nullptr;
    return m_effects[index].get();
}

Effect* EffectChain::findById(const QString& id) const {
    QMutexLocker lock(&m_mutex);
    for (const auto& e : m_effects) {
        if (e->id() == id) return e.get();
    }
    return nullptr;
}

std::vector<Effect*> EffectChain::enabledEffects() const {
    QMutexLocker lock(&m_mutex);
    std::vector<Effect*> result;
    for (const auto& e : m_effects) {
        if (e->isEnabled()) result.push_back(e.get());
    }
    return result;
}

bool EffectChain::hasEnabledEffects() const {
    QMutexLocker lock(&m_mutex);
    return std::any_of(m_effects.begin(), m_effects.end(),
                       [](const auto& e) { return e->isEnabled(); });
}

QJsonObject EffectChain::toJson() const {
    QMutexLocker lock(&m_mutex);
    QJsonObject obj;
    QJsonArray arr;
    for (const auto& e : m_effects) {
        arr.append(e->toJson());
    }
    obj["effects"] = arr;
    return obj;
}

bool EffectChain::fromJson(const QJsonObject& obj) {
    clear();

    const auto arr = obj.value("effects").toArray();
    for (const auto& val : arr) {
        const auto effectObj = val.toObject();
        const auto type = static_cast<EffectType>(effectObj.value("type").toInt(-1));
        auto effect = EffectFactory::create(type);
        if (effect) {
            effect->fromJson(effectObj);
            addEffect(std::move(effect));
        }
    }
    return true;
}

// ══════════════════════════════════════════════════════════════════════════════
//  EffectFactory — forward declare, implemented after concrete effects exist
// ══════════════════════════════════════════════════════════════════════════════

// Implemented in effect_factory.cpp

} // namespace effects
