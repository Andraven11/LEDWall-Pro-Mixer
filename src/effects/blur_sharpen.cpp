#include "effects/blur_sharpen.h"

namespace effects {

// ══════════════════════════════════════════════════════════════════════════════
//  GaussianBlurEffect
// ══════════════════════════════════════════════════════════════════════════════

GaussianBlurEffect::GaussianBlurEffect(QObject* parent)
    : Effect(EffectType::GaussianBlur, QStringLiteral("Gaussian Blur"), parent)
{
    addFloatParam("radius",  "Radius",  5.0f, 0.0f, 50.0f, 0.5f, "Blur");
    addFloatParam("sigma",   "Sigma",   2.0f, 0.1f, 25.0f, 0.1f, "Blur");
    addIntParam("quality",   "Quality", 1, 1, 3, "Blur"); // 1=normal, 2=high, 3=ultra
    addFloatParam("opacity", "Mix",     1.0f, 0.0f, 1.0f, 0.01f, "Blur");
}

QString GaussianBlurEffect::fragmentShaderSource() const {
    // Separable 2-pass Gaussian blur with up to 33 taps
    return QStringLiteral(R"GLSL(
#version 330 core

in vec2 vTexCoord;
out vec4 fragColor;

uniform sampler2D uInputTexture;
uniform vec2  uTexelSize;      // 1.0/textureSize
uniform vec2  uDirection;      // (1,0) for H pass, (0,1) for V pass
uniform float uRadius;
uniform float uSigma;
uniform int   uQuality;
uniform float uOpacity;

void main() {
    vec4 original = texture(uInputTexture, vTexCoord);

    if (uRadius < 0.5 || uOpacity < 0.001) {
        fragColor = original;
        return;
    }

    float sigma = max(uSigma, 0.001);
    int samples = int(ceil(uRadius)) * uQuality;
    samples = min(samples, 64);

    float twoSigma2 = 2.0 * sigma * sigma;
    float weightSum = 0.0;
    vec4 colorSum = vec4(0.0);

    for (int i = -samples; i <= samples; i++) {
        float offset = float(i);
        float weight = exp(-(offset * offset) / twoSigma2);
        vec2 sampleCoord = vTexCoord + uDirection * uTexelSize * offset;
        colorSum += texture(uInputTexture, sampleCoord) * weight;
        weightSum += weight;
    }

    vec4 blurred = colorSum / weightSum;
    fragColor = mix(original, blurred, uOpacity);
}
)GLSL");
}

void GaussianBlurEffect::setUniforms(
    std::function<void(const QString&, const QVariant&)> setUniform) const
{
    setUniform("uRadius",  getParam("radius"));
    setUniform("uSigma",   getParam("sigma"));
    setUniform("uQuality", getParam("quality"));
    setUniform("uOpacity", getParam("opacity"));
}

// ══════════════════════════════════════════════════════════════════════════════
//  BoxBlurEffect
// ══════════════════════════════════════════════════════════════════════════════

BoxBlurEffect::BoxBlurEffect(QObject* parent)
    : Effect(EffectType::BoxBlur, QStringLiteral("Box Blur"), parent)
{
    addIntParam("radius",    "Radius", 3, 1, 30, "Blur");
    addFloatParam("opacity", "Mix", 1.0f, 0.0f, 1.0f, 0.01f, "Blur");
}

QString BoxBlurEffect::fragmentShaderSource() const {
    return QStringLiteral(R"GLSL(
#version 330 core

in vec2 vTexCoord;
out vec4 fragColor;

uniform sampler2D uInputTexture;
uniform vec2 uTexelSize;
uniform int  uRadius;
uniform float uOpacity;

void main() {
    vec4 original = texture(uInputTexture, vTexCoord);

    if (uRadius < 1 || uOpacity < 0.001) {
        fragColor = original;
        return;
    }

    int size = min(uRadius, 15);
    vec4 colorSum = vec4(0.0);
    float count = 0.0;

    for (int y = -size; y <= size; y++) {
        for (int x = -size; x <= size; x++) {
            vec2 offset = vec2(float(x), float(y)) * uTexelSize;
            colorSum += texture(uInputTexture, vTexCoord + offset);
            count += 1.0;
        }
    }

    vec4 blurred = colorSum / count;
    fragColor = mix(original, blurred, uOpacity);
}
)GLSL");
}

void BoxBlurEffect::setUniforms(
    std::function<void(const QString&, const QVariant&)> setUniform) const
{
    setUniform("uRadius",  getParam("radius"));
    setUniform("uOpacity", getParam("opacity"));
}

// ══════════════════════════════════════════════════════════════════════════════
//  SharpenEffect
// ══════════════════════════════════════════════════════════════════════════════

SharpenEffect::SharpenEffect(QObject* parent)
    : Effect(EffectType::Sharpen, QStringLiteral("Sharpen"), parent)
{
    addFloatParam("amount",    "Amount",    0.5f, 0.0f, 5.0f, 0.05f, "Sharpen");
    addFloatParam("radius",    "Radius",    1.0f, 0.5f, 5.0f, 0.1f,  "Sharpen");
    addFloatParam("threshold", "Threshold", 0.0f, 0.0f, 1.0f, 0.01f, "Sharpen");
    addBoolParam("luminanceOnly", "Luminance Only", true, "Sharpen");
}

QString SharpenEffect::fragmentShaderSource() const {
    return QStringLiteral(R"GLSL(
#version 330 core

in vec2 vTexCoord;
out vec4 fragColor;

uniform sampler2D uInputTexture;
uniform vec2  uTexelSize;
uniform float uAmount;
uniform float uRadius;
uniform float uThreshold;
uniform bool  uLuminanceOnly;

void main() {
    vec4 original = texture(uInputTexture, vTexCoord);

    if (uAmount < 0.001) {
        fragColor = original;
        return;
    }

    // Sample neighbourhood for unsharp mask
    vec2 offset = uTexelSize * uRadius;

    vec4 n = texture(uInputTexture, vTexCoord + vec2(0.0, -offset.y));
    vec4 s = texture(uInputTexture, vTexCoord + vec2(0.0,  offset.y));
    vec4 e = texture(uInputTexture, vTexCoord + vec2( offset.x, 0.0));
    vec4 w = texture(uInputTexture, vTexCoord + vec2(-offset.x, 0.0));
    vec4 ne = texture(uInputTexture, vTexCoord + vec2( offset.x, -offset.y));
    vec4 nw = texture(uInputTexture, vTexCoord + vec2(-offset.x, -offset.y));
    vec4 se = texture(uInputTexture, vTexCoord + vec2( offset.x,  offset.y));
    vec4 sw = texture(uInputTexture, vTexCoord + vec2(-offset.x,  offset.y));

    // Gaussian-weighted blur approximation
    vec4 blurred = (n + s + e + w) * 0.125 + (ne + nw + se + sw) * 0.0625 + original * 0.25;

    // Unsharp mask: original + (original - blurred) * amount
    vec4 diff = original - blurred;

    if (uLuminanceOnly) {
        float lumaDiff = dot(diff.rgb, vec3(0.2126, 0.7152, 0.0722));
        if (abs(lumaDiff) < uThreshold) {
            fragColor = original;
            return;
        }
        // Apply sharpening only to luminance
        float luma = dot(original.rgb, vec3(0.2126, 0.7152, 0.0722));
        float sharpenedLuma = luma + lumaDiff * uAmount;
        float lumaRatio = luma > 0.001 ? sharpenedLuma / luma : 1.0;
        fragColor = vec4(clamp(original.rgb * lumaRatio, 0.0, 1.0), original.a);
    } else {
        float diffMag = length(diff.rgb);
        if (diffMag < uThreshold) {
            fragColor = original;
            return;
        }
        fragColor = vec4(clamp(original.rgb + diff.rgb * uAmount, 0.0, 1.0), original.a);
    }
}
)GLSL");
}

void SharpenEffect::setUniforms(
    std::function<void(const QString&, const QVariant&)> setUniform) const
{
    setUniform("uAmount",        getParam("amount"));
    setUniform("uRadius",        getParam("radius"));
    setUniform("uThreshold",     getParam("threshold"));
    setUniform("uLuminanceOnly", getParam("luminanceOnly"));
}

} // namespace effects
