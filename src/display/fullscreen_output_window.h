#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  FullscreenOutputWindow — borderless window for rendering on external screens.
//
//  One instance per active output slot.  Created by OutputWindowManager.
//  Supports:
//    • Program feed rendering (OpenGL texture upload)
//    • Built-in test patterns (color bars, grid, gradient, solid)
//    • "Identify" overlay (large slot number flashed for 3 seconds)
//    • Clean black output when idle
// ═══════════════════════════════════════════════════════════════════════════════

#include <QOpenGLWidget>
#include <QOpenGLExtraFunctions>
#include <QTimer>
#include <QElapsedTimer>
#include <QString>
#include <QColor>
#include <QSurfaceFormat>

#include <atomic>
#include <cstdint>

class QOpenGLShaderProgram;

class QScreen;

namespace display {

/// Built-in test pattern types.
enum class TestPattern : int {
    None        = 0,  ///< Black / idle
    ColorBars   = 1,  ///< SMPTE-style color bars
    Grid        = 2,  ///< White grid on black background
    Gradient    = 3,  ///< Horizontal white-to-black gradient
    SolidRed    = 4,
    SolidGreen  = 5,
    SolidBlue   = 6,
    SolidWhite  = 7
};

/**
 * @brief Borderless fullscreen OpenGL window for a single output destination.
 *
 * Usage:
 *   auto* win = new FullscreenOutputWindow(slotIndex);
 *   win->moveToScreen(targetScreen);
 *   win->show();
 *   win->setTestPattern(TestPattern::ColorBars);
 *   // ... later
 *   win->showIdentify(3000);         // flash "OUTPUT 3" for 3 seconds
 */
class FullscreenOutputWindow : public QOpenGLWidget, protected QOpenGLExtraFunctions {
    Q_OBJECT

public:
    explicit FullscreenOutputWindow(int slotIndex, QWidget* parent = nullptr);
    ~FullscreenOutputWindow() override;

    /// Slot index this window is bound to (0-7).
    [[nodiscard]] int slotIndex() const noexcept { return m_slotIndex; }

    /// Output device ID this window renders.
    [[nodiscard]] QString outputId() const { return m_outputId; }
    void setOutputId(const QString& id) { m_outputId = id; }

    /// Move this window fullscreen onto the target QScreen.
    void moveToScreen(QScreen* screen);

    /// Currently assigned screen (may be null).
    [[nodiscard]] QScreen* targetScreen() const { return m_screen; }

    // ── Test patterns ────────────────────────────────────────────

    /// Set the active test pattern (TestPattern::None = black).
    void setTestPattern(TestPattern pattern);
    [[nodiscard]] TestPattern testPattern() const noexcept { return m_testPattern; }

    // ── Identify overlay ─────────────────────────────────────────

    /// Flash a large "OUTPUT N" overlay for the given duration in ms.
    void showIdentify(int durationMs = 3000);

    /// Whether the identify overlay is currently showing.
    [[nodiscard]] bool isIdentifying() const noexcept { return m_identifying; }

    // ── Program feed rendering ────────────────────────────────────

    /// Display a program frame from the compositor.
    /// @param textureId  OpenGL texture name (must be in shared GL context)
    /// @param width      texture width
    /// @param height     texture height
    /// Thread-safe: stores texture ID atomically, repaint occurs on next tick.
    void displayTexture(uint32_t textureId, int width, int height);

    /// Clear the program feed (return to test pattern or black).
    void clearProgramFeed();

    /// Whether a program feed texture is currently being displayed.
    [[nodiscard]] bool hasProgramFeed() const noexcept { return m_programTextureId.load() != 0; }

    // ── Output state ─────────────────────────────────────────────

    /// Whether this output window is actively rendering.
    [[nodiscard]] bool isOutputActive() const noexcept { return m_active; }
    void setOutputActive(bool active);

    /// Force the window back to HWND_TOPMOST (called periodically).
    void enforceTopmost();

    // ── Performance / latency ────────────────────────────────────

    /// Configure swap interval (0 = no VSync / minimum latency, 1 = VSync).
    void setSwapInterval(int interval);

    /// Set continuous render refresh rate in Hz (default 60). 0 = on-demand only.
    void setRenderRefreshHz(int hz);

signals:
    /// Emitted when user requests closing this window (e.g. ESC key).
    void closeRequested(int slotIndex);

protected:
    void initializeGL() override;
    void paintGL() override;
    void resizeGL(int w, int h) override;

    void keyPressEvent(QKeyEvent* event) override;

private:
    void drawTestPattern();
    void drawColorBars();
    void drawGrid();
    void drawGradient();
    void drawSolidColor(const QColor& color);
    void drawIdentifyOverlay();
    void drawProgramFeed();

    /// Initialize OpenGL resources for fullscreen quad blit (shader + VAO/VBO).
    void initBlitResources();
    void destroyBlitResources();

    int           m_slotIndex    = 0;
    QString       m_outputId;
    QScreen*      m_screen       = nullptr;
    TestPattern   m_testPattern  = TestPattern::None;
    bool          m_active       = true;
    bool          m_identifying  = false;
    bool          m_glInitialized = false;
    int           m_swapInterval  = 0;   ///< 0 = no VSync (min latency)

    // ── Program feed texture (set by MixBus via OutputWindowManager) ──
    std::atomic<uint32_t>  m_programTextureId{0};  ///< GL texture from compositor (shared context)
    std::atomic<int>       m_programTexWidth{0};
    std::atomic<int>       m_programTexHeight{0};
    std::atomic<bool>      m_dirty{true};          ///< True when repaint is needed

    // ── Blit shader + geometry for program feed ──
    QOpenGLShaderProgram*  m_blitShader = nullptr; ///< Simple texture blit shader
    uint32_t               m_blitVAO = 0;
    uint32_t               m_blitVBO = 0;
    bool                   m_blitResourcesReady = false;

    QTimer        m_identifyTimer;
    QTimer        m_renderTimer;         ///< Continuous render loop (output always active)
    QTimer        m_topmostTimer;        ///< Periodic Win32 HWND_TOPMOST enforcement
};

} // namespace display
