#pragma once

#include <QObject>
#include <QString>
#include <QJsonObject>
#include <QVariant>
#include <QColor>
#include <QMutex>

#include <vector>
#include <map>
#include <memory>
#include <string>
#include <functional>
#include <atomic>

namespace effects {

// ── Effect Parameter ──────────────────────────────────────────────────────────

enum class ParamType {
    Float,      // single float value with min/max/step
    Int,        // integer value with min/max
    Bool,       // on/off toggle
    Color,      // QColor (RGBA)
    Enum,       // dropdown from label list
    FloatVec2,  // 2 floats (e.g., x, y)
    FloatVec3,  // 3 floats (e.g., lift/gamma/gain)
};

struct ParamDef {
    QString     name;           // internal name (key)
    QString     displayName;    // user-visible label
    ParamType   type    = ParamType::Float;
    QVariant    value;          // current value
    QVariant    defaultValue;
    float       minVal  = 0.0f;
    float       maxVal  = 1.0f;
    float       step    = 0.01f;
    QStringList enumLabels;     // for ParamType::Enum
    QString     group;          // UI grouping
};

// ── Effect Type Enum ──────────────────────────────────────────────────────────

enum class EffectType : int {
    // Keying
    ChromaKey       = 0,
    LumaKey         = 1,

    // Blur/Sharpen
    GaussianBlur    = 10,
    BoxBlur         = 11,
    MotionBlur      = 12,
    Sharpen         = 13,

    // Color
    ColorGrading    = 20,
    LUT             = 21,
    ColorCorrection = 22,

    // Utility
    Crop            = 30,
    Border          = 31,
    Shadow          = 32,
    Deinterlace     = 33,

    // AI
    AIUpscale           = 40,
    AIDenoise           = 41,
    AIBackgroundRemoval = 42,

    // Custom
    Custom          = 100,
};

[[nodiscard]] const char* effectTypeName(EffectType type) noexcept;

// ── Abstract Effect ───────────────────────────────────────────────────────────

class Effect : public QObject {
    Q_OBJECT

public:
    explicit Effect(EffectType type, const QString& name, QObject* parent = nullptr);
    ~Effect() override;

    // ── Identity ──
    [[nodiscard]] QString       id() const noexcept { return m_id; }
    [[nodiscard]] QString       name() const noexcept { return m_name; }
    [[nodiscard]] EffectType    type() const noexcept { return m_type; }

    // ── Enable/Bypass ──
    [[nodiscard]] bool  isEnabled() const noexcept { return m_enabled; }
    void                setEnabled(bool e);

    // ── Parameters ──
    [[nodiscard]] const std::vector<ParamDef>& parameters() const noexcept { return m_params; }
    [[nodiscard]] QVariant getParam(const QString& name) const;
    bool                   setParam(const QString& name, const QVariant& value);
    void                   resetParams();

    // ── Shader source (to be compiled by Compositor) ──
    [[nodiscard]] virtual QString fragmentShaderSource() const = 0;

    /// Set uniforms on the shader program before rendering.
    /// @param setUniform  callable: void(const char* name, <value>)
    virtual void setUniforms(std::function<void(const QString&, const QVariant&)> setUniform) const;

    // ── Serialization ──
    [[nodiscard]] virtual QJsonObject toJson() const;
    virtual bool fromJson(const QJsonObject& obj);

signals:
    void enabledChanged(const QString& effectId, bool enabled);
    void paramChanged(const QString& effectId, const QString& paramName, const QVariant& value);
    void effectChanged(const QString& effectId);

protected:
    void addParam(const ParamDef& param);
    void addFloatParam(const QString& name, const QString& display,
                       float defaultVal, float minVal, float maxVal,
                       float step = 0.01f, const QString& group = {});
    void addIntParam(const QString& name, const QString& display,
                     int defaultVal, int minVal, int maxVal,
                     const QString& group = {});
    void addBoolParam(const QString& name, const QString& display,
                      bool defaultVal, const QString& group = {});
    void addColorParam(const QString& name, const QString& display,
                       const QColor& defaultVal, const QString& group = {});
    void addEnumParam(const QString& name, const QString& display,
                      int defaultVal, const QStringList& labels,
                      const QString& group = {});

private:
    QString                  m_id;
    QString                  m_name;
    EffectType               m_type;
    bool                     m_enabled = true;
    std::vector<ParamDef>    m_params;

    static inline std::atomic<int> s_nextId{1};
};

// ── Effect Chain ──────────────────────────────────────────────────────────────

class EffectChain : public QObject {
    Q_OBJECT

public:
    explicit EffectChain(QObject* parent = nullptr);
    ~EffectChain() override;

    void addEffect(std::unique_ptr<Effect> effect);
    void insertEffect(int index, std::unique_ptr<Effect> effect);
    std::unique_ptr<Effect> removeEffect(int index);
    void moveEffect(int fromIndex, int toIndex);
    void clear();

    [[nodiscard]] int effectCount() const noexcept;
    [[nodiscard]] Effect* effectAt(int index) const;
    [[nodiscard]] Effect* findById(const QString& id) const;
    [[nodiscard]] const std::vector<std::unique_ptr<Effect>>& effects() const noexcept { return m_effects; }

    /// Get only enabled effects (in order)
    [[nodiscard]] std::vector<Effect*> enabledEffects() const;

    [[nodiscard]] bool hasEnabledEffects() const;

    // ── Serialization ──
    [[nodiscard]] QJsonObject toJson() const;
    bool fromJson(const QJsonObject& obj);

signals:
    void chainChanged();
    void effectAdded(int index);
    void effectRemoved(int index);
    void effectMoved(int fromIndex, int toIndex);

private:
    mutable QMutex m_mutex;
    std::vector<std::unique_ptr<Effect>> m_effects;
};

// ── Effect Factory ────────────────────────────────────────────────────────────

class EffectFactory {
public:
    static std::unique_ptr<Effect> create(EffectType type);
    static std::vector<EffectType> availableEffects();
    static QString effectDisplayName(EffectType type);
    static QString effectCategory(EffectType type);
};

} // namespace effects
