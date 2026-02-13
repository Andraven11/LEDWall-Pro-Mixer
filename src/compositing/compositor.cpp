#include "compositing/compositor.h"
#include "compositing/layer.h"
#include "compositing/scene.h"
#include "compositing/hdr_pipeline.h"
#include "video/input_source.h"
#include "video/video_frame.h"
#include "ai/ai_processor.h"
#include "effects/effect.h"
#include "effects/lut_effect.h"
#include "core/logger.h"

#include <QOpenGLContext>
#include <QOpenGLShaderProgram>
#include <QOpenGLFramebufferObject>
#include <QOpenGLExtraFunctions>
#include <QOffscreenSurface>
#include <QImage>
#include <QElapsedTimer>

#define _USE_MATH_DEFINES
#include <cmath>
#include <cstring>
#include <functional>

namespace compositing {

// ── Inline shader sources ────────────────────────────────────────

// Passthrough vertex shader used for effect processing passes
static const char* kEffectVertexShader = R"(
#version 330 core
layout(location = 0) in vec2 aPosition;
layout(location = 1) in vec2 aTexCoord;
out vec2 vTexCoord;
void main() {
    gl_Position = vec4(aPosition, 0.0, 1.0);
    vTexCoord = aTexCoord;
}
)";

static const char* kLayerVertexShader = R"(
#version 330 core

layout(location = 0) in vec2 aPosition;
layout(location = 1) in vec2 aTexCoord;

uniform mat4 uTransform;

out vec2 vTexCoord;

void main() {
    gl_Position = uTransform * vec4(aPosition, 0.0, 1.0);
    vTexCoord = aTexCoord;
}
)";

static const char* kLayerFragmentShader = R"(
#version 330 core

in vec2 vTexCoord;

uniform sampler2D uTexture;     // RGBA or Y-plane
uniform sampler2D uTextureU;    // U-plane (planar) or UV-plane (NV12)
uniform sampler2D uTextureV;    // V-plane (planar only)
uniform float     uOpacity;
uniform int       uBlendMode;
uniform vec4      uTintColor;

// Crop (in texture coords)
uniform vec4      uCrop;  // left, top, right, bottom

// Color format: 0 = RGBA/RGB, 1 = YUV planar (420P/422P/444P), 2 = NV12/P010
uniform int       uColorFormat;

// Back-buffer for non-Normal blend modes (ping-pong FBO approach)
// Contains the current FBO content copied before this layer is drawn.
uniform sampler2D uBackBuffer;
uniform bool      uHasBackBuffer;  // true when non-Normal blend mode
uniform vec2      uViewportSize;   // viewport dimensions for screen-space UV

out vec4 fragColor;

// ── YUV→RGB conversion (BT.709 limited range) ───────────────
// Standard for HD content (>=720p). Y in [16/255, 235/255], UV in [16/255, 240/255]
vec3 yuvToRGB_BT709(float y, float u, float v) {
    // Scale from limited range to [0,1]
    float Y = (y - 0.0625) * 1.1644;  // (y - 16/255) * (255/219)
    float Cb = u - 0.5;
    float Cr = v - 0.5;

    vec3 rgb;
    rgb.r = Y + 1.7927 * Cr;
    rgb.g = Y - 0.2132 * Cb - 0.5329 * Cr;
    rgb.b = Y + 2.1124 * Cb;

    return clamp(rgb, 0.0, 1.0);
}

// ── Per-component blend mode functions ───────────────────────
float blendMultiply(float b, float s) { return b * s; }
float blendScreen(float b, float s)   { return 1.0 - (1.0 - b) * (1.0 - s); }
float blendOverlay(float b, float s) {
    return b < 0.5 ? 2.0 * b * s : 1.0 - 2.0 * (1.0 - b) * (1.0 - s);
}
float blendSoftLight(float b, float s) {
    return s < 0.5 ? b - (1.0 - 2.0*s) * b * (1.0 - b)
                   : b + (2.0*s - 1.0) * (sqrt(b) - b);
}
float blendHardLight(float b, float s)  { return blendOverlay(s, b); }
float blendColorDodge(float b, float s) { return s >= 1.0 ? 1.0 : min(1.0, b / (1.0 - s)); }
float blendColorBurn(float b, float s)  { return s <= 0.0 ? 0.0 : max(0.0, 1.0 - (1.0 - b) / s); }

// ── HSL helpers (for Hue/Saturation/Color/Luminosity modes) ──
// Uses the W3C compositing spec luminosity formula
float getLuminosity(vec3 c) { return dot(c, vec3(0.3, 0.59, 0.11)); }
float getSaturation(vec3 c) { return max(c.r, max(c.g, c.b)) - min(c.r, min(c.g, c.b)); }

vec3 clipColor(vec3 c) {
    float l = getLuminosity(c);
    float n = min(c.r, min(c.g, c.b));
    float x = max(c.r, max(c.g, c.b));
    if (n < 0.0) c = l + (c - l) * l / (l - n + 1e-6);
    if (x > 1.0) c = l + (c - l) * (1.0 - l) / (x - l + 1e-6);
    return c;
}

vec3 setLuminosity(vec3 c, float l) {
    float d = l - getLuminosity(c);
    return clipColor(c + d);
}

vec3 setSaturation(vec3 c, float s) {
    float cmin = min(c.r, min(c.g, c.b));
    float cmax = max(c.r, max(c.g, c.b));
    if (cmax > cmin) {
        vec3 result;
        result.r = (c.r == cmin) ? 0.0 : ((c.r == cmax) ? s : ((c.r - cmin) * s / (cmax - cmin)));
        result.g = (c.g == cmin) ? 0.0 : ((c.g == cmax) ? s : ((c.g - cmin) * s / (cmax - cmin)));
        result.b = (c.b == cmin) ? 0.0 : ((c.b == cmax) ? s : ((c.b - cmin) * s / (cmax - cmin)));
        return result;
    }
    return vec3(0.0);
}

// ── Composite blend mode dispatch ────────────────────────────
// Modes 0-15 match the C++ BlendMode enum in layer.h
vec3 applyBlend(vec3 base, vec3 blend, int mode) {
    vec3 result = blend; // Normal (mode 0)
    if (mode == 1) { // Multiply
        result = vec3(blendMultiply(base.r, blend.r),
                      blendMultiply(base.g, blend.g),
                      blendMultiply(base.b, blend.b));
    } else if (mode == 2) { // Screen
        result = vec3(blendScreen(base.r, blend.r),
                      blendScreen(base.g, blend.g),
                      blendScreen(base.b, blend.b));
    } else if (mode == 3) { // Overlay
        result = vec3(blendOverlay(base.r, blend.r),
                      blendOverlay(base.g, blend.g),
                      blendOverlay(base.b, blend.b));
    } else if (mode == 4) { // SoftLight
        result = vec3(blendSoftLight(base.r, blend.r),
                      blendSoftLight(base.g, blend.g),
                      blendSoftLight(base.b, blend.b));
    } else if (mode == 5) { // HardLight
        result = vec3(blendHardLight(base.r, blend.r),
                      blendHardLight(base.g, blend.g),
                      blendHardLight(base.b, blend.b));
    } else if (mode == 6) { // ColorDodge
        result = vec3(blendColorDodge(base.r, blend.r),
                      blendColorDodge(base.g, blend.g),
                      blendColorDodge(base.b, blend.b));
    } else if (mode == 7) { // ColorBurn
        result = vec3(blendColorBurn(base.r, blend.r),
                      blendColorBurn(base.g, blend.g),
                      blendColorBurn(base.b, blend.b));
    } else if (mode == 8) { // Darken
        result = min(base, blend);
    } else if (mode == 9) { // Lighten
        result = max(base, blend);
    } else if (mode == 10) { // Difference
        result = abs(base - blend);
    } else if (mode == 11) { // Exclusion
        result = base + blend - 2.0 * base * blend;
    } else if (mode == 12) { // Hue — blend's hue, base's saturation & luminosity
        result = setLuminosity(setSaturation(blend, getSaturation(base)), getLuminosity(base));
    } else if (mode == 13) { // Saturation — base's hue, blend's saturation, base's luminosity
        result = setLuminosity(setSaturation(base, getSaturation(blend)), getLuminosity(base));
    } else if (mode == 14) { // Color — blend's hue & saturation, base's luminosity
        result = setLuminosity(blend, getLuminosity(base));
    } else if (mode == 15) { // Luminosity — base's hue & saturation, blend's luminosity
        result = setLuminosity(base, getLuminosity(blend));
    } else if (mode == 16) { // MaskAlpha — layer's alpha erases underlying content
        // Handled in main() — should not reach here
        result = base;
    } else if (mode == 17) { // MaskLuminance — layer's luminance erases underlying content
        // Handled in main() — should not reach here
        result = base;
    }
    return result;
}

