#include "compositing/hdr_pipeline.h"

#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QOpenGLExtraFunctions>
#include <QOpenGLShaderProgram>
#include <QDebug>

// OpenGL constants (avoid including gl.h directly)
#ifndef GL_RGBA8
#define GL_RGBA8 0x8058
#endif
#ifndef GL_RGBA16F
#define GL_RGBA16F 0x881A
#endif
#ifndef GL_UNSIGNED_BYTE
#define GL_UNSIGNED_BYTE 0x1401
#endif
#ifndef GL_HALF_FLOAT
#define GL_HALF_FLOAT 0x140B
#endif
#ifndef GL_TEXTURE_2D
#define GL_TEXTURE_2D 0x0DE1
#endif
#ifndef GL_TEXTURE0
#define GL_TEXTURE0 0x84C0
#endif
#ifndef GL_TRIANGLES
#define GL_TRIANGLES 0x0004
#endif

namespace compositing {

HDRPipeline::HDRPipeline(QObject* parent)
    : QObject(parent)
{
}

HDRPipeline::~HDRPipeline()
{
    shutdownShaders();
}

// ── Configuration ────────────────────────────────────────────────

void HDRPipeline::setEnabled(bool enabled)
{
    bool was = m_enabled.exchange(enabled, std::memory_order_relaxed);
    if (was != enabled) {
        emit enabledChanged(enabled);
        emit settingsChanged();
    }
}

void HDRPipeline::setBitDepth(int bits)
{
    m_bitDepth = (bits >= 16) ? 16 : (bits >= 10) ? 10 : 8;
    emit settingsChanged();
}

void HDRPipeline::setTransferFunction(TransferFunction tf)
{
    m_transferFunction = tf;
    emit settingsChanged();
}

void HDRPipeline::setColorGamut(ColorGamut gamut)
{
    m_colorGamut = gamut;
    emit settingsChanged();
}

void HDRPipeline::setMaxLuminance(float nits)
{
    m_maxLuminance = std::clamp(nits, 100.0f, 10000.0f);
    emit settingsChanged();
}

void HDRPipeline::setPaperWhite(float nits)
{
    m_paperWhite = std::clamp(nits, 80.0f, 500.0f);
    emit settingsChanged();
}

// ── GL Format Queries ────────────────────────────────────────────

uint32_t HDRPipeline::fboInternalFormat() const
{
    if (m_enabled.load(std::memory_order_relaxed) && m_bitDepth >= 10)
        return GL_RGBA16F;
    return GL_RGBA8;
}

uint32_t HDRPipeline::fboDataType() const
{
    if (m_enabled.load(std::memory_order_relaxed) && m_bitDepth >= 10)
        return GL_HALF_FLOAT;
    return GL_UNSIGNED_BYTE;
}

int HDRPipeline::bytesPerPixel() const
{
    if (m_enabled.load(std::memory_order_relaxed) && m_bitDepth >= 10)
        return 8;  // 4 channels × 2 bytes (half float)
    return 4;      // 4 channels × 1 byte (RGBA8)
}

// ── Shader Integration ───────────────────────────────────────────

static const char* tonemapVertexShader = R"(
#version 330 core

layout (location = 0) in vec2 aPos;
layout (location = 1) in vec2 aTexCoord;

out vec2 vTexCoord;

void main() {
    gl_Position = vec4(aPos, 0.0, 1.0);
    vTexCoord = aTexCoord;
}
)";

static const char* tonemapFragmentShader = R"(
#version 330 core

in vec2 vTexCoord;
out vec4 fragColor;

uniform sampler2D hdrTexture;
uniform float maxLuminance;   // nits
uniform float paperWhite;     // nits
uniform int transferFunc;     // 0=PQ, 1=HLG, 2=Linear, 3=sRGB

// ── PQ EOTF (ST 2084) ──────────────────────────────────────────
// Converts PQ-encoded [0,1] to linear light [0, maxLuminance/10000]
vec3 pq_eotf(vec3 pq) {
    const float m1 = 0.1593017578125;
    const float m2 = 78.84375;
    const float c1 = 0.8359375;
    const float c2 = 18.8515625;
    const float c3 = 18.6875;

    vec3 Np = pow(max(pq, vec3(0.0)), vec3(1.0 / m2));
    vec3 L = pow(max(Np - c1, vec3(0.0)) / (c2 - c3 * Np), vec3(1.0 / m1));
    return L * 10000.0; // absolute luminance in nits
}

