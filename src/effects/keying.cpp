#include "effects/keying.h"

namespace effects {

// ══════════════════════════════════════════════════════════════════════════════
//  ChromaKeyEffect
// ══════════════════════════════════════════════════════════════════════════════

ChromaKeyEffect::ChromaKeyEffect(QObject* parent)
    : Effect(EffectType::ChromaKey, QStringLiteral("Chroma Key"), parent)
{
    addColorParam("keyColor", "Key Color", QColor(0, 177, 64), "Key");
    addFloatParam("similarity", "Similarity",   0.40f, 0.0f, 1.0f, 0.01f, "Key");
    addFloatParam("smoothness", "Smoothness",   0.08f, 0.0f, 0.5f, 0.01f, "Key");
    addFloatParam("spillReduction", "Spill Suppression", 0.5f, 0.0f, 1.0f, 0.01f, "Spill");
    addEnumParam("spillMethod", "Spill Method", 0,
                 QStringList{"Average", "Desaturate", "Replace"}, "Spill");
    addColorParam("spillReplaceColor", "Spill Replace Color", QColor(128, 128, 128), "Spill");
    addFloatParam("edgeFeather",  "Edge Feather",  0.0f, 0.0f, 0.1f, 0.001f, "Edge");
    addFloatParam("edgeContract", "Edge Contract", 0.0f, 0.0f, 0.1f, 0.001f, "Edge");
    addFloatParam("opacity", "Opacity", 1.0f, 0.0f, 1.0f, 0.01f, "Key");
}

QString ChromaKeyEffect::fragmentShaderSource() const {
    return QStringLiteral(R"GLSL(
#version 330 core

in vec2 vTexCoord;
out vec4 fragColor;

uniform sampler2D uInputTexture;

uniform vec3  uKeyColor;
uniform float uSimilarity;
uniform float uSmoothness;
uniform float uSpillReduction;
uniform int   uSpillMethod;     // 0=Average, 1=Desaturate, 2=Replace
uniform vec3  uSpillReplaceColor;
uniform float uEdgeFeather;
uniform float uEdgeContract;
uniform float uOpacity;

// Convert RGB to YCbCr for better chroma separation
vec2 rgb2CbCr(vec3 rgb) {
    float cb = -0.168736 * rgb.r - 0.331264 * rgb.g + 0.5      * rgb.b + 0.5;
    float cr =  0.5      * rgb.r - 0.418688 * rgb.g - 0.081312 * rgb.b + 0.5;
    return vec2(cb, cr);
}

void main() {
    vec4 color = texture(uInputTexture, vTexCoord);
    vec3 rgb = color.rgb;

    // Compute chroma distance in CbCr space
    vec2 pixelCbCr = rgb2CbCr(rgb);
    vec2 keyCbCr   = rgb2CbCr(uKeyColor);
    float dist = distance(pixelCbCr, keyCbCr);

    // Generate alpha mask
    float innerEdge = uSimilarity - uEdgeContract;
    float outerEdge = uSimilarity + uSmoothness + uEdgeFeather;

    float mask;
    if (dist < innerEdge)
        mask = 0.0;  // fully keyed out
    else if (dist > outerEdge)
        mask = 1.0;  // fully kept
    else
        mask = smoothstep(innerEdge, outerEdge, dist);

    // ── Spill suppression ──
    if (uSpillReduction > 0.001 && mask > 0.01 && mask < 0.99) {
        float spillAmount = 1.0 - dist / max(outerEdge, 0.001);
        spillAmount = clamp(spillAmount * uSpillReduction, 0.0, 1.0);

        if (uSpillMethod == 0) {
            // Average: replace key channel with average of others
            float avg = (rgb.r + rgb.g + rgb.b) / 3.0;
            rgb = mix(rgb, vec3(avg), spillAmount * 0.5);
        } else if (uSpillMethod == 1) {
            // Desaturate spill areas
            float luma = dot(rgb, vec3(0.2126, 0.7152, 0.0722));
            rgb = mix(rgb, vec3(luma), spillAmount);
        } else {
            // Replace with custom color
            rgb = mix(rgb, uSpillReplaceColor, spillAmount);
        }
    }

    float finalAlpha = color.a * mask * uOpacity;
    fragColor = vec4(rgb, finalAlpha);
}
)GLSL");
}

void ChromaKeyEffect::setUniforms(
    std::function<void(const QString&, const QVariant&)> setUniform) const
{
    const QColor keyCol = getParam("keyColor").value<QColor>();
    QVariantList keyVec = {keyCol.redF(), keyCol.greenF(), keyCol.blueF()};
    setUniform("uKeyColor", QVariant::fromValue(keyVec));

    setUniform("uSimilarity",     getParam("similarity"));
    setUniform("uSmoothness",     getParam("smoothness"));
    setUniform("uSpillReduction", getParam("spillReduction"));
    setUniform("uSpillMethod",    getParam("spillMethod"));

    const QColor spillCol = getParam("spillReplaceColor").value<QColor>();
    QVariantList spillVec = {spillCol.redF(), spillCol.greenF(), spillCol.blueF()};
    setUniform("uSpillReplaceColor", QVariant::fromValue(spillVec));

    setUniform("uEdgeFeather",  getParam("edgeFeather"));
    setUniform("uEdgeContract", getParam("edgeContract"));
    setUniform("uOpacity",      getParam("opacity"));
}

// ══════════════════════════════════════════════════════════════════════════════
//  LumaKeyEffect
// ══════════════════════════════════════════════════════════════════════════════

LumaKeyEffect::LumaKeyEffect(QObject* parent)
    : Effect(EffectType::LumaKey, QStringLiteral("Luma Key"), parent)
{
    addEnumParam("mode",       "Mode",       0, QStringList{"Key Dark", "Key Bright"}, "Key");
    addFloatParam("threshold", "Threshold",  0.1f, 0.0f, 1.0f, 0.01f, "Key");
    addFloatParam("softness",  "Softness",   0.1f, 0.0f, 1.0f, 0.01f, "Key");
    addBoolParam("premultiply", "Premultiply Alpha", true, "Key");
    addFloatParam("opacity",   "Opacity",    1.0f, 0.0f, 1.0f, 0.01f, "Key");
}

QString LumaKeyEffect::fragmentShaderSource() const {
    return QStringLiteral(R"GLSL(
#version 330 core

in vec2 vTexCoord;
out vec4 fragColor;

uniform sampler2D uInputTexture;

uniform int   uMode;        // 0 = key dark, 1 = key bright
uniform float uThreshold;
uniform float uSoftness;
uniform bool  uPremultiply;
uniform float uOpacity;

void main() {
    vec4 color = texture(uInputTexture, vTexCoord);
    float luma = dot(color.rgb, vec3(0.2126, 0.7152, 0.0722));

    float mask;
    if (uMode == 0) {
        // Key out dark: dark pixels become transparent
        mask = smoothstep(uThreshold, uThreshold + uSoftness, luma);
    } else {
        // Key out bright: bright pixels become transparent
        mask = 1.0 - smoothstep(1.0 - uThreshold - uSoftness, 1.0 - uThreshold, luma);
    }

    float finalAlpha = color.a * mask * uOpacity;
    vec3 rgb = uPremultiply ? color.rgb * mask : color.rgb;

    fragColor = vec4(rgb, finalAlpha);
}
)GLSL");
}

void LumaKeyEffect::setUniforms(
    std::function<void(const QString&, const QVariant&)> setUniform) const
{
    setUniform("uMode",        getParam("mode"));
    setUniform("uThreshold",   getParam("threshold"));
    setUniform("uSoftness",    getParam("softness"));
    setUniform("uPremultiply", getParam("premultiply"));
    setUniform("uOpacity",     getParam("opacity"));
}

} // namespace effects
