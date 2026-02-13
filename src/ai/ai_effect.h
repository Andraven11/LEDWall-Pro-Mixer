#pragma once

#include "effects/effect.h"

namespace ai {

// ══════════════════════════════════════════════════════════════════════════════
//  AIUpscaleEffect — AI super-resolution upscaling
// ══════════════════════════════════════════════════════════════════════════════

class AIUpscaleEffect : public effects::Effect {
    Q_OBJECT

public:
    explicit AIUpscaleEffect(QObject* parent = nullptr);

    [[nodiscard]] QString fragmentShaderSource() const override;
    void setUniforms(std::function<void(const QString&, const QVariant&)> setUniform) const override;
    [[nodiscard]] QJsonObject toJson() const override;
    bool fromJson(const QJsonObject& obj) override;
};

// ══════════════════════════════════════════════════════════════════════════════
//  AIDenoiseEffect — AI video denoising
// ══════════════════════════════════════════════════════════════════════════════

class AIDenoiseEffect : public effects::Effect {
    Q_OBJECT

public:
    explicit AIDenoiseEffect(QObject* parent = nullptr);

    [[nodiscard]] QString fragmentShaderSource() const override;
    void setUniforms(std::function<void(const QString&, const QVariant&)> setUniform) const override;
    [[nodiscard]] QJsonObject toJson() const override;
    bool fromJson(const QJsonObject& obj) override;
};

// ══════════════════════════════════════════════════════════════════════════════
//  AIBackgroundRemovalEffect — AI semantic background removal
// ══════════════════════════════════════════════════════════════════════════════

class AIBackgroundRemovalEffect : public effects::Effect {
    Q_OBJECT

public:
    explicit AIBackgroundRemovalEffect(QObject* parent = nullptr);

    [[nodiscard]] QString fragmentShaderSource() const override;
    void setUniforms(std::function<void(const QString&, const QVariant&)> setUniform) const override;
    [[nodiscard]] QJsonObject toJson() const override;
    bool fromJson(const QJsonObject& obj) override;
};

} // namespace ai
