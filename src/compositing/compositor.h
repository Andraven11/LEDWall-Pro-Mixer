#pragma once

#include <QObject>
#include <QSize>
#include <QColor>
#include <QMutex>

#include <memory>
#include <vector>
#include <map>
#include <cstdint>

#include "transition.h"   // TransitionType enum for blend()

class QOpenGLContext;
class QOpenGLFramebufferObject;
class QOpenGLShaderProgram;
class QOffscreenSurface;

namespace video { class InputSource; struct VideoFrame; }
namespace ai { class AIProcessor; }
namespace effects { class Effect; class EffectChain; class LUTEffect; }

namespace compositing {

class Layer;
class Scene;
class HDRPipeline;

/**
 * @brief Result of a single compositing pass.
 *
 * Contains the OpenGL texture ID of the composited frame, plus metadata.
 * The texture is owned by the Compositor and valid until the next compose() call
 * or until the Compositor is destroyed.
 */
struct CompositeFrame {
    uint32_t textureId   = 0;     ///< OpenGL texture name (GL_TEXTURE_2D)
    int      width       = 0;     ///< Texture width in pixels
    int      height      = 0;     ///< Texture height in pixels
    double   timestamp   = 0.0;   ///< PTS of the most recent layer frame
    int      layerCount  = 0;     ///< Number of layers composited
    bool     valid       = false; ///< Whether this frame has content
};

/**
 * @brief GPU-based compositing pipeline.
 *
 * Takes a Scene (collection of layers), fetches the latest frame from each
 * layer's InputSource, uploads to GPU textures, and composites them in z-order
 * using blend modes — all in a single off-screen FBO pass.
 *
 * Design:
 * - Owns its own OpenGL context (shared with the main context)
 * - Performs all GPU work on the thread that calls compose()
 * - Output is an OpenGL texture that can be:
 *   (a) delivered to FullscreenOutputWindow (texture sharing)
 *   (b) read back to QImage for preview (glReadPixels)
 *   (c) sent to the encoder for recording
 *
 * The Compositor does NOT own Scenes or InputSources — those are managed by
 * SceneManager and InputManager respectively.
 *
 * Usage:
 *   compositor->initialize(mainContext);
 *   compositor->setOutputSize(1920, 1080);
 *   // ... in render loop:
 *   CompositeFrame frame = compositor->compose(scene);
 *   outputWindow->displayTexture(frame.textureId);
 */
class Compositor : public QObject {
    Q_OBJECT

public:
    explicit Compositor(QObject* parent = nullptr);
    ~Compositor() override;

    /// Initialize OpenGL resources. Must be called from the main GL thread.
    /// @param shareContext  the application's main OpenGL context for texture sharing
    bool initialize(QOpenGLContext* shareContext = nullptr);

    /// Release all GPU resources. Safe to call multiple times.
    void shutdown();

    [[nodiscard]] bool isInitialized() const noexcept { return m_initialized; }

    /// Runtime-detected OpenGL version (e.g. 4, 6 for GL 4.6).
    [[nodiscard]] int glVersionMajor() const noexcept { return m_glVersionMajor; }
    [[nodiscard]] int glVersionMinor() const noexcept { return m_glVersionMinor; }

    /// True if the GPU supports compute shaders (OpenGL 4.3+).
    [[nodiscard]] bool hasComputeShaders() const noexcept { return m_hasComputeShaders; }

    // ── Configuration ────────────────────────────────────────────
    /// Set the output resolution for compositing.
    void setOutputSize(int width, int height);
    void setOutputSize(const QSize& size) { setOutputSize(size.width(), size.height()); }

    [[nodiscard]] QSize outputSize() const noexcept { return m_outputSize; }

    /// Set the background clear color.
    void setClearColor(const QColor& color);

    /// Set master output opacity (0.0 = black, 1.0 = full). Used by FTB (Fade to Black).
    void setMasterOpacity(float opacity);
    [[nodiscard]] float masterOpacity() const noexcept { return m_masterOpacity; }

    // ── AI Processing ────────────────────────────────────────────
    /// Assign the AI processor for optional per-frame post-processing.
    void setAIProcessor(ai::AIProcessor* processor);

    /// Assign the HDR pipeline for 10-bit / HDR-aware FBO creation.
    void setHDRPipeline(HDRPipeline* hdr);

    /// Apply AI post-processing to a composited frame (readback → AI → reupload).
    /// Returns the processed texture ID, or the original if AI is not active.
    QImage applyAIPostProcess(const QImage& frame, const QString& modelId,
                              float strength = 1.0f);