void main() {
    // Discard pixels outside the crop region
    if (vTexCoord.x < uCrop.x || vTexCoord.x > (1.0 - uCrop.z) ||
        vTexCoord.y < uCrop.y || vTexCoord.y > (1.0 - uCrop.w)) {
        discard;
    }

    vec4 texColor;

    if (uColorFormat == 1) {
        // ── YUV Planar (YUV420P / YUV422P / YUV444P) ────────────
        float y = texture(uTexture, vTexCoord).r;
        float u = texture(uTextureU, vTexCoord).r;
        float v = texture(uTextureV, vTexCoord).r;
        texColor = vec4(yuvToRGB_BT709(y, u, v), 1.0);
    } else if (uColorFormat == 2) {
        // ── NV12 / P010 (Y + interleaved UV) ─────────────────────
        float y  = texture(uTexture, vTexCoord).r;
        vec2  uv = texture(uTextureU, vTexCoord).rg;
        texColor = vec4(yuvToRGB_BT709(y, uv.r, uv.g), 1.0);
    } else if (uColorFormat == 3) {
        // ── Grayscale (GL_R8) ────────────────────────────────────
        float g = texture(uTexture, vTexCoord).r;
        texColor = vec4(g, g, g, 1.0);
    } else if (uColorFormat == 4) {
        // ── YUYV 4:2:2 Packed ────────────────────────────────────
        // Uploaded as RGBA at half-width: each texel = [Y0, U, Y1, V]
        // Reconstruct two pixels from one texel pair
        vec4 yuyv = texture(uTexture, vTexCoord);
        float pixX = vTexCoord.x * float(textureSize(uTexture, 0).x) * 2.0;
        bool isOdd = fract(pixX * 0.5) > 0.25;
        float y = isOdd ? yuyv.b : yuyv.r;   // Y1 or Y0
        float u = yuyv.g;                      // U
        float v = yuyv.a;                      // V
        texColor = vec4(yuvToRGB_BT709(y, u, v), 1.0);
    } else if (uColorFormat == 5) {
        // ── UYVY 4:2:2 Packed ────────────────────────────────────
        // Uploaded as RGBA at half-width: each texel = [U, Y0, V, Y1]
        vec4 uyvy = texture(uTexture, vTexCoord);
        float pixX = vTexCoord.x * float(textureSize(uTexture, 0).x) * 2.0;
        bool isOdd = fract(pixX * 0.5) > 0.25;
        float y = isOdd ? uyvy.a : uyvy.g;   // Y1 or Y0
        float u = uyvy.r;                     // U
        float v = uyvy.b;                     // V
        texColor = vec4(yuvToRGB_BT709(y, u, v), 1.0);
    } else {
        // ── RGBA / RGB / BGR ─────────────────────────────────────
        texColor = texture(uTexture, vTexCoord);
    }

    // Apply tint
    texColor.rgb *= uTintColor.rgb;

    // Apply opacity
    texColor.a *= uOpacity * uTintColor.a;

    // ── Blend mode compositing ───────────────────────────────────
    // For non-Normal blend modes, the back-buffer contains the current FBO
    // content (copied before this layer is drawn). The shader performs the
    // blend and outputs the final color; glBlendFunc is set to GL_ONE/GL_ZERO
    // so the shader output replaces the framebuffer entirely.
    if (uHasBackBuffer && uBlendMode != 0) {
        // Sample the back-buffer at screen-space position
        vec2 screenUV = gl_FragCoord.xy / uViewportSize;
        vec4 base = texture(uBackBuffer, screenUV);

        if (uBlendMode == 16) {
            // ── MaskAlpha: layer alpha punches through the base ──
            float mask = texColor.a;
            fragColor.rgb = base.rgb;
            fragColor.a   = base.a * (1.0 - mask);
        } else if (uBlendMode == 17) {
            // ── MaskLuminance: layer luminance punches through ───
            float lum  = getLuminosity(texColor.rgb);
            float mask = lum * texColor.a;
            fragColor.rgb = base.rgb;
            fragColor.a   = base.a * (1.0 - mask);
        } else {
            // Apply blend mode
            vec3 blended = applyBlend(base.rgb, texColor.rgb, uBlendMode);

            // Layer alpha controls how much the blend replaces the base
            fragColor.rgb = mix(base.rgb, blended, texColor.a);
            fragColor.a = max(base.a, texColor.a);
        }
    } else {
        // Normal blend mode: standard alpha blending via glBlendFunc
        fragColor = texColor;
    }
}
)";

static const char* kBlendFragmentShader = R"(
#version 330 core

in vec2 vTexCoord;

uniform sampler2D uTextureA;   // outgoing scene
uniform sampler2D uTextureB;   // incoming scene
uniform float     uProgress;   // 0.0 = A, 1.0 = B
uniform int       uTransitionType;  // matches TransitionType enum
uniform float     uSoftEdge;   // wipe edge softness [0.001, 0.1]

out vec4 fragColor;

// TransitionType enum values (must match C++ enum order)
// 0  = Cut           (handled CPU-side, fallback to Dissolve here)
// 1  = Dissolve
// 2  = WipeLeft      (edge moves left-to-right)
// 3  = WipeRight     (edge moves right-to-left)
// 4  = WipeUp        (edge moves bottom-to-top)
// 5  = WipeDown      (edge moves top-to-bottom)
// 6  = WipeDiagonal  (edge moves diagonal)
// 7  = SlideLeft     (incoming slides in from right)
// 8  = SlideRight    (incoming slides in from left)
// 9  = SlideUp       (incoming slides in from bottom)
// 10 = SlideDown     (incoming slides in from top)
// 11 = PushLeft      (A pushed left, B enters from right)
// 12 = PushRight     (A pushed right, B enters from left)
// 13 = ZoomIn        (B zooms in from center)
// 14 = ZoomOut       (A zooms out, reveals B)
// 15 = Stinger       (handled CPU-side, fallback to Dissolve)

void main() {
    float p = uProgress;
    float se = max(uSoftEdge, 0.001);

    // ── Dissolve (default) ──────────────────────────────────
    if (uTransitionType <= 1 || uTransitionType == 15) {
        // Cut(0), Dissolve(1), Stinger(15) => simple cross-fade
        vec4 cA = texture(uTextureA, vTexCoord);
        vec4 cB = texture(uTextureB, vTexCoord);
        fragColor = mix(cA, cB, p);
        return;
    }

    // ── Wipe transitions (2-6) ──────────────────────────────
    if (uTransitionType >= 2 && uTransitionType <= 6) {
        float edge;
        if (uTransitionType == 2)       // WipeLeft  — edge sweeps left-to-right
            edge = vTexCoord.x;
        else if (uTransitionType == 3)  // WipeRight — edge sweeps right-to-left
            edge = 1.0 - vTexCoord.x;
        else if (uTransitionType == 4)  // WipeUp    — edge sweeps bottom-to-top
            edge = vTexCoord.y;
        else if (uTransitionType == 5)  // WipeDown  — edge sweeps top-to-bottom
            edge = 1.0 - vTexCoord.y;
        else                            // WipeDiagonal
            edge = (vTexCoord.x + vTexCoord.y) * 0.5;

        float factor = smoothstep(p - se, p + se, edge);
        vec4 cA = texture(uTextureA, vTexCoord);
        vec4 cB = texture(uTextureB, vTexCoord);
        // factor=0 where edge < progress (B region), =1 where edge > progress (A region)
        fragColor = mix(cB, cA, factor);
        return;
    }

    // ── Slide transitions (7-10) ────────────────────────────
    // Incoming B slides over A from one direction
    if (uTransitionType >= 7 && uTransitionType <= 10) {
        vec2 uvB = vTexCoord;
        if (uTransitionType == 7)       // SlideLeft — B enters from right
            uvB.x = vTexCoord.x - (1.0 - p);
        else if (uTransitionType == 8)  // SlideRight — B enters from left
            uvB.x = vTexCoord.x + (1.0 - p);
        else if (uTransitionType == 9)  // SlideUp — B enters from bottom
            uvB.y = vTexCoord.y - (1.0 - p);
        else                            // SlideDown — B enters from top
            uvB.y = vTexCoord.y + (1.0 - p);

        // If B's UV is in [0,1], show B; otherwise show A
        if (uvB.x >= 0.0 && uvB.x <= 1.0 && uvB.y >= 0.0 && uvB.y <= 1.0)
            fragColor = texture(uTextureB, uvB);
        else
            fragColor = texture(uTextureA, vTexCoord);
        return;
    }

    // ── Push transitions (11-12) ────────────────────────────
    // A is pushed away, B enters from the opposite side
    if (uTransitionType == 11 || uTransitionType == 12) {
        vec2 uvA = vTexCoord;
        vec2 uvB = vTexCoord;
        if (uTransitionType == 11) {    // PushLeft
            uvA.x = vTexCoord.x + p;        // A slides left (offset +)
            uvB.x = vTexCoord.x - (1.0 - p); // B enters from right
        } else {                        // PushRight
            uvA.x = vTexCoord.x - p;        // A slides right (offset -)
            uvB.x = vTexCoord.x + (1.0 - p); // B enters from left
        }

        // Show whichever is in-bounds
        if (uvB.x >= 0.0 && uvB.x <= 1.0)
            fragColor = texture(uTextureB, uvB);
        else if (uvA.x >= 0.0 && uvA.x <= 1.0)
            fragColor = texture(uTextureA, uvA);
        else
            fragColor = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    // ── Zoom transitions (13-14) ────────────────────────────
    if (uTransitionType == 13) {
        // ZoomIn — B starts small at center, zooms to full size
        float scale = p;  // 0→1
        if (scale < 0.001) {
            fragColor = texture(uTextureA, vTexCoord);
            return;
        }
        vec2 uvB = (vTexCoord - 0.5) / scale + 0.5;
        if (uvB.x >= 0.0 && uvB.x <= 1.0 && uvB.y >= 0.0 && uvB.y <= 1.0) {
            vec4 cB = texture(uTextureB, uvB);
            // Alpha-blend B over A for smooth zoom
            float alpha = smoothstep(0.0, 0.3, p);
            fragColor = mix(texture(uTextureA, vTexCoord), cB, alpha);
        } else {
            fragColor = texture(uTextureA, vTexCoord);
        }
        return;
    }

    if (uTransitionType == 14) {
        // ZoomOut — A zooms out (shrinks), revealing B behind
        float scale = 1.0 - p;  // 1→0
        if (scale < 0.001) {
            fragColor = texture(uTextureB, vTexCoord);
            return;
        }
        vec2 uvA = (vTexCoord - 0.5) / scale + 0.5;
        if (uvA.x >= 0.0 && uvA.x <= 1.0 && uvA.y >= 0.0 && uvA.y <= 1.0) {
            fragColor = texture(uTextureA, uvA);
        } else {
            fragColor = texture(uTextureB, vTexCoord);
        }
        return;
    }

    // ── Fallback: dissolve ──────────────────────────────────
    vec4 cA = texture(uTextureA, vTexCoord);
    vec4 cB = texture(uTextureB, vTexCoord);
    fragColor = mix(cA, cB, p);
}
)";

// ── Constructor / Destructor ─────────────────────────────────────

Compositor::Compositor(QObject* parent)
    : QObject(parent)
{
}

Compositor::~Compositor() {
    shutdown();
}

// ── Initialize / Shutdown ────────────────────────────────────────

