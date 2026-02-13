#pragma once

#include "effect.h"

namespace effects {

// ══════════════════════════════════════════════════════════════════════════════
//  CropEffect — Programmable crop with soft edges
// ══════════════════════════════════════════════════════════════════════════════

class CropEffect : public Effect {
    Q_OBJECT

public:
    explicit CropEffect(QObject* parent = nullptr);

    [[nodiscard]] QString fragmentShaderSource() const override;
    void setUniforms(std::function<void(const QString&, const QVariant&)> setUniform) const override;
};

// ══════════════════════════════════════════════════════════════════════════════
//  BorderEffect — Colored border / frame around the image
// ══════════════════════════════════════════════════════════════════════════════

class BorderEffect : public Effect {
    Q_OBJECT

public:
    explicit BorderEffect(QObject* parent = nullptr);

    [[nodiscard]] QString fragmentShaderSource() const override;
    void setUniforms(std::function<void(const QString&, const QVariant&)> setUniform) const override;
};

// ══════════════════════════════════════════════════════════════════════════════
//  ShadowEffect — Drop shadow (offset + blur + color)
// ══════════════════════════════════════════════════════════════════════════════

class ShadowEffect : public Effect {
    Q_OBJECT

public:
    explicit ShadowEffect(QObject* parent = nullptr);

    [[nodiscard]] QString fragmentShaderSource() const override;
    void setUniforms(std::function<void(const QString&, const QVariant&)> setUniform) const override;
};

// ══════════════════════════════════════════════════════════════════════════════
//  DeinterlaceEffect — Simple bob/blend deinterlacing via shader
// ══════════════════════════════════════════════════════════════════════════════

class DeinterlaceEffect : public Effect {
    Q_OBJECT

public:
    explicit DeinterlaceEffect(QObject* parent = nullptr);

    [[nodiscard]] QString fragmentShaderSource() const override;
    void setUniforms(std::function<void(const QString&, const QVariant&)> setUniform) const override;
};

// ══════════════════════════════════════════════════════════════════════════════
//  MotionBlurEffect — Directional motion blur
// ══════════════════════════════════════════════════════════════════════════════

class MotionBlurEffect : public Effect {
    Q_OBJECT

public:
    explicit MotionBlurEffect(QObject* parent = nullptr);

    [[nodiscard]] QString fragmentShaderSource() const override;
    void setUniforms(std::function<void(const QString&, const QVariant&)> setUniform) const override;
};

} // namespace effects
