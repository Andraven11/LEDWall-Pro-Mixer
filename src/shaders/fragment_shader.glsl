#version 330 core

// Input from vertex shader
in VS_OUT {
    vec2 texCoord;
    vec3 worldPos;
    vec3 viewPos;
    vec3 normal;
    vec4 color;
    vec4 instanceColor;
    float opacity;
    flat int layerId;
    flat int blendMode;
    vec4 clipSpacePos;
} fs_in;

in VS_LED_OUT {
    vec2 ledCoord;
    vec2 pixelCoord;
    vec3 worldPos3D;
    float brightness;
    vec4 calibrationData;
} fs_led_in;

// Textures — bindings set in C++ via glUniform1i()
uniform sampler2D mainTexture;      // unit 0
uniform sampler2D normalMap;        // unit 1
uniform sampler2D maskTexture;      // unit 2
uniform sampler2D lutTexture;       // unit 3
uniform sampler2D noiseTexture;     // unit 4

// Multi-layer textures for compositing
uniform sampler2DArray layerTextures; // unit 5
uniform sampler2D backgroundTexture;  // unit 6
uniform sampler2D overlayTexture;     // unit 7

// LED Wall calibration textures
uniform sampler2D calibrationMap;   // unit 8
uniform sampler2D uniformityMap;    // unit 9
uniform sampler2D gammaLUT;         // unit 10

// AI processing textures
uniform sampler2D aiEnhancedTexture; // unit 11
uniform sampler2D aiMaskTexture;     // unit 12

// Uniform buffers — bindings set in C++ via glUniformBlockBinding()
layout (std140) uniform MaterialData {
    vec4 diffuseColor;
    vec4 specularColor;
    vec4 emissiveColor;
    float roughness;
    float metallic;
    float normalStrength;
    float emissiveStrength;
};

layout (std140) uniform EffectData {
    vec4 effectParams1;    // Generic effect parameters
    vec4 effectParams2;
    vec4 effectParams3;
    vec4 effectParams4;
    mat4 effectMatrix;     // Transform matrix for effects
};

layout (std140) uniform ColorGradingData {
    vec4 shadows;          // RGB + intensity
    vec4 midtones;         // RGB + intensity
    vec4 highlights;       // RGB + intensity
    vec4 colorBalance;     // Temperature, tint, saturation, vibrance
    vec4 exposureContrast; // Exposure, contrast, gamma, brightness
    vec4 hslShift;         // Hue shift, saturation scale, lightness offset
};

layout (std140) uniform LEDWallData {
    vec4 panelDimensions;  // width, height, pixel_pitch, total_panels
    vec4 brightnessGamma;  // brightness, gamma, white_balance_r, white_balance_g
    vec4 colorMatrix[3];   // 3x4 color correction matrix
    vec4 calibrationParams; // uniformity_strength, color_correction, temperature_comp
};

// Output
layout (location = 0) out vec4 fragColor;
layout (location = 1) out vec4 brightColor; // For bloom effect
layout (location = 2) out vec4 normalOut;   // For deferred rendering
layout (location = 3) out vec4 materialOut; // Material properties

// Blend mode constants
const int BLEND_NORMAL = 0;
const int BLEND_MULTIPLY = 1;
const int BLEND_SCREEN = 2;
const int BLEND_OVERLAY = 3;
const int BLEND_SOFT_LIGHT = 4;
const int BLEND_HARD_LIGHT = 5;
const int BLEND_COLOR_DODGE = 6;
const int BLEND_COLOR_BURN = 7;
const int BLEND_DARKEN = 8;
const int BLEND_LIGHTEN = 9;
const int BLEND_DIFFERENCE = 10;
const int BLEND_EXCLUSION = 11;
const int BLEND_HUE = 12;
const int BLEND_SATURATION = 13;
const int BLEND_COLOR = 14;
const int BLEND_LUMINOSITY = 15;

// Utility functions
vec3 rgb2hsv(vec3 c) {
    vec4 K = vec4(0.0, -1.0 / 3.0, 2.0 / 3.0, -1.0);
    vec4 p = mix(vec4(c.bg, K.wz), vec4(c.gb, K.xy), step(c.b, c.g));
    vec4 q = mix(vec4(p.xyw, c.r), vec4(c.r, p.yzx), step(p.x, c.r));
    float d = q.x - min(q.w, q.y);
    float e = 1.0e-10;
    return vec3(abs(q.z + (q.w - q.y) / (6.0 * d + e)), d / (q.x + e), q.x);
}

