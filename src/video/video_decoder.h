#pragma once

#include <QString>
#include <QObject>

#include <functional>
#include <memory>
#include <atomic>

#include "video/video_frame.h"

// Forward-declare FFmpeg types to avoid leaking C headers into consumers
#ifdef HAVE_FFMPEG
struct AVFormatContext;
struct AVCodecContext;
struct AVFrame;
struct AVPacket;
struct SwsContext;
struct AVBufferRef;
#endif

namespace video {

class HWAccelManager;

/// Stream metadata extracted from the container
struct StreamInfo {
    int      width         = 0;
    int      height        = 0;
    double   fps           = 0.0;
    double   durationSec   = 0.0;
    int64_t  totalFrames   = 0;
    QString  codecName;
    PixelFormat pixelFormat = PixelFormat::Unknown;
    int      bitDepth      = 8;
    bool     hasAudio      = false;
    bool     hwAccelerated = false;  ///< Using hardware-accelerated decode
    QString  hwDecoderName;          ///< Name of HW decoder if active (e.g. "h264_cuvid")
};

/// Decoder status
enum class DecoderState {
    Closed,
    Opening,
    Ready,
    Playing,
    Paused,
    EndOfStream,
    Error,
};

/**
 * @brief Decodes a video file or stream via FFmpeg.
 *
 * Supports hardware-accelerated decoding via HWAccelManager.
 * When a HWAccelManager is set, the decoder will automatically try
 * to use the best HW decoder for the detected codec.
 *
 * Priority: HW decoder (NVDEC/AMF/QSV/D3D11VA) → Software decoder
 *
 * Single-threaded design: call decodeNextFrame() from the render thread
 * (or a dedicated decode thread) and consume the returned VideoFrame.
 *
 * Lifecycle:
 *   setHWAccelManager(mgr) → open(path) → [decodeNextFrame() loop] → close()
 */
class VideoDecoder : public QObject {
    Q_OBJECT

public:
    explicit VideoDecoder(QObject* parent = nullptr);
    ~VideoDecoder() override;

    // ── HW acceleration ────────────────────────────────────────────
    /// Set the HW accel manager (optional — enables HW decode)
    void setHWAccelManager(HWAccelManager* mgr) { m_hwAccelMgr = mgr; }
    [[nodiscard]] HWAccelManager* hwAccelManager() const { return m_hwAccelMgr; }

    /// Check if HW accelerated decode is active for the current file
    [[nodiscard]] bool isHWAccelActive() const { return m_hwAccelActive; }

    // ── File operations ────────────────────────────────────────────
    bool open(const QString& filePath);
    void close();
    [[nodiscard]] bool isOpen() const noexcept;

    // ── Decoding ───────────────────────────────────────────────────
    /// Decode the next video frame. Returns an invalid frame on EOF / error.
    [[nodiscard]] VideoFrame decodeNextFrame();

    // ── Seek ───────────────────────────────────────────────────────
    bool seekToTimestamp(double seconds);
    bool seekToFrame(int64_t frameNumber);

    // ── Stream information ─────────────────────────────────────────
    [[nodiscard]] const StreamInfo& streamInfo() const noexcept { return m_streamInfo; }
    [[nodiscard]] DecoderState state() const noexcept { return m_state.load(); }

    // ── Playback state helpers ─────────────────────────────────────
    void pause()  { setState(DecoderState::Paused); }
    void resume() { if (m_state == DecoderState::Paused) setState(DecoderState::Playing); }

signals:
    void stateChanged(DecoderState newState);
    void errorOccurred(const QString& message);
    void streamInfoReady(const StreamInfo& info);

private:
    void setState(DecoderState s);
    void logError(const QString& context);

#ifdef HAVE_FFMPEG
    bool openCodec();
    bool tryOpenHWCodec(int codecId);
    void freeResources();
    PixelFormat mapPixelFormat(int avPixFmt) const;
    bool isHWPixelFormat(int avPixFmt) const;

    AVFormatContext* m_fmtCtx    = nullptr;
    AVCodecContext*  m_codecCtx  = nullptr;
    AVFrame*         m_frame     = nullptr;  ///< Decoded frame (reused)
    AVFrame*         m_rgbFrame  = nullptr;  ///< Converted frame (when needed)
    AVFrame*         m_swFrame   = nullptr;  ///< Software frame for HW→CPU transfer
    AVPacket*        m_packet    = nullptr;
    SwsContext*      m_swsCtx    = nullptr;

    int m_videoStreamIdx = -1;
    uint8_t* m_rgbBuffer = nullptr;
#endif

    HWAccelManager* m_hwAccelMgr = nullptr;
    bool m_hwAccelActive = false;
    bool m_flushing = false;  ///< True when draining buffered frames at EOF

    StreamInfo m_streamInfo;
    std::atomic<DecoderState> m_state{DecoderState::Closed};
    QString m_filePath;
};

} // namespace video
