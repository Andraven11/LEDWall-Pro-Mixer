#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  MultiViewRenderer — renders a configurable grid of input sources,
//  PVW, and PGM thumbnails into a single OpenGL texture (FBO).
//
//  This is the "multi-view" / "wall monitor" feature common in hardware
//  video switchers (vMix, ATEM, Tricaster).  A single output monitor can
//  show all sources at once, with tally borders (red = PGM, green = PVW)
//  and labels.
//
//  ARCHITECTURE:
//    InputManager → source textures (each InputSource delivers a frame)
//    MixBus       → PVW / PGM scene IDs + compositor (for preview/program FBO)
//    MultiViewRenderer → per-tick: compose all thumbnails into a grid FBO
//                      → emits multiViewTextureReady(textureId, w, h)
//    OutputWindowManager → deliver to one slot via displayTexture()
//
//  Thread safety:
//    • Rendering runs on the GUI/OpenGL thread (same as MixBus render loop)
//    • Configuration changes (setLayout, setSlotSource) are from UI thread
//    • Protected by QMutex where needed
// ═══════════════════════════════════════════════════════════════════════════════

#include <QObject>
#include <QString>
#include <QStringList>
#include <QSize>
#include <QColor>
#include <QMutex>
#include <QJsonObject>
#include <QHash>

#include <cstdint>
#include <vector>
#include <memory>

class QOpenGLContext;
class QOpenGLShaderProgram;
class QOpenGLFramebufferObject;

namespace video {
class InputManager;
}

namespace compositing {
class MixBus;
}

namespace display {

// ── Grid layout presets ─────────────────────────────────────────────────────
enum class MultiViewLayout {
    Grid2x2  = 0,   //  4 cells
    Grid3x3  = 1,   //  9 cells
    Grid4x4  = 2,   // 16 cells
    PgmLarge = 3,   //  1 large PGM + 5 small thumbnails (vMix-style)
    PvwPgm2x2 = 4,  // PVW+PGM top row, 4 inputs on bottom
    Custom   = 5    // fully user-defined
};

// ── Slot type — what each cell shows ────────────────────────────────────────
enum class MultiViewSlotType {
    Empty,        ///< Black / unused
    InputSource,  ///< A specific input source (by ID)
    Preview,      ///< The current PVW scene composite
    Program,      ///< The current PGM scene composite
    MediaPlayer,  ///< Media pool playback (future)
    Label         ///< Static text / clock
};

// ── Single cell definition ──────────────────────────────────────────────────
struct MultiViewSlot {
    MultiViewSlotType  type    = MultiViewSlotType::Empty;
    QString            sourceId;      ///< InputSource ID (for InputSource type)
    QString            label;         ///< Display label text
    bool               showLabel  = true;
    bool               showTally  = true;   ///< Red/green tally border
    bool               showAudioMeter = false;
};

// ═══════════════════════════════════════════════════════════════════════════════

class MultiViewRenderer : public QObject {
    Q_OBJECT

public:
    explicit MultiViewRenderer(QObject* parent = nullptr);
    ~MultiViewRenderer() override;

    // ── Lifecycle ────────────────────────────────────────────────
    bool initialize(QOpenGLContext* shareContext);
    void shutdown();
    [[nodiscard]] bool isInitialized() const noexcept { return m_initialized; }

    void setEnabled(bool enabled);
    [[nodiscard]] bool isEnabled() const noexcept { return m_enabled; }

    // ── Dependencies ─────────────────────────────────────────────
    void setInputManager(video::InputManager* mgr);
    void setMixBus(compositing::MixBus* bus);

    // ── Output configuration ─────────────────────────────────────
    void setOutputSize(int width, int height);
    [[nodiscard]] QSize outputSize() const;

    // ── Layout ───────────────────────────────────────────────────
    void setLayout(MultiViewLayout layout);
    [[nodiscard]] MultiViewLayout layout() const;

    /// Number of cells in the current layout.
    [[nodiscard]] int cellCount() const;

    /// Get/set individual cell assignment.
    void setSlot(int cellIndex, const MultiViewSlot& slot);
    [[nodiscard]] MultiViewSlot slot(int cellIndex) const;

    /// Quick-assign: fill grid with first N inputs + PVW + PGM.
    void autoAssignSources();

    // ── Tally ────────────────────────────────────────────────────
    void setTallyBorderWidth(int pixels);
    [[nodiscard]] int tallyBorderWidth() const noexcept { return m_tallyBorderPx; }
    void setTallyProgramColor(const QColor& c);
    void setTallyPreviewColor(const QColor& c);

    // ── Rendering ────────────────────────────────────────────────
    /// Compose the multi-view into the internal FBO.  Call once per frame.
    /// Returns the resulting GL texture ID, or 0 on failure.
    uint32_t render();

    /// Last-rendered texture ID.
    [[nodiscard]] uint32_t lastTextureId() const noexcept { return m_lastTexId; }

    // ── Assigned output slot ─────────────────────────────────────
    void setOutputSlot(int slotIndex);
    [[nodiscard]] int outputSlot() const noexcept { return m_outputSlot; }

    // ── Serialization ────────────────────────────────────────────
    [[nodiscard]] QJsonObject toJson() const;
    bool fromJson(const QJsonObject& json);

signals:
    void multiViewTextureReady(uint32_t textureId, int width, int height);
    void layoutChanged();

private:
    void buildDefaultSlots();
    void renderSlotToFBO(int cellIndex, const MultiViewSlot& s,
                         int x, int y, int w, int h);
    void drawTallyBorder(int x, int y, int w, int h, const QColor& color);
    void drawLabel(int x, int y, int w, int h, const QString& text);
    void blitTexture(uint32_t texId, int srcW, int srcH,
                     int dstX, int dstY, int dstW, int dstH);

    /// Calculate cell rect (x, y, w, h) for a given cell index.
    void cellRect(int cellIndex, int& x, int& y, int& w, int& h) const;

    // Determine tally state for a source — returns PGM color, PVW color, or none.
    QColor tallyColorForSource(const QString& sourceId) const;

    mutable QMutex m_mutex;
    bool m_initialized = false;
    bool m_enabled     = false;

    // Dependencies (non-owning)
    video::InputManager*   m_inputManager = nullptr;
    compositing::MixBus*   m_mixBus       = nullptr;

    // GL resources
    QOpenGLContext*                          m_glContext  = nullptr;
    std::unique_ptr<QOpenGLShaderProgram>    m_blitShader;
    std::unique_ptr<QOpenGLFramebufferObject> m_fbo;
    uint32_t m_vao = 0;
    uint32_t m_vbo = 0;

    // Layout
    MultiViewLayout       m_layout = MultiViewLayout::Grid3x3;
    std::vector<MultiViewSlot> m_slots;
    QSize                 m_outputSz{1920, 1080};

    // Tally
    int    m_tallyBorderPx = 4;
    QColor m_tallyPgmColor{255, 0, 0};
    QColor m_tallyPvwColor{0, 255, 0};

    // Label texture cache
    QHash<QString, uint32_t> m_labelTexCache;

    // State
    uint32_t m_lastTexId  = 0;
    int      m_outputSlot = -1;  ///< Which OutputWindowManager slot to deliver to (-1 = none)
};

} // namespace display
