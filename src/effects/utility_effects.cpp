#include "effects/utility_effects.h"

namespace effects {

// ══════════════════════════════════════════════════════════════════════════════
//  CropEffect
// ══════════════════════════════════════════════════════════════════════════════

CropEffect::CropEffect(QObject* parent)
    : Effect(EffectType::Crop, QStringLiteral("Crop"), parent)
{
    addFloatParam("left",       "Left",        0.0f, 0.0f, 0.5f, 0.01f, "Crop");
    addFloatParam("right",      "Right",       0.0f, 0.0f, 0.5f, 0.01f, "Crop");
    addFloatParam("top",        "Top",         0.0f, 0.0f, 0.5f, 0.01f, "Crop");
    addFloatParam("bottom",     "Bottom",      0.0f, 0.0f, 0.5f, 0.01f, "Crop");
    addFloatParam("softness",   "Edge Softness", 0.0f, 0.0f, 0.1f, 0.001f, "Crop");
}

QString CropEffect::fragmentShaderSource() const {
    return QStringLiteral(R"GLSL(
#version 330 core

in vec2 vTexCoord;
out vec4 fragColor;

uniform sampler2D uInputTexture;
uniform float uLeft;
uniform float uRight;
uniform float uTop;
uniform float uBottom;
uniform float uSoftness;

void main() {
    vec4 color = texture(uInputTexture, vTexCoord);

    float soft = max(uSoftness, 0.0001);

    // Compute distance from each crop edge
    float alphaL = smoothstep(uLeft - soft, uLeft + soft, vTexCoord.x);
    float alphaR = smoothstep(uRight - soft, uRight + soft, 1.0 - vTexCoord.x);
    float alphaT = smoothstep(uTop - soft, uTop + soft, vTexCoord.y);
    float alphaB = smoothstep(uBottom - soft, uBottom + soft, 1.0 - vTexCoord.y);

    float alpha = alphaL * alphaR * alphaT * alphaB;
    fragColor = vec4(color.rgb, color.a * alpha);
}
)GLSL");
}

void CropEffect::setUniforms(
    std::function<void(const QString&, const QVariant&)> setUniform) const
{
    setUniform("uLeft",     getParam("left"));
    setUniform("uRight",    getParam("right"));
    setUniform("uTop",      getParam("top"));
    setUniform("uBottom",   getParam("bottom"));
    setUniform("uSoftness", getParam("softness"));
}

// ══════════════════════════════════════════════════════════════════════════════
//  BorderEffect
// ══════════════════════════════════════════════════════════════════════════════

BorderEffect::BorderEffect(QObject* parent)
    : Effect(EffectType::Border, QStringLiteral("Border"), parent)
{
    addFloatParam("width",     "Width",     0.02f, 0.0f, 0.2f, 0.005f, "Border");
    addColorParam("color",     "Color",     QColor(255, 255, 255), "Border");
    addFloatParam("roundness", "Roundness", 0.0f, 0.0f, 0.5f, 0.01f, "Border");
    addFloatParam("opacity",   "Opacity",   1.0f, 0.0f, 1.0f, 0.01f, "Border");
}

QString BorderEffect::fragmentShaderSource() const {
    return QStringLiteral(R"GLSL(
#version 330 core

in vec2 vTexCoord;
out vec4 fragColor;

uniform sampler2D uInputTexture;
uniform float uWidth;
uniform vec4  uColor;
uniform float uRoundness;
uniform float uOpacity;

void main() {
    vec4 color = texture(uInputTexture, vTexCoord);

    // Compute distance from edges
    vec2 d = min(vTexCoord, 1.0 - vTexCoord);
    float edgeDist;

    if (uRoundness > 0.001) {
        // Rounded rectangle: SDF
        vec2 p = abs(vTexCoord - 0.5) - (0.5 - uWidth - uRoundness);
        edgeDist = length(max(p, 0.0)) - uRoundness;
        float borderFactor = smoothstep(-0.002, 0.002, edgeDist);
        borderFactor = max(borderFactor,
            1.0 - smoothstep(0.0, uWidth, min(d.x, d.y)));

        float borderAlphaR = borderFactor * uOpacity * uColor.a;
        fragColor = vec4(mix(color.rgb, uColor.rgb, borderAlphaR), color.a);
        return;
    }

    // Simple rectangular border
    float minDist = min(d.x, d.y);
    float borderMask = 1.0 - smoothstep(uWidth - 0.002, uWidth + 0.002, minDist);

    vec3 borderColor = uColor.rgb;
    float borderAlpha = borderMask * uOpacity * uColor.a;

    fragColor = vec4(mix(color.rgb, borderColor, borderAlpha), color.a);
}
)GLSL");
}

void BorderEffect::setUniforms(
    std::function<void(const QString&, const QVariant&)> setUniform) const
{
    setUniform("uWidth",     getParam("width"));
    setUniform("uColor",     getParam("color"));
    setUniform("uRoundness", getParam("roundness"));
    setUniform("uOpacity",   getParam("opacity"));
}

// ══════════════════════════════════════════════════════════════════════════════
//  ShadowEffect
// ══════════════════════════════════════════════════════════════════════════════

ShadowEffect::ShadowEffect(QObject* parent)
    : Effect(EffectType::Shadow, QStringLiteral("Shadow"), parent)
{
    addFloatParam("offsetX",  "Offset X",  0.02f, -0.2f, 0.2f, 0.005f, "Shadow");
    addFloatParam("offsetY",  "Offset Y",  0.02f, -0.2f, 0.2f, 0.005f, "Shadow");
    addFloatParam("blur",     "Blur",      0.01f,  0.0f, 0.1f, 0.002f, "Shadow");
    addColorParam("color",    "Color",     QColor(0, 0, 0, 180), "Shadow");
    addFloatParam("opacity",  "Opacity",   0.7f,  0.0f, 1.0f,  0.01f, "Shadow");
}

QString ShadowEffect::fragmentShaderSource() const {
    return QStringLiteral(R"GLSL(
#version 330 core

in vec2 vTexCoord;
out vec4 fragColor;

uniform sampler2D uInputTexture;
uniform vec2 uTexelSize;
uniform float uOffsetX;
uniform float uOffsetY;
uniform float uBlur;
uniform vec4  uColor;
uniform float uOpacity;

void main() {
    // Sample the shadow (shifted + blurred alpha from the source)
    vec2 shadowUV = vTexCoord - vec2(uOffsetX, uOffsetY);

    float shadowAlpha = 0.0;
    if (uBlur > 0.0001) {
        // 9-tap box blur of the shifted alpha channel
        float total = 0.0;
        for (int y = -1; y <= 1; ++y) {
            for (int x = -1; x <= 1; ++x) {
                vec2 offset = vec2(float(x), float(y)) * uBlur;
                float a = texture(uInputTexture, shadowUV + offset).a;
                total += a;
            }
        }
        shadowAlpha = total / 9.0;
    } else {
        shadowAlpha = texture(uInputTexture, shadowUV).a;
    }

    shadowAlpha *= uOpacity;

    // Foreground
    vec4 fg = texture(uInputTexture, vTexCoord);

    // Composite: shadow behind, foreground on top (correct over compositing)
    vec3 shadowRGB = uColor.rgb;
    vec3 result = fg.rgb * fg.a + shadowRGB * shadowAlpha * (1.0 - fg.a);
    float alpha = fg.a + shadowAlpha * uColor.a * (1.0 - fg.a);
    fragColor = vec4(result / max(alpha, 0.001), alpha);
}
)GLSL");
}

void ShadowEffect::setUniforms(
    std::function<void(const QString&, const QVariant&)> setUniform) const
{
    setUniform("uOffsetX", getParam("offsetX"));
    setUniform("uOffsetY", getParam("offsetY"));
    setUniform("uBlur",    getParam("blur"));
    setUniform("uColor",   getParam("color"));
    setUniform("uOpacity", getParam("opacity"));
}

// ══════════════════════════════════════════════════════════════════════════════
//  DeinterlaceEffect
// ══════════════════════════════════════════════════════════════════════════════

DeinterlaceEffect::DeinterlaceEffect(QObject* parent)
    : Effect(EffectType::Deinterlace, QStringLiteral("Deinterlace"), parent)
{
    addEnumParam("mode", "Mode", 0,
                 QStringList{"Blend", "Bob (Even)", "Bob (Odd)", "Discard (Even)", "Discard (Odd)"},
                 "Deinterlace");
}

QString DeinterlaceEffect::fragmentShaderSource() const {
    return QStringLiteral(R"GLSL(
#version 330 core

in vec2 vTexCoord;
out vec4 fragColor;

uniform sampler2D uInputTexture;
uniform vec2 uTexelSize;
uniform int  uMode;

void main() {
    vec4 color = texture(uInputTexture, vTexCoord);
    float row = floor(gl_FragCoord.y);
    bool isEven = mod(row, 2.0) < 0.5;

    if (uMode == 0) {
        // Blend: average current line with neighbor
        vec4 above = texture(uInputTexture, vTexCoord - vec2(0.0, uTexelSize.y));
        vec4 below = texture(uInputTexture, vTexCoord + vec2(0.0, uTexelSize.y));
        if (isEven) {
            fragColor = mix(color, (above + below) * 0.5, 0.5);
        } else {
            fragColor = mix(color, (above + below) * 0.5, 0.3);
        }
    } else if (uMode == 1) {
        // Bob Even: replace odd lines with interpolation of even neighbors
        if (!isEven) {
            vec4 above = texture(uInputTexture, vTexCoord - vec2(0.0, uTexelSize.y));
            vec4 below = texture(uInputTexture, vTexCoord + vec2(0.0, uTexelSize.y));
            fragColor = (above + below) * 0.5;
        } else {
            fragColor = color;
        }
    } else if (uMode == 2) {
        // Bob Odd: replace even lines with interpolation of odd neighbors
        if (isEven) {
            vec4 above = texture(uInputTexture, vTexCoord - vec2(0.0, uTexelSize.y));
            vec4 below = texture(uInputTexture, vTexCoord + vec2(0.0, uTexelSize.y));
            fragColor = (above + below) * 0.5;
        } else {
            fragColor = color;
        }
    } else if (uMode == 3) {
        // Discard Even: keep odd lines, duplicate to even
        if (isEven) {
            fragColor = texture(uInputTexture, vTexCoord + vec2(0.0, uTexelSize.y));
        } else {
            fragColor = color;
        }
    } else {
        // Discard Odd: keep even lines, duplicate to odd
        if (!isEven) {
            fragColor = texture(uInputTexture, vTexCoord - vec2(0.0, uTexelSize.y));
        } else {
            fragColor = color;
        }
    }
}
)GLSL");
}

void DeinterlaceEffect::setUniforms(
    std::function<void(const QString&, const QVariant&)> setUniform) const
{
    setUniform("uMode", getParam("mode"));
}

// ══════════════════════════════════════════════════════════════════════════════
//  MotionBlurEffect
// ══════════════════════════════════════════════════════════════════════════════

MotionBlurEffect::MotionBlurEffect(QObject* parent)
    : Effect(EffectType::MotionBlur, QStringLiteral("Motion Blur"), parent)
{
    addFloatParam("angle",    "Angle",    0.0f,  0.0f, 360.0f, 1.0f,  "Motion Blur");
    addFloatParam("strength", "Strength", 0.01f, 0.0f, 0.1f,   0.002f, "Motion Blur");
    addIntParam  ("samples",  "Samples",  9,     3,    25,             "Motion Blur");
}

QString MotionBlurEffect::fragmentShaderSource() const {
    return QStringLiteral(R"GLSL(
#version 330 core

in vec2 vTexCoord;
out vec4 fragColor;

uniform sampler2D uInputTexture;
uniform float uAngle;
uniform float uStrength;
uniform int   uSamples;

void main() {
    float rad = radians(uAngle);
    vec2 dir = vec2(cos(rad), sin(rad)) * uStrength;

    int n = max(uSamples, 1);
    vec4 color = vec4(0.0);

    for (int i = 0; i < n; ++i) {
        float t = (n > 1) ? (float(i) / float(n - 1) - 0.5) : 0.0;  // avoid div/0 when n=1
        vec2 offset = dir * t;
        color += texture(uInputTexture, vTexCoord + offset);
    }

    fragColor = color / float(n);
}
)GLSL");
}

void MotionBlurEffect::setUniforms(
    std::function<void(const QString&, const QVariant&)> setUniform) const
{
    setUniform("uAngle",    getParam("angle"));
    setUniform("uStrength", getParam("strength"));
    setUniform("uSamples",  getParam("samples"));
}

} // namespace effects
