#pragma once

#include "video/input_source.h"

#include <QColor>
#include <QMutex>
#include <vector>

namespace video {

/**
 * @brief Solid color input source — generates a uniform color frame.
 *
 * Used as background, matte, or placeholder source. Extremely lightweight:
 * - Single RGBA32 buffer allocated once
 * - nextFrame() returns pointer to same buffer (zero-copy)
 * - No decode, no I/O, minimal CPU
 *
 * Lifecycle:
 *   setColor() → open() → start() → [nextFrame()] → stop() → close()
 */
class ColorInputSource : public InputSource {
    Q_OBJECT

public:
    explicit ColorInputSource(QObject* parent = nullptr);
    ~ColorInputSource() override;

    /// Set the color (default: black)
    void setColor(const QColor& color);
    [[nodiscard]] QColor color() const { return m_color; }

    /// Set output resolution (default: 1920x1080)
    void setResolution(int width, int height);

    // ── InputSource interface ────────────────────────────────────
    bool open() override;
    void close() override;
    bool start() override;
    void stop() override;

    [[nodiscard]] VideoFrame nextFrame() override;

    [[nodiscard]] int width() const override { return m_width; }
    [[nodiscard]] int height() const override { return m_height; }
    [[nodiscard]] double fps() const override { return 1.0; }
    [[nodiscard]] QString codecName() const override { return QStringLiteral("raw/rgba"); }
    [[nodiscard]] bool isLive() const override { return false; }
    [[nodiscard]] bool isLooping() const override { return true; }

private:
    void regenerateBuffer();

    mutable QMutex m_bufferMutex;
    QColor m_color{0, 0, 0, 255};
    int m_width     = 1920;
    int m_height    = 1080;
    int m_stride    = 0;
    std::vector<uint8_t> m_buffer;
};

} // namespace video
