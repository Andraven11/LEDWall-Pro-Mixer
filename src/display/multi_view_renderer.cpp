#include "display/multi_view_renderer.h"
#include "video/input_manager.h"
#include "video/input_source.h"
#include "compositing/mix_bus.h"
#include "compositing/compositor.h"
#include "compositing/scene.h"
#include "compositing/layer.h"
#include "core/logger.h"

#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLFramebufferObject>
#include <QPainter>
#include <QFont>
#include <QJsonArray>

#include <algorithm>
#include <cstring>

namespace display {

// ═══════════════════════════════════════════════════════════════════════════════
//  Construction / destruction
// ═══════════════════════════════════════════════════════════════════════════════

MultiViewRenderer::MultiViewRenderer(QObject* parent)
    : QObject(parent)
{
    buildDefaultSlots();
}

MultiViewRenderer::~MultiViewRenderer()
{
    shutdown();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Lifecycle
// ═══════════════════════════════════════════════════════════════════════════════

bool MultiViewRenderer::initialize(QOpenGLContext* shareContext)
{
    if (m_initialized) return true;
    if (!shareContext) {
        core::Logger::error("[MultiView] No OpenGL context provided");
        return false;
    }

    m_glContext = shareContext;

    auto* f = m_glContext->extraFunctions();
    if (!f) {
        core::Logger::error("[MultiView] OpenGL extra functions unavailable");
        return false;
    }

    // ── Blit shader (fullscreen quad with texture sampling) ──────
    m_blitShader = std::make_unique<QOpenGLShaderProgram>();
    m_blitShader->addShaderFromSourceCode(QOpenGLShader::Vertex, R"(
        #version 330 core
        layout(location = 0) in vec2 aPos;
        layout(location = 1) in vec2 aUV;
        out vec2 vUV;
        uniform vec4 uRect;   // (x, y, w, h) in NDC
        void main() {
            vec2 pos = uRect.xy + aPos * uRect.zw;
            gl_Position = vec4(pos * 2.0 - 1.0, 0.0, 1.0);
            vUV = aUV;
        }
    )");
    m_blitShader->addShaderFromSourceCode(QOpenGLShader::Fragment, R"(
        #version 330 core
        in vec2 vUV;
        out vec4 fragColor;
        uniform sampler2D uTex;
        void main() {
            fragColor = texture(uTex, vUV);
        }
    )");
    if (!m_blitShader->link()) {
        core::Logger::error("[MultiView] Blit shader link failed");
        return false;
    }

    // ── Fullscreen quad VAO/VBO ─────────────────────────────────
    // Positions (0..1) + UVs
    static const float quadVerts[] = {
        // pos       uv
        0.0f, 0.0f,  0.0f, 1.0f,  // BL (UV flipped Y for FBO)
        1.0f, 0.0f,  1.0f, 1.0f,  // BR
        0.0f, 1.0f,  0.0f, 0.0f,  // TL
        1.0f, 1.0f,  1.0f, 0.0f,  // TR
    };

    f->glGenVertexArrays(1, &m_vao);
    f->glGenBuffers(1, &m_vbo);

    f->glBindVertexArray(m_vao);
    f->glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    f->glBufferData(GL_ARRAY_BUFFER, sizeof(quadVerts), quadVerts, GL_STATIC_DRAW);

    f->glEnableVertexAttribArray(0);
    f->glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), nullptr);
    f->glEnableVertexAttribArray(1);
    f->glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float),
                             reinterpret_cast<const void*>(2 * sizeof(float)));

    f->glBindVertexArray(0);
    f->glBindBuffer(GL_ARRAY_BUFFER, 0);

    // ── FBO ─────────────────────────────────────────────────────
    m_fbo = std::make_unique<QOpenGLFramebufferObject>(
        m_outputSz.width(), m_outputSz.height(),
        QOpenGLFramebufferObject::NoAttachment, GL_TEXTURE_2D, GL_RGBA8);
    if (!m_fbo->isValid()) {
        core::Logger::error("[MultiView] FBO creation failed");
        return false;
    }

    m_initialized = true;
    core::Logger::info(QStringLiteral("[MultiView] Initialized — %1×%2, layout %3")
                           .arg(m_outputSz.width())
                           .arg(m_outputSz.height())
                           .arg(static_cast<int>(m_layout)));
    return true;
}