bool Compositor::initialize(QOpenGLContext* shareContext) {
    if (m_initialized) return true;

    // Create offscreen surface
    m_surface = std::make_unique<QOffscreenSurface>();
    m_surface->setFormat(QSurfaceFormat::defaultFormat());
    m_surface->create();
    if (!m_surface->isValid()) {
        core::Logger::error("Compositor: failed to create offscreen surface");
        return false;
    }

    // Create OpenGL context (shared with main app context for texture sharing)
    m_glContext = std::make_unique<QOpenGLContext>();
    if (shareContext) {
        m_glContext->setShareContext(shareContext);
    } else if (QOpenGLContext::globalShareContext()) {
        // Fallback: use the global share context (set by AA_ShareOpenGLContexts).
        // This ensures our FBO textures are visible to all QOpenGLWidgets.
        m_glContext->setShareContext(QOpenGLContext::globalShareContext());
    }
    m_glContext->setFormat(m_surface->format());
    if (!m_glContext->create()) {
        core::Logger::error("Compositor: failed to create OpenGL context");
        return false;
    }

    // Make our context current
    if (!m_glContext->makeCurrent(m_surface.get())) {
        core::Logger::error("Compositor: failed to make GL context current");
        return false;
    }

    // ── Log actual OpenGL version granted by the driver ─────────────────
    {
        auto* gl = m_glContext->extraFunctions();
        const char* vendor   = reinterpret_cast<const char*>(gl->glGetString(GL_VENDOR));
        const char* renderer = reinterpret_cast<const char*>(gl->glGetString(GL_RENDERER));
        const char* version  = reinterpret_cast<const char*>(gl->glGetString(GL_VERSION));
        const char* glsl     = reinterpret_cast<const char*>(gl->glGetString(GL_SHADING_LANGUAGE_VERSION));

        core::Logger::info(QStringLiteral("Compositor: OpenGL %1 | GLSL %2")
            .arg(version ? version : "?").arg(glsl ? glsl : "?"));
        core::Logger::info(QStringLiteral("Compositor: GPU %1 — %2")
            .arg(vendor ? vendor : "?").arg(renderer ? renderer : "?"));

        // Verify minimum version (3.3)
        const auto fmt = m_glContext->format();
        if (fmt.majorVersion() < 3 || (fmt.majorVersion() == 3 && fmt.minorVersion() < 3)) {
            core::Logger::error(QStringLiteral(
                "Compositor: OpenGL %1.%2 is below minimum 3.3 — compositing will not work")
                .arg(fmt.majorVersion()).arg(fmt.minorVersion()));
            m_glContext->doneCurrent();
            return false;
        }

        // Log extra capabilities
        m_glVersionMajor = fmt.majorVersion();
        m_glVersionMinor = fmt.minorVersion();
        m_hasComputeShaders = (m_glVersionMajor > 4) ||
                              (m_glVersionMajor == 4 && m_glVersionMinor >= 3);
        if (m_hasComputeShaders) {
            core::Logger::info("Compositor: compute shaders available (GL 4.3+)");
        } else {
            core::Logger::info("Compositor: compute shaders NOT available — AI upscale will use CPU fallback");
        }
    }

    if (!initializeGL()) {
        m_glContext->doneCurrent();
        return false;
    }

    m_glContext->doneCurrent();

    m_initialized = true;
    core::Logger::info(QStringLiteral("Compositor: initialized (%1x%2, GL %3.%4)")
        .arg(m_outputSize.width()).arg(m_outputSize.height())
        .arg(m_glVersionMajor).arg(m_glVersionMinor));

    return true;
}

void Compositor::shutdown() {
    if (!m_initialized) return;

    if (m_glContext && m_glContext->makeCurrent(m_surface.get())) {
        destroyGL();
        m_glContext->doneCurrent();
    }

    m_surface.reset();
    m_glContext.reset();
    m_initialized = false;

    core::Logger::info("Compositor: shutdown");
}

// ── Configuration ────────────────────────────────────────────────

void Compositor::setOutputSize(int width, int height) {
    if (m_outputSize.width() == width && m_outputSize.height() == height)
        return;

    m_outputSize = QSize(width, height);

    // Recreate FBO if already initialized
    if (m_initialized && m_glContext && m_glContext->makeCurrent(m_surface.get())) {
        destroyFBO();
        createFBO(width, height);
        m_glContext->doneCurrent();
    }

    emit outputSizeChanged(width, height);
    core::Logger::info(QStringLiteral("Compositor: output size set to %1x%2")
        .arg(width).arg(height));
}

void Compositor::setClearColor(const QColor& color) {
    m_clearColor = color;
}

void Compositor::setMasterOpacity(float opacity) {
    m_masterOpacity = std::clamp(opacity, 0.0f, 1.0f);
}

void Compositor::setAIProcessor(ai::AIProcessor* processor) {
    m_aiProcessor = processor;
}

void Compositor::setHDRPipeline(HDRPipeline* hdr) {
    m_hdrPipeline = hdr;
}

QImage Compositor::applyAIPostProcess(const QImage& frame, const QString& modelId,
                                       float strength) {
    if (!m_aiProcessor || !m_aiProcessor->isInitialized())
        return frame;

    if (!m_aiProcessor->isModelEnabled(modelId))
        return frame;

    ai::AIProcessRequest request;
    request.inputFrame = frame;
    request.modelId = modelId;
    request.strength = strength;
    request.outputWidth = frame.width();
    request.outputHeight = frame.height();

    ai::AIProcessResult result = m_aiProcessor->processFrame(request);
    return result.success ? result.outputFrame : frame;
}

// ── Single-context render batching ───────────────────────────────

void Compositor::beginFrame() {
    if (m_contextActive || !m_initialized) return;
    if (m_glContext->makeCurrent(m_surface.get())) {
        m_contextActive = true;
        // Advance PBO ring once per frame so all uploads within the frame share
        // one PBO while the GPU reads from the previous frame's PBO.
        m_pboIndex = (m_pboIndex + 1) % kPBORingSize;
    }
}

void Compositor::endFrame() {
    if (!m_contextActive) return;
    auto* gl = m_glContext->extraFunctions();
    gl->glFlush();
    m_glContext->doneCurrent();
    m_contextActive = false;
}

// ── Compositing ──────────────────────────────────────────────────

CompositeFrame Compositor::compose(Scene* scene) {
    return composeInternal(scene, m_fbo, m_compositeTexture);
}

CompositeFrame Compositor::composeToAlternate(Scene* scene) {
    return composeInternal(scene, m_fboB, m_compositeTextureB);
}

CompositeFrame Compositor::composeInternal(Scene* scene, uint32_t targetFBO, uint32_t targetTexture) {
    if (!m_initialized || !scene) {
        return {};
    }

    // Activate the GL context only if beginFrame() was not already called
    const bool ownContext = !m_contextActive;
    if (ownContext) {
        if (!m_glContext->makeCurrent(m_surface.get())) {
            core::Logger::error("Compositor: failed to make context current for compose");
            return {};
        }
        m_contextActive = true;
    }

    QElapsedTimer timer;
    timer.start();

    auto* gl = m_glContext->extraFunctions();

    // Bind compositing FBO
    gl->glBindFramebuffer(GL_FRAMEBUFFER, targetFBO);
    gl->glViewport(0, 0, m_outputSize.width(), m_outputSize.height());

    // Clear to scene background color
    const QColor bg = scene->backgroundColor();
    gl->glClearColor(
        static_cast<float>(bg.redF()),
        static_cast<float>(bg.greenF()),
        static_cast<float>(bg.blueF()),
        static_cast<float>(bg.alphaF()));
    gl->glClear(GL_COLOR_BUFFER_BIT);

    // Enable alpha blending
    gl->glEnable(GL_BLEND);
    gl->glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // Get visible layers (bottom-to-top)
    const auto layers = scene->visibleLayers();

    int composited = 0;
    double latestPts = 0.0;

    for (int i = 0; i < static_cast<int>(layers.size()); ++i) {
        const Layer* layer = layers[i];
        if (!layer->source()) continue;

        // Get the latest frame from the source
        video::VideoFrame frame = layer->source()->nextFrame();
        if (frame.width <= 0 || frame.height <= 0) continue;

        // Upload frame to texture
        uint32_t texId = uploadFrameToTexture(frame, i);
        if (texId == 0) continue;

        // ── Apply per-layer effect chain (color grading, keying, blur, LUT, etc.)
        uint32_t savedTex = 0;
        int savedFormat = 0;
        effects::EffectChain* chain = layer->effectChain();
        if (chain && chain->hasEnabledEffects()) {
            uint32_t processedTex = applyEffectChain(chain, texId,
                                                     frame.width, frame.height);
            if (processedTex != 0 && processedTex != texId) {
                // Save original texture and swap in the processed one
                savedTex = m_layerTextures[i];
                savedFormat = m_layerColorFormat[i];
                m_layerTextures[i] = processedTex;
                m_layerColorFormat[i] = 0; // Effects always output RGBA
            }
        }

        // ── Ping-pong for non-Normal blend modes ─────────────────
        // For blend modes other than Normal, the shader needs the current
        // FBO content as the "base" color. We blit the FBO into the
        // ping-pong FBO (m_ppFBO) using glBlitFramebuffer which runs on
        // the GPU copy engine without forcing a 3D pipeline flush.
        const int blendMode = static_cast<int>(layer->blendMode());
        if (blendMode != 0 && m_ppFBO) {
            // Fast GPU-to-GPU blit: targetFBO → m_ppFBO
            gl->glBindFramebuffer(GL_READ_FRAMEBUFFER, targetFBO);
            gl->glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_ppFBO);
            gl->glBlitFramebuffer(0, 0, m_outputSize.width(), m_outputSize.height(),
                                 0, 0, m_outputSize.width(), m_outputSize.height(),
                                 GL_COLOR_BUFFER_BIT, GL_NEAREST);
            // Restore render target
            gl->glBindFramebuffer(GL_FRAMEBUFFER, targetFBO);

            // Shader will output the fully-blended color — replace framebuffer
            gl->glBlendFunc(GL_ONE, GL_ZERO);
        }

        // Render layer quad with transform, blend, opacity
        renderLayer(i, layer);

        // Restore original layer texture if effect chain swapped it
        if (savedTex != 0) {
            m_layerTextures[i] = savedTex;
            m_layerColorFormat[i] = savedFormat;
        }

        // Restore standard alpha blending for subsequent layers
        if (blendMode != 0 && m_ppFBO) {
            gl->glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        }

        if (frame.pts > latestPts) latestPts = frame.pts;
        ++composited;
    }

    // ── Apply master opacity (FTB — Fade to Black) ───────────────
    // When masterOpacity < 1.0, darken the entire composited result by
    // drawing a black quad over it with alpha = (1 - masterOpacity).
    if (m_masterOpacity < 0.999f) {
        gl->glEnable(GL_BLEND);
        gl->glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        m_layerShader->bind();
        m_layerShader->setUniformValue("uTransform", QMatrix4x4());
        m_layerShader->setUniformValue("uOpacity", 1.0f - m_masterOpacity);
        m_layerShader->setUniformValue("uBlendMode", 0);
        m_layerShader->setUniformValue("uHasBackBuffer", false);
        m_layerShader->setUniformValue("uTintColor", QVector4D(0, 0, 0, 1));
        m_layerShader->setUniformValue("uCrop", QVector4D(0, 0, 0, 0));
        m_layerShader->setUniformValue("uColorFormat", 0);

        // Bind dedicated 1×1 black texture so FTB draws pure black
        gl->glActiveTexture(GL_TEXTURE0);
        gl->glBindTexture(GL_TEXTURE_2D, m_blackTexture);
        m_layerShader->setUniformValue("uTexture", 0);

        gl->glBindVertexArray(m_quadVAO);
        gl->glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        gl->glBindVertexArray(0);

        m_layerShader->release();
    }

    gl->glDisable(GL_BLEND);

    // Unbind FBO
    gl->glBindFramebuffer(GL_FRAMEBUFFER, 0);

    // Release context only if we acquired it ourselves (not in beginFrame/endFrame batch)
    if (ownContext) {
        gl->glFlush();
        m_glContext->doneCurrent();
        m_contextActive = false;
    }

    // Only update the cached m_compositeFrame for the primary FBO (A).
    // composeToAlternate() writes to FBO B, and readback() reads from FBO A,
    // so m_compositeFrame must always reflect FBO A's state.
    if (targetFBO == m_fbo) {
        m_compositeFrame.textureId  = targetTexture;
        m_compositeFrame.width      = m_outputSize.width();
        m_compositeFrame.height     = m_outputSize.height();
        m_compositeFrame.timestamp  = latestPts;
        m_compositeFrame.layerCount = composited;
        m_compositeFrame.valid      = true;
    }

    m_lastComposeTimeMs = timer.nsecsElapsed() / 1'000'000.0;
    ++m_totalFrames;

    emit compositeReady(targetTexture, m_outputSize.width(), m_outputSize.height());

    CompositeFrame result;
    result.textureId  = targetTexture;
    result.width      = m_outputSize.width();
    result.height     = m_outputSize.height();
    result.timestamp  = latestPts;
    result.layerCount = composited;
    result.valid      = true;
    return result;
}

