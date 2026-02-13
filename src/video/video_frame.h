#pragma once

#include <cstdint>
#include <cstring>
#include <memory>
#include <chrono>

namespace video {

/// Pixel formats supported by the video pipeline
enum class PixelFormat {
    Unknown = 0,
    YUV420P,   ///< Planar YUV 4:2:0 (3 planes)
    NV12,      ///< Semi-planar Y + interleaved UV (2 planes)
    YUV422P,   ///< Planar YUV 4:2:2 (3 planes)
    YUV444P,   ///< Planar YUV 4:4:4 (3 planes)
    YUYV422,   ///< Packed YUV 4:2:2 (YUYV — most common webcam/capture format)
    UYVY422,   ///< Packed YUV 4:2:2 (UYVY — common professional capture)
    RGB24,     ///< Packed RGB 8-bit per channel
    RGBA32,    ///< Packed RGBA 8-bit per channel
    BGR24,     ///< Packed BGR 8-bit per channel
    BGRA32,    ///< Packed BGRA 8-bit per channel
    P010LE,    ///< 10-bit YUV 4:2:0 semi-planar (HDR)
    GRAY8,     ///< 8-bit grayscale
    V210,      ///< Packed 10-bit YUV 4:2:2 (DeckLink/AJA professional capture)
};

/// Maximum number of data planes in a video frame
constexpr int kMaxPlanes = 4;

/**
 * @brief Core video frame container — zero-copy when possible.
 *
 * Holds decoded pixel data for a single frame. Supports multi-planar
 * formats (YUV) and packed formats (RGB/RGBA). Timestamps use microseconds
 * relative to stream start to match FFmpeg's AV_TIME_BASE.
 */
struct VideoFrame {
    /// Raw pixel data per plane (not owned — points into decoder buffer or GPU memory)
    uint8_t* data[kMaxPlanes]{};

    /// Stride (bytes per row) per plane
    int linesize[kMaxPlanes]{};

    int width  = 0;          ///< Frame width in pixels
    int height = 0;          ///< Frame height in pixels

    PixelFormat format = PixelFormat::Unknown;

    int64_t pts      = 0;    ///< Presentation timestamp in stream time_base units
    int64_t duration = 0;    ///< Frame duration in stream time_base units
    double  ptsSec   = 0.0;  ///< Presentation timestamp in seconds (computed)

    int streamIndex  = 0;    ///< Stream index within the container

    bool keyFrame    = false; ///< Is this an I-frame?

    /// Number of active planes for the current pixel format
    [[nodiscard]] int planeCount() const noexcept {
        switch (format) {
            case PixelFormat::YUV420P:
            case PixelFormat::YUV422P:
            case PixelFormat::YUV444P:  return 3;
            case PixelFormat::NV12:
            case PixelFormat::P010LE:   return 2;
            case PixelFormat::RGB24:
            case PixelFormat::BGR24:
            case PixelFormat::YUYV422:
            case PixelFormat::UYVY422:
            case PixelFormat::V210:
            case PixelFormat::GRAY8:    return 1;
            case PixelFormat::RGBA32:
            case PixelFormat::BGRA32:   return 1;
            default:                    return 0;
        }
    }

    /// Returns true if this frame contains valid image data
    [[nodiscard]] bool isValid() const noexcept {
        return width > 0 && height > 0
            && format != PixelFormat::Unknown
            && data[0] != nullptr;
    }

    /// Total bytes for one plane at the given index
    [[nodiscard]] int planeSizeBytes(int planeIdx) const noexcept {
        if (planeIdx < 0 || planeIdx >= planeCount()) return 0;
        if (linesize[planeIdx] <= 0) return 0;

        int planeHeight = height;
        if (planeIdx > 0) {
            switch (format) {
                case PixelFormat::YUV420P:
                case PixelFormat::NV12:
                case PixelFormat::P010LE:
                    planeHeight = height / 2;
                    break;
                default:
                    break;
            }
        }
        return linesize[planeIdx] * planeHeight;
    }
};

/**
 * @brief Owning video frame that manages its own pixel buffer.
 *
 * Use this when you need the frame data to outlive the decoder's internal
 * buffer (e.g. for queueing frames between threads).
 */
class OwnedVideoFrame {
public:
    OwnedVideoFrame() = default;

    /// Deep-copy from a non-owning VideoFrame
    explicit OwnedVideoFrame(const VideoFrame& src) {
        m_frame.width       = src.width;
        m_frame.height      = src.height;
        m_frame.format      = src.format;
        m_frame.pts         = src.pts;
        m_frame.duration    = src.duration;
        m_frame.ptsSec      = src.ptsSec;
        m_frame.streamIndex = src.streamIndex;
        m_frame.keyFrame    = src.keyFrame;

        int totalBytes = 0;
        for (int i = 0; i < src.planeCount(); ++i) {
            totalBytes += src.planeSizeBytes(i);
        }

        if (totalBytes > 0) {
            m_buffer = std::make_unique<uint8_t[]>(static_cast<size_t>(totalBytes));
            uint8_t* ptr = m_buffer.get();

            for (int i = 0; i < src.planeCount(); ++i) {
                int sz = src.planeSizeBytes(i);
                std::memcpy(ptr, src.data[i], static_cast<size_t>(sz));
                m_frame.data[i]     = ptr;
                m_frame.linesize[i] = src.linesize[i];
                ptr += sz;
            }
        }
    }

    OwnedVideoFrame(OwnedVideoFrame&& other) noexcept
        : m_buffer(std::move(other.m_buffer)), m_frame(other.m_frame) {
        // Fix up data pointers — they point into our buffer
        // (move already transferred ownership of the buffer)
        other.m_frame = {};
    }

    OwnedVideoFrame& operator=(OwnedVideoFrame&& other) noexcept {
        if (this != &other) {
            m_buffer = std::move(other.m_buffer);
            m_frame  = other.m_frame;
            other.m_frame = {};
        }
        return *this;
    }

    // No copy — use explicit clone() if needed
    OwnedVideoFrame(const OwnedVideoFrame&)            = delete;
    OwnedVideoFrame& operator=(const OwnedVideoFrame&) = delete;

    [[nodiscard]] const VideoFrame& frame() const noexcept { return m_frame; }
    [[nodiscard]] VideoFrame& frame() noexcept { return m_frame; }
    [[nodiscard]] bool isValid() const noexcept { return m_frame.isValid(); }

private:
    std::unique_ptr<uint8_t[]> m_buffer;
    VideoFrame m_frame{};
};

} // namespace video
