#pragma once

#include "effect.h"

namespace effects {

// ══════════════════════════════════════════════════════════════════════════════
//  ColorGradingEffect — Professional color grading with Lift/Gamma/Gain,
//  Temperature/Tint, Saturation, HSL selective correction
// ══════════════════════════════════════════════════════════════════════════════

class ColorGradingEffect : public Effect {
    Q_OBJECT

public:
    explicit ColorGradingEffect(QObject* parent = nullptr);

    [[nodiscard]] QString fragmentShaderSource() const override;
    void setUniforms(std::function<void(const QString&, const QVariant&)> setUniform) const override;
};

// ══════════════════════════════════════════════════════════════════════════════
//  ColorCorrectionEffect — Simple brightness/contrast/gamma
// ══════════════════════════════════════════════════════════════════════════════

class ColorCorrectionEffect : public Effect {
    Q_OBJECT

public:
    explicit ColorCorrectionEffect(QObject* parent = nullptr);

    [[nodiscard]] QString fragmentShaderSource() const override;
    void setUniforms(std::function<void(const QString&, const QVariant&)> setUniform) const override;
};

} // namespace effects
