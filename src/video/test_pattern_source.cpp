#include "video/test_pattern_source.h"
#include "core/logger.h"

#include <QMutexLocker>

#include <cstring>
#include <cmath>

namespace video {

// ─────────────────────────────────────────────────────────────────────────────
// Construction / Destruction
// ─────────────────────────────────────────────────────────────────────────────

TestPatternSource::TestPatternSource(QObject* parent)
    : InputSource(InputSourceType::TestPattern, parent) {}

TestPatternSource::~TestPatternSource() {
    close();
}

// ─────────────────────────────────────────────────────────────────────────────
// Configuration
// ─────────────────────────────────────────────────────────────────────────────

void TestPatternSource::setPattern(Pattern pattern) {
    QMutexLocker lock(&m_bufferMutex);
    m_pattern = pattern;

    if (!m_buffer.empty()) {
        generatePattern();
    }
}

void TestPatternSource::setResolution(int width, int height) {
    m_width  = qMax(64, width);
    m_height = qMax(64, height);
}

QString TestPatternSource::patternName(Pattern p) {
    switch (p) {
        case SMPTE:        return QStringLiteral("SMPTE Bars");
        case ColorBars:    return QStringLiteral("Color Bars");
        case Gradient:     return QStringLiteral("Gradient");
        case Grid:         return QStringLiteral("Grid");
        case Checkerboard: return QStringLiteral("Checkerboard");
        case White:        return QStringLiteral("White");
    }
    return QStringLiteral("Unknown");
}

// ─────────────────────────────────────────────────────────────────────────────
// Lifecycle
// ─────────────────────────────────────────────────────────────────────────────

bool TestPatternSource::open() {
    setState(InputSourceState::Opening);

    m_stride = m_width * 4;
    m_buffer.resize(static_cast<size_t>(m_stride) * static_cast<size_t>(m_height));
    generatePattern();

    if (m_name.isEmpty()) {
        m_name = QStringLiteral("TestPattern: %1").arg(patternName(m_pattern));
    }

    // Generate thumbnail
    {
        QImage thumb(m_buffer.data(), m_width, m_height, m_stride, QImage::Format_RGBA8888);
        m_thumbnail = thumb.scaled(160, 90, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }

    resetMetrics();
    setState(InputSourceState::Ready);

    core::Logger::info(QStringLiteral("TestPatternSource: opened '%1' — %2x%3")
        .arg(patternName(m_pattern)).arg(m_width).arg(m_height));

    return true;
}

void TestPatternSource::close() {
    if (m_state == InputSourceState::Closed) return;
    m_buffer.clear();
    setState(InputSourceState::Closed);
}

bool TestPatternSource::start() {
    auto cur = m_state.load();
    if (cur != InputSourceState::Ready && cur != InputSourceState::Stopped) {
        return false;
    }
    resetMetrics();
    setState(InputSourceState::Streaming);
    return true;
}

void TestPatternSource::stop() {
    setState(InputSourceState::Stopped);
}

// ─────────────────────────────────────────────────────────────────────────────
// Frame production
// ─────────────────────────────────────────────────────────────────────────────

VideoFrame TestPatternSource::nextFrame() {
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
// Pattern generation
// ─────────────────────────────────────────────────────────────────────────────

void TestPatternSource::setPixel(int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    if (x < 0 || x >= m_width || y < 0 || y >= m_height) return;
    uint8_t* p = m_buffer.data() + y * m_stride + x * 4;
    p[0] = r; p[1] = g; p[2] = b; p[3] = a;
}

void TestPatternSource::generatePattern() {
    std::memset(m_buffer.data(), 0, m_buffer.size());

    switch (m_pattern) {
        case SMPTE:        generateSMPTE(); break;
        case ColorBars:    generateColorBars(); break;
        case Gradient:     generateGradient(); break;
        case Grid:         generateGrid(); break;
        case Checkerboard: generateCheckerboard(); break;
        case White:        generateWhite(); break;
    }
}

void TestPatternSource::generateSMPTE() {
    // SMPTE bars layout:
    // Top 67%: 7 vertical color bars
    // Middle 8%: reverse mini bars
    // Bottom 25%: pluge + ramp

    int topH   = m_height * 67 / 100;
    int midH   = m_height * 8 / 100;

    // Top bars: White, Yellow, Cyan, Green, Magenta, Red, Blue
    struct { uint8_t r, g, b; } topColors[] = {
        {192, 192, 192}, // 75% White
        {192, 192, 0},   // Yellow
        {0, 192, 192},   // Cyan
        {0, 192, 0},     // Green
        {192, 0, 192},   // Magenta
        {192, 0, 0},     // Red
        {0, 0, 192},     // Blue
    };

    int barW = m_width / 7;
    for (int y = 0; y < topH; ++y) {
        for (int x = 0; x < m_width; ++x) {
            int bar = qMin(x / barW, 6);
            setPixel(x, y, topColors[bar].r, topColors[bar].g, topColors[bar].b);
        }
    }

    // Middle row: reverse bars  Blue, Black, Magenta, Black, Cyan, Black, White
    struct { uint8_t r, g, b; } midColors[] = {
        {0, 0, 192},     // Blue
        {16, 16, 16},    // Black
        {192, 0, 192},   // Magenta
        {16, 16, 16},    // Black
        {0, 192, 192},   // Cyan
        {16, 16, 16},    // Black
        {192, 192, 192}, // White
    };

    for (int y = topH; y < topH + midH; ++y) {
        for (int x = 0; x < m_width; ++x) {
            int bar = qMin(x / barW, 6);
            setPixel(x, y, midColors[bar].r, midColors[bar].g, midColors[bar].b);
        }
    }

    // Bottom: PLUGE pattern
    // Left third: -I (dark blue-black)
    // Middle: 0 IRE (black), +2, +4 (slightly above black) — "pluge"
    // Right: gradient ramp
    int botY = topH + midH;
    int thirdW = m_width / 3;

    for (int y = botY; y < m_height; ++y) {
        for (int x = 0; x < m_width; ++x) {
            if (x < thirdW) {
                // -I signal (dark)
                setPixel(x, y, 0, 16, 33);
            } else if (x < thirdW * 2) {
                // White field
                setPixel(x, y, 192, 192, 192);
            } else {
                // 0 → 100%  gray ramp
                int localX = x - thirdW * 2;
                int rampW  = m_width - thirdW * 2;
                uint8_t val = static_cast<uint8_t>((localX * 255) / qMax(1, rampW - 1));
                setPixel(x, y, val, val, val);
            }
        }
    }
}

void TestPatternSource::generateColorBars() {
    // 8 vertical bars: White, Yellow, Cyan, Green, Magenta, Red, Blue, Black
    struct { uint8_t r, g, b; } colors[] = {
        {255, 255, 255}, {255, 255, 0}, {0, 255, 255}, {0, 255, 0},
        {255, 0, 255},   {255, 0, 0},   {0, 0, 255},   {0, 0, 0}
    };

    int barW = m_width / 8;
    for (int y = 0; y < m_height; ++y) {
        for (int x = 0; x < m_width; ++x) {
            int bar = qMin(x / barW, 7);
            setPixel(x, y, colors[bar].r, colors[bar].g, colors[bar].b);
        }
    }
}

void TestPatternSource::generateGradient() {
    for (int y = 0; y < m_height; ++y) {
        for (int x = 0; x < m_width; ++x) {
            uint8_t val = static_cast<uint8_t>((x * 255) / qMax(1, m_width - 1));
            setPixel(x, y, val, val, val);
        }
    }
}

void TestPatternSource::generateGrid() {
    int gridSpacing = qMax(16, m_width / 32);
    int lineWidth   = qMax(1, gridSpacing / 16);

    for (int y = 0; y < m_height; ++y) {
        for (int x = 0; x < m_width; ++x) {
            bool onLine = (x % gridSpacing < lineWidth) || (y % gridSpacing < lineWidth);
            // Cross-hair at center
            bool crossH = (std::abs(y - m_height / 2) < lineWidth * 2);
            bool crossV = (std::abs(x - m_width / 2)  < lineWidth * 2);

            if (crossH || crossV) {
                setPixel(x, y, 255, 0, 0); // Red crosshair
            } else if (onLine) {
                setPixel(x, y, 128, 128, 128); // Gray grid
            } else {
                setPixel(x, y, 0, 0, 0); // Black background
            }
        }
    }

    // Safe area markers (80% and 90%)
    auto drawRect = [this](int x1, int y1, int x2, int y2, uint8_t r, uint8_t g, uint8_t b) {
        for (int x = x1; x <= x2; ++x) {
            setPixel(x, y1, r, g, b);
            setPixel(x, y2, r, g, b);
        }
        for (int y = y1; y <= y2; ++y) {
            setPixel(x1, y, r, g, b);
            setPixel(x2, y, r, g, b);
        }
    };

    // 90% safe area (title safe)
    int margin90 = m_width * 5 / 100;
    drawRect(margin90, margin90 * m_height / m_width,
             m_width - margin90, m_height - margin90 * m_height / m_width,
             255, 255, 0);

    // 80% safe area (action safe)
    int margin80 = m_width * 10 / 100;
    drawRect(margin80, margin80 * m_height / m_width,
             m_width - margin80, m_height - margin80 * m_height / m_width,
             0, 255, 0);
}

void TestPatternSource::generateCheckerboard() {
    int cellSize = qMax(8, m_width / 32);

    for (int y = 0; y < m_height; ++y) {
        for (int x = 0; x < m_width; ++x) {
            bool white = ((x / cellSize) + (y / cellSize)) % 2 == 0;
            uint8_t val = white ? 255 : 0;
            setPixel(x, y, val, val, val);
        }
    }
}

void TestPatternSource::generateWhite() {
    std::memset(m_buffer.data(), 255, m_buffer.size());
}

} // namespace video
