#pragma once

#include <QOpenGLWidget>
#include <QOpenGLExtraFunctions>
#include <QElapsedTimer>
#include <QTimer>
#include <QString>
#include <QMutex>

#include <memory>
#include <atomic>

#include "video/video_frame.h"

namespace gpu { class ShaderManager; }

namespace video { class VideoDecoder; }

namespace ui {

/**
 * @brief OpenGL-accelerated video viewport with GPU-based YUV→RGB conversion.
 *
 * Renders decoded VideoFrame data using OpenGL textures and shaders.
 * Supports YUV420P, NV12, and RGB/RGBA pixel formats.
 *
 * Frame timing is driven by a high-resolution timer that matches the
 * stream's frame rate. Frames are uploaded to GPU textures each tick.
 */
class VideoViewport : public QOpenGLWidget, protected QOpenGLExtraFunctions {
    Q_OBJECT

public:
    explicit VideoViewport(QWidget* parent = nullptr);
    ~VideoViewport() override;

    /// Assign a decoder whose frames will be rendered. Can be changed at runtime.
    void setDecoder(video::VideoDecoder* decoder);

    /// Start / stop the render timer (playback)
    void startPlayback();
    void stopPlayback();
    void pausePlayback();

    /// Seek the underlying decoder to the given second
    void seekTo(double seconds);

    /// Current playback position in seconds
    [[nodiscard]] double currentPositionSec() const noexcept { return m_currentPts; }

    /// FPS actually achieved for rendering
    [[nodiscard]] double measuredFps() const noexcept { return m_measuredFps; }

    /// Whether a frame has been displayed at least once
    [[nodiscard]] bool hasFrame() const noexcept { return m_hasFrame; }

signals:
    void positionChanged(double seconds);
    void playbackFinished();
    void fpsUpdated(double fps);

protected:
    // QOpenGLWidget overrides
    void initializeGL() override;
    void resizeGL(int w, int h) override;
    void paintGL() override;

private slots:
    void onRenderTick();

private:
    void createQuadVAO();
    void ensureTextures(int width, int height, video::PixelFormat fmt);
    void uploadFrame(const video::VideoFrame& frame);
    void renderFrame();
    void destroyGLResources();

    // ── OpenGL resources ──────────────────────────────────────────
    GLuint m_vao = 0;
    GLuint m_vbo = 0;

    // Texture IDs for up to 3 planes (Y, U, V or Y, UV)
    GLuint m_textures[3]{};
    int    m_texCount = 0;

    // ── Shader manager (borrowed, owned by GPUManager) ────────────
    gpu::ShaderManager* m_shaderManager = nullptr;
    std::unique_ptr<gpu::ShaderManager> m_ownedShaderManager; // fallback

    // ── Video state ──────────────────────────────────────────────
    video::VideoDecoder* m_decoder = nullptr;

    QTimer   m_renderTimer;
    QElapsedTimer m_fpsTimer;

    int    m_frameWidth   = 0;
    int    m_frameHeight  = 0;
    video::PixelFormat m_frameFormat = video::PixelFormat::Unknown;

    double m_currentPts    = 0.0;
    double m_measuredFps   = 0.0;
    int    m_frameCounter  = 0;
    bool   m_hasFrame      = false;
    bool   m_glInitialized = false;

    std::atomic<bool> m_playing{false};
};

} // namespace ui