    // ── Compositing ──────────────────────────────────────────────
    /**
     * @brief Composite all visible layers from the given scene.
     *
     * Fetches the latest frame from each visible layer's InputSource,
     * uploads to textures, and renders them in z-order with blend modes.
     *
     * @param scene  the Scene to composite
     * @return       the composited frame (texture on GPU)
     */
    CompositeFrame compose(Scene* scene);

    /**
     * @brief Composite to the alternate FBO (for transition dual-compose).
     *
     * Identical to compose(), but renders into FBO B instead of A.
     * This avoids the single-FBO overwrite bug during transitions where
     * compose(pgm) and compose(pvw) would both write to the same texture.
     *
     * @param scene  the Scene to composite
     * @return       the composited frame (texture B on GPU)
     */
    CompositeFrame composeToAlternate(Scene* scene);

    /**
     * @brief Blend two CompositeFrames together (used during transitions).
     *
     * @param a          source frame A (e.g. outgoing scene)
     * @param b          source frame B (e.g. incoming scene)
     * @param progress   blend factor [0,1] — 0 = full A, 1 = full B
     * @param type       geometric transition type (Dissolve, WipeLeft, etc.)
     * @param softEdge   wipe edge softness [0.001, 0.1] (default 0.02)
     * @return           blended frame
     */
    CompositeFrame blend(const CompositeFrame& a, const CompositeFrame& b,
                         float progress, TransitionType type = TransitionType::Dissolve,
                         float softEdge = 0.02f);

    /// Read the last composited frame back to CPU as QImage.
    /// Expensive — use only for preview thumbnails, not per-frame.
    /// @note Thread constraint: must be called from the same thread that calls compose(),
    ///       or externally serialised; m_contextActive is read without synchronisation.
    [[nodiscard]] QImage readback() const;

    /// Get the OpenGL texture ID of the last composited frame.
    [[nodiscard]] uint32_t lastTextureId() const noexcept { return m_compositeFrame.textureId; }

    // ── Keyer overlay compositing ─────────────────────────────────
    /**
     * @brief Composite additional layers (USK/DSK) onto an existing FBO.
     *
     * Renders the given layers on top of the specified FBO without clearing it.
     * Used by MixBus to overlay Upstream/Downstream Keyer layers onto the
     * Program output at different stages of the render pipeline.
     *
     * @param frame     the existing composited frame whose FBO will be rendered into
     * @param layers    ordered list of keyer layers to render (bottom to top)
     */
    void composeLayers(const CompositeFrame& frame, const std::vector<Layer*>& layers);

    // ── Single-context render batching ────────────────────────────
    /// Activate the GL context for a batch of compose/blend calls.
    /// Call once before the first compose() in a render tick.
    /// Paired with endFrame() to release the context.
    /// Also advances the PBO ring index so all uploads within the frame share one PBO.
    void beginFrame();

    /// Release the GL context after all compose/blend calls are done.
    void endFrame();

    // ── Metrics ──────────────────────────────────────────────────
    /// Time (ms) taken by the last compose() call.
    [[nodiscard]] double lastComposeTimeMs() const noexcept { return m_lastComposeTimeMs; }

    /// Total frames composited since initialization.
    [[nodiscard]] int64_t totalFramesComposited() const noexcept { return m_totalFrames; }

signals:
    void compositeReady(uint32_t textureId, int width, int height);
    void outputSizeChanged(int width, int height);

private:
    // ── OpenGL resource management ───────────────────────────────
    bool initializeGL();
    void destroyGL();
    bool createFBO(int width, int height);
    void destroyFBO();
    bool compileShaders();

    /// Internal compose implementation that renders into the specified FBO/texture.
    CompositeFrame composeInternal(Scene* scene, uint32_t fbo, uint32_t texture);

    // ── Per-layer operations ─────────────────────────────────────
    /// Upload a VideoFrame (CPU data) to an OpenGL texture.
    /// Returns the texture ID, or 0 on failure.
    uint32_t uploadFrameToTexture(const video::VideoFrame& frame, int layerIndex);

    /// Render a single layer quad with transform + blend mode + opacity.
    void renderLayer(int layerIndex, const Layer* layer);

    /// Render a fullscreen quad with texture (for blend/transition pass).
    void renderFullscreenQuad(uint32_t textureId, float opacity = 1.0f);

    /// Apply layer's effect chain via ping-pong FBO passes.
    /// Returns the final texture ID after all effect passes.
    uint32_t applyEffectChain(effects::EffectChain* chain, uint32_t inputTexture,
                              int width, int height);

    /// Get or compile an effect's shader program (cached by shader source hash).
    QOpenGLShaderProgram* getEffectShader(effects::Effect* effect);

    /// Upload LUT 3D texture data for a LUTEffect.
    void uploadLUTTexture(effects::LUTEffect* lutEffect);

