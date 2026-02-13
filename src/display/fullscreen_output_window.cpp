#include "display/fullscreen_output_window.h"
#include "core/logger.h"

#include <QGuiApplication>
#include <QScreen>
#include <QWindow>
#include <QKeyEvent>
#include <QPainter>
#include <QOpenGLPaintDevice>
#include <QOpenGLShaderProgram>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace display {

// ═══════════════════════════════════════════════════════════════════════════════
//  Construction
// ═══════════════════════════════════════════════════════════════════════════════

FullscreenOutputWindow::FullscreenOutputWindow(int slotIndex, QWidget* parent)
    : QOpenGLWidget(parent)
    , m_slotIndex(slotIndex) {
    // ── Low-latency surface format ─────────────────────────────
    QSurfaceFormat fmt = QSurfaceFormat::defaultFormat();
    fmt.setSwapBehavior(QSurfaceFormat::DoubleBuffer);
    fmt.setSwapInterval(m_swapInterval);   // 0 = no VSync (minimum latency)
    // Version/profile inherited from the default format (3.3 Core).
    // No need to override — the shared context already negotiated the
    // highest available version; downgrading here would be pointless.
    setFormat(fmt);

    // Frameless fullscreen — no title bar, no border
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    setAttribute(Qt::WA_DeleteOnClose, false);
    setAttribute(Qt::WA_OpaquePaintEvent);
    setWindowTitle(QStringLiteral("Output %1").arg(slotIndex + 1));

    // Cursor hiding for clean output
    setCursor(Qt::BlankCursor);

    // Identify timer — single shot
    m_identifyTimer.setSingleShot(true);
    connect(&m_identifyTimer, &QTimer::timeout, this, [this]() {
        m_identifying = false;
        m_dirty.store(true, std::memory_order_release);
        update();
    });

    // ── Continuous render timer (output always active) ──────────
    // Runs at 60 Hz by default — ensures output is never stale.
    m_renderTimer.setTimerType(Qt::PreciseTimer);
    m_renderTimer.setInterval(16);   // ~60 fps
    connect(&m_renderTimer, &QTimer::timeout, this, QOverload<>::of(&QOpenGLWidget::update));
    m_renderTimer.start();

    // ── Periodic topmost enforcement (every 2 seconds) ─────────
    // Prevents other windows, notifications, taskbar, or system dialogs
    // from covering the live output. PGM is sacred.
    m_topmostTimer.setTimerType(Qt::CoarseTimer);
    m_topmostTimer.setInterval(2000);
    connect(&m_topmostTimer, &QTimer::timeout, this, &FullscreenOutputWindow::enforceTopmost);
    m_topmostTimer.start();
}