CompositeFrame Compositor::blend(const CompositeFrame& a, const CompositeFrame& b,
                                 float progress, TransitionType type, float softEdge) {
    if (!m_initialized) return {};

    const bool ownContext = !m_contextActive;
    if (ownContext) {
        if (!m_glContext->makeCurrent(m_surface.get())) return {};
        m_contextActive = true;
    }

    auto* gl = m_glContext->extraFunctions();

    // Bind blend FBO
    gl->glBindFramebuffer(GL_FRAMEBUFFER, m_blendFBO);
    gl->glViewport(0, 0, m_outputSize.width(), m_outputSize.height());
    gl->glClear(GL_COLOR_BUFFER_BIT);

    // Use blend shader
    m_blendShader->bind();

    // The blend shader reuses kLayerVertexShader which multiplies by uTransform.
    // Set to identity so the fullscreen quad fills the viewport.
    m_blendShader->setUniformValue("uTransform", QMatrix4x4());

    m_blendShader->setUniformValue("uProgress", progress);
    m_blendShader->setUniformValue("uTransitionType", static_cast<int>(type));
    m_blendShader->setUniformValue("uSoftEdge", softEdge);

    // Bind textures
    gl->glActiveTexture(GL_TEXTURE0);
    gl->glBindTexture(GL_TEXTURE_2D, a.textureId);
    m_blendShader->setUniformValue("uTextureA", 0);

    gl->glActiveTexture(GL_TEXTURE1);
    gl->glBindTexture(GL_TEXTURE_2D, b.textureId);
    m_blendShader->setUniformValue("uTextureB", 1);

    // Draw fullscreen quad
    gl->glBindVertexArray(m_quadVAO);
    gl->glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    gl->glBindVertexArray(0);

    m_blendShader->release();

    gl->glBindFramebuffer(GL_FRAMEBUFFER, 0);

    if (ownContext) {
        gl->glFlush();
        m_glContext->doneCurrent();
        m_contextActive = false;
    }

    CompositeFrame result;
    result.textureId  = m_blendTexture;
    result.width      = m_outputSize.width();
    result.height     = m_outputSize.height();
    result.timestamp  = progress < 0.5 ? a.timestamp : b.timestamp;
    result.layerCount = a.layerCount + b.layerCount;
    result.valid      = true;
    return result;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Keyer overlay compositing
// ═══════════════════════════════════════════════════════════════════════════════

void Compositor::composeLayers(const CompositeFrame& frame,
                                const std::vector<Layer*>& layers) {
    if (!m_initialized || layers.empty() || !frame.valid) return;

    const bool ownContext = !m_contextActive;
    if (ownContext) {
        if (!m_glContext->makeCurrent(m_surface.get())) return;
    }

    auto* gl = m_glContext->extraFunctions();

    // Determine which FBO owns 'frame.textureId'
    uint32_t targetFBO = 0;
    if (frame.textureId == m_compositeTexture)  targetFBO = m_fbo;
    else if (frame.textureId == m_compositeTextureB) targetFBO = m_fboB;
    else if (frame.textureId == m_blendTexture) targetFBO = m_blendFBO;

    if (targetFBO == 0) {
        core::Logger::warn(QStringLiteral("Compositor::composeLayers: unknown texture ID"));
        if (ownContext) m_glContext->doneCurrent();
        return;
    }

    // Bind the existing FBO (do NOT clear — overlay on top)
    gl->glBindFramebuffer(GL_FRAMEBUFFER, targetFBO);
    gl->glViewport(0, 0, m_outputSize.width(), m_outputSize.height());

    gl->glEnable(GL_BLEND);
    gl->glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    m_layerShader->bind();

    int composited = 0;
    for (const auto* layer : layers) {
        if (!layer || !layer->isVisible()) continue;
        if (layer->opacity() < 0.001f) continue;

        auto* source = layer->source();
        if (!source) continue;

        // Fetch latest frame from the source
        auto frameData = source->nextFrame();
        if (!frameData.data[0]) continue;

        const int idx = composited % kMaxLayerTextures;
        uint32_t texId = uploadFrameToTexture(frameData, idx);
        if (texId == 0) continue;

        // Apply effect chain if present
        uint32_t savedTex = 0;
        int savedFormat = 0;
        if (layer->effectChain() && layer->effectChain()->hasEnabledEffects()
            && m_layerColorFormat[idx] == 0) {
            savedTex = m_layerTextures[idx];
            savedFormat = m_layerColorFormat[idx];
            uint32_t processed = applyEffectChain(layer->effectChain(), texId,
                                                   frameData.width, frameData.height);
            if (processed != texId) {
                m_layerTextures[idx] = processed;
                m_layerColorFormat[idx] = 0;
            }
        }

        // Non-Normal blend modes: blit current FBO to ping-pong
        const int blendMode = static_cast<int>(layer->blendMode());
        if (blendMode != 0 && m_ppFBO) {
            gl->glBindFramebuffer(GL_READ_FRAMEBUFFER, targetFBO);
            gl->glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_ppFBO);
            gl->glBlitFramebuffer(0, 0, m_outputSize.width(), m_outputSize.height(),
                                  0, 0, m_outputSize.width(), m_outputSize.height(),
                                  GL_COLOR_BUFFER_BIT, GL_NEAREST);
            gl->glBindFramebuffer(GL_FRAMEBUFFER, targetFBO);
            gl->glBlendFunc(GL_ONE, GL_ZERO);
        }

        renderLayer(idx, layer);

        if (savedTex != 0) {
            m_layerTextures[idx] = savedTex;
            m_layerColorFormat[idx] = savedFormat;
        }

        if (blendMode != 0 && m_ppFBO) {
            gl->glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        }

        ++composited;
    }

    m_layerShader->release();
    gl->glDisable(GL_BLEND);
    gl->glBindFramebuffer(GL_FRAMEBUFFER, 0);

    if (ownContext) {
        m_glContext->doneCurrent();
    }
}

QImage Compositor::readback() const {
    if (!m_initialized || !m_compositeFrame.valid) return {};

    const bool ownContext = !m_contextActive;
    if (ownContext) {
        if (!m_glContext->makeCurrent(m_surface.get())) return {};
    }

    auto* gl = m_glContext->extraFunctions();

    QImage image(m_outputSize, QImage::Format_RGBA8888);

    gl->glBindFramebuffer(GL_READ_FRAMEBUFFER, m_fbo);
    gl->glReadPixels(0, 0, m_outputSize.width(), m_outputSize.height(),
                     GL_RGBA, GL_UNSIGNED_BYTE, image.bits());
    gl->glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);

    if (ownContext) {
        m_glContext->doneCurrent();
    }

    // OpenGL origin is bottom-left, QImage is top-left
    return image.mirrored(false, true);
}

// ── OpenGL initialization ────────────────────────────────────────