    // ── State ────────────────────────────────────────────────────
    bool                                      m_initialized = false;
    QSize                                     m_outputSize{1920, 1080};
    QColor                                    m_clearColor{Qt::black};
    float                                     m_masterOpacity = 1.0f;

    // OpenGL context (owned — shared with main app context)
    std::unique_ptr<QOpenGLContext>            m_glContext;
    std::unique_ptr<QOffscreenSurface>         m_surface;

    // FBO for off-screen compositing (primary — FBO A)
    uint32_t                                  m_fbo = 0;
    uint32_t                                  m_compositeTexture = 0;  ///< Color attachment A
    uint32_t                                  m_depthRBO = 0;         ///< Depth renderbuffer A

    // Secondary compositing FBO (FBO B — for dual-compose during transitions)
    uint32_t                                  m_fboB = 0;
    uint32_t                                  m_compositeTextureB = 0; ///< Color attachment B
    uint32_t                                  m_depthRBO_B = 0;       ///< Depth renderbuffer B

    // Tertiary FBO for transition blending
    uint32_t                                  m_blendFBO = 0;
    uint32_t                                  m_blendTexture = 0;

    // Ping-pong FBO for non-Normal blend modes.
    // Receives a fast glBlitFramebuffer copy of the compositing FBO before each
    // non-Normal layer, eliminating the former glCopyTexSubImage2D pipeline stall.
    uint32_t                                  m_ppFBO = 0;
    uint32_t                                  m_ppTexture = 0;

    // ── Effect processing FBOs (ping-pong pair for multi-pass effects) ──
    uint32_t                                  m_effectFBO_A = 0;
    uint32_t                                  m_effectTexture_A = 0;
    uint32_t                                  m_effectFBO_B = 0;
    uint32_t                                  m_effectTexture_B = 0;

    // Compiled effect shader cache (keyed by shader source hash)
    std::map<size_t, std::unique_ptr<QOpenGLShaderProgram>> m_effectShaderCache;

    // LUT 3D texture cache (keyed by effect ID)
    std::map<QString, uint32_t>               m_lutTextureCache;

    // Shader programs
    std::unique_ptr<QOpenGLShaderProgram>      m_layerShader;     ///< Per-layer compositing
    std::unique_ptr<QOpenGLShaderProgram>      m_blendShader;     ///< Transition blend

    // Fullscreen quad geometry
    uint32_t                                  m_quadVAO = 0;
    uint32_t                                  m_quadVBO = 0;

    // Per-layer texture cache (reused across frames)
    static constexpr int kMaxLayerTextures = 32;
    uint32_t                                  m_layerTextures[kMaxLayerTextures] = {};
    uint32_t                                  m_yuvTextureU[kMaxLayerTextures] = {};  ///< U plane (planar) or UV plane (NV12)
    uint32_t                                  m_yuvTextureV[kMaxLayerTextures] = {};  ///< V plane (planar only)
    int                                       m_layerTextureCount = 0;
    struct TexDims { int w = 0; int h = 0; uint32_t internalFmt = 0; };
    TexDims                                   m_layerTexDims[kMaxLayerTextures] = {};
    TexDims                                   m_yuvTexDimsU[kMaxLayerTextures] = {};
    TexDims                                   m_yuvTexDimsV[kMaxLayerTextures] = {};

    /// Per-layer color format: 0=RGBA/RGB, 1=YUV planar, 2=NV12/P010
    int                                       m_layerColorFormat[kMaxLayerTextures] = {};

    // PBO ring for async CPU→GPU texture uploads
    static constexpr int kPBORingSize = 3;
    uint32_t                                  m_pboRing[kPBORingSize] = {};
    int                                       m_pboIndex = 0;      ///< Advances once per frame (beginFrame)
    size_t                                    m_pboCapacity[kPBORingSize] = {}; ///< Per-PBO allocation size (bytes)

    // Dedicated 1×1 black texture for FTB overlay (avoids reusing m_ppTexture)
    uint32_t                                  m_blackTexture = 0;

    // Single-context render mode (beginFrame/endFrame)
    bool                                      m_contextActive = false;

    // Last composited frame
    CompositeFrame                            m_compositeFrame;

    // Metrics
    double                                    m_lastComposeTimeMs = 0.0;
    int64_t                                   m_totalFrames = 0;

    // GL capabilities (detected at init)
    int                                       m_glVersionMajor = 0;
    int                                       m_glVersionMinor = 0;
    bool                                      m_hasComputeShaders = false;

    // AI processor (non-owning)
    ai::AIProcessor*                          m_aiProcessor = nullptr;

    // HDR pipeline (non-owning) — provides FBO format selection
    HDRPipeline*                              m_hdrPipeline = nullptr;
};

} // namespace compositing