vec3 hsv2rgb(vec3 c) {
    vec4 K = vec4(1.0, 2.0 / 3.0, 1.0 / 3.0, 3.0);
    vec3 p = abs(fract(c.xxx + K.xyz) * 6.0 - K.www);
    return c.z * mix(K.xxx, clamp(p - K.xxx, 0.0, 1.0), c.y);
}

// Advanced blend modes
vec3 blendMode(vec3 base, vec3 blend, int mode, float opacity) {
    vec3 result = base;
    
    switch(mode) {
        case BLEND_NORMAL:
            result = blend;
            break;
        case BLEND_MULTIPLY:
            result = base * blend;
            break;
        case BLEND_SCREEN:
            result = 1.0 - (1.0 - base) * (1.0 - blend);
            break;
        case BLEND_OVERLAY:
            result = mix(2.0 * base * blend, 1.0 - 2.0 * (1.0 - base) * (1.0 - blend), step(0.5, base));
            break;
        case BLEND_SOFT_LIGHT:
            result = mix(2.0 * base * blend + base * base * (1.0 - 2.0 * blend),
                        sqrt(base) * (2.0 * blend - 1.0) + 2.0 * base * (1.0 - blend),
                        step(0.5, blend));
            break;
        case BLEND_HARD_LIGHT:
            result = mix(2.0 * base * blend, 1.0 - 2.0 * (1.0 - base) * (1.0 - blend), step(0.5, blend));
            break;
        case BLEND_COLOR_DODGE:
            result = base / (1.0 - blend + 1e-6);
            break;
        case BLEND_COLOR_BURN:
            result = 1.0 - (1.0 - base) / (blend + 1e-6);
            break;
        case BLEND_DARKEN:
            result = min(base, blend);
            break;
        case BLEND_LIGHTEN:
            result = max(base, blend);
            break;
        case BLEND_DIFFERENCE:
            result = abs(base - blend);
            break;
        case BLEND_EXCLUSION:
            result = base + blend - 2.0 * base * blend;
            break;
        case BLEND_HUE: {
            // Blend's hue with base's saturation & value
            vec3 blendHSV = rgb2hsv(blend);
            vec3 baseHSV  = rgb2hsv(base);
            result = hsv2rgb(vec3(blendHSV.x, baseHSV.y, baseHSV.z));
            break;
        }
        case BLEND_SATURATION: {
            // Base's hue & value with blend's saturation
            vec3 blendHSV = rgb2hsv(blend);
            vec3 baseHSV  = rgb2hsv(base);
            result = hsv2rgb(vec3(baseHSV.x, blendHSV.y, baseHSV.z));
            break;
        }
        case BLEND_COLOR: {
            // Blend's hue & saturation with base's value
            vec3 blendHSV = rgb2hsv(blend);
            vec3 baseHSV  = rgb2hsv(base);
            result = hsv2rgb(vec3(blendHSV.x, blendHSV.y, baseHSV.z));
            break;
        }
        case BLEND_LUMINOSITY: {
            // Base's hue & saturation with blend's value
            vec3 blendHSV = rgb2hsv(blend);
            vec3 baseHSV  = rgb2hsv(base);
            result = hsv2rgb(vec3(baseHSV.x, baseHSV.y, blendHSV.z));
            break;
        }
    }
    
    return mix(base, result, opacity);
}

// Color grading function
vec3 applyColorGrading(vec3 color) {
    // Exposure adjustment
    color *= pow(2.0, exposureContrast.x);
    
    // Contrast adjustment
    color = (color - 0.5) * exposureContrast.y + 0.5;
    
    // Gamma correction
    color = pow(max(color, vec3(0.0)), vec3(1.0 / exposureContrast.z));
    
    // Brightness adjustment
    color += exposureContrast.w;
    
    // Color balance (temperature/tint)
    float temperature = colorBalance.x;
    float tint = colorBalance.y;
    
    // Simple temperature adjustment
    if (temperature > 0.0) {
        color.r += temperature * 0.1;
        color.b -= temperature * 0.1;
    } else {
        color.r += temperature * 0.1;
        color.b -= temperature * 0.1;
    }
    
    // Tint adjustment
    color.g += tint * 0.1;
    
    // Saturation
    vec3 luminance = vec3(dot(color, vec3(0.299, 0.587, 0.114)));
    color = mix(luminance, color, colorBalance.z);
    
    // HSL adjustments
    vec3 hsv = rgb2hsv(color);
    hsv.x += hslShift.x; // Hue shift
    hsv.y *= hslShift.y; // Saturation scale
    hsv.z += hslShift.z; // Lightness offset
    color = hsv2rgb(hsv);
    
    return clamp(color, 0.0, 1.0);
}

