#pragma once

#include "effect.h"

namespace effects {

// ══════════════════════════════════════════════════════════════════════════════
//  ChromaKeyEffect — Green/Blue screen removal with spill suppression
// ══════════════════════════════════════════════════════════════════════════════

class ChromaKeyEffect : public Effect {
    Q_OBJECT

public:
    explicit ChromaKeyEffect(QObject* parent = nullptr);

    [[nodiscard]] QString fragmentShaderSource() const override;
    void setUniforms(std::function<void(const QString&, const QVariant&)> setUniform) const override;
};

// ══════════════════════════════════════════════════════════════════════════════
//  LumaKeyEffect — Luminance-based keying (key out dark or bright areas)
// ══════════════════════════════════════════════════════════════════════════════

class LumaKeyEffect : public Effect {
    Q_OBJECT

public:
    explicit LumaKeyEffect(QObject* parent = nullptr);

    [[nodiscard]] QString fragmentShaderSource() const override;
    void setUniforms(std::function<void(const QString&, const QVariant&)> setUniform) const override;
};

} // namespace effects
