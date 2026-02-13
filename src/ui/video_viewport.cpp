#include "ui/video_viewport.h"
#include "gpu/shader_manager.h"
#include "video/video_decoder.h"
#include "core/logger.h"

#include <QOpenGLContext>

namespace ui {

// Full-screen quad: positions (2) + tex coords (2)
static constexpr float kQuadVertices[] = {
    // pos        // uv
    -1.0f,  1.0f,  0.0f, 0.0f,   // top-left
    -1.0f, -1.0f,  0.0f, 1.0f,   // bottom-left
     1.0f,  1.0f,  1.0f, 0.0f,   // top-right
     1.0f, -1.0f,  1.0f, 1.0f,   // bottom-right
};

VideoViewport::VideoViewport(QWidget* parent)
    : QOpenGLWidget(parent) {
    // Render timer drives decode → upload → repaint cycle
    m_renderTimer.setTimerType(Qt::PreciseTimer);
    connect(&m_renderTimer, &QTimer::timeout, this, &VideoViewport::onRenderTick);
}

VideoViewport::~VideoViewport() {
    makeCurrent();
    destroyGLResources();
    doneCurrent();
}

void VideoViewport::setDecoder(video::VideoDecoder* decoder) {
    stopPlayback();
    m_decoder     = decoder;
    m_hasFrame    = false;
    m_currentPts  = 0.0;
    update();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Playback control
// ═══════════════════════════════════════════════════════════════════════════════

void VideoViewport::startPlayback() {
    if (!m_decoder || !m_decoder->isOpen()) return;

    double fps = m_decoder->streamInfo().fps;
    if (fps <= 0) fps = 30.0;

    int intervalMs = static_cast<int>(1000.0 / fps);
    m_renderTimer.setInterval(intervalMs);
    m_renderTimer.start();
    m_playing = true;
    m_decoder->resume();

    m_fpsTimer.start();
    m_frameCounter = 0;

    core::Logger::info(QStringLiteral("Playback started — target %1 fps (timer %2ms)")
        .arg(fps, 0, 'f', 1).arg(intervalMs));
}

void VideoViewport::stopPlayback() {
    m_renderTimer.stop();
    m_playing = false;
    if (m_decoder) m_decoder->pause();
}

void VideoViewport::pausePlayback() {
    if (m_playing) {
        stopPlayback();
    } else if (m_decoder && m_decoder->isOpen()) {
        startPlayback();
    }
}

void VideoViewport::seekTo(double seconds) {
    if (!m_decoder) return;
    m_decoder->seekToTimestamp(seconds);

    // Decode one frame to show the seek target
    auto frame = m_decoder->decodeNextFrame();
    if (frame.isValid()) {
        makeCurrent();
        ensureTextures(frame.width, frame.height, frame.format);
        uploadFrame(frame);
        doneCurrent();

        m_currentPts = frame.ptsSec;
        m_hasFrame   = true;
        update();
        emit positionChanged(m_currentPts);
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  OpenGL lifecycle
// ═══════════════════════════════════════════════════════════════════════════════

void VideoViewport::initializeGL() {
    initializeOpenGLFunctions();

    glClearColor(0.05f, 0.05f, 0.05f, 1.0f);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);

    createQuadVAO();

    // Set up shader manager (fallback: own one if GPUManager didn't provide)
    if (!m_shaderManager) {
        m_ownedShaderManager = std::make_unique<gpu::ShaderManager>();
        m_shaderManager = m_ownedShaderManager.get();
    }

    // Compile built-in shaders for YUV conversion
    m_shaderManager->loadFromSource(
        QStringLiteral("yuv420"),
        gpu::ShaderManager::passthroughVertexSource(),
        gpu::ShaderManager::yuv420FragmentSource());

    m_shaderManager->loadFromSource(
        QStringLiteral("nv12"),
        gpu::ShaderManager::passthroughVertexSource(),
        gpu::ShaderManager::nv12FragmentSource());

    // Simple passthrough for RGBA textures
    const QString rgbaFrag = QStringLiteral(R"glsl(
        #version 330 core
        in vec2 vTexCoord;
        out vec4 FragColor;
        uniform sampler2D texRGBA;
        void main() {
            FragColor = texture(texRGBA, vTexCoord);
        }
    )glsl");

    m_shaderManager->loadFromSource(
        QStringLiteral("rgba"),
        gpu::ShaderManager::passthroughVertexSource(),
        rgbaFrag);

    m_glInitialized = true;
    core::Logger::info("VideoViewport GL initialized");
}

void VideoViewport::resizeGL(int w, int h) {
    glViewport(0, 0, w, h);
}

void VideoViewport::paintGL() {
    glClear(GL_COLOR_BUFFER_BIT);

    if (m_hasFrame && m_texCount > 0) {
        renderFrame();
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Render tick — called by QTimer at stream FPS
// ═══════════════════════════════════════════════════════════════════════════════

void VideoViewport::onRenderTick() {
    if (!m_decoder || !m_playing) return;

    auto frame = m_decoder->decodeNextFrame();
    if (!frame.isValid()) {
        // End of stream or paused
        if (m_decoder->state() == video::DecoderState::EndOfStream) {
            stopPlayback();
            emit playbackFinished();
        }
        return;
    }

    makeCurrent();
    ensureTextures(frame.width, frame.height, frame.format);
    uploadFrame(frame);
    doneCurrent();

    m_currentPts = frame.ptsSec;
    m_hasFrame   = true;

    // Measure actual FPS
    m_frameCounter++;
    qint64 elapsed = m_fpsTimer.elapsed();
    if (elapsed >= 1000) {
        m_measuredFps = static_cast<double>(m_frameCounter) * 1000.0 / elapsed;
        m_frameCounter = 0;
        m_fpsTimer.restart();
        emit fpsUpdated(m_measuredFps);
    }

    update();  // Schedule repaint
    emit positionChanged(m_currentPts);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Internal GL helpers
// ═══════════════════════════════════════════════════════════════════════════════

void VideoViewport::createQuadVAO() {
    glGenVertexArrays(1, &m_vao);
    glGenBuffers(1, &m_vbo);

    glBindVertexArray(m_vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(kQuadVertices), kQuadVertices, GL_STATIC_DRAW);

    // attribute 0: position (vec2)
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), nullptr);
    glEnableVertexAttribArray(0);

    // attribute 1: texcoord (vec2)
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float),
                          reinterpret_cast<void*>(2 * sizeof(float)));
    glEnableVertexAttribArray(1);

    glBindVertexArray(0);
}

void VideoViewport::ensureTextures(int width, int height, video::PixelFormat fmt) {
    if (width == m_frameWidth && height == m_frameHeight && fmt == m_frameFormat) {
        return;  // Already allocated
    }

    // Delete old textures
    if (m_texCount > 0) {
        glDeleteTextures(m_texCount, m_textures);
        m_texCount = 0;
    }

    m_frameWidth  = width;
    m_frameHeight = height;
    m_frameFormat = fmt;

    auto allocTex = [this](int idx, int w, int h, GLenum internalFmt, GLenum dataFmt) {
        glGenTextures(1, &m_textures[idx]);
        glBindTexture(GL_TEXTURE_2D, m_textures[idx]);
        glTexImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(internalFmt),
                     w, h, 0, dataFmt, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    };

    switch (fmt) {
        case video::PixelFormat::YUV420P:
        case video::PixelFormat::YUV422P:
        case video::PixelFormat::YUV444P: {
            int chromaW = width,  chromaH = height;
            if (fmt == video::PixelFormat::YUV420P) { chromaW /= 2; chromaH /= 2; }
            else if (fmt == video::PixelFormat::YUV422P) { chromaW /= 2; }

            allocTex(0, width,  height,  GL_R8, GL_RED);  // Y
            allocTex(1, chromaW, chromaH, GL_R8, GL_RED);  // U
            allocTex(2, chromaW, chromaH, GL_R8, GL_RED);  // V
            m_texCount = 3;
            break;
        }
        case video::PixelFormat::NV12: {
            allocTex(0, width,      height,      GL_R8,  GL_RED);  // Y
            allocTex(1, width / 2,  height / 2,  GL_RG8, GL_RG);  // UV interleaved
            m_texCount = 2;
            break;
        }
        case video::PixelFormat::RGBA32:
        case video::PixelFormat::BGRA32: {
            allocTex(0, width, height, GL_RGBA8, GL_RGBA);
            m_texCount = 1;
            break;
        }
        case video::PixelFormat::RGB24:
        case video::PixelFormat::BGR24: {
            allocTex(0, width, height, GL_RGB8, GL_RGB);
            m_texCount = 1;
            break;
        }
        default:
            core::Logger::warn(QStringLiteral("Unsupported pixel format for texture upload: %1")
                .arg(static_cast<int>(fmt)));
            break;
    }

    core::Logger::info(QStringLiteral("Video textures allocated: %1x%2, %3 planes")
        .arg(width).arg(height).arg(m_texCount));
}

void VideoViewport::uploadFrame(const video::VideoFrame& frame) {
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

    switch (frame.format) {
        case video::PixelFormat::YUV420P:
        case video::PixelFormat::YUV422P:
        case video::PixelFormat::YUV444P: {
            int chromaW = frame.width,  chromaH = frame.height;
            if (frame.format == video::PixelFormat::YUV420P) { chromaW /= 2; chromaH /= 2; }
            else if (frame.format == video::PixelFormat::YUV422P) { chromaW /= 2; }

            // Y plane
            glBindTexture(GL_TEXTURE_2D, m_textures[0]);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, frame.width, frame.height,
                            GL_RED, GL_UNSIGNED_BYTE, frame.data[0]);
            // U plane
            glBindTexture(GL_TEXTURE_2D, m_textures[1]);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, chromaW, chromaH,
                            GL_RED, GL_UNSIGNED_BYTE, frame.data[1]);
            // V plane
            glBindTexture(GL_TEXTURE_2D, m_textures[2]);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, chromaW, chromaH,
                            GL_RED, GL_UNSIGNED_BYTE, frame.data[2]);
            break;
        }
        case video::PixelFormat::NV12: {
            glBindTexture(GL_TEXTURE_2D, m_textures[0]);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, frame.width, frame.height,
                            GL_RED, GL_UNSIGNED_BYTE, frame.data[0]);
            glBindTexture(GL_TEXTURE_2D, m_textures[1]);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, frame.width / 2, frame.height / 2,
                            GL_RG, GL_UNSIGNED_BYTE, frame.data[1]);
            break;
        }
        case video::PixelFormat::RGBA32:
        case video::PixelFormat::BGRA32: {
            GLenum fmt = (frame.format == video::PixelFormat::BGRA32) ? GL_BGRA : GL_RGBA;
            glBindTexture(GL_TEXTURE_2D, m_textures[0]);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, frame.width, frame.height,
                            fmt, GL_UNSIGNED_BYTE, frame.data[0]);
            break;
        }
        case video::PixelFormat::RGB24:
        case video::PixelFormat::BGR24: {
            GLenum fmt = (frame.format == video::PixelFormat::BGR24) ? GL_BGR : GL_RGB;
            glBindTexture(GL_TEXTURE_2D, m_textures[0]);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, frame.width, frame.height,
                            fmt, GL_UNSIGNED_BYTE, frame.data[0]);
            break;
        }
        default:
            break;
    }
}

