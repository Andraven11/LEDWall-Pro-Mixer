#pragma once

#include "video/input_source.h"

#include <QMutex>
#include <vector>

namespace video {

/**
 * @brief Test pattern generator — SMPTE bars, color gradient, grid, etc.
 *
 * Generates standard broadcast test patterns for monitor calibration
 * and output verification. Patterns are rendered once on open() and
 * served from a static buffer.
 *
 * Available patterns:
 * - SMPTE: Standard SMPTE color bars (EBU)
 * - ColorBars: Simple 8-color vertical bars
 * - Gradient: Horizontal gray gradient (0→255)
 * - Grid: White grid on black background (for geometry check)
 * - Checkerboard: Black/white checkerboard pattern
 * - White: Full-field white (brightness reference)
 *
 * Lifecycle:
 *   setPattern() → setResolution() → open() → start() → [nextFrame()] → stop() → close()
 */
class TestPatternSource : public InputSource {
    Q_OBJECT

public:
    enum Pattern {
        SMPTE,          ///< SMPTE color bars (broadcast standard)
        ColorBars,      ///< Simple 8-color vertical bars
        Gradient,       ///< Horizontal grayscale gradient
        Grid,           ///< White grid lines on black
        Checkerboard,   ///< Black/white checkerboard
        White,          ///< Full-field white
    };
    Q_ENUM(Pattern)

    explicit TestPatternSource(QObject* parent = nullptr);
    ~TestPatternSource() override;

    void setPattern(Pattern pattern);
    [[nodiscard]] Pattern pattern() const { return m_pattern; }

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

    /// Pattern name string
    static QString patternName(Pattern p);

private:
    void generatePattern();
    void generateSMPTE();
    void generateColorBars();
    void generateGradient();
    void generateGrid();
    void generateCheckerboard();
    void generateWhite();

    void setPixel(int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255);

    mutable QMutex m_bufferMutex;
    Pattern m_pattern = SMPTE;
    int m_width       = 1920;
    int m_height      = 1080;
    int m_stride      = 0;
    std::vector<uint8_t> m_buffer;
};

} // namespace video
