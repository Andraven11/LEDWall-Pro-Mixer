#pragma once

#include "video/input_source.h"

#include <QImage>
#include <vector>

namespace video {

/**
 * @brief Static image input source — loads any image format Qt supports.
 *
 * Supported formats (via Qt QImage + plugins):
 * - Common: JPG/JPEG, PNG, BMP, GIF, TIFF/TIF, WebP
 * - Professional: TGA, ICO, SVG, PBM, PGM, PPM, XBM, XPM
 * - With plugins: EXR, HDR
 *
 * Design for performance:
 * - Image loaded once on open(), converted to RGBA32
 * - Pixel buffer stored persistently in memory
 * - nextFrame() returns pointer to same buffer (zero-copy reads)
 * - No re-allocation during streaming
 *
 * For animated GIF: loads all frames, cycles through them at native FPS
 *
 * Lifecycle:
 *   setFilePath() → open() → start() → [nextFrame() loop] → stop() → close()
 */
class ImageInputSource : public InputSource {
    Q_OBJECT

public:
    explicit ImageInputSource(QObject* parent = nullptr);
    ~ImageInputSource() override;

    /// Set the image file path before calling open()
    void setFilePath(const QString& path) { m_filePath = path; }
    [[nodiscard]] QString filePath() const { return m_filePath; }

    /// Set output resolution (0 = use original image size)
    void setOutputSize(int width, int height);

    // ── InputSource interface ────────────────────────────────────
    bool open() override;
    void close() override;
    bool start() override;
    void stop() override;

    [[nodiscard]] VideoFrame nextFrame() override;

    [[nodiscard]] int width() const override { return m_width; }
    [[nodiscard]] int height() const override { return m_height; }
    [[nodiscard]] double fps() const override { return m_fps; }
    [[nodiscard]] double durationSeconds() const override;
    [[nodiscard]] QString codecName() const override { return m_codecName; }
    [[nodiscard]] bool isLive() const override { return false; }

    /// For images, duration is "infinite" but we set isLooping = true
    [[nodiscard]] bool isLooping() const override { return true; }

    /// Static list of supported image extensions
    static QStringList supportedExtensions();

private:
    struct FrameBuffer {
        std::vector<uint8_t> data;   ///< RGBA32 pixel data
        int width  = 0;
        int height = 0;
        int stride = 0;             ///< Bytes per row (width * 4 for RGBA32)
    };

    bool loadStaticImage(const QString& path);
    bool loadAnimatedGif(const QString& path);

    QString m_filePath;
    QString m_codecName;

    int m_width     = 0;
    int m_height    = 0;
    double m_fps    = 1.0;  ///< Default 1fps for static, native for animated

    int m_outputWidth  = 0;  ///< Requested output width (0 = original)
    int m_outputHeight = 0;

    // Frame buffers (1 for static, N for animated GIF)
    std::vector<FrameBuffer> m_frames;
    int m_currentFrame = 0;
    bool m_isAnimated  = false;
};

} // namespace video