// LED Wall calibration
vec3 applyLEDCalibration(vec3 color, vec2 ledCoord) {
    // Sample calibration maps
    vec4 calibration = texture(calibrationMap, ledCoord);
    vec3 uniformity = texture(uniformityMap, ledCoord).rgb;
    
    // Apply color matrix correction
    vec3 corrected = color;
    corrected.r = dot(color, colorMatrix[0].rgb) + colorMatrix[0].w;
    corrected.g = dot(color, colorMatrix[1].rgb) + colorMatrix[1].w;
    corrected.b = dot(color, colorMatrix[2].rgb) + colorMatrix[2].w;
    
    // Apply uniformity correction
    corrected *= uniformity;
    
    // White balance adjustment
    corrected.r *= brightnessGamma.z;
    corrected.g *= brightnessGamma.w;
    // Blue channel multiplier would be in another uniform if needed
    
    // Gamma correction specific to LED panels
    corrected = pow(max(corrected, vec3(0.0)), vec3(1.0 / brightnessGamma.y));
    
    // Brightness adjustment
    corrected *= brightnessGamma.x;
    
    return clamp(corrected, 0.0, 1.0);
}

// AI enhancement integration
vec3 applyAIEnhancement(vec3 color, vec2 texCoord) {
    vec4 aiEnhanced = texture(aiEnhancedTexture, texCoord);
    vec4 aiMask = texture(aiMaskTexture, texCoord);
    
    // Blend AI enhanced result with original based on mask
    vec3 enhanced = mix(color, aiEnhanced.rgb, aiMask.r * effectParams1.x);
    
    return enhanced;
}

// Advanced noise reduction
vec3 applyNoiseReduction(vec3 color, vec2 texCoord) {
    vec2 texelSize = 1.0 / textureSize(mainTexture, 0);
    vec3 sum = vec3(0.0);
    float weightSum = 0.0;
    
    // 3x3 bilateral filter
    for (int x = -1; x <= 1; x++) {
        for (int y = -1; y <= 1; y++) {
            vec2 offset = vec2(float(x), float(y)) * texelSize;
            vec3 sample = texture(mainTexture, texCoord + offset).rgb;
            
            // Calculate spatial and color distance weights
            float spatialWeight = exp(-0.5 * (float(x*x + y*y)) / 1.0);
            float colorWeight = exp(-0.5 * length(sample - color) / 0.1);
            float weight = spatialWeight * colorWeight;
            
            sum += sample * weight;
            weightSum += weight;
        }
    }
    
    return sum / weightSum;
}

void main() {
    // Sample main texture
    vec4 texColor = texture(mainTexture, fs_in.texCoord);
    
    // Apply AI enhancement if enabled
    if (effectParams1.y > 0.5) {
        texColor.rgb = applyAIEnhancement(texColor.rgb, fs_in.texCoord);
    }
    
    // Apply noise reduction if enabled
    if (effectParams1.z > 0.5) {
        texColor.rgb = applyNoiseReduction(texColor.rgb, fs_in.texCoord);
    }
    
    // Combine with vertex colors
    vec4 baseColor = texColor * fs_in.color * fs_in.instanceColor;
    
    // Apply material properties
    baseColor *= diffuseColor;
    
    // Color grading
    baseColor.rgb = applyColorGrading(baseColor.rgb);
    
    // LED Wall calibration (if this is an LED wall output)
    if (calibrationParams.y > 0.5) {
        baseColor.rgb = applyLEDCalibration(baseColor.rgb, fs_led_in.ledCoord);
        // Apply brightness compensation for viewing angle
        baseColor.rgb *= fs_led_in.brightness;
    }
    
    // Apply layer opacity and blend mode would be handled in compositor
    baseColor.a *= fs_in.opacity;
    
    // Masking
    if (textureSize(maskTexture, 0).x > 1) {
        float mask = texture(maskTexture, fs_in.texCoord).r;
        baseColor.a *= mask;
    }
    
    // Output
    fragColor = baseColor;
    
    // Bright color extraction for bloom
    float brightness = dot(fragColor.rgb, vec3(0.299, 0.587, 0.114));
    if (brightness > 1.0) {
        brightColor = vec4(fragColor.rgb, 1.0);
    } else {
        brightColor = vec4(0.0, 0.0, 0.0, 1.0);
    }
    
    // Normal output for deferred rendering
    normalOut = vec4(normalize(fs_in.normal) * 0.5 + 0.5, 1.0);
    
    // Material properties output
    materialOut = vec4(roughness, metallic, 0.0, 1.0);
}