bool Compositor::initializeGL() {
    if (!compileShaders()) return false;
    if (!createFBO(m_outputSize.width(), m_outputSize.height())) return false;

    auto* gl = m_glContext->extraFunctions();

    // Create fullscreen quad VAO/VBO
    // Positions (NDC) + TexCoords
    static const float quadVertices[] = {
        // pos.x, pos.y, tex.x, tex.y
        -1.0f, -1.0f,   0.0f, 0.0f,
         1.0f, -1.0f,   1.0f, 0.0f,
        -1.0f,  1.0f,   0.0f, 1.0f,
         1.0f,  1.0f,   1.0f, 1.0f,
    };

    gl->glGenVertexArrays(1, &m_quadVAO);
    gl->glGenBuffers(1, &m_quadVBO);

    gl->glBindVertexArray(m_quadVAO);
    gl->glBindBuffer(GL_ARRAY_BUFFER, m_quadVBO);
    gl->glBufferData(GL_ARRAY_BUFFER, sizeof(quadVertices), quadVertices, GL_STATIC_DRAW);

    // aPosition (location 0)
    gl->glEnableVertexAttribArray(0);
    gl->glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), nullptr);

    // aTexCoord (location 1)
    gl->glEnableVertexAttribArray(1);
    gl->glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float),
                              reinterpret_cast<void*>(2 * sizeof(float)));

    gl->glBindVertexArray(0);
    gl->glBindBuffer(GL_ARRAY_BUFFER, 0);

    // Pre-allocate per-layer textures (Y / RGB / RGBA)
    gl->glGenTextures(kMaxLayerTextures, m_layerTextures);
    for (int i = 0; i < kMaxLayerTextures; ++i) {
        gl->glBindTexture(GL_TEXTURE_2D, m_layerTextures[i]);
        gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }

    // Pre-allocate YUV chroma plane textures (U/UV and V)
    gl->glGenTextures(kMaxLayerTextures, m_yuvTextureU);
    gl->glGenTextures(kMaxLayerTextures, m_yuvTextureV);
    for (int i = 0; i < kMaxLayerTextures; ++i) {
        gl->glBindTexture(GL_TEXTURE_2D, m_yuvTextureU[i]);
        gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

        gl->glBindTexture(GL_TEXTURE_2D, m_yuvTextureV[i]);
        gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    gl->glBindTexture(GL_TEXTURE_2D, 0);
    m_layerTextureCount = kMaxLayerTextures;

    // Pre-allocate PBO ring for async texture uploads
    // Triple-buffered: GPU reads from PBO N-2 while CPU fills PBO N.
    gl->glGenBuffers(kPBORingSize, m_pboRing);
    const size_t initialPBOSize = static_cast<size_t>(m_outputSize.width()) *
                                  m_outputSize.height() * 4; // RGBA8 worst case
    for (int i = 0; i < kPBORingSize; ++i) {
        gl->glBindBuffer(GL_PIXEL_UNPACK_BUFFER, m_pboRing[i]);
        gl->glBufferData(GL_PIXEL_UNPACK_BUFFER, static_cast<GLsizeiptr>(initialPBOSize),
                         nullptr, GL_STREAM_DRAW);
    }
    gl->glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    for (int i = 0; i < kPBORingSize; ++i)
        m_pboCapacity[i] = initialPBOSize;
    m_pboIndex = 0;

    return true;
}

void Compositor::destroyGL() {
    auto* gl = m_glContext->extraFunctions();

    destroyFBO();

    if (m_quadVAO) { gl->glDeleteVertexArrays(1, &m_quadVAO); m_quadVAO = 0; }
    if (m_quadVBO) { gl->glDeleteBuffers(1, &m_quadVBO); m_quadVBO = 0; }

    // Delete PBO ring
    if (m_pboRing[0]) {
        gl->glDeleteBuffers(kPBORingSize, m_pboRing);
        std::memset(m_pboRing, 0, sizeof(m_pboRing));
        std::memset(m_pboCapacity, 0, sizeof(m_pboCapacity));
        m_pboIndex = 0;
    }

    if (m_layerTextureCount > 0) {
        gl->glDeleteTextures(m_layerTextureCount, m_layerTextures);
        gl->glDeleteTextures(m_layerTextureCount, m_yuvTextureU);
        gl->glDeleteTextures(m_layerTextureCount, m_yuvTextureV);
        std::memset(m_layerTextures, 0, sizeof(m_layerTextures));
        std::memset(m_yuvTextureU, 0, sizeof(m_yuvTextureU));
        std::memset(m_yuvTextureV, 0, sizeof(m_yuvTextureV));
        std::memset(m_layerColorFormat, 0, sizeof(m_layerColorFormat));
        m_layerTextureCount = 0;
    }

    m_layerShader.reset();
    m_blendShader.reset();
}

bool Compositor::createFBO(int width, int height) {
    auto* gl = m_glContext->extraFunctions();

    // Select FBO internal format: GL_RGBA16F for HDR, GL_RGBA8 for SDR
    const GLenum colorFormat = (m_hdrPipeline && m_hdrPipeline->isEnabled())
        ? m_hdrPipeline->fboInternalFormat()
        : GL_RGBA8;
    const GLenum dataType = (m_hdrPipeline && m_hdrPipeline->isEnabled())
        ? m_hdrPipeline->fboDataType()
        : GL_UNSIGNED_BYTE;

    // ── Primary compositing FBO (A) ─────────────────────────────
    gl->glGenFramebuffers(1, &m_fbo);
    gl->glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);

    // Color attachment (RGBA8 or RGBA16F for HDR)
    gl->glGenTextures(1, &m_compositeTexture);
    gl->glBindTexture(GL_TEXTURE_2D, m_compositeTexture);
    gl->glTexImage2D(GL_TEXTURE_2D, 0, colorFormat, width, height, 0,
                     GL_RGBA, dataType, nullptr);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                               GL_TEXTURE_2D, m_compositeTexture, 0);

    // Depth renderbuffer (optional but prevents z-fighting artifacts)
    gl->glGenRenderbuffers(1, &m_depthRBO);
    gl->glBindRenderbuffer(GL_RENDERBUFFER, m_depthRBO);
    gl->glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, width, height);
    gl->glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                                  GL_RENDERBUFFER, m_depthRBO);

    if (gl->glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        core::Logger::error("Compositor: primary FBO (A) incomplete");
        gl->glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return false;
    }

    // ── Secondary compositing FBO (B) — for dual-compose during transitions ──
    gl->glGenFramebuffers(1, &m_fboB);
    gl->glBindFramebuffer(GL_FRAMEBUFFER, m_fboB);

    gl->glGenTextures(1, &m_compositeTextureB);
    gl->glBindTexture(GL_TEXTURE_2D, m_compositeTextureB);
    gl->glTexImage2D(GL_TEXTURE_2D, 0, colorFormat, width, height, 0,
                     GL_RGBA, dataType, nullptr);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                               GL_TEXTURE_2D, m_compositeTextureB, 0);

    gl->glGenRenderbuffers(1, &m_depthRBO_B);
    gl->glBindRenderbuffer(GL_RENDERBUFFER, m_depthRBO_B);
    gl->glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, width, height);
    gl->glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                                  GL_RENDERBUFFER, m_depthRBO_B);

    if (gl->glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        core::Logger::error("Compositor: secondary FBO (B) incomplete");
        gl->glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return false;
    }

    // ── Blend/transition FBO ─────────────────────────────────────
    gl->glGenFramebuffers(1, &m_blendFBO);
    gl->glBindFramebuffer(GL_FRAMEBUFFER, m_blendFBO);

    gl->glGenTextures(1, &m_blendTexture);
    gl->glBindTexture(GL_TEXTURE_2D, m_blendTexture);
    gl->glTexImage2D(GL_TEXTURE_2D, 0, colorFormat, width, height, 0,
                     GL_RGBA, dataType, nullptr);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                               GL_TEXTURE_2D, m_blendTexture, 0);

    if (gl->glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        core::Logger::error("Compositor: blend FBO incomplete");
        gl->glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return false;
    }

    // ── Ping-pong FBO for non-Normal blend modes ─────────────
    // Instead of a standalone texture + glCopyTexSubImage2D (which forces a
    // pipeline flush), we use a dedicated FBO and glBlitFramebuffer for fast
    // GPU-to-GPU blit that runs on the copy engine.
    gl->glGenFramebuffers(1, &m_ppFBO);
    gl->glBindFramebuffer(GL_FRAMEBUFFER, m_ppFBO);

    gl->glGenTextures(1, &m_ppTexture);
    gl->glBindTexture(GL_TEXTURE_2D, m_ppTexture);
    gl->glTexImage2D(GL_TEXTURE_2D, 0, colorFormat, width, height, 0,
                     GL_RGBA, dataType, nullptr);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                               GL_TEXTURE_2D, m_ppTexture, 0);

    if (gl->glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        core::Logger::error("Compositor: ping-pong FBO incomplete");
        gl->glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return false;
    }
    gl->glBindTexture(GL_TEXTURE_2D, 0);

    // ── 1×1 opaque-black texture (used by FTB overlay) ───────────
    {
        gl->glGenTextures(1, &m_blackTexture);
        gl->glBindTexture(GL_TEXTURE_2D, m_blackTexture);
        const uint8_t black[4] = {0, 0, 0, 255};
        gl->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0,
                         GL_RGBA, GL_UNSIGNED_BYTE, black);
        gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        gl->glBindTexture(GL_TEXTURE_2D, 0);
    }

    // ── Effect processing FBOs (ping-pong pair for multi-pass effects) ──
    auto createEffectFBO = [&](uint32_t& fbo, uint32_t& tex) -> bool {
        gl->glGenFramebuffers(1, &fbo);
        gl->glBindFramebuffer(GL_FRAMEBUFFER, fbo);

        gl->glGenTextures(1, &tex);
        gl->glBindTexture(GL_TEXTURE_2D, tex);
        gl->glTexImage2D(GL_TEXTURE_2D, 0, colorFormat, width, height, 0,
                         GL_RGBA, dataType, nullptr);
        gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        gl->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                   GL_TEXTURE_2D, tex, 0);

        if (gl->glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            core::Logger::error("Compositor: effect FBO incomplete");
            return false;
        }
        return true;
    };

    if (!createEffectFBO(m_effectFBO_A, m_effectTexture_A)) {
        gl->glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return false;
    }
    if (!createEffectFBO(m_effectFBO_B, m_effectTexture_B)) {
        gl->glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return false;
    }

    gl->glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return true;
}