void MultiViewRenderer::shutdown()
{
    if (!m_initialized) return;

    if (m_glContext) {
        auto* f = m_glContext->extraFunctions();
        if (f) {
            if (m_vao) { f->glDeleteVertexArrays(1, &m_vao); m_vao = 0; }
            if (m_vbo) { f->glDeleteBuffers(1, &m_vbo); m_vbo = 0; }
        }
    }

    // Delete cached label textures
    if (m_glContext) {
        auto* fCleanup = m_glContext->extraFunctions();
        if (fCleanup) {
            for (auto it = m_labelTexCache.begin(); it != m_labelTexCache.end(); ++it) {
                GLuint tex = it.value();
                fCleanup->glDeleteTextures(1, &tex);
            }
        }
    }
    m_labelTexCache.clear();

    m_fbo.reset();
    m_blitShader.reset();
    m_glContext = nullptr;
    m_initialized = false;
    m_lastTexId = 0;

    core::Logger::info("[MultiView] Shutdown");
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Dependencies
// ═══════════════════════════════════════════════════════════════════════════════

void MultiViewRenderer::setInputManager(video::InputManager* mgr) { m_inputManager = mgr; }
void MultiViewRenderer::setMixBus(compositing::MixBus* bus)       { m_mixBus = bus; }

// ═══════════════════════════════════════════════════════════════════════════════
//  Output size
// ═══════════════════════════════════════════════════════════════════════════════

void MultiViewRenderer::setOutputSize(int width, int height)
{
    QMutexLocker lock(&m_mutex);
    if (m_outputSz == QSize(width, height)) return;
    m_outputSz = QSize(width, height);

    // Recreate FBO if initialized
    if (m_initialized && m_glContext) {
        m_fbo = std::make_unique<QOpenGLFramebufferObject>(
            width, height,
            QOpenGLFramebufferObject::NoAttachment, GL_TEXTURE_2D, GL_RGBA8);
        core::Logger::info(QStringLiteral("[MultiView] Resized FBO to %1×%2").arg(width).arg(height));
    }
}

QSize MultiViewRenderer::outputSize() const
{
    QMutexLocker lock(&m_mutex);
    return m_outputSz;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Layout
// ═══════════════════════════════════════════════════════════════════════════════

void MultiViewRenderer::setLayout(MultiViewLayout layout)
{
    QMutexLocker lock(&m_mutex);
    if (m_layout == layout) return;
    m_layout = layout;
    buildDefaultSlots();
    lock.unlock();
    emit layoutChanged();
}

MultiViewLayout MultiViewRenderer::layout() const
{
    QMutexLocker lock(&m_mutex);
    return m_layout;
}

int MultiViewRenderer::cellCount() const
{
    QMutexLocker lock(&m_mutex);
    return static_cast<int>(m_slots.size());
}

void MultiViewRenderer::setSlot(int cellIndex, const MultiViewSlot& slot)
{
    QMutexLocker lock(&m_mutex);
    if (cellIndex < 0 || cellIndex >= static_cast<int>(m_slots.size())) return;
    m_slots[static_cast<size_t>(cellIndex)] = slot;
}

MultiViewSlot MultiViewRenderer::slot(int cellIndex) const
{
    QMutexLocker lock(&m_mutex);
    if (cellIndex < 0 || cellIndex >= static_cast<int>(m_slots.size()))
        return {};
    return m_slots[static_cast<size_t>(cellIndex)];
}

void MultiViewRenderer::autoAssignSources()
{
    QMutexLocker lock(&m_mutex);
    const int cells = static_cast<int>(m_slots.size());

    // First two cells: PVW and PGM
    int idx = 0;
    if (idx < cells) {
        m_slots[static_cast<size_t>(idx)].type  = MultiViewSlotType::Preview;
        m_slots[static_cast<size_t>(idx)].label  = QStringLiteral("PREVIEW");
        m_slots[static_cast<size_t>(idx)].showTally = true;
        ++idx;
    }
    if (idx < cells) {
        m_slots[static_cast<size_t>(idx)].type  = MultiViewSlotType::Program;
        m_slots[static_cast<size_t>(idx)].label  = QStringLiteral("PROGRAM");
        m_slots[static_cast<size_t>(idx)].showTally = true;
        ++idx;
    }

    // Fill remaining cells with input sources
    QStringList sourceIds;
    if (m_inputManager)
        sourceIds = m_inputManager->sourceIds();

    for (int i = 0; idx < cells && i < sourceIds.size(); ++i, ++idx) {
        auto& s      = m_slots[static_cast<size_t>(idx)];
        s.type        = MultiViewSlotType::InputSource;
        s.sourceId    = sourceIds[i];
        auto* src     = m_inputManager ? m_inputManager->source(sourceIds[i]) : nullptr;
        s.label       = src ? src->name() : sourceIds[i];
        s.showTally   = true;
    }

    // Clear remaining
    for (; idx < cells; ++idx) {
        m_slots[static_cast<size_t>(idx)] = {};
    }
}

// ── Tally ────────────────────────────────────────────────────────────────────

void MultiViewRenderer::setTallyBorderWidth(int pixels)
{
    m_tallyBorderPx = std::clamp(pixels, 1, 20);
}

void MultiViewRenderer::setTallyProgramColor(const QColor& c) { m_tallyPgmColor = c; }
void MultiViewRenderer::setTallyPreviewColor(const QColor& c) { m_tallyPvwColor = c; }

// ═══════════════════════════════════════════════════════════════════════════════
//  Rendering
// ═══════════════════════════════════════════════════════════════════════════════

void MultiViewRenderer::setEnabled(bool enabled)
{
    m_enabled = enabled;
}

uint32_t MultiViewRenderer::render()
{
    if (!m_enabled || !m_initialized || !m_fbo || !m_glContext) return 0;

    auto* f = m_glContext->extraFunctions();
    if (!f) return 0;

    QMutexLocker lock(&m_mutex);

    // Bind multi-view FBO
    m_fbo->bind();
    f->glViewport(0, 0, m_outputSz.width(), m_outputSz.height());
    f->glClearColor(0.05f, 0.05f, 0.08f, 1.0f);  // Dark background
    f->glClear(GL_COLOR_BUFFER_BIT);

    f->glDisable(GL_DEPTH_TEST);
    f->glEnable(GL_BLEND);
    f->glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // Render each cell
    const int cells = static_cast<int>(m_slots.size());
    for (int i = 0; i < cells; ++i) {
        int cx = 0, cy = 0, cw = 0, ch = 0;
        cellRect(i, cx, cy, cw, ch);
        renderSlotToFBO(i, m_slots[static_cast<size_t>(i)], cx, cy, cw, ch);
    }

    // Unbind
    m_fbo->release();

    m_lastTexId = m_fbo->texture();
    lock.unlock();

    emit multiViewTextureReady(m_lastTexId, m_outputSz.width(), m_outputSz.height());
    return m_lastTexId;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Output slot assignment
// ═══════════════════════════════════════════════════════════════════════════════

void MultiViewRenderer::setOutputSlot(int slotIndex)
{
    m_outputSlot = slotIndex;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Serialization
// ═══════════════════════════════════════════════════════════════════════════════

static QString slotTypeToString(MultiViewSlotType t) {
    switch (t) {
    case MultiViewSlotType::Empty:       return QStringLiteral("empty");
    case MultiViewSlotType::InputSource: return QStringLiteral("input");
    case MultiViewSlotType::Preview:     return QStringLiteral("preview");
    case MultiViewSlotType::Program:     return QStringLiteral("program");
    case MultiViewSlotType::MediaPlayer: return QStringLiteral("media");
    case MultiViewSlotType::Label:       return QStringLiteral("label");
    }
    return QStringLiteral("empty");
}

static MultiViewSlotType stringToSlotType(const QString& s) {
    if (s == QLatin1String("input"))   return MultiViewSlotType::InputSource;
    if (s == QLatin1String("preview")) return MultiViewSlotType::Preview;
    if (s == QLatin1String("program")) return MultiViewSlotType::Program;
    if (s == QLatin1String("media"))   return MultiViewSlotType::MediaPlayer;
    if (s == QLatin1String("label"))   return MultiViewSlotType::Label;
    return MultiViewSlotType::Empty;
}

QJsonObject MultiViewRenderer::toJson() const
{
    QMutexLocker lock(&m_mutex);
    QJsonObject obj;
    obj["layout"]     = static_cast<int>(m_layout);
    obj["outputSlot"] = m_outputSlot;
    obj["width"]      = m_outputSz.width();
    obj["height"]     = m_outputSz.height();
    obj["tallyBorder"]= m_tallyBorderPx;

    QJsonArray slotsArr;
    for (const auto& s : m_slots) {
        QJsonObject so;
        so["type"]      = slotTypeToString(s.type);
        so["sourceId"]  = s.sourceId;
        so["label"]     = s.label;
        so["showLabel"] = s.showLabel;
        so["showTally"] = s.showTally;
        so["showAudio"] = s.showAudioMeter;
        slotsArr.append(so);
    }
    obj["slots"] = slotsArr;
    return obj;
}

bool MultiViewRenderer::fromJson(const QJsonObject& json)
{
    QMutexLocker lock(&m_mutex);
    m_layout     = static_cast<MultiViewLayout>(json.value("layout").toInt(1));
    m_outputSlot = json.value("outputSlot").toInt(-1);
    m_outputSz   = QSize(json.value("width").toInt(1920),
                         json.value("height").toInt(1080));
    m_tallyBorderPx = json.value("tallyBorder").toInt(4);

    const QJsonArray arr = json.value("slots").toArray();
    m_slots.clear();
    m_slots.reserve(static_cast<size_t>(arr.size()));
    for (const auto& val : arr) {
        const QJsonObject so = val.toObject();
        MultiViewSlot s;
        s.type           = stringToSlotType(so.value("type").toString());
        s.sourceId       = so.value("sourceId").toString();
        s.label          = so.value("label").toString();
        s.showLabel      = so.value("showLabel").toBool(true);
        s.showTally      = so.value("showTally").toBool(true);
        s.showAudioMeter = so.value("showAudio").toBool(false);
        m_slots.push_back(std::move(s));
    }

    if (m_slots.empty())
        buildDefaultSlots();

    return true;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Private helpers
// ═══════════════════════════════════════════════════════════════════════════════

void MultiViewRenderer::buildDefaultSlots()
{
    int rows = 3, cols = 3;
    switch (m_layout) {
    case MultiViewLayout::Grid2x2:   rows = 2; cols = 2; break;
    case MultiViewLayout::Grid3x3:   rows = 3; cols = 3; break;
    case MultiViewLayout::Grid4x4:   rows = 4; cols = 4; break;
    case MultiViewLayout::PgmLarge:
    {
        const int total6 = 6; // 1 large + 3 right col + 2 bottom row
        m_slots.clear();
        m_slots.resize(static_cast<size_t>(total6));
        return;
    }
    case MultiViewLayout::PvwPgm2x2: rows = 2; cols = 3; break; // PVW+PGM top, 4 below
    case MultiViewLayout::Custom:    rows = 3; cols = 3; break;
    }

    const int total = rows * cols;
    m_slots.clear();
    m_slots.resize(static_cast<size_t>(total));
}

void MultiViewRenderer::cellRect(int cellIndex, int& x, int& y, int& w, int& h) const
{
    const int outW = m_outputSz.width();
    const int outH = m_outputSz.height();

    int rows = 3, cols = 3;
    switch (m_layout) {
    case MultiViewLayout::Grid2x2:   rows = 2; cols = 2; break;
    case MultiViewLayout::Grid3x3:   rows = 3; cols = 3; break;
    case MultiViewLayout::Grid4x4:   rows = 4; cols = 4; break;
    case MultiViewLayout::PgmLarge:
        // Cell 0 = PGM large (occupies top-left 2×2 of a 3×3)
        if (cellIndex == 0) {
            x = 0; y = 0;
            w = (outW * 2) / 3;
            h = (outH * 2) / 3;
            return;
        } else {
            // Cells 1-3: right column (1/3 width, 1/3 height each)
            // Cells 4-5: bottom row (1/3 width, 1/3 height each)
            if (cellIndex >= 1 && cellIndex <= 3) {
                // Right column, rows 0-2
                const int ri = cellIndex - 1;
                x = (outW * 2) / 3;
                y = ri * (outH / 3);
                w = outW / 3;
                h = outH / 3;
            } else {
                // Bottom row, cols 0-1
                const int ci = cellIndex - 4;
                x = ci * (outW / 3);
                y = (outH * 2) / 3;
                w = outW / 3;
                h = outH / 3;
            }
            return;
        }
    case MultiViewLayout::PvwPgm2x2:
        // Row 0: PVW (left half), PGM (right half) — only 2 cells in top row
        // Row 1: 4 cells across
        if (cellIndex < 2) {
            x = cellIndex * (outW / 2);
            y = 0;
            w = outW / 2;
            h = outH / 2;
        } else {
            const int ci = cellIndex - 2;
            x = ci * (outW / 4);
            y = outH / 2;
            w = outW / 4;
            h = outH / 2;
        }
        return;
    case MultiViewLayout::Custom:
        rows = 3; cols = 3; break;
    }

    // Standard grid
    const int cellW = outW / cols;
    const int cellH = outH / rows;
    const int col   = cellIndex % cols;
    const int row   = cellIndex / cols;
    x = col * cellW;
    y = row * cellH;
    w = cellW;
    h = cellH;
}

void MultiViewRenderer::renderSlotToFBO(int /*cellIndex*/, const MultiViewSlot& s,
                                         int x, int y, int w, int h)
{
    auto* f = m_glContext->extraFunctions();
    if (!f) return;

    uint32_t texId = 0;
    int      texW  = 0;
    int      texH  = 0;
    QString  label = s.label;
    QColor   tally;

    switch (s.type) {
    case MultiViewSlotType::Preview:
        if (m_mixBus && m_mixBus->compositor() && m_mixBus->previewScene()) {
            // Compose the PVW scene into FBO B (alternate)
            auto pvwFrame = m_mixBus->compositor()->composeToAlternate(m_mixBus->previewScene());
            if (pvwFrame.valid) {
                texId = pvwFrame.textureId;
                texW  = pvwFrame.width;
                texH  = pvwFrame.height;
            }
        }
        if (label.isEmpty()) label = QStringLiteral("PREVIEW");
        tally = m_tallyPvwColor;
        break;

    case MultiViewSlotType::Program:
        if (m_mixBus && m_mixBus->compositor()) {
            // PGM is already composed by MixBus — use lastTextureId
            texId = m_mixBus->compositor()->lastTextureId();
            texW  = m_mixBus->compositor()->outputSize().width();
            texH  = m_mixBus->compositor()->outputSize().height();
        }
        if (label.isEmpty()) label = QStringLiteral("PROGRAM");
        tally = m_tallyPgmColor;
        break;

    case MultiViewSlotType::InputSource:
        // For individual sources, we show a label with source name.
        // Full source thumbnails would require per-source texture upload
        // which is expensive.  Placeholder rendering for now — sources
        // used in a scene will show via the PVW/PGM composites.
        if (m_inputManager && !s.sourceId.isEmpty()) {
            auto* source = m_inputManager->source(s.sourceId);
            if (label.isEmpty() && source)
                label = source->name();
        }
        // Determine tally
        tally = tallyColorForSource(s.sourceId);
        break;

    case MultiViewSlotType::Label:
        // Just draw label, no texture
        break;

    case MultiViewSlotType::MediaPlayer:
    case MultiViewSlotType::Empty:
    default:
        break;
    }

    // Draw content (texture blit if available)
    if (texId != 0 && texW > 0 && texH > 0) {
        // Letterbox / pillarbox to maintain aspect ratio
        const float srcAspect = static_cast<float>(texW) / static_cast<float>(texH);
        const float dstAspect = static_cast<float>(w) / static_cast<float>(h);

        int drawX = x, drawY = y, drawW = w, drawH = h;
        if (srcAspect > dstAspect) {
            // Source is wider — pillarbox (bars top/bottom)
            drawH = static_cast<int>(static_cast<float>(w) / srcAspect);
            drawY = y + (h - drawH) / 2;
            drawW = w;
        } else if (srcAspect < dstAspect) {
            // Source is taller — letterbox (bars left/right)
            drawW = static_cast<int>(static_cast<float>(h) * srcAspect);
            drawX = x + (w - drawW) / 2;
            drawH = h;
        }

        blitTexture(texId, texW, texH, drawX, drawY, drawW, drawH);
    }

    // Draw tally border (if enabled and has a color)
    if (s.showTally && tally.isValid() && tally.alpha() > 0) {
        drawTallyBorder(x, y, w, h, tally);
    }

    // Draw label overlay
    if (s.showLabel && !label.isEmpty()) {
        drawLabel(x, y, w, h, label);
    }
}

void MultiViewRenderer::blitTexture(uint32_t texId, int /*srcW*/, int /*srcH*/,
                                     int dstX, int dstY, int dstW, int dstH)
{
    auto* f = m_glContext->extraFunctions();
    if (!f || !m_blitShader || m_vao == 0) return;

    m_blitShader->bind();

    // Convert pixel coords to normalized (0..1) for the uRect uniform
    const float outW = static_cast<float>(m_outputSz.width());
    const float outH = static_cast<float>(m_outputSz.height());
    const float rx = static_cast<float>(dstX) / outW;
    const float ry = static_cast<float>(dstY) / outH;
    const float rw = static_cast<float>(dstW) / outW;
    const float rh = static_cast<float>(dstH) / outH;

    m_blitShader->setUniformValue("uRect", rx, ry, rw, rh);

    f->glActiveTexture(GL_TEXTURE0);
    f->glBindTexture(GL_TEXTURE_2D, texId);
    m_blitShader->setUniformValue("uTex", 0);

    f->glBindVertexArray(m_vao);
    f->glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    f->glBindVertexArray(0);

    f->glBindTexture(GL_TEXTURE_2D, 0);
    m_blitShader->release();
}

void MultiViewRenderer::drawTallyBorder(int x, int y, int w, int h, const QColor& color)
{
    auto* f = m_glContext->extraFunctions();
    if (!f) return;

    // Draw 4 solid-color quads for the border using scissor + clear
    const int bw = m_tallyBorderPx;

    // Use glScissor + glClear for simple border drawing (no extra shader needed)
    f->glEnable(GL_SCISSOR_TEST);
    f->glClearColor(color.redF(), color.greenF(), color.blueF(), color.alphaF());

    // FBO coords: Y is bottom-up in OpenGL, so flip
    const int fboH = m_outputSz.height();
    const int glY  = fboH - y - h;

    // Top
    f->glScissor(x, glY + h - bw, w, bw);
    f->glClear(GL_COLOR_BUFFER_BIT);
    // Bottom
    f->glScissor(x, glY, w, bw);
    f->glClear(GL_COLOR_BUFFER_BIT);
    // Left
    f->glScissor(x, glY, bw, h);
    f->glClear(GL_COLOR_BUFFER_BIT);
    // Right
    f->glScissor(x + w - bw, glY, bw, h);
    f->glClear(GL_COLOR_BUFFER_BIT);

    f->glDisable(GL_SCISSOR_TEST);

    // Restore clear color
    f->glClearColor(0.05f, 0.05f, 0.08f, 1.0f);
}

void MultiViewRenderer::drawLabel(int x, int y, int w, int /*h*/, const QString& text)
{
    // Labels are rendered as a semi-transparent background strip with text.
    // Since we're in pure OpenGL without Qt text rendering, we use glScissor
    // to draw a dark background bar at the bottom of the cell.
    // The actual text will be composited by the UI layer (overlay), or we
    // can render it to a QImage and upload as a texture.
    //
    // For simplicity, draw a dark bar — the label text rendering uses
    // a small QImage-based texture.

    auto* f = m_glContext->extraFunctions();
    if (!f) return;

    const int barH = std::max(18, m_outputSz.height() / 40);
    const int fboH = m_outputSz.height();
    const int barY = fboH - y - barH;  // OpenGL Y flip; label at top of cell

    f->glEnable(GL_SCISSOR_TEST);
    f->glScissor(x, barY, w, barH);
    f->glClearColor(0.0f, 0.0f, 0.0f, 0.65f);
    f->glClear(GL_COLOR_BUFFER_BIT);
    f->glDisable(GL_SCISSOR_TEST);

    // Restore clear color
    f->glClearColor(0.05f, 0.05f, 0.08f, 1.0f);

    // Render label text to a tiny QImage and upload as texture (cached)
    const int texW = std::min(w, 512);
    const int texH = barH;

    GLuint labelTex = 0;
    auto cacheIt = m_labelTexCache.find(text);
    if (cacheIt != m_labelTexCache.end()) {
        labelTex = cacheIt.value();
    } else {
        QImage labelImg(texW, texH, QImage::Format_RGBA8888);
        labelImg.fill(Qt::transparent);
        {
            QPainter p(&labelImg);
            p.setRenderHint(QPainter::TextAntialiasing);
            QFont font;
            font.setPixelSize(std::max(10, texH - 4));
            font.setBold(true);
            p.setFont(font);
            p.setPen(Qt::white);
            p.drawText(QRect(4, 0, texW - 8, texH), Qt::AlignLeft | Qt::AlignVCenter, text);
        }

        f->glGenTextures(1, &labelTex);
        f->glBindTexture(GL_TEXTURE_2D, labelTex);
        f->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        f->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        f->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, texW, texH, 0,
                        GL_RGBA, GL_UNSIGNED_BYTE, labelImg.constBits());
        m_labelTexCache.insert(text, labelTex);
    }

    blitTexture(labelTex, texW, texH, x, y, w, barH);
}

QColor MultiViewRenderer::tallyColorForSource(const QString& sourceId) const
{
    if (!m_mixBus || sourceId.isEmpty()) return {};

    // Check if this source is used in the current PGM scene
    auto* pgmScene = m_mixBus->programScene();
    if (pgmScene) {
        for (int i = 0; i < pgmScene->layerCount(); ++i) {
            auto* layer = pgmScene->layerAt(i);
            if (layer && layer->sourceId() == sourceId)
                return m_tallyPgmColor;
        }
    }

    // Check if this source is used in the current PVW scene
    auto* pvwScene = m_mixBus->previewScene();
    if (pvwScene) {
        for (int i = 0; i < pvwScene->layerCount(); ++i) {
            auto* layer = pvwScene->layerAt(i);
            if (layer && layer->sourceId() == sourceId)
                return m_tallyPvwColor;
        }
    }

    return {};
}

} // namespace display