// ── PQ Inverse EOTF (OETF for encoding) ────────────────────────
vec3 pq_oetf(vec3 L) {
    const float m1 = 0.1593017578125;
    const float m2 = 78.84375;
    const float c1 = 0.8359375;
    const float c2 = 18.8515625;
    const float c3 = 18.6875;

    vec3 Lp = pow(max(L / 10000.0, vec3(0.0)), vec3(m1));
    return pow((c1 + c2 * Lp) / (1.0 + c3 * Lp), vec3(m2));
}

// ── HLG OETF ────────────────────────────────────────────────────
vec3 hlg_oetf(vec3 L) {
    const float a = 0.17883277;
    const float b = 0.28466892;
    const float c = 0.55991073;

    vec3 result;
    result.r = (L.r <= 1.0/12.0) ? sqrt(3.0 * L.r) : a * log(12.0 * L.r - b) + c;
    result.g = (L.g <= 1.0/12.0) ? sqrt(3.0 * L.g) : a * log(12.0 * L.g - b) + c;
    result.b = (L.b <= 1.0/12.0) ? sqrt(3.0 * L.b) : a * log(12.0 * L.b - b) + c;
    return result;
}

// ── BT.709 ↔ BT.2020 color space matrices ──────────────────────
const mat3 BT709_TO_BT2020 = mat3(
    0.6274,  0.0691,  0.0164,
    0.3293,  0.9195,  0.0880,
    0.0433,  0.0114,  0.8956
);

const mat3 BT2020_TO_BT709 = mat3(
     1.6605, -0.1246, -0.0182,
    -0.5877,  1.1330, -0.1006,
    -0.0728, -0.0084,  1.1187
);

// ── Tone mapping (Reinhard extended with luminance) ─────────────
vec3 reinhardTonemap(vec3 hdr, float maxL, float paperWhiteNits) {
    // Convert to luminance
    float luma = dot(hdr, vec3(0.2126, 0.7152, 0.0722));
    if (luma < 1e-6) return vec3(0.0);

    // Scale relative to paper white
    float scaledLuma = luma / paperWhiteNits;
    float maxScaled = maxL / paperWhiteNits;

    // Reinhard extended
    float mappedLuma = (scaledLuma * (1.0 + scaledLuma / (maxScaled * maxScaled)))
                     / (1.0 + scaledLuma);

    // Preserve hue
    vec3 result = hdr * (mappedLuma / luma);

    // sRGB gamma
    result = pow(max(result / paperWhiteNits, vec3(0.0)), vec3(1.0 / 2.2));

    return clamp(result, 0.0, 1.0);
}

void main() {
    vec4 hdrColor = texture(hdrTexture, vTexCoord);

    vec3 color;

    if (transferFunc == 0) {
        // PQ → linear luminance → tone map → sRGB
        vec3 linear = pq_eotf(hdrColor.rgb);
        // BT.2020 → BT.709
        linear = BT2020_TO_BT709 * linear;
        color = reinhardTonemap(linear, maxLuminance, paperWhite);
    } else if (transferFunc == 1) {
        // HLG → linear → tone map
        // Simplified: assume scene-referred
        vec3 linear = pow(hdrColor.rgb, vec3(2.2)) * maxLuminance;
        linear = BT2020_TO_BT709 * linear;
        color = reinhardTonemap(linear, maxLuminance, paperWhite);
    } else if (transferFunc == 2) {
        // Linear → tone map
        color = reinhardTonemap(hdrColor.rgb * maxLuminance, maxLuminance, paperWhite);
    } else {
        // Already SDR sRGB — passthrough
        color = hdrColor.rgb;
    }

    fragColor = vec4(color, hdrColor.a);
}
)";