void Compositor::destroyFBO() {
    auto* gl = m_glContext->extraFunctions();

    // ── Primary compositing FBO (A) ──
    if (m_fbo) {
        gl->glDeleteFramebuffers(1, &m_fbo);
        m_fbo = 0;
    }
    if (m_compositeTexture) {
        gl->glDeleteTextures(1, &m_compositeTexture);
        m_compositeTexture = 0;
    }
    if (m_depthRBO) {
        gl->glDeleteRenderbuffers(1, &m_depthRBO);
        m_depthRBO = 0;
    }

    // ── Secondary compositing FBO (B) ──
    if (m_fboB) {
        gl->glDeleteFramebuffers(1, &m_fboB);
        m_fboB = 0;
    }
    if (m_compositeTextureB) {
        gl->glDeleteTextures(1, &m_compositeTextureB);
        m_compositeTextureB = 0;
    }
    if (m_depthRBO_B) {
        gl->glDeleteRenderbuffers(1, &m_depthRBO_B);
        m_depthRBO_B = 0;
    }

    // ── Blend/transition FBO ──
    if (m_blendFBO) {
        gl->glDeleteFramebuffers(1, &m_blendFBO);
        m_blendFBO = 0;
    }
    if (m_blendTexture) {
        gl->glDeleteTextures(1, &m_blendTexture);
        m_blendTexture = 0;
    }

    // ── Ping-pong FBO for blend modes ──
    if (m_ppFBO) {
        gl->glDeleteFramebuffers(1, &m_ppFBO);
        m_ppFBO = 0;
    }
    if (m_ppTexture) {
        gl->glDeleteTextures(1, &m_ppTexture);
        m_ppTexture = 0;
    }

    // ── 1×1 black texture (FTB) ──
    if (m_blackTexture) {
        gl->glDeleteTextures(1, &m_blackTexture);
        m_blackTexture = 0;
    }

    // ── Effect processing FBOs ──
    if (m_effectFBO_A) { gl->glDeleteFramebuffers(1, &m_effectFBO_A); m_effectFBO_A = 0; }
    if (m_effectTexture_A) { gl->glDeleteTextures(1, &m_effectTexture_A); m_effectTexture_A = 0; }
    if (m_effectFBO_B) { gl->glDeleteFramebuffers(1, &m_effectFBO_B); m_effectFBO_B = 0; }
    if (m_effectTexture_B) { gl->glDeleteTextures(1, &m_effectTexture_B); m_effectTexture_B = 0; }

    // ── LUT 3D textures ──
    for (auto& [id, tex] : m_lutTextureCache) {
        if (tex) gl->glDeleteTextures(1, &tex);
    }
    m_lutTextureCache.clear();
    m_effectShaderCache.clear();
}

bool Compositor::compileShaders() {
    // ── Layer compositing shader ─────────────────────────────────
    m_layerShader = std::make_unique<QOpenGLShaderProgram>();
    if (!m_layerShader->addShaderFromSourceCode(QOpenGLShader::Vertex, kLayerVertexShader)) {
        core::Logger::error(QStringLiteral("Compositor: layer VS compile failed: %1")
            .arg(m_layerShader->log()));
        return false;
    }
    if (!m_layerShader->addShaderFromSourceCode(QOpenGLShader::Fragment, kLayerFragmentShader)) {
        core::Logger::error(QStringLiteral("Compositor: layer FS compile failed: %1")
            .arg(m_layerShader->log()));
        return false;
    }
    if (!m_layerShader->link()) {
        core::Logger::error(QStringLiteral("Compositor: layer shader link failed: %1")
            .arg(m_layerShader->log()));
        return false;
    }

    // ── Blend/transition shader ──────────────────────────────────
    m_blendShader = std::make_unique<QOpenGLShaderProgram>();
    if (!m_blendShader->addShaderFromSourceCode(QOpenGLShader::Vertex, kLayerVertexShader)) {
        core::Logger::error(QStringLiteral("Compositor: blend VS compile failed: %1")
            .arg(m_blendShader->log()));
        return false;
    }
    if (!m_blendShader->addShaderFromSourceCode(QOpenGLShader::Fragment, kBlendFragmentShader)) {
        core::Logger::error(QStringLiteral("Compositor: blend FS compile failed: %1")
            .arg(m_blendShader->log()));
        return false;
    }
    if (!m_blendShader->link()) {
        core::Logger::error(QStringLiteral("Compositor: blend shader link failed: %1")
            .arg(m_blendShader->log()));
        return false;
    }

    core::Logger::info("Compositor: shaders compiled and linked");
    return true;
}

// ── Per-layer operations ─────────────────────────────────────────

uint32_t Compositor::uploadFrameToTexture(const video::VideoFrame& frame, int layerIndex) {
    if (layerIndex < 0 || layerIndex >= m_layerTextureCount) return 0;

    auto* gl = m_glContext->extraFunctions();
    const uint32_t texId = m_layerTextures[layerIndex];

    // Helper: set row alignment for non-RGBA data (avoids GL_INVALID_OPERATION on odd widths)
    gl->glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

    // Determine pixel format and upload
    // Use glTexSubImage2D when dimensions match (fast path) to avoid
    // GPU re-allocation every frame; fall back to glTexImage2D on first
    // upload or when resolution changes.

    auto& dims = m_layerTexDims[layerIndex];

    auto uploadTex = [&](uint32_t tex, TexDims& td,
                         GLenum internalFmt, int w, int h,
                         GLenum fmt, GLenum type, const void* data,
                         int rowLength = 0) {
        gl->glBindTexture(GL_TEXTURE_2D, tex);
        // Handle FFmpeg padded strides: rowLength = linesize / bytes_per_pixel
        gl->glPixelStorei(GL_UNPACK_ROW_LENGTH, rowLength);

        // Compute bytes per pixel for PBO sizing
        int channels = 1;
        switch (fmt) {
            case GL_RG:   channels = 2; break;
            case GL_RGB:  case GL_BGR:  channels = 3; break;
            case GL_RGBA: case GL_BGRA: channels = 4; break;
            default: break; // GL_RED = 1
        }
        const int typeSize = (type == GL_UNSIGNED_SHORT) ? 2 : 1;
        const int bpp = channels * typeSize;
        const int effectiveRowPixels = (rowLength > 0) ? rowLength : w;
        const size_t dataSize = static_cast<size_t>(effectiveRowPixels) * bpp * h;

        // Bind the current frame's PBO (index advances once per frame in beginFrame)
        const int pboIdx = m_pboIndex % kPBORingSize;
        gl->glBindBuffer(GL_PIXEL_UNPACK_BUFFER, m_pboRing[pboIdx]);

        // If this PBO is too small, re-allocate (orphan the old storage)
        if (dataSize > m_pboCapacity[pboIdx]) {
            gl->glBufferData(GL_PIXEL_UNPACK_BUFFER, static_cast<GLsizeiptr>(dataSize),
                             nullptr, GL_STREAM_DRAW);
            m_pboCapacity[pboIdx] = dataSize;
        }

        // Map PBO, copy frame data in, unmap — starts async DMA
        void* mapped = gl->glMapBufferRange(GL_PIXEL_UNPACK_BUFFER, 0,
                                            static_cast<GLsizeiptr>(dataSize),
                                            GL_MAP_WRITE_BIT | GL_MAP_INVALIDATE_BUFFER_BIT);
        if (mapped) {
            std::memcpy(mapped, data, dataSize);
            gl->glUnmapBuffer(GL_PIXEL_UNPACK_BUFFER);

            // nullptr tells GL to read from the bound PIXEL_UNPACK_BUFFER
            if (td.w == w && td.h == h && td.internalFmt == static_cast<uint32_t>(internalFmt)) {
                gl->glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, fmt, type, nullptr);
            } else {
                gl->glTexImage2D(GL_TEXTURE_2D, 0, internalFmt, w, h, 0, fmt, type, nullptr);
                td.w = w;
                td.h = h;
                td.internalFmt = static_cast<uint32_t>(internalFmt);
            }
        } else {
            // Fallback: direct upload without PBO
            if (td.w == w && td.h == h && td.internalFmt == static_cast<uint32_t>(internalFmt)) {
                gl->glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, fmt, type, data);
            } else {
                gl->glTexImage2D(GL_TEXTURE_2D, 0, internalFmt, w, h, 0, fmt, type, data);
                td.w = w;
                td.h = h;
                td.internalFmt = static_cast<uint32_t>(internalFmt);
            }
        }

        gl->glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
        gl->glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    };

    if (frame.format == video::PixelFormat::RGBA32 ||
        frame.format == video::PixelFormat::BGRA32) {
        // ── Packed RGBA / BGRA ───────────────────────────────────
        const GLenum fmt = (frame.format == video::PixelFormat::RGBA32) ? GL_RGBA : GL_BGRA;
        uploadTex(texId, dims, GL_RGBA8, frame.width, frame.height, fmt, GL_UNSIGNED_BYTE, frame.data[0],
                  frame.linesize[0] / 4);
        m_layerColorFormat[layerIndex] = 0; // RGBA

    } else if (frame.format == video::PixelFormat::RGB24) {
        uploadTex(texId, dims, GL_RGB8, frame.width, frame.height, GL_RGB, GL_UNSIGNED_BYTE, frame.data[0],
                  frame.linesize[0] / 3);
        m_layerColorFormat[layerIndex] = 0;

    } else if (frame.format == video::PixelFormat::BGR24) {
        uploadTex(texId, dims, GL_RGB8, frame.width, frame.height, GL_BGR, GL_UNSIGNED_BYTE, frame.data[0],
                  frame.linesize[0] / 3);
        m_layerColorFormat[layerIndex] = 0;

    } else if (frame.format == video::PixelFormat::YUV420P) {
        // ── YUV 4:2:0 Planar (most common — H.264 / HEVC) ───────
        // Y: full resolution, U/V: half width × half height
        const int cw = frame.width / 2;
        const int ch = frame.height / 2;

        uploadTex(texId, dims,
                  GL_R8, frame.width, frame.height,
                  GL_RED, GL_UNSIGNED_BYTE, frame.data[0],
                  frame.linesize[0]);
        uploadTex(m_yuvTextureU[layerIndex], m_yuvTexDimsU[layerIndex],
                  GL_R8, cw, ch,
                  GL_RED, GL_UNSIGNED_BYTE, frame.data[1],
                  frame.linesize[1]);
        uploadTex(m_yuvTextureV[layerIndex], m_yuvTexDimsV[layerIndex],
                  GL_R8, cw, ch,
                  GL_RED, GL_UNSIGNED_BYTE, frame.data[2],
                  frame.linesize[2]);

        m_layerColorFormat[layerIndex] = 1; // YUV planar

    } else if (frame.format == video::PixelFormat::YUV422P) {
        // ── YUV 4:2:2 Planar ─────────────────────────────────────
        // Y: full, U/V: half width × full height
        const int cw = frame.width / 2;

        uploadTex(texId, dims,
                  GL_R8, frame.width, frame.height,
                  GL_RED, GL_UNSIGNED_BYTE, frame.data[0],
                  frame.linesize[0]);
        uploadTex(m_yuvTextureU[layerIndex], m_yuvTexDimsU[layerIndex],
                  GL_R8, cw, frame.height,
                  GL_RED, GL_UNSIGNED_BYTE, frame.data[1],
                  frame.linesize[1]);
        uploadTex(m_yuvTextureV[layerIndex], m_yuvTexDimsV[layerIndex],
                  GL_R8, cw, frame.height,
                  GL_RED, GL_UNSIGNED_BYTE, frame.data[2],
                  frame.linesize[2]);

        m_layerColorFormat[layerIndex] = 1; // YUV planar

    } else if (frame.format == video::PixelFormat::YUV444P) {
        // ── YUV 4:4:4 Planar ─────────────────────────────────────
        // All planes same resolution
        uploadTex(texId, dims,
                  GL_R8, frame.width, frame.height,
                  GL_RED, GL_UNSIGNED_BYTE, frame.data[0],
                  frame.linesize[0]);
        uploadTex(m_yuvTextureU[layerIndex], m_yuvTexDimsU[layerIndex],
                  GL_R8, frame.width, frame.height,
                  GL_RED, GL_UNSIGNED_BYTE, frame.data[1],
                  frame.linesize[1]);
        uploadTex(m_yuvTextureV[layerIndex], m_yuvTexDimsV[layerIndex],
                  GL_R8, frame.width, frame.height,
                  GL_RED, GL_UNSIGNED_BYTE, frame.data[2],
                  frame.linesize[2]);

        m_layerColorFormat[layerIndex] = 1; // YUV planar

    } else if (frame.format == video::PixelFormat::NV12) {
        // ── NV12 Semi-planar (HW decode: D3D11VA, QSV, NVDEC) ───
        // Y: full resolution, UV: interleaved U/V at half width × half height
        const int cw = frame.width / 2;
        const int ch = frame.height / 2;

        uploadTex(texId, dims,
                  GL_R8, frame.width, frame.height,
                  GL_RED, GL_UNSIGNED_BYTE, frame.data[0],
                  frame.linesize[0]);
        uploadTex(m_yuvTextureU[layerIndex], m_yuvTexDimsU[layerIndex],
                  GL_RG8, cw, ch,
                  GL_RG, GL_UNSIGNED_BYTE, frame.data[1],
                  frame.linesize[1] / 2);

        m_layerColorFormat[layerIndex] = 2; // NV12

    } else if (frame.format == video::PixelFormat::P010LE) {
        // ── P010 10-bit Semi-planar (HDR HW decode) ──────────────
        // Y: full resolution 16-bit, UV: interleaved 16-bit at half res
        const int cw = frame.width / 2;
        const int ch = frame.height / 2;

        uploadTex(texId, dims,
                  GL_R16, frame.width, frame.height,
                  GL_RED, GL_UNSIGNED_SHORT, frame.data[0],
                  frame.linesize[0] / 2);
        uploadTex(m_yuvTextureU[layerIndex], m_yuvTexDimsU[layerIndex],
                  GL_RG16, cw, ch,
                  GL_RG, GL_UNSIGNED_SHORT, frame.data[1],
                  frame.linesize[1] / 4);

        m_layerColorFormat[layerIndex] = 2; // NV12-style (P010)

    } else if (frame.format == video::PixelFormat::YUYV422) {
        // ── YUYV 4:2:2 Packed (webcam) ───────────────────────────
        // Pairs of pixels: [Y0 U0 Y1 V0]. Upload as RGBA at half width,
        // then decode in the fragment shader using colorFormat 4.
        uploadTex(texId, dims,
                  GL_RGBA8, frame.width / 2, frame.height,
                  GL_RGBA, GL_UNSIGNED_BYTE, frame.data[0],
                  frame.linesize[0] / 4);
        m_layerColorFormat[layerIndex] = 4; // YUYV — decoded in shader

    } else if (frame.format == video::PixelFormat::UYVY422) {
        // ── UYVY 4:2:2 Packed (professional capture) ────────────
        // [U0 Y0 V0 Y1]. Upload as RGBA at half width.
        uploadTex(texId, dims,
                  GL_RGBA8, frame.width / 2, frame.height,
                  GL_RGBA, GL_UNSIGNED_BYTE, frame.data[0],
                  frame.linesize[0] / 4);
        m_layerColorFormat[layerIndex] = 5; // UYVY — decoded in shader

    } else if (frame.format == video::PixelFormat::GRAY8) {
        // ── Grayscale 8-bit ──────────────────────────────────────
        uploadTex(texId, dims,
                  GL_R8, frame.width, frame.height,
                  GL_RED, GL_UNSIGNED_BYTE, frame.data[0],
                  frame.linesize[0]);
        m_layerColorFormat[layerIndex] = 3; // Grayscale — shader replicates .r to RGB

    } else {
        // Unsupported format — skip
        gl->glBindTexture(GL_TEXTURE_2D, 0);
        gl->glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        return 0;
    }

    gl->glBindTexture(GL_TEXTURE_2D, 0);
    gl->glPixelStorei(GL_UNPACK_ALIGNMENT, 4); // Restore default
    return texId;
}