void VideoViewport::renderFrame() {
    if (!m_shaderManager) return;

    // Select shader based on pixel format
    QString shaderName;
    switch (m_frameFormat) {
        case video::PixelFormat::YUV420P:
        case video::PixelFormat::YUV422P:
        case video::PixelFormat::YUV444P:
            shaderName = QStringLiteral("yuv420");
            break;
        case video::PixelFormat::NV12:
            shaderName = QStringLiteral("nv12");
            break;
        default:
            shaderName = QStringLiteral("rgba");
            break;
    }

    auto* prog = m_shaderManager->program(shaderName);
    if (!prog) return;

    prog->bind();

    // Bind textures
    if (shaderName == QStringLiteral("yuv420")) {
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, m_textures[0]);
        prog->setUniformValue("texY", 0);

        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, m_textures[1]);
        prog->setUniformValue("texU", 1);

        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, m_textures[2]);
        prog->setUniformValue("texV", 2);
    } else if (shaderName == QStringLiteral("nv12")) {
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, m_textures[0]);
        prog->setUniformValue("texY", 0);

        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, m_textures[1]);
        prog->setUniformValue("texUV", 1);
    } else {
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, m_textures[0]);
        prog->setUniformValue("texRGBA", 0);
    }

    // Draw fullscreen quad
    glBindVertexArray(m_vao);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glBindVertexArray(0);

    prog->release();
}

void VideoViewport::destroyGLResources() {
    if (m_texCount > 0) {
        glDeleteTextures(m_texCount, m_textures);
        m_texCount = 0;
    }
    if (m_vao) { glDeleteVertexArrays(1, &m_vao); m_vao = 0; }
    if (m_vbo) { glDeleteBuffers(1, &m_vbo); m_vbo = 0; }

    m_ownedShaderManager.reset();
    m_shaderManager = nullptr;
    m_glInitialized = false;
}

} // namespace ui
