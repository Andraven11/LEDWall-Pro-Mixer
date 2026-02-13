#include "video/color_input_source.h"
#include "core/logger.h"

#include <QMutexLocker>
#include <cstring>

namespace video {

// ─────────────────────────────────────────────────────────────────────────────
// Construction / Destruction
// ─────────────────────────────────────────────────────────────────────────────

ColorInputSource::ColorInputSource(QObject* parent)
    : InputSource(InputSourceType::Color, parent) {}

ColorInputSource::~ColorInputSource() {
    close();
}

// ─────────────────────────────────────────────────────────────────────────────
// Configuration
// ─────────────────────────────────────────────────────────────────────────────

void ColorInputSource::setColor(const QColor& color) {
    QMutexLocker lock(&m_bufferMutex);
    m_color = color;

    // If already open, regenerate buffer
    if (!m_buffer.empty()) {
        regenerateBuffer();
    }
}

void ColorInputSource::setResolution(int width, int height) {
    m_width  = qMax(1, width);
    m_height = qMax(1, height);
}

// ─────────────────────────────────────────────────────────────────────────────
// Lifecycle
// ─────────────────────────────────────────────────────────────────────────────

bool ColorInputSource::open() {
    setState(InputSourceState::Opening);

    regenerateBuffer();

    if (m_name.isEmpty()) {
        m_name = QStringLiteral("Color %1").arg(m_color.name());
    }

    // Generate thumbnail
    {
        QImage thumb(160, 90, QImage::Format_RGBA8888);
        thumb.fill(m_color);
        m_thumbnail = thumb;
    }

    resetMetrics();
    setState(InputSourceState::Ready);

    core::Logger::info(QStringLiteral("ColorInputSource: opened '%1' — %2x%3 color=%4")
        .arg(m_name).arg(m_width).arg(m_height).arg(m_color.name()));

    return true;
}

void ColorInputSource::close() {
    if (m_state == InputSourceState::Closed) return;
    m_buffer.clear();
    setState(InputSourceState::Closed);
}

bool ColorInputSource::start() {
    auto cur = m_state.load();
    if (cur != InputSourceState::Ready && cur != InputSourceState::Stopped) {
        return false;
    }
    resetMetrics();
    setState(InputSourceState::Streaming);
    return true;
}

void ColorInputSource::stop() {
    setState(InputSourceState::Stopped);
}

// ─────────────────────────────────────────────────────────────────────────────
// Frame production
// ─────────────────────────────────────────────────────────────────────────────

VideoFrame ColorInputSource::nextFrame() {
    QMutexLocker lock(&m_bufferMutex);
    if (m_state != InputSourceState::Streaming || m_buffer.empty()) {
        return {};
    }

    VideoFrame frame;
    frame.width       = m_width;
    frame.height      = m_height;
    frame.format      = PixelFormat::RGBA32;
    frame.data[0]     = m_buffer.data();
    frame.linesize[0] = m_stride;
    frame.keyFrame    = true;

    recordFrameDelivered();
    return frame;
}

// ─────────────────────────────────────────────────────────────────────────────
// Buffer generation
// ─────────────────────────────────────────────────────────────────────────────

void ColorInputSource::regenerateBuffer() {
    m_stride = m_width * 4; // RGBA32
    m_buffer.resize(static_cast<size_t>(m_stride) * static_cast<size_t>(m_height));

    uint8_t pixel[4] = {
        static_cast<uint8_t>(m_color.red()),
        static_cast<uint8_t>(m_color.green()),
        static_cast<uint8_t>(m_color.blue()),
        static_cast<uint8_t>(m_color.alpha())
    };

    // Fill first row
    uint8_t* firstRow = m_buffer.data();
    for (int x = 0; x < m_width; ++x) {
        std::memcpy(firstRow + x * 4, pixel, 4);
    }

    // Copy first row to all subsequent rows
    for (int y = 1; y < m_height; ++y) {
        std::memcpy(m_buffer.data() + y * m_stride, firstRow, static_cast<size_t>(m_stride));
    }
}

} // namespace video