// ── Effect Chain Processing ──────────────────────────────────────

uint32_t Compositor::applyEffectChain(effects::EffectChain* chain,
                                       uint32_t inputTexture,
                                       int /*width*/, int /*height*/) {
    if (!chain) return inputTexture;

    auto enabledEffects = chain->enabledEffects();
    if (enabledEffects.empty()) return inputTexture;

    auto* gl = m_glContext->extraFunctions();

    // Save current FBO binding
    GLint prevFBO = 0;
    gl->glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFBO);

    // Ping-pong FBO pair
    uint32_t fbos[2]     = { m_effectFBO_A,     m_effectFBO_B     };
    uint32_t textures[2] = { m_effectTexture_A,  m_effectTexture_B  };
    uint32_t currentInput = inputTexture;
    int      pingPong = 0; // which FBO to write to (0 or 1)

    for (effects::Effect* effect : enabledEffects) {
        QOpenGLShaderProgram* shader = getEffectShader(effect);
        if (!shader) continue;

        // Handle LUT 3D texture upload
        auto* lutEffect = dynamic_cast<effects::LUTEffect*>(effect);
        if (lutEffect && lutEffect->hasLUT() && lutEffect->lutTextureId() == 0) {
            uploadLUTTexture(lutEffect);
        }

        // Bind the output FBO
        gl->glBindFramebuffer(GL_FRAMEBUFFER, fbos[pingPong]);
        gl->glViewport(0, 0, m_outputSize.width(), m_outputSize.height());
        gl->glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
        gl->glClear(GL_COLOR_BUFFER_BIT);

        // Disable blending for effect passes (we want clean texel replacement)
        gl->glDisable(GL_BLEND);

        shader->bind();

        // Bind input texture to unit 0
        gl->glActiveTexture(GL_TEXTURE0);
        gl->glBindTexture(GL_TEXTURE_2D, currentInput);
        shader->setUniformValue("uInputTexture", 0);

        // Bind LUT 3D texture if applicable
        if (lutEffect != nullptr && lutEffect->lutTextureId() != 0) {
            gl->glActiveTexture(GL_TEXTURE1);
            gl->glBindTexture(GL_TEXTURE_3D, lutEffect->lutTextureId());
            shader->setUniformValue("uLUTTexture", 1);
        }

        // Set effect-specific uniforms via the effect's setUniforms callback
#pragma warning(suppress: 28182)  // effect is non-null (from enabledEffects + shader check)
        effect->setUniforms([&](const QString& name, const QVariant& value) {
            if (value.typeId() == QMetaType::Double || value.typeId() == QMetaType::Float) {
                shader->setUniformValue(name.toUtf8().constData(),
                                        static_cast<float>(value.toDouble()));
            } else if (value.typeId() == QMetaType::Int) {
                shader->setUniformValue(name.toUtf8().constData(), value.toInt());
            } else if (value.typeId() == QMetaType::Bool) {
                shader->setUniformValue(name.toUtf8().constData(), value.toBool());
            } else if (value.typeId() == QMetaType::QVariantList) {
                // Handle vec2/vec3/vec4 packed as QVariantList
                QVariantList list = value.toList();
                const auto loc = name.toUtf8().constData();
                if (list.size() == 2) {
                    shader->setUniformValue(loc,
                        QVector2D(list[0].toFloat(), list[1].toFloat()));
                } else if (list.size() == 3) {
                    shader->setUniformValue(loc,
                        QVector3D(list[0].toFloat(), list[1].toFloat(), list[2].toFloat()));
                } else if (list.size() == 4) {
                    shader->setUniformValue(loc,
                        QVector4D(list[0].toFloat(), list[1].toFloat(),
                                  list[2].toFloat(), list[3].toFloat()));
                }
            } else if (value.canConvert<QColor>()) {
                QColor c = value.value<QColor>();
                shader->setUniformValue(name.toUtf8().constData(),
                    QVector4D(static_cast<float>(c.redF()),
                              static_cast<float>(c.greenF()),
                              static_cast<float>(c.blueF()),
                              static_cast<float>(c.alphaF())));
            }
        });

        // Set texture size uniform (many effects need this for texel offset calculations)
        shader->setUniformValue("uTexelSize",
            QVector2D(1.0f / static_cast<float>(m_outputSize.width()),
                      1.0f / static_cast<float>(m_outputSize.height())));

        // Draw fullscreen quad
        gl->glBindVertexArray(m_quadVAO);
        gl->glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        gl->glBindVertexArray(0);

        // Unbind LUT texture
        if (lutEffect && lutEffect->lutTextureId() != 0) {
            gl->glActiveTexture(GL_TEXTURE1);
            gl->glBindTexture(GL_TEXTURE_3D, 0);
        }
        gl->glActiveTexture(GL_TEXTURE0);

        shader->release();

        // The output of this pass becomes the input for the next
        currentInput = textures[pingPong];
        pingPong = 1 - pingPong; // flip
    }

    // Restore previous FBO and blending state
    gl->glBindFramebuffer(GL_FRAMEBUFFER, static_cast<uint32_t>(prevFBO));
    gl->glEnable(GL_BLEND);
    gl->glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    return currentInput;
}

