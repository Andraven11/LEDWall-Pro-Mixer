// ────────────────────────────────────────────────────────────────
// HDR → SDR Tone Mapping Shader
// ────────────────────────────────────────────────────────────────
//
// Operators provided:
//   1. Reinhard Extended — natural look, good for moderate HDR
//   2. ACES Filmic — cinematic, handles extreme luminance
//   3. Hable (Uncharted 2) — film-like, slightly desaturated
//
// The uniform `tonemapOperator` selects which to use.
// ────────────────────────────────────────────────────────────────

#version 330 core

in vec2 vTexCoord;
out vec4 fragColor;

uniform sampler2D hdrTexture;
uniform float maxLuminance;     // peak luminance (nits)
uniform float paperWhite;       // SDR reference white (nits, typically 203)
uniform int tonemapOperator;    // 0=Reinhard, 1=ACES, 2=Hable
uniform float exposure;         // exposure adjustment multiplier (default 1.0)

// Luminance coefficients (BT.709)
float luminance(vec3 c) {
    return dot(c, vec3(0.2126, 0.7152, 0.0722));
}

// ── Reinhard Extended ────────────────────────────────────────────
vec3 reinhardExtended(vec3 hdr, float Lwhite) {
    float L = luminance(hdr);
    if (L < 1e-6) return vec3(0.0);
    float Ld = (L * (1.0 + L / (Lwhite * Lwhite))) / (1.0 + L);
    return hdr * (Ld / L);
}

// ── ACES Filmic (Stephen Hill approximation) ─────────────────────
vec3 acesFilm(vec3 x) {
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

// ── Hable (Uncharted 2) ─────────────────────────────────────────
vec3 hableOp(vec3 x) {
    const float A = 0.15;
    const float B = 0.50;
    const float C = 0.10;
    const float D = 0.20;
    const float E = 0.02;
    const float F = 0.30;
    return ((x * (A * x + C * B) + D * E) / (x * (A * x + B) + D * F)) - E / F;
}

vec3 hableTonemap(vec3 hdr, float maxL) {
    vec3 numerator = hableOp(hdr);
    vec3 denominator = hableOp(vec3(maxL));
    return numerator / denominator;
}

// ── sRGB gamma ──────────────────────────────────────────────────
vec3 linearToSRGB(vec3 lin) {
    return mix(
        lin * 12.92,
        1.055 * pow(lin, vec3(1.0 / 2.4)) - 0.055,
        step(vec3(0.0031308), lin)
    );
}

void main() {
    vec4 hdrColor = texture(hdrTexture, vTexCoord);
    vec3 hdr = hdrColor.rgb;

    // Normalize from absolute nits to [0,1] relative
    hdr = hdr / paperWhite;

    // Exposure adjustment
    hdr *= exposure;

    float maxL = maxLuminance / paperWhite;
    vec3 mapped;

    if (tonemapOperator == 0) {
        mapped = reinhardExtended(hdr, maxL);
    } else if (tonemapOperator == 1) {
        // ACES expects ~0-1 range, scale down
        mapped = acesFilm(hdr * 0.6);
    } else {
        mapped = hableTonemap(hdr, maxL);
    }

    // Apply sRGB gamma curve
    mapped = linearToSRGB(clamp(mapped, 0.0, 1.0));

    fragColor = vec4(mapped, hdrColor.a);
}
