#include "video/video_decoder.h"
#include "video/hw_accel_manager.h"
#include "core/logger.h"

#ifdef HAVE_FFMPEG
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/hwcontext.h>
#include <libavutil/imgutils.h>
#include <libavutil/opt.h>
#include <libavutil/pixdesc.h>
#include <libswscale/swscale.h>
}
#endif

namespace video {

// ───────────────────────────────────────────────────────────────────────────────
// Construction / Destruction
// ───────────────────────────────────────────────────────────────────────────────

VideoDecoder::VideoDecoder(QObject* parent)
    : QObject(parent) {}

VideoDecoder::~VideoDecoder() {
    close();
}

// ───────────────────────────────────────────────────────────────────────────────
// State management
// ───────────────────────────────────────────────────────────────────────────────

void VideoDecoder::setState(DecoderState s) {
    if (m_state.exchange(s) != s) {
        emit stateChanged(s);
    }
}

void VideoDecoder::logError(const QString& context) {
    core::Logger::error(QStringLiteral("VideoDecoder: %1").arg(context));
    emit errorOccurred(context);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  FFmpeg-backed implementation
// ═══════════════════════════════════════════════════════════════════════════════
#ifdef HAVE_FFMPEG

bool VideoDecoder::open(const QString& filePath) {
    close();

    m_filePath = filePath;
    setState(DecoderState::Opening);

    const QByteArray pathUtf8 = filePath.toUtf8();

    // Open container
    int ret = avformat_open_input(&m_fmtCtx, pathUtf8.constData(), nullptr, nullptr);
    if (ret < 0) {
        char errBuf[256]{};
        av_strerror(ret, errBuf, sizeof(errBuf));
        logError(QStringLiteral("Cannot open '%1': %2").arg(filePath, QString::fromUtf8(errBuf)));
        setState(DecoderState::Error);
        return false;
    }

    // Probe streams
    ret = avformat_find_stream_info(m_fmtCtx, nullptr);
    if (ret < 0) {
        logError(QStringLiteral("Cannot find stream info in '%1'").arg(filePath));
        freeResources();
        setState(DecoderState::Error);
        return false;
    }

    // Find best video stream
    m_videoStreamIdx = av_find_best_stream(m_fmtCtx, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    if (m_videoStreamIdx < 0) {
        logError(QStringLiteral("No video stream found in '%1'").arg(filePath));
        freeResources();
        setState(DecoderState::Error);
        return false;
    }

    // Check for audio (metadata only — no audio decode yet)
    int audioIdx = av_find_best_stream(m_fmtCtx, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    m_streamInfo.hasAudio = (audioIdx >= 0);

    if (!openCodec()) {
        freeResources();
        setState(DecoderState::Error);
        return false;
    }

    // Fill stream info
    const auto* stream = m_fmtCtx->streams[m_videoStreamIdx];
    m_streamInfo.width       = m_codecCtx->width;
    m_streamInfo.height      = m_codecCtx->height;
    m_streamInfo.codecName   = QString::fromUtf8(avcodec_get_name(m_codecCtx->codec_id));
    m_streamInfo.pixelFormat = mapPixelFormat(m_codecCtx->pix_fmt);
    m_streamInfo.hwAccelerated = m_hwAccelActive;
    m_streamInfo.hwDecoderName = m_hwAccelActive
        ? QString::fromUtf8(m_codecCtx->codec->name) : QString();

    if (stream->avg_frame_rate.den > 0) {
        m_streamInfo.fps = av_q2d(stream->avg_frame_rate);
    } else if (stream->r_frame_rate.den > 0) {
        m_streamInfo.fps = av_q2d(stream->r_frame_rate);
    }

    if (m_fmtCtx->duration > 0) {
        m_streamInfo.durationSec = static_cast<double>(m_fmtCtx->duration) / AV_TIME_BASE;
    } else if (stream->duration > 0) {
        m_streamInfo.durationSec = static_cast<double>(stream->duration) * av_q2d(stream->time_base);
    }

    m_streamInfo.totalFrames = stream->nb_frames;
    if (m_streamInfo.totalFrames <= 0 && m_streamInfo.fps > 0) {
        m_streamInfo.totalFrames = static_cast<int64_t>(m_streamInfo.durationSec * m_streamInfo.fps);
    }

    // Allocate reusable packet and frames
    m_packet   = av_packet_alloc();
    m_frame    = av_frame_alloc();
    m_rgbFrame = av_frame_alloc();
    m_swFrame  = av_frame_alloc();  // For HW→CPU frame transfer

    if (!m_packet || !m_frame || !m_rgbFrame || !m_swFrame) {
        logError("Failed to allocate FFmpeg packet/frames");
        freeResources();
        setState(DecoderState::Error);
        return false;
    }

    core::Logger::info(QStringLiteral("Opened '%1' — %2x%3 @ %4 fps, codec=%5, duration=%6s%7")
        .arg(filePath)
        .arg(m_streamInfo.width)
        .arg(m_streamInfo.height)
        .arg(m_streamInfo.fps, 0, 'f', 2)
        .arg(m_streamInfo.codecName)
        .arg(m_streamInfo.durationSec, 0, 'f', 2)
        .arg(m_hwAccelActive
            ? QStringLiteral(" [HW: %1]").arg(m_streamInfo.hwDecoderName)
            : QStringLiteral(" [SW]")));

    setState(DecoderState::Ready);
    emit streamInfoReady(m_streamInfo);
    return true;
}

bool VideoDecoder::openCodec() {
    const auto* stream   = m_fmtCtx->streams[m_videoStreamIdx];
    const auto* codecPar = stream->codecpar;

    m_hwAccelActive = false;

    // ── Step 1: Try HW-accelerated decoder if available ─────────
    if (m_hwAccelMgr && m_hwAccelMgr->isHWDecodeAvailable()) {
        if (tryOpenHWCodec(codecPar->codec_id)) {
            return true; // HW decode active
        }
        core::Logger::info("VideoDecoder: HW decode not available for this codec, falling back to software");
    }

    // ── Step 2: Fall back to software decoder ───────────────────
    const auto* codec = avcodec_find_decoder(codecPar->codec_id);
    if (!codec) {
        logError(QStringLiteral("Unsupported codec id %1").arg(static_cast<int>(codecPar->codec_id)));
        return false;
    }

    m_codecCtx = avcodec_alloc_context3(codec);
    if (!m_codecCtx) {
        logError("Failed to allocate codec context");
        return false;
    }

    int ret = avcodec_parameters_to_context(m_codecCtx, codecPar);
    if (ret < 0) {
        logError("Failed to copy codec parameters");
        return false;
    }

    // Enable multi-threaded decoding
    m_codecCtx->thread_count = 0;  // auto
    m_codecCtx->thread_type  = FF_THREAD_FRAME | FF_THREAD_SLICE;

    ret = avcodec_open2(m_codecCtx, codec, nullptr);
    if (ret < 0) {
        char errBuf[256]{};
        av_strerror(ret, errBuf, sizeof(errBuf));
        logError(QStringLiteral("Cannot open codec '%1': %2")
            .arg(QString::fromUtf8(codec->name), QString::fromUtf8(errBuf)));
        return false;
    }

    core::Logger::info(QStringLiteral("Video codec opened (SW): %1 (threads=%2)")
        .arg(QString::fromUtf8(codec->long_name))
        .arg(m_codecCtx->thread_count));

    return true;
}

bool VideoDecoder::tryOpenHWCodec(int codecId) {
    if (!m_hwAccelMgr) return false;

    // Find the best HW decoder for this codec
    QString hwDecoderName = m_hwAccelMgr->findBestHWDecoder(codecId);
    if (hwDecoderName.isEmpty()) return false;

    const AVCodec* hwCodec = avcodec_find_decoder_by_name(hwDecoderName.toUtf8().constData());
    if (!hwCodec) return false;

    const auto* stream   = m_fmtCtx->streams[m_videoStreamIdx];
    const auto* codecPar = stream->codecpar;

    m_codecCtx = avcodec_alloc_context3(hwCodec);
    if (!m_codecCtx) {
        core::Logger::warn("VideoDecoder: failed to allocate HW codec context");
        return false;
    }

    int ret = avcodec_parameters_to_context(m_codecCtx, codecPar);
    if (ret < 0) {
        avcodec_free_context(&m_codecCtx);
        return false;
    }

    // Setup HW device context
    if (!m_hwAccelMgr->setupHWContext(m_codecCtx)) {
        core::Logger::warn(QStringLiteral("VideoDecoder: failed to setup HW context for '%1'")
            .arg(hwDecoderName));
        avcodec_free_context(&m_codecCtx);
        return false;
    }

    // For cuvid decoders, multi-threading is handled by the GPU
    // For d3d11va, we still want threading for the demux side
    if (!hwDecoderName.contains(QStringLiteral("cuvid"))) {
        m_codecCtx->thread_count = 0;
        m_codecCtx->thread_type  = FF_THREAD_FRAME;
    }

    ret = avcodec_open2(m_codecCtx, hwCodec, nullptr);
    if (ret < 0) {
        char errBuf[256]{};
        av_strerror(ret, errBuf, sizeof(errBuf));
        core::Logger::warn(QStringLiteral("VideoDecoder: HW codec '%1' open failed: %2 — will try software")
            .arg(hwDecoderName, QString::fromUtf8(errBuf)));
        avcodec_free_context(&m_codecCtx);
        return false;
    }

    m_hwAccelActive = true;

    core::Logger::info(QStringLiteral("Video codec opened (HW): %1 — %2")
        .arg(hwDecoderName)
        .arg(QString::fromUtf8(hwCodec->long_name)));

    return true;
}

bool VideoDecoder::isHWPixelFormat(int avPixFmt) const {
    return avPixFmt == AV_PIX_FMT_CUDA
        || avPixFmt == AV_PIX_FMT_D3D11
        || avPixFmt == AV_PIX_FMT_DXVA2_VLD
        || avPixFmt == AV_PIX_FMT_QSV
        || avPixFmt == AV_PIX_FMT_VULKAN;
}

void VideoDecoder::close() {
    if (m_state == DecoderState::Closed) return;

    freeResources();
    m_streamInfo = {};
    m_filePath.clear();
    m_videoStreamIdx = -1;
    m_hwAccelActive = false;
    m_flushing = false;
    setState(DecoderState::Closed);
}

void VideoDecoder::freeResources() {
    if (m_swsCtx)    { sws_freeContext(m_swsCtx); m_swsCtx = nullptr; }
    if (m_rgbBuffer) { av_free(m_rgbBuffer); m_rgbBuffer = nullptr; }
    if (m_swFrame)   { av_frame_free(&m_swFrame); }
    if (m_rgbFrame)  { av_frame_free(&m_rgbFrame); }
    if (m_frame)     { av_frame_free(&m_frame); }
    if (m_packet)    { av_packet_free(&m_packet); }
    if (m_codecCtx)  { avcodec_free_context(&m_codecCtx); }
    if (m_fmtCtx)    { avformat_close_input(&m_fmtCtx); }
}

bool VideoDecoder::isOpen() const noexcept {
    auto s = m_state.load();
    return s != DecoderState::Closed && s != DecoderState::Error;
}

VideoFrame VideoDecoder::decodeNextFrame() {
    VideoFrame result;

    if (!isOpen()) return result;

    auto currentState = m_state.load();
    if (currentState == DecoderState::Paused) return result;
    if (currentState == DecoderState::EndOfStream) return result;

    if (currentState == DecoderState::Ready) {
        setState(DecoderState::Playing);
    }

    // Read packets until we get a decoded video frame
    while (true) {
        if (!m_flushing) {
            int ret = av_read_frame(m_fmtCtx, m_packet);
            if (ret < 0) {
                if (ret == AVERROR_EOF) {
                    // Enter flushing state — drain all buffered frames
                    avcodec_send_packet(m_codecCtx, nullptr);
                    m_flushing = true;
                } else {
                    char errBuf[256]{};
                    av_strerror(ret, errBuf, sizeof(errBuf));
                    logError(QStringLiteral("Read error: %1").arg(QString::fromUtf8(errBuf)));
                    setState(DecoderState::Error);
                    return result;
                }
            } else {
                // Skip non-video packets
                if (m_packet->stream_index != m_videoStreamIdx) {
                    av_packet_unref(m_packet);
                    continue;
                }

                // Send packet to decoder
                int sendRet = avcodec_send_packet(m_codecCtx, m_packet);
                av_packet_unref(m_packet);

                if (sendRet < 0 && sendRet != AVERROR(EAGAIN)) {
                    logError("Decoder send error");
                    setState(DecoderState::Error);
                    return result;
                }
            }
        }

        // Try to receive decoded frame
        int ret = avcodec_receive_frame(m_codecCtx, m_frame);
        if (ret == AVERROR_EOF) {
            m_flushing = false;  // reset for potential seek-after-EOF
            setState(DecoderState::EndOfStream);
            return result;
        }
        if (ret == AVERROR(EAGAIN)) {
            if (m_flushing) {
                // No more buffered frames
                m_flushing = false;
                setState(DecoderState::EndOfStream);
                return result;
            }
            continue;  // Need more packets
        }
        if (ret < 0) {
            logError("Decoder receive error");
            setState(DecoderState::Error);
            return result;
        }

        // We have a decoded frame in m_frame — populate VideoFrame
        const auto* stream = m_fmtCtx->streams[m_videoStreamIdx];

        // If HW decode active and frame is in GPU memory, transfer to CPU
        AVFrame* outputFrame = m_frame;
        if (m_hwAccelActive && isHWPixelFormat(m_frame->format)) {
            av_frame_unref(m_swFrame);
            if (HWAccelManager::transferHWFrame(m_frame, m_swFrame)) {
                outputFrame = m_swFrame;
            } else {
                // Transfer failed — try to use the frame as-is (may not work)
                core::Logger::warn("VideoDecoder: HW frame transfer failed, using raw frame");
            }
        }

        result.width       = outputFrame->width;
        result.height      = outputFrame->height;
        result.format      = mapPixelFormat(outputFrame->format);
        result.pts         = outputFrame->pts;
        result.duration    = outputFrame->duration;
        result.streamIndex = m_videoStreamIdx;
        result.keyFrame    = (outputFrame->flags & AV_FRAME_FLAG_KEY) != 0;

        // Compute PTS in seconds
        if (outputFrame->pts != AV_NOPTS_VALUE) {
            result.ptsSec = static_cast<double>(outputFrame->pts) * av_q2d(stream->time_base);
        }

        // Copy plane pointers (data lifetime = until next decode call)
        for (int i = 0; i < kMaxPlanes; ++i) {
            result.data[i]     = outputFrame->data[i];
            result.linesize[i] = outputFrame->linesize[i];
        }

        return result;
    }
}

bool VideoDecoder::seekToTimestamp(double seconds) {
    if (!isOpen()) return false;

    int64_t ts = static_cast<int64_t>(seconds * AV_TIME_BASE);
    int ret = av_seek_frame(m_fmtCtx, -1, ts, AVSEEK_FLAG_BACKWARD);
    if (ret < 0) {
        logError(QStringLiteral("Seek to %1s failed").arg(seconds));
        return false;
    }

    avcodec_flush_buffers(m_codecCtx);
    m_flushing = false;

    if (m_state == DecoderState::EndOfStream) {
        setState(DecoderState::Ready);
    }

    core::Logger::info(QStringLiteral("Seeked to %1s").arg(seconds, 0, 'f', 3));
    return true;
}

bool VideoDecoder::seekToFrame(int64_t frameNumber) {
    if (m_streamInfo.fps <= 0) return false;
    double seconds = static_cast<double>(frameNumber) / m_streamInfo.fps;
    return seekToTimestamp(seconds);
}

PixelFormat VideoDecoder::mapPixelFormat(int avPixFmt) const {
    switch (avPixFmt) {
        case AV_PIX_FMT_YUV420P:
        case AV_PIX_FMT_YUVJ420P:  return PixelFormat::YUV420P;
        case AV_PIX_FMT_NV12:      return PixelFormat::NV12;
        case AV_PIX_FMT_YUV422P:
        case AV_PIX_FMT_YUVJ422P:  return PixelFormat::YUV422P;
        case AV_PIX_FMT_YUV444P:
        case AV_PIX_FMT_YUVJ444P:  return PixelFormat::YUV444P;
        case AV_PIX_FMT_RGB24:     return PixelFormat::RGB24;
        case AV_PIX_FMT_RGBA:      return PixelFormat::RGBA32;
        case AV_PIX_FMT_BGR24:     return PixelFormat::BGR24;
        case AV_PIX_FMT_BGRA:      return PixelFormat::BGRA32;
        case AV_PIX_FMT_YUYV422:   return PixelFormat::YUYV422;
        case AV_PIX_FMT_UYVY422:   return PixelFormat::UYVY422;
        case AV_PIX_FMT_GRAY8:     return PixelFormat::GRAY8;
        case AV_PIX_FMT_P010LE:    return PixelFormat::P010LE;
        default:                   return PixelFormat::Unknown;
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Stub implementation (no FFmpeg)
// ═══════════════════════════════════════════════════════════════════════════════
#else  // !HAVE_FFMPEG

bool VideoDecoder::open(const QString& filePath) {
    Q_UNUSED(filePath);
    logError("FFmpeg not available — video decode disabled at build time");
    setState(DecoderState::Error);
    return false;
}

void VideoDecoder::close() {
    setState(DecoderState::Closed);
}

bool VideoDecoder::isOpen() const noexcept {
    return false;
}

VideoFrame VideoDecoder::decodeNextFrame() {
    return {};
}

bool VideoDecoder::seekToTimestamp(double seconds) {
    Q_UNUSED(seconds);
    return false;
}

bool VideoDecoder::seekToFrame(int64_t frameNumber) {
    Q_UNUSED(frameNumber);
    return false;
}

#endif // HAVE_FFMPEG

} // namespace video
