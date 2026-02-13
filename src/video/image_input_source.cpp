#include "video/image_input_source.h"
#include "core/logger.h"

#include <QFileInfo>
#include <QImageReader>

namespace video {

// ─────────────────────────────────────────────────────────────────────────────
// Construction / Destruction
// ─────────────────────────────────────────────────────────────────────────────

ImageInputSource::ImageInputSource(QObject* parent)
    : InputSource(InputSourceType::Image, parent) {}

ImageInputSource::~ImageInputSource() {
    close();
}

// ─────────────────────────────────────────────────────────────────────────────
// Configuration
// ─────────────────────────────────────────────────────────────────────────────

void ImageInputSource::setOutputSize(int width, int height) {
    m_outputWidth  = width;
    m_outputHeight = height;
}

QStringList ImageInputSource::supportedExtensions() {
    return {
        // Common raster
        QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("png"),
        QStringLiteral("bmp"), QStringLiteral("gif"),  QStringLiteral("tiff"),
        QStringLiteral("tif"), QStringLiteral("webp"),
        // Professional / specialized
        QStringLiteral("tga"), QStringLiteral("ico"),  QStringLiteral("svg"),
        QStringLiteral("svgz"),
        // Portable formats
        QStringLiteral("pbm"), QStringLiteral("pgm"),  QStringLiteral("ppm"),
        QStringLiteral("xbm"), QStringLiteral("xpm"),
        // Qt plugin-based (EXR, HDR available if plugins installed)
        QStringLiteral("exr"), QStringLiteral("hdr"),
    };
}

// ─────────────────────────────────────────────────────────────────────────────
// Lifecycle
// ─────────────────────────────────────────────────────────────────────────────

bool ImageInputSource::open() {
    if (m_filePath.isEmpty()) {
        reportError("ImageInputSource: no file path set");
        return false;
    }

    QFileInfo fi(m_filePath);
    if (!fi.exists() || !fi.isFile()) {
        reportError(QStringLiteral("Image not found: '%1'").arg(m_filePath));
        return false;
    }

    setState(InputSourceState::Opening);

    QString ext = fi.suffix().toLower();

    // Check for animated GIF
    if (ext == QStringLiteral("gif")) {
        QImageReader reader(m_filePath);
        if (reader.supportsAnimation() && reader.imageCount() > 1) {
            if (!loadAnimatedGif(m_filePath)) return false;
        } else {
            if (!loadStaticImage(m_filePath)) return false;
        }
    } else {
        if (!loadStaticImage(m_filePath)) return false;
    }

    m_codecName = QStringLiteral("image/%1").arg(ext);

    if (m_name.isEmpty()) {
        m_name = fi.fileName();
    }

    // Generate thumbnail
    if (!m_frames.empty()) {
        QImage thumb(m_frames[0].data.data(), m_frames[0].width, m_frames[0].height,
                     m_frames[0].stride, QImage::Format_RGBA8888);
        m_thumbnail = thumb.scaled(160, 90, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }

    resetMetrics();
    setState(InputSourceState::Ready);

    core::Logger::info(QStringLiteral("ImageInputSource: opened '%1' — %2x%3 [%4]%5")
        .arg(fi.fileName())
        .arg(m_width).arg(m_height)
        .arg(m_codecName)
        .arg(m_isAnimated ? QStringLiteral(" animated %1 frames").arg(m_frames.size()) : QString()));

    return true;
}

void ImageInputSource::close() {
    if (m_state == InputSourceState::Closed) return;

    m_frames.clear();
    m_currentFrame = 0;
    m_width = 0;
    m_height = 0;

    setState(InputSourceState::Closed);
}

bool ImageInputSource::start() {
    auto cur = m_state.load();
    if (cur != InputSourceState::Ready && cur != InputSourceState::Stopped) {
        return false;
    }

    resetMetrics();
    m_currentFrame = 0;
    setState(InputSourceState::Streaming);
    return true;
}

void ImageInputSource::stop() {
    setState(InputSourceState::Stopped);
}

// ─────────────────────────────────────────────────────────────────────────────
// Frame production
// ─────────────────────────────────────────────────────────────────────────────

VideoFrame ImageInputSource::nextFrame() {
    if (m_state != InputSourceState::Streaming || m_frames.empty()) {
        return {};
    }

    auto& buf = m_frames[m_currentFrame];

    VideoFrame frame;
    frame.width       = buf.width;
    frame.height      = buf.height;
    frame.format      = PixelFormat::RGBA32;
    frame.data[0]     = buf.data.data();
    frame.linesize[0] = buf.stride;
    frame.pts         = static_cast<int64_t>(m_currentFrame);
    frame.keyFrame    = true;

    // Advance for animated images
    if (m_isAnimated && m_frames.size() > 1) {
        m_currentFrame = (m_currentFrame + 1) % static_cast<int>(m_frames.size());
    }

    recordFrameDelivered();
    return frame;
}

double ImageInputSource::durationSeconds() const {
    if (m_isAnimated) {
        return static_cast<double>(m_frames.size()) / m_fps;
    }
    return 0.0; // Static image: infinite
}

// ─────────────────────────────────────────────────────────────────────────────
// Image loading
// ─────────────────────────────────────────────────────────────────────────────

bool ImageInputSource::loadStaticImage(const QString& path) {
    QImage img(path);
    if (img.isNull()) {
        reportError(QStringLiteral("Cannot load image: '%1'").arg(path));
        return false;
    }

    // Convert to RGBA8888 for consistent pixel format
    QImage rgba = img.convertToFormat(QImage::Format_RGBA8888);

    // Apply output size if requested
    if (m_outputWidth > 0 && m_outputHeight > 0) {
        rgba = rgba.scaled(m_outputWidth, m_outputHeight,
                           Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }

    m_width  = rgba.width();
    m_height = rgba.height();
    m_fps    = 1.0; // Static: 1fps is enough

    FrameBuffer buf;
    buf.width  = m_width;
    buf.height = m_height;
    buf.stride = static_cast<int>(rgba.bytesPerLine());

    // Deep-copy pixel data (QImage data is not guaranteed to persist)
    size_t totalBytes = static_cast<size_t>(buf.stride) * static_cast<size_t>(buf.height);
    buf.data.resize(totalBytes);
    std::memcpy(buf.data.data(), rgba.constBits(), totalBytes);

    m_frames.clear();
    m_frames.push_back(std::move(buf));
    m_isAnimated = false;

    return true;
}

bool ImageInputSource::loadAnimatedGif(const QString& path) {
    QImageReader reader(path);
    if (!reader.supportsAnimation()) {
        return loadStaticImage(path);
    }

    m_frames.clear();
    m_isAnimated = true;

    // Read all frames
    int totalDelayMs = 0;
    int frameCount   = 0;

    while (reader.canRead()) {
        QImage img = reader.read();
        if (img.isNull()) break;

        QImage rgba = img.convertToFormat(QImage::Format_RGBA8888);

        if (m_outputWidth > 0 && m_outputHeight > 0) {
            rgba = rgba.scaled(m_outputWidth, m_outputHeight,
                               Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        }

        if (frameCount == 0) {
            m_width  = rgba.width();
            m_height = rgba.height();
        }

        FrameBuffer buf;
        buf.width  = rgba.width();
        buf.height = rgba.height();
        buf.stride = static_cast<int>(rgba.bytesPerLine());

        size_t totalBytes = static_cast<size_t>(buf.stride) * static_cast<size_t>(buf.height);
        buf.data.resize(totalBytes);
        std::memcpy(buf.data.data(), rgba.constBits(), totalBytes);

        m_frames.push_back(std::move(buf));

        totalDelayMs += reader.nextImageDelay();
        frameCount++;
    }

    if (m_frames.empty()) {
        reportError(QStringLiteral("No frames in animated GIF: '%1'").arg(path));
        return false;
    }

    // Compute average FPS
    if (totalDelayMs > 0 && frameCount > 0) {
        double avgDelayMs = static_cast<double>(totalDelayMs) / frameCount;
        m_fps = (avgDelayMs > 0) ? (1000.0 / avgDelayMs) : 10.0;
    } else {
        m_fps = 10.0; // Default for animated GIF
    }

    core::Logger::info(QStringLiteral("ImageInputSource: animated GIF — %1 frames, %2 fps")
        .arg(m_frames.size()).arg(m_fps, 0, 'f', 1));

    return true;
}

} // namespace video