QOpenGLShaderProgram* Compositor::getEffectShader(effects::Effect* effect) {
    if (!effect) return nullptr;

    // Use a hash of the fragment shader source for caching
    const QString fragSource = effect->fragmentShaderSource();
    const size_t hash = std::hash<std::string>{}(fragSource.toStdString());

    auto it = m_effectShaderCache.find(hash);
    if (it != m_effectShaderCache.end()) {
        return it->second.get();
    }

    // Compile new shader
    auto shader = std::make_unique<QOpenGLShaderProgram>();
    if (!shader->addShaderFromSourceCode(QOpenGLShader::Vertex, kEffectVertexShader)) {
        core::Logger::error(QStringLiteral("Compositor: effect VS compile failed for '%1': %2")
            .arg(effect->name(), shader->log()));
        return nullptr;
    }
    if (!shader->addShaderFromSourceCode(QOpenGLShader::Fragment, fragSource)) {
        core::Logger::error(QStringLiteral("Compositor: effect FS compile failed for '%1': %2")
            .arg(effect->name(), shader->log()));
        return nullptr;
    }
    if (!shader->link()) {
        core::Logger::error(QStringLiteral("Compositor: effect shader link failed for '%1': %2")
            .arg(effect->name(), shader->log()));
        return nullptr;
    }

    core::Logger::info(QStringLiteral("Compositor: compiled effect shader for '%1'")
        .arg(effect->name()));

    QOpenGLShaderProgram* raw = shader.get();
    m_effectShaderCache[hash] = std::move(shader);
    return raw;
}

void Compositor::uploadLUTTexture(effects::LUTEffect* lutEffect) {
    if (!lutEffect || !lutEffect->hasLUT()) return;

    auto* gl = m_glContext->extraFunctions();
    const auto& lut = lutEffect->lutData();

    // Check if already uploaded
    auto it = m_lutTextureCache.find(lutEffect->id());
    if (it != m_lutTextureCache.end() && it->second != 0) {
        lutEffect->setLUTTextureId(it->second);
        return;
    }

    uint32_t texId = 0;
    gl->glGenTextures(1, &texId);
    gl->glBindTexture(GL_TEXTURE_3D, texId);

    gl->glTexImage3D(GL_TEXTURE_3D, 0, GL_RGB32F,
                     lut.size, lut.size, lut.size, 0,
                     GL_RGB, GL_FLOAT, lut.data.data());

    gl->glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gl->glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl->glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl->glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    gl->glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);

    gl->glBindTexture(GL_TEXTURE_3D, 0);

    lutEffect->setLUTTextureId(texId);
    m_lutTextureCache[lutEffect->id()] = texId;

    core::Logger::info(QStringLiteral("Compositor: uploaded LUT 3D texture (%1x%1x%1) for '%2'")
        .arg(lut.size).arg(lutEffect->name()));
}

void Compositor::renderLayer(int layerIndex, const Layer* layer) {
    if (layerIndex < 0 || layerIndex >= m_layerTextureCount || !layer) return;

    auto* gl = m_glContext->extraFunctions();
    const auto transform = layer->transform();
    const uint32_t textureId = m_layerTextures[layerIndex];
    if (!textureId) return;

    m_layerShader->bind();

    // Build transform matrix ─────────────────────────────────────
    // NDC coordinate system: (-1,-1) bottom-left to (1,1) top-right
    // Layer transform is in normalized [0,1] → map to NDC

    // Start with identity (NDC fullscreen quad is already -1..1)
    float mat[16] = {
        1,0,0,0,
        0,1,0,0,
        0,0,1,0,
        0,0,0,1
    };

    // Translate: posX/Y [0,1] → NDC offset
    const float tx = transform.posX * 2.0f;      // 0→0, 0.5→1.0, 1→2.0
    const float ty = -transform.posY * 2.0f;     // flip Y (OpenGL Y is up)

    // Scale
    const float sx = transform.scaleX;
    const float sy = transform.scaleY;

    // Apply scale then translate (row-major, QMatrix4x4 ctor expects row-major)
    mat[0]  = sx;
    mat[5]  = sy;
    mat[12] = -1.0f + sx + tx;   // center the scaled quad, then offset
    mat[13] =  1.0f - sy + ty;

    // Rotation around anchor point (translate → rotate → translate back)
    if (std::abs(transform.rotation) > 0.01f) {
        const float rad = transform.rotation * static_cast<float>(M_PI) / 180.0f;
        const float cosR = std::cos(rad);
        const float sinR = std::sin(rad);

        // Anchor point in NDC.  The quad vertices (±1,±1) after scale+translate
        // span [mat[12]−sx, mat[12]+sx] in X and [mat[13]−sy, mat[13]+sy] in Y.
        // anchorX/Y ∈ [0,1]: 0 = left/top, 0.5 = centre, 1 = right/bottom.
        const float anchorNdcX = mat[12] + (2.0f * transform.anchorX - 1.0f) * sx;
        const float anchorNdcY = mat[13] + (1.0f - 2.0f * transform.anchorY) * sy;

        // Translate so anchor is at origin
        float preT[16] = {
            1, 0, 0, 0,
            0, 1, 0, 0,
            0, 0, 1, 0,
            -anchorNdcX, -anchorNdcY, 0, 1
        };
        // Rotate
        float rot[16] = {
             cosR, sinR, 0, 0,
            -sinR, cosR, 0, 0,
            0,     0,    1, 0,
            0,     0,    0, 1
        };
        // Translate back
        float postT[16] = {
            1, 0, 0, 0,
            0, 1, 0, 0,
            0, 0, 1, 0,
            anchorNdcX, anchorNdcY, 0, 1
        };

        // Helper lambda: 4×4 multiply (row-major)
        auto mul4x4 = [](const float* a, const float* b, float* out) {
            for (int r = 0; r < 4; ++r)
                for (int c = 0; c < 4; ++c) {
                    out[r * 4 + c] = 0;
                    for (int k = 0; k < 4; ++k)
                        out[r * 4 + c] += a[r * 4 + k] * b[k * 4 + c];
                }
        };

        // result = mat × preT × rot × postT
        float t1[16], t2[16], t3[16];
        mul4x4(mat, preT, t1);    // translate to anchor
        mul4x4(t1, rot, t2);      // rotate
        mul4x4(t2, postT, t3);    // translate back
        std::memcpy(mat, t3, sizeof(mat));
    }

    m_layerShader->setUniformValue("uTransform", QMatrix4x4(mat));

    // Uniforms
    m_layerShader->setUniformValue("uOpacity", layer->opacity());
    const int blendMode = static_cast<int>(layer->blendMode());
    m_layerShader->setUniformValue("uBlendMode", blendMode);

    // ── Back-buffer for non-Normal blend modes ───────────────────
    if (blendMode != 0 && m_ppTexture) {
        gl->glActiveTexture(GL_TEXTURE3);
        gl->glBindTexture(GL_TEXTURE_2D, m_ppTexture);
        m_layerShader->setUniformValue("uBackBuffer", 3);
        m_layerShader->setUniformValue("uHasBackBuffer", true);
        m_layerShader->setUniformValue("uViewportSize", QVector2D(
            static_cast<float>(m_outputSize.width()),
            static_cast<float>(m_outputSize.height())));
    } else {
        m_layerShader->setUniformValue("uHasBackBuffer", false);
    }

    const QColor tint = layer->tintColor();
    m_layerShader->setUniformValue("uTintColor", QVector4D(
        static_cast<float>(tint.redF()),
        static_cast<float>(tint.greenF()),
        static_cast<float>(tint.blueF()),
        static_cast<float>(tint.alphaF())));

    m_layerShader->setUniformValue("uCrop", QVector4D(
        transform.cropLeft, transform.cropTop,
        transform.cropRight, transform.cropBottom));

    // ── Color format & texture binding ───────────────────────────
    const int colorFormat = m_layerColorFormat[layerIndex];
    m_layerShader->setUniformValue("uColorFormat", colorFormat);

    // Bind Y / RGBA texture to unit 0
    gl->glActiveTexture(GL_TEXTURE0);
    gl->glBindTexture(GL_TEXTURE_2D, textureId);
    m_layerShader->setUniformValue("uTexture", 0);

    if (colorFormat == 1) {
        // YUV planar: bind U to unit 1, V to unit 2
        gl->glActiveTexture(GL_TEXTURE1);
        gl->glBindTexture(GL_TEXTURE_2D, m_yuvTextureU[layerIndex]);
        m_layerShader->setUniformValue("uTextureU", 1);

        gl->glActiveTexture(GL_TEXTURE2);
        gl->glBindTexture(GL_TEXTURE_2D, m_yuvTextureV[layerIndex]);
        m_layerShader->setUniformValue("uTextureV", 2);
    } else if (colorFormat == 2) {
        // NV12/P010: bind UV (interleaved) to unit 1
        gl->glActiveTexture(GL_TEXTURE1);
        gl->glBindTexture(GL_TEXTURE_2D, m_yuvTextureU[layerIndex]);
        m_layerShader->setUniformValue("uTextureU", 1);
    }

    // Draw quad
    gl->glBindVertexArray(m_quadVAO);
    gl->glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    gl->glBindVertexArray(0);

    // Unbind extra texture units
    if (blendMode != 0 && m_ppTexture) {
        gl->glActiveTexture(GL_TEXTURE3);
        gl->glBindTexture(GL_TEXTURE_2D, 0);
    }
    if (colorFormat >= 1) {
        gl->glActiveTexture(GL_TEXTURE2);
        gl->glBindTexture(GL_TEXTURE_2D, 0);
        gl->glActiveTexture(GL_TEXTURE1);
        gl->glBindTexture(GL_TEXTURE_2D, 0);
    }
    gl->glActiveTexture(GL_TEXTURE0);

    m_layerShader->release();
}

void Compositor::renderFullscreenQuad(uint32_t textureId, float opacity) {
    if (!textureId) return;

    auto* gl = m_glContext->extraFunctions();

    m_layerShader->bind();

    // Identity transform
    m_layerShader->setUniformValue("uTransform", QMatrix4x4());
    m_layerShader->setUniformValue("uOpacity", opacity);
    m_layerShader->setUniformValue("uBlendMode", 0);  // Normal
    m_layerShader->setUniformValue("uHasBackBuffer", false);  // No blend mode compositing
    m_layerShader->setUniformValue("uTintColor", QVector4D(1, 1, 1, 1));
    m_layerShader->setUniformValue("uCrop", QVector4D(0, 0, 0, 0));
    m_layerShader->setUniformValue("uColorFormat", 0);  // Already converted RGBA

    gl->glActiveTexture(GL_TEXTURE0);
    gl->glBindTexture(GL_TEXTURE_2D, textureId);
    m_layerShader->setUniformValue("uTexture", 0);

    gl->glBindVertexArray(m_quadVAO);
    gl->glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    gl->glBindVertexArray(0);

    m_layerShader->release();
}

} // namespace compositing
