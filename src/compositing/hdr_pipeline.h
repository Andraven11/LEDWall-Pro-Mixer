#pragma once

#include <QObject>
#include <QJsonObject>
#include <cstdint>
#include <atomic>

class QOpenGLShaderProgram;
class QOpenGLContext;

namespace compositing {

/**
 * @brief HDR / 10-bit rendering pipeline management.
 *
 * Manages the transition between SDR (GL_RGBA8) and HDR (GL_RGBA16F) rendering:
 *   - FBO format selection based on HDR state
 *   - PQ (ST 2084) transfer function for HDR10 output
 *   - BT.2020 wide color gamut support
 *   - HDR → SDR tone mapping for SDR preview outputs
 *
 * This class does NOT own FBOs — the Compositor still manages those.
 * Instead, it provides:
 *   1. The correct GL internal format to use when creating FBOs
 *   2. Shader subroutines for PQ/HLG EOTF/OETF
 *   3. Tone-mapping shader for SDR preview
 *
 * Usage:
 *   hdr->setEnabled(true);
 *   hdr->setBitDepth(10);
 *   // When creating FBOs:
 *   GLenum format = hdr->fboInternalFormat();  // GL_RGBA16F or GL_RGBA8
 *   // For SDR preview readback:
 *   hdr->tonemap(hdrTexture, sdrFBO);
 */
class HDRPipeline : public QObject {
    Q_OBJECT

public:
    /// Transfer function for HDR output
    enum class TransferFunction : int {
        PQ = 0,       ///< SMPTE ST 2084 (Perceptual Quantizer) — HDR10
        HLG,          ///< Hybrid Log-Gamma (BBC/NHK)
        Linear,       ///< Scene-referred linear light
        SDR_sRGB      ///< Standard sRGB gamma (~2.2)
    };
    Q_ENUM(TransferFunction)

    /// Color space / gamut
    enum class ColorGamut : int {
        BT709 = 0,    ///< Rec. 709 / sRGB (standard)
        BT2020,       ///< Rec. 2020 wide gamut (HDR10, HLG)
        DCI_P3        ///< DCI-P3 (cinema, Apple displays)
    };
    Q_ENUM(ColorGamut)

    explicit HDRPipeline(QObject* parent = nullptr);
    ~HDRPipeline() override;

    // ── Configuration ────────────────────────────────────────────

    /// Enable/disable HDR rendering pipeline
    void setEnabled(bool enabled);
    [[nodiscard]] bool isEnabled() const { return m_enabled.load(std::memory_order_relaxed); }

    /// Set bit depth: 8 (SDR), 10, or 16 (float)
    void setBitDepth(int bits);
    [[nodiscard]] int bitDepth() const { return m_bitDepth; }

    /// Set the transfer function for HDR output
    void setTransferFunction(TransferFunction tf);
    [[nodiscard]] TransferFunction transferFunction() const { return m_transferFunction; }

    /// Set the color gamut
    void setColorGamut(ColorGamut gamut);
    [[nodiscard]] ColorGamut colorGamut() const { return m_colorGamut; }

    /// Maximum luminance in nits (for PQ encoding, default 1000)
    void setMaxLuminance(float nits);
    [[nodiscard]] float maxLuminance() const { return m_maxLuminance; }

    /// Paper white level in nits for tone mapping (default 203)
    void setPaperWhite(float nits);
    [[nodiscard]] float paperWhite() const { return m_paperWhite; }

    // ── GL Format Queries ────────────────────────────────────────

    /// Returns GL_RGBA16F if HDR enabled + bit depth >= 10, else GL_RGBA8
    [[nodiscard]] uint32_t fboInternalFormat() const;

    /// Returns GL_HALF_FLOAT if HDR, else GL_UNSIGNED_BYTE
    [[nodiscard]] uint32_t fboDataType() const;

    /// Returns 4 for RGBA in both cases
    [[nodiscard]] int bytesPerPixel() const;

    // ── Shader Integration ───────────────────────────────────────

    /// Initialize shaders (PQ transfer, tone mapping). Call after GL context is current.
    bool initializeShaders(QOpenGLContext* context);

    /// Release shader resources
    void shutdownShaders();

    /**
     * @brief Tone-map an HDR texture to SDR for preview output.
     *
     * Renders a fullscreen quad with the tone-mapping shader, reading from
     * hdrTextureId and writing to the currently bound FBO.
     *
     * @param hdrTextureId  source HDR texture (GL_RGBA16F)
     * @param quadVAO       fullscreen quad VAO
     */
    void tonemap(uint32_t hdrTextureId, uint32_t quadVAO);

    /// Get GLSL #define block to inject into existing shaders for HDR support
    [[nodiscard]] QString shaderDefines() const;

    // ── Serialization ────────────────────────────────────────────
    [[nodiscard]] QJsonObject toJson() const;
    void fromJson(const QJsonObject& obj);

signals:
    void enabledChanged(bool enabled);
    void settingsChanged();

private:
    std::atomic<bool> m_enabled{false};
    int m_bitDepth{8};
    TransferFunction m_transferFunction{TransferFunction::SDR_sRGB};
    ColorGamut m_colorGamut{ColorGamut::BT709};
    float m_maxLuminance{1000.0f};
    float m_paperWhite{203.0f};

    // Shader programs
    std::unique_ptr<QOpenGLShaderProgram> m_tonemapShader;
    bool m_shadersInitialized{false};
};

} // namespace compositing
