// ────────────────────────────────────────────────────────────────
// PQ Transfer Functions — SMPTE ST 2084 (Perceptual Quantizer)
// ────────────────────────────────────────────────────────────────
//
// This file provides GLSL functions for PQ EOTF/OETF conversion
// and BT.2020 ↔ BT.709 gamut mapping.
//
// Include via:
//   #include "pq_transfer.glsl"   (using shader include extension)
// or paste into your shader source.
// ────────────────────────────────────────────────────────────────

// PQ constants (ST 2084)
const float PQ_m1 = 0.1593017578125;     // = 2610 / 16384
const float PQ_m2 = 78.84375;            // = 2523 / 32 * 128
const float PQ_c1 = 0.8359375;           // = 3424 / 4096
const float PQ_c2 = 18.8515625;          // = 2413 / 128 * 32
const float PQ_c3 = 18.6875;             // = 2392 / 128 * 32

/// PQ EOTF: Decode PQ signal [0,1] → absolute luminance [0, 10000] nits
vec3 PQ_EOTF(vec3 pq) {
    vec3 Np = pow(max(pq, vec3(0.0)), vec3(1.0 / PQ_m2));
    vec3 L = pow(
        max(Np - PQ_c1, vec3(0.0)) / (PQ_c2 - PQ_c3 * Np),
        vec3(1.0 / PQ_m1)
    );
    return L * 10000.0;
}

/// PQ inverse EOTF (OETF): Encode linear luminance [0, 10000] nits → PQ signal [0,1]
vec3 PQ_OETF(vec3 L) {
    vec3 Lp = pow(max(L / 10000.0, vec3(0.0)), vec3(PQ_m1));
    return pow(
        (PQ_c1 + PQ_c2 * Lp) / (1.0 + PQ_c3 * Lp),
        vec3(PQ_m2)
    );
}

/// Linearize sRGB → linear light
vec3 sRGB_to_linear(vec3 srgb) {
    return mix(
        srgb / 12.92,
        pow((srgb + 0.055) / 1.055, vec3(2.4)),
        step(vec3(0.04045), srgb)
    );
}

/// Linear → sRGB gamma encode
vec3 linear_to_sRGB(vec3 lin) {
    return mix(
        lin * 12.92,
        1.055 * pow(lin, vec3(1.0 / 2.4)) - 0.055,
        step(vec3(0.0031308), lin)
    );
}

// ── Color space conversion matrices ─────────────────────────────

/// BT.709 → BT.2020 (linear light)
const mat3 MAT_709_TO_2020 = mat3(
    0.6274,  0.0691,  0.0164,
    0.3293,  0.9195,  0.0880,
    0.0433,  0.0114,  0.8956
);

/// BT.2020 → BT.709 (linear light)
const mat3 MAT_2020_TO_709 = mat3(
     1.6605, -0.1246, -0.0182,
    -0.5877,  1.1330, -0.1006,
    -0.0728, -0.0084,  1.1187
);

/// BT.709 → DCI-P3 (linear light)
const mat3 MAT_709_TO_P3 = mat3(
    0.8225,  0.0332,  0.0171,
    0.1774,  0.9669,  0.0724,
    0.0001, -0.0001,  0.9105
);

/// DCI-P3 → BT.709 (linear light)
const mat3 MAT_P3_TO_709 = mat3(
     1.2249, -0.0420, -0.0197,
    -0.2247,  1.0421, -0.0786,
    -0.0002, -0.0001,  1.0983
);
