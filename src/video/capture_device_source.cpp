#include "video/capture_device_source.h"
#include "core/logger.h"

#include <chrono>

#ifdef HAVE_FFMPEG
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavdevice/avdevice.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/imgutils.h>
#include <libavutil/opt.h>
}
#endif

namespace video {

// ─────────────────────────────────────────────────────────────────────────────
// Construction / Destruction
// ─────────────────────────────────────────────────────────────────────────────

CaptureDeviceSource::CaptureDeviceSource(QObject* parent)
    : InputSource(InputSourceType::CaptureDevice, parent) {}

CaptureDeviceSource::~CaptureDeviceSource() {
    close();
}

// ─────────────────────────────────────────────────────────────────────────────
// Configuration
// ─────────────────────────────────────────────────────────────────────────────

void CaptureDeviceSource::setRequestedFormat(int width, int height, double fps) {
    m_requestedWidth  = width;
    m_requestedHeight = height;
    m_requestedFps    = fps;
}

// ─────────────────────────────────────────────────────────────────────────────
// Lifecycle
// ─────────────────────────────────────────────────────────────────────────────

bool CaptureDeviceSource::open() {
    if (m_deviceName.isEmpty()) {
        reportError("CaptureDeviceSource: no device name set");
        return false;
    }

    setState(InputSourceState::Opening);

    // ── Auto-detect device brand and apply optimized profile ────
    m_profile = DeviceProfileDatabase::instance().profileForDevice(m_deviceName, m_deviceId);

    // Apply profile defaults for format if user didn't specify
    if (m_requestedWidth <= 0 && m_profile.preferredWidth > 0) {
        m_requestedWidth  = m_profile.preferredWidth;
        m_requestedHeight = m_profile.preferredHeight;
    }
    if (m_requestedFps <= 0 && m_profile.preferredFps > 0.0) {
        m_requestedFps = m_profile.preferredFps;
    }

#ifdef HAVE_FFMPEG
    if (!openDirectShow()) {
        return false;
    }

    // Set up watchdog timeout based on device profile
    // Pro devices (DeckLink) get longer timeout due to signal detection
    m_watchdogTimeoutMs = (m_profile.brand == DeviceBrand::Blackmagic) ? 8000 : 5000;
    m_watchdogTripped = false;
#else
    reportError("FFmpeg not available — capture disabled");
    return false;
#endif

    if (m_name.isEmpty()) {
        m_name = m_deviceName;
    }

    resetMetrics();
    setState(InputSourceState::Ready);

    core::Logger::info(QStringLiteral("CaptureDeviceSource: opened '%1' — %2x%3 @ %4fps [profile: %5]")
        .arg(m_deviceName)
        .arg(m_width)
        .arg(m_height)
        .arg(m_fps, 0, 'f', 2)
        .arg(m_profile.profileName));

    return true;
}

void CaptureDeviceSource::close() {
    if (m_state == InputSourceState::Closed) return;

#ifdef HAVE_FFMPEG
    freeResources();
#endif

    m_width = 0;
    m_height = 0;
    m_fps = 0.0;
    m_codecName.clear();
    m_consecutiveErrors = 0;
    m_signalLost = false;

    setState(InputSourceState::Closed);
}

bool CaptureDeviceSource::start() {
    auto cur = m_state.load();
    if (cur != InputSourceState::Ready && cur != InputSourceState::Stopped) {
        core::Logger::warn(QStringLiteral("CaptureDeviceSource: cannot start from state %1")
            .arg(stateToString(cur)));
        return false;
    }

    resetMetrics();
    m_consecutiveErrors = 0;
    m_signalLost = false;
    setState(InputSourceState::Streaming);
    return true;
}

void CaptureDeviceSource::stop() {
    setState(InputSourceState::Stopped);
}

// ─────────────────────────────────────────────────────────────────────────────
// Frame production
// ─────────────────────────────────────────────────────────────────────────────

VideoFrame CaptureDeviceSource::nextFrame() {
    VideoFrame result;

    if (m_state != InputSourceState::Streaming) {
        return result;
    }

#ifdef HAVE_FFMPEG
    if (!m_fmtCtx || !m_codecCtx) return result;

    // Ping watchdog before blocking I/O
    watchdogPing();

    // Read packet from capture device (protected by interrupt callback watchdog)
    int ret = av_read_frame(m_fmtCtx, m_packet);

    // Check if watchdog tripped (device hung)
    if (m_watchdogTripped.load(std::memory_order_relaxed)) {
        core::Logger::error(QStringLiteral(
            "CaptureDeviceSource: WATCHDOG TIMEOUT on '%1' — device hung for >%2ms")
            .arg(m_deviceName).arg(m_watchdogTimeoutMs));
        m_watchdogTripped = false;

        if (!m_signalLost.exchange(true)) {
            emit signalLost();
            emit watchdogTimeout();
        }

        recordFrameDropped();
        return result;
    }

    if (ret < 0) {
        m_consecutiveErrors++;

        const int maxErrors = m_profile.maxConsecutiveErrors;
        if (m_consecutiveErrors >= maxErrors) {
            if (!m_signalLost.exchange(true)) {
                core::Logger::warn(QStringLiteral("CaptureDeviceSource: signal lost on '%1'")
                    .arg(m_deviceName));
                emit signalLost();
            }
        }

        recordFrameDropped();

        // Don't treat as fatal — device might recover
        if (m_consecutiveErrors < maxErrors * 10) {
            return result; // caller retries
        }

        // Too many errors — give up
        reportError(QStringLiteral("Capture device '%1' — too many read errors").arg(m_deviceName));
        return result;
    }

    // Reset error counter on successful read
    if (m_consecutiveErrors > 0) {
        m_consecutiveErrors = 0;
        if (m_signalLost.exchange(false)) {
            core::Logger::info(QStringLiteral("CaptureDeviceSource: signal restored on '%1'")
                .arg(m_deviceName));
            emit signalRestored();
        }
    }

    // Only process video packets
    if (m_packet->stream_index != m_videoStreamIdx) {
        av_packet_unref(m_packet);
        return result;
    }

    // Send packet to decoder
    ret = avcodec_send_packet(m_codecCtx, m_packet);
    av_packet_unref(m_packet);

    if (ret < 0 && ret != AVERROR(EAGAIN)) {
        recordFrameDropped();
        return result;
    }

    // Receive decoded frame
    ret = avcodec_receive_frame(m_codecCtx, m_frame);
    if (ret == AVERROR(EAGAIN) || ret < 0) {
        return result; // Need more packets or error
    }

    // Populate VideoFrame
    result.width       = m_frame->width;
    result.height      = m_frame->height;
    result.format      = mapPixelFormat(m_frame->format);
    result.pts         = m_frame->pts;
    result.duration    = m_frame->duration;
    result.streamIndex = m_videoStreamIdx;
    result.keyFrame    = (m_frame->flags & AV_FRAME_FLAG_KEY) != 0;

    if (m_frame->pts != AV_NOPTS_VALUE) {
        const auto* stream = m_fmtCtx->streams[m_videoStreamIdx];
        result.ptsSec = static_cast<double>(m_frame->pts) * av_q2d(stream->time_base);
    }

    for (int i = 0; i < kMaxPlanes; ++i) {
        result.data[i]     = m_frame->data[i];
        result.linesize[i] = m_frame->linesize[i];
    }

    recordFrameDelivered();

#endif // HAVE_FFMPEG

    return result;
}

// ─────────────────────────────────────────────────────────────────────────────
// FFmpeg DirectShow implementation
// ─────────────────────────────────────────────────────────────────────────────

#ifdef HAVE_FFMPEG

bool CaptureDeviceSource::openDirectShow() {
    // Find dshow input format
    const AVInputFormat* inputFmt = av_find_input_format("dshow");
    if (!inputFmt) {
        reportError("FFmpeg: dshow input format not available");
        return false;
    }

    // ── Build FFmpeg options from device profile ────────────────
    AVDictionary* options = nullptr;
    applyProfileToOptions(&options);

    // Request specific format if set (user override or from profile)
    if (m_requestedWidth > 0 && m_requestedHeight > 0) {
        QString videoSize = QStringLiteral("%1x%2").arg(m_requestedWidth).arg(m_requestedHeight);
        av_dict_set(&options, "video_size", videoSize.toUtf8().constData(), 0);
    }

    if (m_requestedFps > 0) {
        QString fpsStr = QString::number(m_requestedFps, 'f', 2);
        av_dict_set(&options, "framerate", fpsStr.toUtf8().constData(), 0);
    }

    // Request preferred pixel format from profile
    if (!m_profile.preferredPixelFormat.isEmpty()) {
        av_dict_set(&options, "pixel_format",
                    m_profile.preferredPixelFormat.toUtf8().constData(), 0);
    }

    // Build device URL: "video=Device Name"
    QString deviceUrl = QStringLiteral("video=%1").arg(m_deviceName);

    m_fmtCtx = avformat_alloc_context();
    if (!m_fmtCtx) {
        av_dict_free(&options);
        reportError("Failed to allocate AVFormatContext");
        return false;
    }

    // ── Install interrupt callback for watchdog ─────────────────
    m_fmtCtx->interrupt_callback.callback = &CaptureDeviceSource::interruptCallback;
    m_fmtCtx->interrupt_callback.opaque   = this;
    watchdogPing();

    int ret = avformat_open_input(&m_fmtCtx, deviceUrl.toUtf8().constData(),
                                   inputFmt, &options);
    av_dict_free(&options);

    if (ret < 0) {
        char errBuf[256]{};
        av_strerror(ret, errBuf, sizeof(errBuf));
        reportError(QStringLiteral("Cannot open capture device '%1': %2")
            .arg(m_deviceName, QString::fromUtf8(errBuf)));
        m_fmtCtx = nullptr;
        return false;
    }

    // Find streams (minimal probe for low latency)
    ret = avformat_find_stream_info(m_fmtCtx, nullptr);
    if (ret < 0) {
        reportError(QStringLiteral("Cannot find stream info for device '%1'").arg(m_deviceName));
        freeResources();
        return false;
    }

    // Find video stream
    m_videoStreamIdx = av_find_best_stream(m_fmtCtx, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    if (m_videoStreamIdx < 0) {
        reportError(QStringLiteral("No video stream from device '%1'").arg(m_deviceName));
        freeResources();
        return false;
    }

    // Open codec
    const auto* stream   = m_fmtCtx->streams[m_videoStreamIdx];
    const auto* codecPar = stream->codecpar;
    const auto* codec    = avcodec_find_decoder(codecPar->codec_id);

    if (!codec) {
        reportError(QStringLiteral("Unsupported codec from device '%1'").arg(m_deviceName));
        freeResources();
        return false;
    }

    m_codecCtx = avcodec_alloc_context3(codec);
    if (!m_codecCtx) {
        reportError("Failed to allocate codec context");
        freeResources();
        return false;
    }

    ret = avcodec_parameters_to_context(m_codecCtx, codecPar);
    if (ret < 0) {
        reportError("Failed to copy codec parameters");
        freeResources();
        return false;
    }

    // Thread configuration from profile
    m_codecCtx->thread_count = m_profile.decoderThreads; // 0 = auto
    m_codecCtx->thread_type  = FF_THREAD_FRAME | FF_THREAD_SLICE;

    // Low-delay flags — essential for live capture
    m_codecCtx->flags  |= AV_CODEC_FLAG_LOW_DELAY;
    m_codecCtx->flags2 |= AV_CODEC_FLAG2_FAST;

    ret = avcodec_open2(m_codecCtx, codec, nullptr);
    if (ret < 0) {
        char errBuf[256]{};
        av_strerror(ret, errBuf, sizeof(errBuf));
        reportError(QStringLiteral("Cannot open codec for '%1': %2")
            .arg(m_deviceName, QString::fromUtf8(errBuf)));
        freeResources();
        return false;
    }

    // Allocate packet and frame
    m_packet = av_packet_alloc();
    m_frame  = av_frame_alloc();

    if (!m_packet || !m_frame) {
        reportError("Failed to allocate packet/frame");
        freeResources();
        return false;
    }

    // Fill actual format info
    m_width     = m_codecCtx->width;
    m_height    = m_codecCtx->height;
    m_codecName = QString::fromUtf8(avcodec_get_name(m_codecCtx->codec_id));

    if (stream->avg_frame_rate.den > 0) {
        m_fps = av_q2d(stream->avg_frame_rate);
    } else if (stream->r_frame_rate.den > 0) {
        m_fps = av_q2d(stream->r_frame_rate);
    } else {
        m_fps = 30.0; // Default assumption for capture
    }

    // Update metrics
    {
        QMutexLocker lock(&m_metricsMutex);
        m_metrics.codecName = m_codecName;
    }

    return true;
}

void CaptureDeviceSource::applyProfileToOptions(AVDictionary** options) const {
    // ── Buffer size — tuned per device ──────────────────────────
    av_dict_set(options, "rtbufsize",
                m_profile.rtbufsize.toUtf8().constData(), 0);

    // ── Probing — minimal for live capture ──────────────────────
    av_dict_set(options, "probesize",
                QString::number(m_profile.probesize).toUtf8().constData(), 0);
    av_dict_set(options, "analyzeduration",
                QString::number(m_profile.analyzeDuration).toUtf8().constData(), 0);

    // ── Buffering flags ─────────────────────────────────────────
    if (m_profile.nobuffer) {
        av_dict_set(options, "fflags", "nobuffer", 0);
    }
    if (m_profile.lowDelay) {
        av_dict_set(options, "flags", "low_delay", 0);
    }

    core::Logger::info(QStringLiteral("CaptureDeviceSource: applied profile '%1' — rtbufsize=%2, "
                                      "probesize=%3, nobuffer=%4, lowDelay=%5")
        .arg(m_profile.profileName)
        .arg(m_profile.rtbufsize)
        .arg(m_profile.probesize)
        .arg(m_profile.nobuffer ? "yes" : "no")
        .arg(m_profile.lowDelay ? "yes" : "no"));
}

void CaptureDeviceSource::freeResources() {
    if (m_frame)    { av_frame_free(&m_frame); }
    if (m_packet)   { av_packet_free(&m_packet); }
    if (m_codecCtx) { avcodec_free_context(&m_codecCtx); }
    if (m_fmtCtx)   { avformat_close_input(&m_fmtCtx); }
    m_videoStreamIdx = -1;
}

PixelFormat CaptureDeviceSource::mapPixelFormat(int avPixFmt) const {
    switch (avPixFmt) {
        case AV_PIX_FMT_YUV420P:
        case AV_PIX_FMT_YUVJ420P:  return PixelFormat::YUV420P;
        case AV_PIX_FMT_NV12:      return PixelFormat::NV12;
        case AV_PIX_FMT_YUV422P:
        case AV_PIX_FMT_YUVJ422P:  return PixelFormat::YUV422P;
        case AV_PIX_FMT_YUV444P:
        case AV_PIX_FMT_YUVJ444P:  return PixelFormat::YUV444P;
        case AV_PIX_FMT_YUYV422:   return PixelFormat::YUYV422;
        case AV_PIX_FMT_UYVY422:   return PixelFormat::UYVY422;
        case AV_PIX_FMT_RGB24:     return PixelFormat::RGB24;
        case AV_PIX_FMT_RGBA:      return PixelFormat::RGBA32;
        case AV_PIX_FMT_BGR24:     return PixelFormat::BGR24;
        case AV_PIX_FMT_BGRA:      return PixelFormat::BGRA32;
        case AV_PIX_FMT_P010LE:    return PixelFormat::P010LE;
        case AV_PIX_FMT_GRAY8:     return PixelFormat::GRAY8;
        default:                   return PixelFormat::Unknown;
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Watchdog — interrupt callback for blocking FFmpeg I/O
// ─────────────────────────────────────────────────────────────────────────────

int CaptureDeviceSource::interruptCallback(void* opaque) {
    auto* self = static_cast<CaptureDeviceSource*>(opaque);
    if (!self) return 0;

    if (self->isWatchdogExpired()) {
        self->m_watchdogTripped.store(true, std::memory_order_relaxed);
        return 1; // Abort the blocking I/O operation
    }
    return 0;
}

void CaptureDeviceSource::watchdogPing() {
    auto deadline = std::chrono::steady_clock::now()
                  + std::chrono::milliseconds(m_watchdogTimeoutMs);
    m_watchdogDeadline.store(deadline, std::memory_order_relaxed);
}

bool CaptureDeviceSource::isWatchdogExpired() const {
    auto deadline = m_watchdogDeadline.load(std::memory_order_relaxed);
    return std::chrono::steady_clock::now() > deadline;
}

#endif // HAVE_FFMPEG

} // namespace video