FullscreenOutputWindow::~FullscreenOutputWindow() {
    m_renderTimer.stop();
    m_identifyTimer.stop();
    m_topmostTimer.stop();

    // Explicitly release GL resources while our context is still valid.
    // makeCurrent() ensures the right GL context is bound for deletion.
    makeCurrent();
    destroyBlitResources();
    doneCurrent();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Screen placement
// ═══════════════════════════════════════════════════════════════════════════════

void FullscreenOutputWindow::moveToScreen(QScreen* screen) {
    if (!screen) return;
    m_screen = screen;

    // Position the window exactly on the target screen
    const QRect geo = screen->geometry();
    setGeometry(geo);

    // Force native window creation if not yet created
    if (!windowHandle()) {
        winId();
    }

    // Ensure the window is on the correct screen
    windowHandle()->setScreen(screen);
    setGeometry(geo);  // re-apply after screen assignment

    core::Logger::info(QStringLiteral("Output %1 → screen '%2' (%3×%4 @ %5,%6)")
                           .arg(m_slotIndex + 1)
                           .arg(screen->name())
                           .arg(geo.width()).arg(geo.height())
                           .arg(geo.x()).arg(geo.y()));

    // Immediately enforce topmost so the window is above everything
    enforceTopmost();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Test patterns
// ═══════════════════════════════════════════════════════════════════════════════

void FullscreenOutputWindow::setTestPattern(TestPattern pattern) {
    m_testPattern = pattern;
    m_dirty.store(true, std::memory_order_release);
    update();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Identify overlay
// ═══════════════════════════════════════════════════════════════════════════════

void FullscreenOutputWindow::showIdentify(int durationMs) {
    m_identifying = true;
    m_identifyTimer.start(durationMs);
    m_dirty.store(true, std::memory_order_release);
    update();
    core::Logger::info(QStringLiteral("Identify: Output %1 for %2ms").arg(m_slotIndex + 1).arg(durationMs));
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Output active state
// ═══════════════════════════════════════════════════════════════════════════════

void FullscreenOutputWindow::setOutputActive(bool active) {
    m_active = active;
    if (active && !m_renderTimer.isActive()) {
        m_renderTimer.start();
    } else if (!active) {
        m_renderTimer.stop();
    }
    m_dirty.store(true, std::memory_order_release);
    update();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Performance / latency configuration
// ═══════════════════════════════════════════════════════════════════════════════

void FullscreenOutputWindow::setSwapInterval(int interval) {
    m_swapInterval = interval;
    QSurfaceFormat fmt = format();
    fmt.setSwapInterval(interval);
    setFormat(fmt);
    core::Logger::info(QStringLiteral("Output %1: swap interval = %2 (%3)")
                           .arg(m_slotIndex + 1)
                           .arg(interval)
                           .arg(interval == 0 ? "low latency" : "VSync"));
}

void FullscreenOutputWindow::setRenderRefreshHz(int hz) {
    if (hz <= 0) {
        m_renderTimer.stop();
        core::Logger::info(QStringLiteral("Output %1: render timer disabled (on-demand)")
                               .arg(m_slotIndex + 1));
        return;
    }
    const int intervalMs = qMax(1, 1000 / hz);
    m_renderTimer.setInterval(intervalMs);
    if (!m_renderTimer.isActive() && m_active) {
        m_renderTimer.start();
    }
    core::Logger::info(QStringLiteral("Output %1: render @ %2 Hz (%3 ms)")
                           .arg(m_slotIndex + 1).arg(hz).arg(intervalMs));
}

// ═══════════════════════════════════════════════════════════════════════════════
//  OpenGL
// ═══════════════════════════════════════════════════════════════════════════════

void FullscreenOutputWindow::initializeGL() {
    initializeOpenGLFunctions();
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);

    // Initialize blit resources for program feed rendering
    initBlitResources();

    m_glInitialized = true;
}

void FullscreenOutputWindow::resizeGL(int w, int h) {
    glViewport(0, 0, w, h);
}

void FullscreenOutputWindow::paintGL() {
    if (!m_glInitialized) return;

    // Skip repaint when nothing has changed (static test pattern, idle output).
    // displayTexture() sets m_dirty on every compositor frame, so active program
    // feed still renders at full rate.
    if (!m_dirty.exchange(false, std::memory_order_acq_rel)) return;

    glClear(GL_COLOR_BUFFER_BIT);

    if (!m_active) {
        // Dark screen — output disabled
        return;
    }

    // Priority: program feed > test pattern > black
    const uint32_t texId = m_programTextureId.load(std::memory_order_acquire);
    if (texId != 0 && m_blitResourcesReady) {
        // ── Render program feed (composited frame from MixBus) ───
        drawProgramFeed();
    } else {
        // ── Fallback: test pattern or black ───
        drawTestPattern();
    }

    // Identify overlay on top (always above program feed)
    if (m_identifying) {
        drawIdentifyOverlay();
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Test pattern rendering (uses QPainter over OpenGL for simplicity)
// ═══════════════════════════════════════════════════════════════════════════════

void FullscreenOutputWindow::drawTestPattern() {
    switch (m_testPattern) {
    case TestPattern::ColorBars: drawColorBars();  break;
    case TestPattern::Grid:      drawGrid();       break;
    case TestPattern::Gradient:  drawGradient();   break;
    case TestPattern::SolidRed:  drawSolidColor(QColor(255, 0, 0));   break;
    case TestPattern::SolidGreen:drawSolidColor(QColor(0, 255, 0));   break;
    case TestPattern::SolidBlue: drawSolidColor(QColor(0, 0, 255));   break;
    case TestPattern::SolidWhite:drawSolidColor(QColor(255, 255, 255)); break;
    case TestPattern::None:
    default:
        break;  // black — already cleared
    }
}

void FullscreenOutputWindow::drawColorBars() {
    QOpenGLPaintDevice device(size());
    QPainter painter(&device);
    painter.setRenderHint(QPainter::Antialiasing, false);

    const int w = width();
    const int h = height();

    // SMPTE-style color bars (7 bars: white, yellow, cyan, green, magenta, red, blue)
    static const QColor bars[] = {
        QColor(192, 192, 192),  // White (75%)
        QColor(192, 192, 0),    // Yellow
        QColor(0, 192, 192),    // Cyan
        QColor(0, 192, 0),      // Green
        QColor(192, 0, 192),    // Magenta
        QColor(192, 0, 0),      // Red
        QColor(0, 0, 192)       // Blue
    };

    const int barWidth = w / 7;
    const int topHeight = h * 2 / 3;

    // Top 2/3: main bars
    for (int i = 0; i < 7; ++i) {
        painter.fillRect(i * barWidth, 0, barWidth + 1, topHeight, bars[i]);
    }
    // Fill any remaining pixel on the right
    painter.fillRect(7 * barWidth, 0, w - 7 * barWidth, topHeight, bars[6]);

    // Bottom 1/3: reverse bars (darker), then gray ramp
    const int midHeight = h / 12;
    const int bottomTop = topHeight;

    // Reverse bars section (smaller)
    static const QColor reverseBars[] = {
        QColor(0, 0, 192),    // Blue
        QColor(19, 19, 19),   // Black
        QColor(192, 0, 192),  // Magenta
        QColor(19, 19, 19),   // Black
        QColor(0, 192, 192),  // Cyan
        QColor(19, 19, 19),   // Black
        QColor(192, 192, 192) // White
    };
    for (int i = 0; i < 7; ++i) {
        painter.fillRect(i * barWidth, bottomTop, barWidth + 1, midHeight, reverseBars[i]);
    }

    // Gray ramp at very bottom
    const int rampTop = bottomTop + midHeight;
    const int rampHeight = h - rampTop;
    const int rampSteps = 16;
    const int stepWidth = w / rampSteps;
    for (int i = 0; i < rampSteps; ++i) {
        const int gray = 255 * i / (rampSteps - 1);
        painter.fillRect(i * stepWidth, rampTop, stepWidth + 1, rampHeight, QColor(gray, gray, gray));
    }

    // Resolution text overlay
    painter.setPen(Qt::white);
    painter.setFont(QFont(QStringLiteral("Arial"), 14, QFont::Bold));
    const QString info = QStringLiteral("%1×%2 • Output %3").arg(w).arg(h).arg(m_slotIndex + 1);
    painter.drawText(QRect(0, topHeight - 30, w, 30), Qt::AlignCenter, info);

    painter.end();
}

void FullscreenOutputWindow::drawGrid() {
    QOpenGLPaintDevice device(size());
    QPainter painter(&device);
    painter.setRenderHint(QPainter::Antialiasing, false);

    const int w = width();
    const int h = height();

    // Black background (already cleared)
    // White grid lines every 64 pixels
    painter.setPen(QPen(QColor(60, 60, 60), 1));
    for (int x = 0; x < w; x += 64) painter.drawLine(x, 0, x, h);
    for (int y = 0; y < h; y += 64) painter.drawLine(0, y, w, y);

    // Brighter lines every 256 pixels
    painter.setPen(QPen(QColor(120, 120, 120), 1));
    for (int x = 0; x < w; x += 256) painter.drawLine(x, 0, x, h);
    for (int y = 0; y < h; y += 256) painter.drawLine(0, y, w, y);

    // Center crosshair
    painter.setPen(QPen(QColor(255, 0, 0), 2));
    painter.drawLine(w / 2, 0, w / 2, h);
    painter.drawLine(0, h / 2, w, h / 2);

    // Corner markers
    painter.setPen(QPen(Qt::white, 2));
    const int cornerLen = 40;
    // Top-left
    painter.drawLine(0, 0, cornerLen, 0);
    painter.drawLine(0, 0, 0, cornerLen);
    // Top-right
    painter.drawLine(w - 1, 0, w - 1 - cornerLen, 0);
    painter.drawLine(w - 1, 0, w - 1, cornerLen);
    // Bottom-left
    painter.drawLine(0, h - 1, cornerLen, h - 1);
    painter.drawLine(0, h - 1, 0, h - 1 - cornerLen);
    // Bottom-right
    painter.drawLine(w - 1, h - 1, w - 1 - cornerLen, h - 1);
    painter.drawLine(w - 1, h - 1, w - 1, h - 1 - cornerLen);

    // Resolution info
    painter.setPen(Qt::white);
    painter.setFont(QFont(QStringLiteral("Arial"), 16, QFont::Bold));
    painter.drawText(QRect(0, 0, w, h), Qt::AlignCenter,
                     QStringLiteral("%1×%2\nOutput %3").arg(w).arg(h).arg(m_slotIndex + 1));

    painter.end();
}

void FullscreenOutputWindow::drawGradient() {
    QOpenGLPaintDevice device(size());
    QPainter painter(&device);
    painter.setRenderHint(QPainter::Antialiasing, false);

    QLinearGradient grad(0, 0, width(), 0);
    grad.setColorAt(0.0, Qt::white);
    grad.setColorAt(1.0, Qt::black);
    painter.fillRect(rect(), grad);

    painter.end();
}

void FullscreenOutputWindow::drawSolidColor(const QColor& color) {
    glClearColor(color.redF(), color.greenF(), color.blueF(), 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);  // reset to black default
}

void FullscreenOutputWindow::drawIdentifyOverlay() {
    QOpenGLPaintDevice device(size());
    QPainter painter(&device);
    painter.setRenderHint(QPainter::TextAntialiasing);

    const int w = width();
    const int h = height();

    // Semi-transparent dark backdrop
    painter.fillRect(rect(), QColor(0, 0, 0, 180));

    // Large bold number
    const int fontSize = qMin(w, h) / 3;
    QFont font(QStringLiteral("Arial"), fontSize, QFont::Bold);
    painter.setFont(font);
    painter.setPen(Qt::white);
    painter.drawText(QRect(0, 0, w, h * 2 / 3), Qt::AlignCenter,
                     QString::number(m_slotIndex + 1));

    // "OUTPUT N" subtitle
    QFont subFont(QStringLiteral("Arial"), fontSize / 6, QFont::Bold);
    painter.setFont(subFont);
    painter.setPen(QColor(180, 180, 180));
    painter.drawText(QRect(0, h / 2, w, h / 4), Qt::AlignCenter,
                     QStringLiteral("OUTPUT %1").arg(m_slotIndex + 1));

    // Resolution info at bottom
    QFont infoFont(QStringLiteral("Arial"), 14);
    painter.setFont(infoFont);
    painter.setPen(QColor(120, 120, 120));
    painter.drawText(QRect(0, h - 60, w, 50), Qt::AlignCenter,
                     QStringLiteral("%1×%2 • %3")
                         .arg(w).arg(h)
                         .arg(m_outputId.isEmpty() ? QStringLiteral("—") : m_outputId));

    painter.end();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Win32 topmost enforcement — PGM output is ALWAYS above everything
// ═══════════════════════════════════════════════════════════════════════════════

void FullscreenOutputWindow::enforceTopmost() {
#ifdef _WIN32
    if (!isVisible() || !windowHandle()) return;
    HWND hwnd = reinterpret_cast<HWND>(windowHandle()->winId());
    if (!hwnd) return;

    // Re-assert HWND_TOPMOST — this defeats any window that tried to
    // steal foreground (notifications, taskbar popups, UAC, etc.).
    SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOSENDCHANGING);

    // Ensure WS_EX_TOPMOST + WS_EX_TOOLWINDOW are set (single read-modify-write)
    constexpr LONG_PTR requiredBits = WS_EX_TOPMOST | WS_EX_TOOLWINDOW;
    LONG_PTR exStyle = GetWindowLongPtr(hwnd, GWL_EXSTYLE);
    if ((exStyle & requiredBits) != requiredBits) {
        SetWindowLongPtr(hwnd, GWL_EXSTYLE, exStyle | requiredBits);
    }
#endif
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Keyboard — ESC closes the fullscreen output
// ═══════════════════════════════════════════════════════════════════════════════

void FullscreenOutputWindow::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Escape) {
        core::Logger::info(QStringLiteral("Output %1: closing fullscreen via ESC").arg(m_slotIndex + 1));
        emit closeRequested(m_slotIndex);
        return;
    }
    QOpenGLWidget::keyPressEvent(event);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Program feed — receive composited texture from MixBus/OutputWindowManager
// ═══════════════════════════════════════════════════════════════════════════════

void FullscreenOutputWindow::displayTexture(uint32_t textureId, int width, int height) {
    m_programTexWidth.store(width, std::memory_order_relaxed);
    m_programTexHeight.store(height, std::memory_order_relaxed);
    m_programTextureId.store(textureId, std::memory_order_release);
    m_dirty.store(true, std::memory_order_release);
    // The continuous render timer calls update() — dirty flag ensures we only
    // do actual GL work when a new frame (or state change) arrives.
}

void FullscreenOutputWindow::clearProgramFeed() {
    m_programTextureId.store(0, std::memory_order_release);
    m_programTexWidth.store(0, std::memory_order_relaxed);
    m_programTexHeight.store(0, std::memory_order_relaxed);
    m_dirty.store(true, std::memory_order_release);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Program feed rendering — fullscreen quad blit of compositor texture
// ═══════════════════════════════════════════════════════════════════════════════

void FullscreenOutputWindow::drawProgramFeed() {
    const uint32_t texId = m_programTextureId.load(std::memory_order_acquire);
    if (texId == 0 || !m_blitResourcesReady) return;

    // Ensure clean GL state for the blit pass.
    // The compositor's texture is fully opaque (no alpha blending needed).
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);

    // Bind the compositor's texture (from shared GL context)
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texId);

    // Ensure proper filtering on this context's view of the shared texture
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    m_blitShader->bind();
    m_blitShader->setUniformValue("uTexture", 0);

    // Letterbox / pillarbox to maintain aspect ratio
    const int winW = width();
    const int winH = height();
    const int texW = m_programTexWidth.load(std::memory_order_relaxed);
    const int texH = m_programTexHeight.load(std::memory_order_relaxed);

    if (texW > 0 && texH > 0 && winW > 0 && winH > 0) {
        const float texAspect = static_cast<float>(texW) / static_cast<float>(texH);
        const float winAspect = static_cast<float>(winW) / static_cast<float>(winH);

        int vpX = 0, vpY = 0, vpW = winW, vpH = winH;
        if (texAspect > winAspect) {
            // Letterbox (black bars top/bottom)
            vpW = winW;
            vpH = static_cast<int>(static_cast<float>(winW) / texAspect);
            vpY = (winH - vpH) / 2;
        } else if (texAspect < winAspect) {
            // Pillarbox (black bars left/right)
            vpH = winH;
            vpW = static_cast<int>(static_cast<float>(winH) * texAspect);
            vpX = (winW - vpW) / 2;
        }
        glViewport(vpX, vpY, vpW, vpH);
    }

    // Draw fullscreen quad
    glBindVertexArray(m_blitVAO);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glBindVertexArray(0);

    m_blitShader->release();
    glBindTexture(GL_TEXTURE_2D, 0);

    // Restore GL state for QPainter-based overlays (identify, test patterns)
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // Restore full viewport (for identify overlay etc.)
    glViewport(0, 0, winW, winH);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Blit shader + quad initialization
// ═══════════════════════════════════════════════════════════════════════════════

void FullscreenOutputWindow::initBlitResources() {
    // ── Fullscreen quad shader (minimal passthrough) ─────────────
    static const char* vertexSrc = R"(
        #version 330 core
        layout(location = 0) in vec2 aPos;
        layout(location = 1) in vec2 aUV;
        out vec2 vUV;
        void main() {
            vUV = aUV;
            gl_Position = vec4(aPos, 0.0, 1.0);
        }
    )";

    static const char* fragmentSrc = R"(
        #version 330 core
        in vec2 vUV;
        out vec4 FragColor;
        uniform sampler2D uTexture;
        void main() {
            FragColor = texture(uTexture, vUV);
        }
    )";

    m_blitShader = new QOpenGLShaderProgram(this);
    if (!m_blitShader->addShaderFromSourceCode(QOpenGLShader::Vertex, vertexSrc)) {
        core::Logger::error(QStringLiteral("Output %1: blit vertex shader compile failed: %2")
                                .arg(m_slotIndex + 1).arg(m_blitShader->log()));
        return;
    }
    if (!m_blitShader->addShaderFromSourceCode(QOpenGLShader::Fragment, fragmentSrc)) {
        core::Logger::error(QStringLiteral("Output %1: blit fragment shader compile failed: %2")
                                .arg(m_slotIndex + 1).arg(m_blitShader->log()));
        return;
    }
    if (!m_blitShader->link()) {
        core::Logger::error(QStringLiteral("Output %1: blit shader link failed: %2")
                                .arg(m_slotIndex + 1).arg(m_blitShader->log()));
        return;
    }

    // ── Fullscreen quad geometry (triangle strip) ────────────────
    // Pos(x,y) + UV(u,v) — note: OpenGL FBO textures have origin bottom-left
    static const float quadVertices[] = {
        // pos       // uv
        -1.0f, -1.0f,  0.0f, 0.0f,  // bottom-left
         1.0f, -1.0f,  1.0f, 0.0f,  // bottom-right
        -1.0f,  1.0f,  0.0f, 1.0f,  // top-left
         1.0f,  1.0f,  1.0f, 1.0f,  // top-right
    };

    glGenVertexArrays(1, &m_blitVAO);
    glGenBuffers(1, &m_blitVBO);

    glBindVertexArray(m_blitVAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_blitVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quadVertices), quadVertices, GL_STATIC_DRAW);

    // aPos — location 0
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), nullptr);

    // aUV — location 1
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float),
                          reinterpret_cast<void*>(2 * sizeof(float)));

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    m_blitResourcesReady = true;
    core::Logger::info(QStringLiteral("Output %1: blit shader + quad ready").arg(m_slotIndex + 1));
}

void FullscreenOutputWindow::destroyBlitResources() {
    if (m_blitVAO) { glDeleteVertexArrays(1, &m_blitVAO); m_blitVAO = 0; }
    if (m_blitVBO) { glDeleteBuffers(1, &m_blitVBO); m_blitVBO = 0; }
    // m_blitShader is parented to this, Qt handles deletion
    m_blitResourcesReady = false;
}

} // namespace display