bool HDRPipeline::initializeShaders(QOpenGLContext* context)
{
    if (m_shadersInitialized || !context)
        return m_shadersInitialized;

    m_tonemapShader = std::make_unique<QOpenGLShaderProgram>();
    if (!m_tonemapShader->addShaderFromSourceCode(QOpenGLShader::Vertex, tonemapVertexShader)) {
        qWarning() << "[HDR] Failed to compile tonemap vertex shader:" << m_tonemapShader->log();
        m_tonemapShader.reset();
        return false;
    }
    if (!m_tonemapShader->addShaderFromSourceCode(QOpenGLShader::Fragment, tonemapFragmentShader)) {
        qWarning() << "[HDR] Failed to compile tonemap fragment shader:" << m_tonemapShader->log();
        m_tonemapShader.reset();
        return false;
    }
    if (!m_tonemapShader->link()) {
        qWarning() << "[HDR] Failed to link tonemap shader:" << m_tonemapShader->log();
        m_tonemapShader.reset();
        return false;
    }

    m_shadersInitialized = true;
    qDebug() << "[HDR] Tone-mapping shaders compiled successfully";
    return true;
}

void HDRPipeline::shutdownShaders()
{
    m_tonemapShader.reset();
    m_shadersInitialized = false;
}

void HDRPipeline::tonemap(uint32_t hdrTextureId, uint32_t quadVAO)
{
    if (!m_tonemapShader || !m_shadersInitialized)
        return;

    auto* gl = QOpenGLContext::currentContext()->extraFunctions();

    m_tonemapShader->bind();
    m_tonemapShader->setUniformValue("hdrTexture", 0);
    m_tonemapShader->setUniformValue("maxLuminance", m_maxLuminance);
    m_tonemapShader->setUniformValue("paperWhite", m_paperWhite);
    m_tonemapShader->setUniformValue("transferFunc", static_cast<int>(m_transferFunction));

    gl->glActiveTexture(GL_TEXTURE0);
    gl->glBindTexture(GL_TEXTURE_2D, hdrTextureId);

    gl->glBindVertexArray(quadVAO);
    gl->glDrawArrays(GL_TRIANGLES, 0, 6);
    gl->glBindVertexArray(0);

    m_tonemapShader->release();
}

QString HDRPipeline::shaderDefines() const
{
    QString defines;
    if (m_enabled.load(std::memory_order_relaxed)) {
        defines += "#define HDR_ENABLED 1\n";
        defines += QString("#define HDR_MAX_LUMINANCE %1\n").arg(m_maxLuminance);
        defines += QString("#define HDR_PAPER_WHITE %1\n").arg(m_paperWhite);

        switch (m_transferFunction) {
        case TransferFunction::PQ:
            defines += "#define HDR_TRANSFER_PQ 1\n";
            break;
        case TransferFunction::HLG:
            defines += "#define HDR_TRANSFER_HLG 1\n";
            break;
        case TransferFunction::Linear:
            defines += "#define HDR_TRANSFER_LINEAR 1\n";
            break;
        default:
            break;
        }

        if (m_colorGamut == ColorGamut::BT2020) {
            defines += "#define HDR_GAMUT_BT2020 1\n";
        } else if (m_colorGamut == ColorGamut::DCI_P3) {
            defines += "#define HDR_GAMUT_P3 1\n";
        }
    }
    return defines;
}

// ── Serialization ────────────────────────────────────────────────

QJsonObject HDRPipeline::toJson() const
{
    QJsonObject obj;
    obj["enabled"] = m_enabled.load(std::memory_order_relaxed);
    obj["bitDepth"] = m_bitDepth;
    obj["transferFunction"] = static_cast<int>(m_transferFunction);
    obj["colorGamut"] = static_cast<int>(m_colorGamut);
    obj["maxLuminance"] = static_cast<double>(m_maxLuminance);
    obj["paperWhite"] = static_cast<double>(m_paperWhite);
    return obj;
}

void HDRPipeline::fromJson(const QJsonObject& obj)
{
    m_enabled.store(obj.value("enabled").toBool(false), std::memory_order_relaxed);
    setBitDepth(obj.value("bitDepth").toInt(8));
    setTransferFunction(static_cast<TransferFunction>(obj.value("transferFunction").toInt(3)));
    setColorGamut(static_cast<ColorGamut>(obj.value("colorGamut").toInt(0)));
    setMaxLuminance(static_cast<float>(obj.value("maxLuminance").toDouble(1000.0)));
    setPaperWhite(static_cast<float>(obj.value("paperWhite").toDouble(203.0)));
}

} // namespace compositing
