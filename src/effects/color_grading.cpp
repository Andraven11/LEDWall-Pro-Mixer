#include "effects/color_grading.h"

namespace effects {

// ══════════════════════════════════════════════════════════════════════════════
//  ColorGradingEffect
// ══════════════════════════════════════════════════════════════════════════════

ColorGradingEffect::ColorGradingEffect(QObject* parent)
    : Effect(EffectType::ColorGrading, QStringLiteral("Color Grading"), parent)
{
    // ── Lift / Gamma / Gain (shadows / midtones / highlights) ──
    addFloatParam("liftR",  "Lift Red",   0.0f, -1.0f, 1.0f, 0.01f, "Lift");
    addFloatParam("liftG",  "Lift Green", 0.0f, -1.0f, 1.0f, 0.01f, "Lift");
    addFloatParam("liftB",  "Lift Blue",  0.0f, -1.0f, 1.0f, 0.01f, "Lift");

    addFloatParam("gammaR", "Gamma Red",   1.0f, 0.1f, 3.0f, 0.01f, "Gamma");
    addFloatParam("gammaG", "Gamma Green", 1.0f, 0.1f, 3.0f, 0.01f, "Gamma");
    addFloatParam("gammaB", "Gamma Blue",  1.0f, 0.1f, 3.0f, 0.01f, "Gamma");

    addFloatParam("gainR",  "Gain Red",   1.0f, 0.0f, 4.0f, 0.01f, "Gain");
    addFloatParam("gainG",  "Gain Green", 1.0f, 0.0f, 4.0f, 0.01f, "Gain");
    addFloatParam("gainB",  "Gain Blue",  1.0f, 0.0f, 4.0f, 0.01f, "Gain");

    // ── Temperature / Tint ──
    addFloatParam("temperature", "Temperature", 0.0f, -1.0f, 1.0f, 0.01f, "WhiteBalance");
    addFloatParam("tint",        "Tint",        0.0f, -1.0f, 1.0f, 0.01f, "WhiteBalance");

    // ── Saturation / Vibrance ──
    addFloatParam("saturation", "Saturation", 1.0f, 0.0f, 3.0f, 0.01f, "Saturation");
    addFloatParam("vibrance",   "Vibrance",   0.0f, -1.0f, 1.0f, 0.01f, "Saturation");

    // ── HSL Hue Shift per range ──
    addFloatParam("hueShiftRed",     "Red Hue Shift",     0.0f, -180.0f, 180.0f, 1.0f, "HSL");
    addFloatParam("hueShiftYellow",  "Yellow Hue Shift",  0.0f, -180.0f, 180.0f, 1.0f, "HSL");
    addFloatParam("hueShiftGreen",   "Green Hue Shift",   0.0f, -180.0f, 180.0f, 1.0f, "HSL");
    addFloatParam("hueShiftCyan",    "Cyan Hue Shift",    0.0f, -180.0f, 180.0f, 1.0f, "HSL");
    addFloatParam("hueShiftBlue",    "Blue Hue Shift",    0.0f, -180.0f, 180.0f, 1.0f, "HSL");
    addFloatParam("hueShiftMagenta", "Magenta Hue Shift", 0.0f, -180.0f, 180.0f, 1.0f, "HSL");

    // ── HSL Saturation per range ──
    addFloatParam("satRed",     "Red Saturation",     0.0f, -1.0f, 1.0f, 0.01f, "HSL");
    addFloatParam("satYellow",  "Yellow Saturation",  0.0f, -1.0f, 1.0f, 0.01f, "HSL");
    addFloatParam("satGreen",   "Green Saturation",   0.0f, -1.0f, 1.0f, 0.01f, "HSL");
    addFloatParam("satCyan",    "Cyan Saturation",    0.0f, -1.0f, 1.0f, 0.01f, "HSL");
    addFloatParam("satBlue",    "Blue Saturation",    0.0f, -1.0f, 1.0f, 0.01f, "HSL");
    addFloatParam("satMagenta", "Magenta Saturation", 0.0f, -1.0f, 1.0f, 0.01f, "HSL");

    // ── HSL Luminance per range ──
    addFloatParam("lumRed",     "Red Luminance",     0.0f, -1.0f, 1.0f, 0.01f, "HSL");
    addFloatParam("lumYellow",  "Yellow Luminance",  0.0f, -1.0f, 1.0f, 0.01f, "HSL");
    addFloatParam("lumGreen",   "Green Luminance",   0.0f, -1.0f, 1.0f, 0.01f, "HSL");
    addFloatParam("lumCyan",    "Cyan Luminance",    0.0f, -1.0f, 1.0f, 0.01f, "HSL");
    addFloatParam("lumBlue",    "Blue Luminance",    0.0f, -1.0f, 1.0f, 0.01f, "HSL");
    addFloatParam("lumMagenta", "Magenta Luminance", 0.0f, -1.0f, 1.0f, 0.01f, "HSL");
}

QString ColorGradingEffect::fragmentShaderSource() const {
    return QStringLiteral(R"GLSL(
#version 330 core

in vec2 vTexCoord;
out vec4 fragColor;

uniform sampler2D uInputTexture;

// Lift / Gamma / Gain
uniform vec3 uLift;   // (liftR, liftG, liftB)
uniform vec3 uGamma;  // (gammaR, gammaG, gammaB)
uniform vec3 uGain;   // (gainR, gainG, gainB)

// White balance
uniform float uTemperature;
uniform float uTint;

// Saturation
uniform float uSaturation;
uniform float uVibrance;

// HSL selective — 6 hue ranges (R, Y, G, C, B, M)
uniform vec3 uHSLShift[6];   // (hueShift, satShift, lumShift) per range

vec3 rgb2hsl(vec3 c) {
    float maxC = max(c.r, max(c.g, c.b));
    float minC = min(c.r, min(c.g, c.b));
    float l = (maxC + minC) * 0.5;
    if (maxC == minC) return vec3(0.0, 0.0, l);
    float d = maxC - minC;
    float s = l > 0.5 ? d / (2.0 - maxC - minC) : d / (maxC + minC);
    float h;
    if (maxC == c.r)      h = (c.g - c.b) / d + (c.g < c.b ? 6.0 : 0.0);
    else if (maxC == c.g) h = (c.b - c.r) / d + 2.0;
    else                  h = (c.r - c.g) / d + 4.0;
    h /= 6.0;
    return vec3(h, s, l);
}

float hue2rgb(float p, float q, float t) {
    if (t < 0.0) t += 1.0;
    if (t > 1.0) t -= 1.0;
    if (t < 1.0/6.0) return p + (q - p) * 6.0 * t;
    if (t < 1.0/2.0) return q;
    if (t < 2.0/3.0) return p + (q - p) * (2.0/3.0 - t) * 6.0;
    return p;
}

vec3 hsl2rgb(vec3 hsl) {
    if (hsl.y <= 0.0) return vec3(hsl.z);
    float q = hsl.z < 0.5 ? hsl.z * (1.0 + hsl.y) : hsl.z + hsl.y - hsl.z * hsl.y;
    float p = 2.0 * hsl.z - q;
    return vec3(
        hue2rgb(p, q, hsl.x + 1.0/3.0),
        hue2rgb(p, q, hsl.x),
        hue2rgb(p, q, hsl.x - 1.0/3.0)
    );
}

// Determine weight for each of 6 hue ranges
float hueWeight(float h, int rangeIdx) {
    // Ranges: 0=Red(0°), 1=Yellow(60°), 2=Green(120°), 3=Cyan(180°), 4=Blue(240°), 5=Magenta(300°)
    float centers[6] = float[6](0.0, 60.0, 120.0, 180.0, 240.0, 300.0);
    float center = centers[rangeIdx];
    float hDeg = h * 360.0;
    float dist = abs(hDeg - center);
    if (dist > 180.0) dist = 360.0 - dist;
    return smoothstep(60.0, 0.0, dist);
}

void main() {
    vec4 color = texture(uInputTexture, vTexCoord);
    vec3 rgb = color.rgb;

    // ── 1. Lift / Gamma / Gain ──
    // Formula: output = gain * (input + lift * (1 - input)) ^ (1/gamma)
    rgb = uGain * pow(max(rgb + uLift * (1.0 - rgb), vec3(0.0)), 1.0 / max(uGamma, vec3(0.01)));

    // ── 2. Temperature / Tint ──
    // Simple color temperature shift
    rgb.r += uTemperature * 0.1;
    rgb.b -= uTemperature * 0.1;
    rgb.g += uTint * 0.1;

    rgb = clamp(rgb, 0.0, 1.0);

    // ── 3. HSL selective correction ──
    vec3 hsl = rgb2hsl(rgb);
    if (hsl.y > 0.01) {  // skip neutral/grey
        for (int i = 0; i < 6; i++) {
            float w = hueWeight(hsl.x, i);
            if (w > 0.001) {
                hsl.x += uHSLShift[i].x / 360.0 * w;  // hue shift
                hsl.y += uHSLShift[i].y * w;            // sat shift
                hsl.z += uHSLShift[i].z * w;            // lum shift
            }
        }
        hsl.x = fract(hsl.x);  // wrap hue
        hsl.y = clamp(hsl.y, 0.0, 1.0);
        hsl.z = clamp(hsl.z, 0.0, 1.0);
        rgb = hsl2rgb(hsl);
    }

    // ── 4. Saturation ──
    float luma = dot(rgb, vec3(0.2126, 0.7152, 0.0722));
    rgb = mix(vec3(luma), rgb, uSaturation);

    // ── 5. Vibrance (selective saturation — boosts undersaturated more) ──
    if (abs(uVibrance) > 0.001) {
        float maxChannel = max(rgb.r, max(rgb.g, rgb.b));
        float minChannel = min(rgb.r, min(rgb.g, rgb.b));
        float chroma = maxChannel - minChannel;
        float boostFactor = 1.0 + uVibrance * (1.0 - chroma);
        rgb = mix(vec3(luma), rgb, boostFactor);
    }

    fragColor = vec4(clamp(rgb, 0.0, 1.0), color.a);
}
)GLSL");
}

void ColorGradingEffect::setUniforms(
    std::function<void(const QString&, const QVariant&)> setUniform) const
{
    // Pack lift/gamma/gain into vec3
    QVariantList lift = {getParam("liftR"), getParam("liftG"), getParam("liftB")};
    QVariantList gamma = {getParam("gammaR"), getParam("gammaG"), getParam("gammaB")};
    QVariantList gain = {getParam("gainR"), getParam("gainG"), getParam("gainB")};

    setUniform("uLift",  QVariant::fromValue(lift));
    setUniform("uGamma", QVariant::fromValue(gamma));
    setUniform("uGain",  QVariant::fromValue(gain));

    setUniform("uTemperature", getParam("temperature"));
    setUniform("uTint",        getParam("tint"));
    setUniform("uSaturation",  getParam("saturation"));
    setUniform("uVibrance",    getParam("vibrance"));

    // Pack HSL shift arrays: [R, Y, G, C, B, M] × (hueShift, satShift, lumShift)
    const QStringList hueNames = {"Red", "Yellow", "Green", "Cyan", "Blue", "Magenta"};
    QVariantList hslShifts;
    for (const auto& name : hueNames) {
        QVariantList vec3;
        vec3.append(getParam(QStringLiteral("hueShift%1").arg(name)));
        vec3.append(getParam(QStringLiteral("sat%1").arg(name)));
        vec3.append(getParam(QStringLiteral("lum%1").arg(name)));
        hslShifts.append(QVariant::fromValue(vec3));
    }
    setUniform("uHSLShift", QVariant::fromValue(hslShifts));
}

// ══════════════════════════════════════════════════════════════════════════════
//  ColorCorrectionEffect
// ══════════════════════════════════════════════════════════════════════════════

ColorCorrectionEffect::ColorCorrectionEffect(QObject* parent)
    : Effect(EffectType::ColorCorrection, QStringLiteral("Color Correction"), parent)
{
    addFloatParam("brightness", "Brightness", 0.0f, -1.0f, 1.0f, 0.01f, "Basic");
    addFloatParam("contrast",   "Contrast",   1.0f,  0.0f, 3.0f, 0.01f, "Basic");
    addFloatParam("gamma",      "Gamma",      1.0f,  0.1f, 5.0f, 0.01f, "Basic");
    addFloatParam("exposure",   "Exposure",   0.0f, -5.0f, 5.0f, 0.05f, "Basic");
    addFloatParam("highlights", "Highlights", 0.0f, -1.0f, 1.0f, 0.01f, "Tone");
    addFloatParam("shadows",    "Shadows",    0.0f, -1.0f, 1.0f, 0.01f, "Tone");
    addBoolParam("invert",      "Invert",     false,                      "Basic");
}

QString ColorCorrectionEffect::fragmentShaderSource() const {
    return QStringLiteral(R"GLSL(
#version 330 core

in vec2 vTexCoord;
out vec4 fragColor;

uniform sampler2D uInputTexture;

uniform float uBrightness;
uniform float uContrast;
uniform float uGamma;
uniform float uExposure;
uniform float uHighlights;
uniform float uShadows;
uniform bool  uInvert;

void main() {
    vec4 color = texture(uInputTexture, vTexCoord);
    vec3 rgb = color.rgb;

    // Exposure (EV stops)
    rgb *= pow(2.0, uExposure);

    // Brightness (additive)
    rgb += uBrightness;

    // Contrast (around midpoint 0.5)
    rgb = (rgb - 0.5) * uContrast + 0.5;

    // Highlights / Shadows
    // Highlights affect bright areas, shadows affect dark areas
    float luma = dot(rgb, vec3(0.2126, 0.7152, 0.0722));
    float highlightMask = smoothstep(0.5, 1.0, luma);
    float shadowMask = 1.0 - smoothstep(0.0, 0.5, luma);
    rgb += uHighlights * highlightMask;
    rgb += uShadows * shadowMask;

    // Gamma
    rgb = pow(max(rgb, vec3(0.0)), vec3(1.0 / uGamma));

    // Invert
    if (uInvert) rgb = 1.0 - rgb;

    fragColor = vec4(clamp(rgb, 0.0, 1.0), color.a);
}
)GLSL");
}

void ColorCorrectionEffect::setUniforms(
    std::function<void(const QString&, const QVariant&)> setUniform) const
{
    setUniform("uBrightness", getParam("brightness"));
    setUniform("uContrast",   getParam("contrast"));
    setUniform("uGamma",      getParam("gamma"));
    setUniform("uExposure",   getParam("exposure"));
    setUniform("uHighlights", getParam("highlights"));
    setUniform("uShadows",    getParam("shadows"));
    setUniform("uInvert",     getParam("invert"));
}

} // namespace effects
