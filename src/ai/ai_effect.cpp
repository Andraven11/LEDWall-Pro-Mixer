#include "ai/ai_effect.h"

#include <QJsonObject>

namespace ai {

// ══════════════════════════════════════════════════════════════════════════════
//  AIUpscaleEffect
// ══════════════════════════════════════════════════════════════════════════════

AIUpscaleEffect::AIUpscaleEffect(QObject* parent)
    : Effect(effects::EffectType::AIUpscale, QStringLiteral("AI Upscale"), parent)
{
    addEnumParam(QStringLiteral("scaleFactor"), QStringLiteral("Scale Factor"),
                 0, {QStringLiteral("2×"), QStringLiteral("4×")},
                 QStringLiteral("Upscale"));
    addFloatParam(QStringLiteral("strength"), QStringLiteral("Strength"),
                  1.0f, 0.0f, 1.0f, 0.01f, QStringLiteral("Upscale"));
    addFloatParam(QStringLiteral("sharpen"), QStringLiteral("Sharpen"),
                  0.3f, 0.0f, 1.0f, 0.01f, QStringLiteral("Post-Process"));
    addFloatParam(QStringLiteral("denoise"), QStringLiteral("Denoise"),
                  0.1f, 0.0f, 1.0f, 0.01f, QStringLiteral("Post-Process"));
}

QString AIUpscaleEffect::fragmentShaderSource() const {
    // Pass-through shader — the actual AI upscaling uses compute shaders
    // dispatched before the fragment pipeline, so this just samples the result.
    return QStringLiteral(R"(
        #version 330 core
        in  vec2 v_texCoord;
        out vec4 fragColor;
        uniform sampler2D u_texture;
        uniform float u_strength;
        void main() {
            vec4 original = texture(u_texture, v_texCoord);
            fragColor = original; // AI output is pre-composited
        }
    )");
}

void AIUpscaleEffect::setUniforms(
    std::function<void(const QString&, const QVariant&)> setUniform) const
{
    setUniform(QStringLiteral("u_strength"), getParam(QStringLiteral("strength")));
}

QJsonObject AIUpscaleEffect::toJson() const {
    QJsonObject obj = Effect::toJson();
    obj[QStringLiteral("effectClass")] = QStringLiteral("AIUpscale");
    return obj;
}

bool AIUpscaleEffect::fromJson(const QJsonObject& obj) {
    return Effect::fromJson(obj);
}

// ══════════════════════════════════════════════════════════════════════════════
//  AIDenoiseEffect
// ══════════════════════════════════════════════════════════════════════════════

AIDenoiseEffect::AIDenoiseEffect(QObject* parent)
    : Effect(effects::EffectType::AIDenoise, QStringLiteral("AI Denoise"), parent)
{
    addFloatParam(QStringLiteral("strength"), QStringLiteral("Strength"),
                  0.5f, 0.0f, 1.0f, 0.01f, QStringLiteral("Denoise"));
    addFloatParam(QStringLiteral("detail"), QStringLiteral("Detail Preservation"),
                  0.7f, 0.0f, 1.0f, 0.01f, QStringLiteral("Denoise"));
    addBoolParam(QStringLiteral("temporal"), QStringLiteral("Temporal Filtering"),
                 true, QStringLiteral("Advanced"));
    addFloatParam(QStringLiteral("chromaDenoise"), QStringLiteral("Chroma Denoise"),
                  0.3f, 0.0f, 1.0f, 0.01f, QStringLiteral("Advanced"));
}

QString AIDenoiseEffect::fragmentShaderSource() const {
    return QStringLiteral(R"(
        #version 330 core
        in  vec2 v_texCoord;
        out vec4 fragColor;
        uniform sampler2D u_texture;
        uniform float u_strength;
        uniform float u_detail;

        // Bilateral-like denoise (simplified — real one is in compute shader)
        void main() {
            vec2 texel = 1.0 / textureSize(u_texture, 0);
            vec4 center = texture(u_texture, v_texCoord);
            vec4 sum = center;
            float wsum = 1.0;

            for (int dy = -1; dy <= 1; dy++) {
                for (int dx = -1; dx <= 1; dx++) {
                    if (dx == 0 && dy == 0) continue;
                    vec2 offset = vec2(float(dx), float(dy)) * texel;
                    vec4 sample_px = texture(u_texture, v_texCoord + offset);
                    float diff = length(sample_px.rgb - center.rgb);
                    float w = exp(-diff * diff / (u_detail * 0.5 + 0.001));
                    sum += sample_px * w;
                    wsum += w;
                }
            }

            vec4 denoised = sum / wsum;
            fragColor = mix(center, denoised, u_strength);
        }
    )");
}

void AIDenoiseEffect::setUniforms(
    std::function<void(const QString&, const QVariant&)> setUniform) const
{
    setUniform(QStringLiteral("u_strength"), getParam(QStringLiteral("strength")));
    setUniform(QStringLiteral("u_detail"), getParam(QStringLiteral("detail")));
}

QJsonObject AIDenoiseEffect::toJson() const {
    QJsonObject obj = Effect::toJson();
    obj[QStringLiteral("effectClass")] = QStringLiteral("AIDenoise");
    return obj;
}

bool AIDenoiseEffect::fromJson(const QJsonObject& obj) {
    return Effect::fromJson(obj);
}

// ══════════════════════════════════════════════════════════════════════════════
//  AIBackgroundRemovalEffect
// ══════════════════════════════════════════════════════════════════════════════

AIBackgroundRemovalEffect::AIBackgroundRemovalEffect(QObject* parent)
    : Effect(effects::EffectType::AIBackgroundRemoval,
             QStringLiteral("AI Background Removal"), parent)
{
    addFloatParam(QStringLiteral("threshold"), QStringLiteral("Threshold"),
                  0.5f, 0.0f, 1.0f, 0.01f, QStringLiteral("Segmentation"));
    addFloatParam(QStringLiteral("edgeSoftness"), QStringLiteral("Edge Softness"),
                  0.1f, 0.0f, 1.0f, 0.01f, QStringLiteral("Segmentation"));
    addBoolParam(QStringLiteral("invertMask"), QStringLiteral("Invert Mask"),
                 false, QStringLiteral("Mask"));
    addColorParam(QStringLiteral("bgColor"), QStringLiteral("Background Color"),
                  QColor(0, 0, 0, 0), QStringLiteral("Background"));
}

QString AIBackgroundRemovalEffect::fragmentShaderSource() const {
    return QStringLiteral(R"(
        #version 330 core
        in  vec2 v_texCoord;
        out vec4 fragColor;
        uniform sampler2D u_texture;
        uniform float u_threshold;
        uniform float u_edgeSoftness;
        uniform bool  u_invertMask;
        uniform vec4  u_bgColor;

        // Simplified luma-based separation (real AI segmentation in compute shader)
        void main() {
            vec4 color = texture(u_texture, v_texCoord);
            float luma = dot(color.rgb, vec3(0.299, 0.587, 0.114));

            // Edge-preserving alpha (placeholder — real model outputs mask)
            float mask = smoothstep(u_threshold - u_edgeSoftness,
                                    u_threshold + u_edgeSoftness, luma);
            if (u_invertMask) mask = 1.0 - mask;

            fragColor = mix(u_bgColor, color, mask);
        }
    )");
}

void AIBackgroundRemovalEffect::setUniforms(
    std::function<void(const QString&, const QVariant&)> setUniform) const
{
    setUniform(QStringLiteral("u_threshold"), getParam(QStringLiteral("threshold")));
    setUniform(QStringLiteral("u_edgeSoftness"), getParam(QStringLiteral("edgeSoftness")));
    setUniform(QStringLiteral("u_invertMask"), getParam(QStringLiteral("invertMask")));
    setUniform(QStringLiteral("u_bgColor"), getParam(QStringLiteral("bgColor")));
}

QJsonObject AIBackgroundRemovalEffect::toJson() const {
    QJsonObject obj = Effect::toJson();
    obj[QStringLiteral("effectClass")] = QStringLiteral("AIBackgroundRemoval");
    return obj;
}

bool AIBackgroundRemovalEffect::fromJson(const QJsonObject& obj) {
    return Effect::fromJson(obj);
}

} // namespace ai
