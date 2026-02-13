#pragma once

#include "effect.h"

namespace effects {

// ══════════════════════════════════════════════════════════════════════════════
//  GaussianBlurEffect — Multi-pass separable Gaussian blur
// ══════════════════════════════════════════════════════════════════════════════

class GaussianBlurEffect : public Effect {
    Q_OBJECT

public:
    explicit GaussianBlurEffect(QObject* parent = nullptr);

    [[nodiscard]] QString fragmentShaderSource() const override;
    void setUniforms(std::function<void(const QString&, const QVariant&)> setUniform) const override;

    /// Gaussian blur is a 2-pass effect (horizontal + vertical).
    /// The compositor handles this by running the shader twice with direction uniform.
    [[nodiscard]] bool isTwoPass() const { return true; }
};

// ══════════════════════════════════════════════════════════════════════════════
//  BoxBlurEffect — Fast box blur
// ══════════════════════════════════════════════════════════════════════════════

class BoxBlurEffect : public Effect {
    Q_OBJECT

public:
    explicit BoxBlurEffect(QObject* parent = nullptr);

    [[nodiscard]] QString fragmentShaderSource() const override;
    void setUniforms(std::function<void(const QString&, const QVariant&)> setUniform) const override;
};

// ══════════════════════════════════════════════════════════════════════════════
//  SharpenEffect — Unsharp mask sharpening
// ══════════════════════════════════════════════════════════════════════════════

class SharpenEffect : public Effect {
    Q_OBJECT

public:
    explicit SharpenEffect(QObject* parent = nullptr);

    [[nodiscard]] QString fragmentShaderSource() const override;
    void setUniforms(std::function<void(const QString&, const QVariant&)> setUniform) const override;
};

} // namespace effects
