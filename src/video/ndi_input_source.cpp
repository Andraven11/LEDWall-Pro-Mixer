// ═══════════════════════════════════════════════════════════════════════════════
//  NDIInputSource — implementation
// ═══════════════════════════════════════════════════════════════════════════════
#include "video/ndi_input_source.h"
#include "video/ndi_manager.h"
#include "core/logger.h"

#include <QMutexLocker>
#include <QThread>
#include <QElapsedTimer>

#include <cstring>

namespace video {

// ─── Construction / Destruction ─────────────────────────────────────────────

NDIInputSource::NDIInputSource(NDIManager* ndiManager,
                               const QString& sourceName,
                               const QString& sourceUrl,
                               QObject* parent)
    : InputSource(InputSourceType::NDI, parent)
    , m_ndiManager(ndiManager)
    , m_sourceName(sourceName)
    , m_sourceUrl(sourceUrl)
{
    setName(sourceName);
}

NDIInputSource::~NDIInputSource()
{
    stop();
    close();
}

// ─── Lifecycle ──────────────────────────────────────────────────────────────

bool NDIInputSource::open()
{
    if (state() != InputSourceState::Created &&
        state() != InputSourceState::Closed) {
        return state() == InputSourceState::Ready ||
               state() == InputSourceState::Streaming;
    }

    setState(InputSourceState::Opening);

#ifdef HAVE_NDI
    if (!m_ndiManager || !m_ndiManager->isNDIAvailable()) {
        reportError("NDI Runtime not available");
        return false;
    }

    if (!m_ndiManager->fn_recv_create) {
        reportError("NDI recv_create function not available");
        return false;
    }

    // Create NDI receiver
    NDIlib_recv_create_v3_t recvCreate;
    // Set the source name
    QByteArray nameUtf8 = m_sourceName.toUtf8();
    QByteArray urlUtf8  = m_sourceUrl.toUtf8();

    NDIlib_source_t ndiSource;
    ndiSource.p_ndi_name    = nameUtf8.constData();
    ndiSource.p_url_address = urlUtf8.isEmpty() ? nullptr : urlUtf8.constData();

    recvCreate.source_to_connect_to = ndiSource;
    recvCreate.color_format         = NDIlib_recv_color_format_UYVY_BGRA;
    recvCreate.bandwidth            = NDIlib_recv_bandwidth_highest;
    recvCreate.allow_video_fields   = false;   // progressive only

    QByteArray recvName = QStringLiteral("LEDWall Pro Mixer - %1").arg(m_sourceName).toUtf8();
    recvCreate.p_ndi_recv_name = recvName.constData();

    m_receiver = m_ndiManager->fn_recv_create(&recvCreate);
    if (!m_receiver) {
        reportError(QStringLiteral("Failed to create NDI receiver for '%1'").arg(m_sourceName));
        return false;
    }

    core::Logger::info(QStringLiteral("NDIInputSource: opened receiver for '%1'").arg(m_sourceName));
    setState(InputSourceState::Ready);
    return true;

#else
    reportError("NDI support not compiled (ENABLE_NDI=OFF)");
    return false;
#endif
}

void NDIInputSource::close()
{
    if (state() == InputSourceState::Streaming)
        stop();

    releaseResources();
    setState(InputSourceState::Closed);
}

bool NDIInputSource::start()
{
    if (state() != InputSourceState::Ready) {
        core::Logger::warn("NDIInputSource: cannot start — not in Ready state");
        return false;
    }

#ifdef HAVE_NDI
    if (!m_receiver) {
        reportError("NDI receiver not created");
        return false;
    }

    m_capturing.store(true);
    setState(InputSourceState::Streaming);

    // Launch capture on a dedicated thread
    m_captureThread.reset(QThread::create([this]() {
        captureLoop();
    }));

    m_captureThread->start();

    core::Logger::info(QStringLiteral("NDIInputSource: started capturing '%1'").arg(m_sourceName));
    return true;
#else
    reportError("NDI support not compiled");
    return false;
#endif
}

void NDIInputSource::stop()
{
    if (state() != InputSourceState::Streaming)
        return;

    m_capturing.store(false);

    // Wake up nextFrame() waiters
    m_queueCond.wakeAll();

    if (m_captureThread && m_captureThread->isRunning()) {
        // No event loop — thread exits when captureLoop() returns
        // after m_capturing goes false and recv_capture times out.
        if (!m_captureThread->wait(5000)) {
            core::Logger::warn("NDIInputSource: capture thread did not stop — terminating");
            m_captureThread->terminate();
            m_captureThread->wait(1000);
        }
    }
    m_captureThread.reset();

    // Clear frame queue
    {
        QMutexLocker lock(&m_queueMutex);
        m_frameQueue.clear();
    }

    setState(InputSourceState::Stopped);
    core::Logger::info(QStringLiteral("NDIInputSource: stopped '%1'").arg(m_sourceName));
}

// ─── Frame production ───────────────────────────────────────────────────────

VideoFrame NDIInputSource::nextFrame()
{
    QMutexLocker lock(&m_queueMutex);

    // Wait for a frame (up to 100 ms)
    if (m_frameQueue.empty()) {
        m_queueCond.wait(&m_queueMutex, 100);
    }

    if (m_frameQueue.empty()) {
        return {};   // timeout — return invalid frame
    }

    m_currentFrame = std::move(m_frameQueue.front());
    m_frameQueue.pop_front();
    recordFrameDelivered();
    return m_currentFrame.frame();
}

// ─── Stream info ────────────────────────────────────────────────────────────

int NDIInputSource::width() const { return m_width.load(); }
int NDIInputSource::height() const { return m_height.load(); }
double NDIInputSource::fps() const { return m_fps.load(); }

QString NDIInputSource::codecName() const
{
    return QStringLiteral("NDI");
}

// ─── Tally ──────────────────────────────────────────────────────────────────

void NDIInputSource::setTally(bool onProgram, bool onPreview)
{
#ifdef HAVE_NDI
    if (!m_receiver || !m_ndiManager || !m_ndiManager->fn_recv_set_tally)
        return;

    NDIlib_tally_t tally;
    tally.on_program = onProgram;
    tally.on_preview = onPreview;
    m_ndiManager->fn_recv_set_tally(m_receiver, &tally);
#else
    Q_UNUSED(onProgram);
    Q_UNUSED(onPreview);
#endif
}

// ─── Capture loop (runs on m_captureThread) ─────────────────────────────────

void NDIInputSource::captureLoop()
{
#ifdef HAVE_NDI
    if (!m_ndiManager || !m_receiver) {
        m_capturing.store(false);
        return;
    }

    auto& mgr = *m_ndiManager;
    QElapsedTimer lastFrameTimer;
    lastFrameTimer.start();
    int reconnectAttempts = 0;

    while (m_capturing.load()) {
        // Guard: if receiver is null (from failed reconnect), wait and retry
        if (!m_receiver) {
            if (reconnectAttempts >= kMaxReconnectAttempts) {
                core::Logger::error(QStringLiteral(
                    "NDIInputSource: giving up on '%1' after %2 reconnect attempts")
                    .arg(m_sourceName).arg(kMaxReconnectAttempts));
                m_capturing.store(false);
                break;
            }
            QThread::msleep(kReconnectDelayMs);
            if (!m_capturing.load()) break;
            ++reconnectAttempts;
            core::Logger::info(QStringLiteral(
                "NDIInputSource: reconnect attempt %1/%2 on '%3'")
                .arg(reconnectAttempts).arg(kMaxReconnectAttempts).arg(m_sourceName));
            if (attemptReconnect()) {
                lastFrameTimer.restart();
            }
            continue;
        }

        NDIlib_video_frame_v2_t videoFrame;
        NDIlib_audio_frame_v3_t audioFrame;

        NDIlib_frame_type_e frameType = mgr.fn_recv_capture(
            m_receiver, &videoFrame, &audioFrame, nullptr, 50);  // 50 ms timeout

        // ── Connection timeout detection ─────────────────────────
        if (frameType == NDIlib_frame_type_none) {
            if (lastFrameTimer.elapsed() > kTimeoutThresholdMs) {
                // Emit signal once on first detection
                if (!m_connectionLost.load(std::memory_order_relaxed)) {
                    m_connectionLost.store(true, std::memory_order_relaxed);
                    core::Logger::warn(QStringLiteral(
                        "NDIInputSource: connection lost on '%1' — no frames for %2ms")
                        .arg(m_sourceName).arg(lastFrameTimer.elapsed()));
                    emit connectionLost(m_sourceName);
                }

                // Attempt reconnection (on every timeout cycle, up to max)
                if (reconnectAttempts < kMaxReconnectAttempts) {
                    QThread::msleep(kReconnectDelayMs);
                    if (!m_capturing.load()) break;
                    ++reconnectAttempts;
                    core::Logger::info(QStringLiteral(
                        "NDIInputSource: reconnect attempt %1/%2 on '%3'")
                        .arg(reconnectAttempts).arg(kMaxReconnectAttempts)
                        .arg(m_sourceName));
                    if (attemptReconnect()) {
                        lastFrameTimer.restart();
                    }
                } else {
                    core::Logger::error(QStringLiteral(
                        "NDIInputSource: giving up on '%1' after %2 reconnect attempts")
                        .arg(m_sourceName).arg(kMaxReconnectAttempts));
                    m_capturing.store(false);
                    break;
                }
            }
            continue;
        }

        switch (frameType) {
        case NDIlib_frame_type_video: {
            // Recover from connection loss
            if (m_connectionLost.exchange(false, std::memory_order_relaxed)) {
                reconnectAttempts = 0;
                core::Logger::info(QStringLiteral(
                    "NDIInputSource: connection restored on '%1'").arg(m_sourceName));
                emit connectionRestored(m_sourceName);
            }
            lastFrameTimer.restart();
            // Update stream info on first frame or change
            if (videoFrame.xres != m_width.load() || videoFrame.yres != m_height.load()) {
                m_width.store(videoFrame.xres);
                m_height.store(videoFrame.yres);

                double newFps = (videoFrame.frame_rate_D > 0)
                    ? static_cast<double>(videoFrame.frame_rate_N) / videoFrame.frame_rate_D
                    : 30.0;
                m_fps.store(newFps);

                core::Logger::info(QStringLiteral("NDIInputSource: format %1x%2 @ %3 fps (FourCC=0x%4)")
                    .arg(videoFrame.xres)
                    .arg(videoFrame.yres)
                    .arg(newFps, 0, 'f', 2)
                    .arg(static_cast<uint32_t>(videoFrame.FourCC), 8, 16, QChar('0')));

                if (!m_firstFrameDelivered) {
                    m_firstFrameDelivered = true;
                    emit firstFrameReady();
                }

                emit formatChanged(videoFrame.xres, videoFrame.yres, newFps);
            }

            // Determine pixel format
            PixelFormat pixFmt = PixelFormat::BGRA32;
            switch (videoFrame.FourCC) {
            case NDIlib_FourCC_video_type_UYVY:
                pixFmt = PixelFormat::UYVY422;
                break;
            case NDIlib_FourCC_video_type_BGRA:
            case NDIlib_FourCC_video_type_BGRX:
                pixFmt = PixelFormat::BGRA32;
                break;
            case NDIlib_FourCC_video_type_RGBA:
            case NDIlib_FourCC_video_type_RGBX:
                pixFmt = PixelFormat::RGBA32;
                break;
            case NDIlib_FourCC_video_type_NV12:
                pixFmt = PixelFormat::NV12;
                break;
            case NDIlib_FourCC_video_type_I420:
                pixFmt = PixelFormat::YUV420P;
                break;
            default:
                pixFmt = PixelFormat::BGRA32;
                break;
            }

            // Build a (non-owning) VideoFrame from the NDI buffer
            VideoFrame vf;
            vf.width    = videoFrame.xres;
            vf.height   = videoFrame.yres;
            vf.format   = pixFmt;
            vf.data[0]  = videoFrame.p_data;
            vf.linesize[0] = videoFrame.line_stride_in_bytes;
            vf.pts      = videoFrame.timecode;
            vf.keyFrame = true;

            // Handle multi-plane for NV12 / I420
            if (pixFmt == PixelFormat::NV12) {
                // Y plane is data[0], UV plane follows
                vf.data[1]    = videoFrame.p_data + videoFrame.line_stride_in_bytes * videoFrame.yres;
                vf.linesize[1] = videoFrame.line_stride_in_bytes;
            } else if (pixFmt == PixelFormat::YUV420P) {
                int ySize = videoFrame.line_stride_in_bytes * videoFrame.yres;
                int uvStride = videoFrame.line_stride_in_bytes / 2;
                int uvHeight = videoFrame.yres / 2;
                vf.data[1]    = videoFrame.p_data + ySize;
                vf.linesize[1] = uvStride;
                vf.data[2]    = videoFrame.p_data + ySize + uvStride * uvHeight;
                vf.linesize[2] = uvStride;
            }

            // Deep-copy into OwnedVideoFrame and enqueue
            OwnedVideoFrame owned(vf);

            {
                QMutexLocker lock(&m_queueMutex);

                // Drop oldest if queue is full (backpressure)
                while (static_cast<int>(m_frameQueue.size()) >= kMaxQueuedFrames) {
                    m_frameQueue.pop_front();
                    recordFrameDropped();
                }

                m_frameQueue.push_back(std::move(owned));
                m_queueCond.wakeOne();
            }

            // Free the NDI video frame
            if (mgr.fn_recv_free_video)
                mgr.fn_recv_free_video(m_receiver, &videoFrame);

            break;
        }

        case NDIlib_frame_type_audio: {
            // Emit audio data for potential mixer integration
            if (audioFrame.p_data && audioFrame.no_samples > 0) {
                emit audioFrameReceived(
                    audioFrame.p_data,
                    audioFrame.no_channels,
                    audioFrame.no_samples,
                    audioFrame.sample_rate);
            }

            // Free the NDI audio frame
            if (mgr.fn_recv_free_audio)
                mgr.fn_recv_free_audio(m_receiver, &audioFrame);
            break;
        }

        case NDIlib_frame_type_error:
            core::Logger::warn(QStringLiteral("NDIInputSource: error on source '%1'")
                .arg(m_sourceName));
            break;

        case NDIlib_frame_type_status_change:
            core::Logger::info(QStringLiteral("NDIInputSource: status change on '%1'")
                .arg(m_sourceName));
            break;

        default:
            break;
        }
    }

#else
    // NDI not compiled — nothing to do
#endif
}

// ─── Reconnect ──────────────────────────────────────────────────────────────

bool NDIInputSource::attemptReconnect()
{
#ifdef HAVE_NDI
    if (!m_ndiManager || !m_ndiManager->fn_recv_create) return false;

    // Destroy current receiver
    if (m_receiver && m_ndiManager->fn_recv_destroy) {
        m_ndiManager->fn_recv_destroy(m_receiver);
        m_receiver = nullptr;
    }

    // Re-create receiver with same parameters
    NDIlib_recv_create_v3_t recvCreate;
    QByteArray nameUtf8 = m_sourceName.toUtf8();
    QByteArray urlUtf8  = m_sourceUrl.toUtf8();

    NDIlib_source_t ndiSource;
    ndiSource.p_ndi_name    = nameUtf8.constData();
    ndiSource.p_url_address = urlUtf8.isEmpty() ? nullptr : urlUtf8.constData();

    recvCreate.source_to_connect_to = ndiSource;
    recvCreate.color_format         = NDIlib_recv_color_format_UYVY_BGRA;
    recvCreate.bandwidth            = NDIlib_recv_bandwidth_highest;
    recvCreate.allow_video_fields   = false;

    QByteArray recvName = QStringLiteral("LEDWall Pro Mixer - %1").arg(m_sourceName).toUtf8();
    recvCreate.p_ndi_recv_name = recvName.constData();

    m_receiver = m_ndiManager->fn_recv_create(&recvCreate);
    return m_receiver != nullptr;
#else
    return false;
#endif
}

// ─── Cleanup ────────────────────────────────────────────────────────────────

void NDIInputSource::releaseResources()
{
#ifdef HAVE_NDI
    if (m_receiver && m_ndiManager && m_ndiManager->fn_recv_destroy) {
        m_ndiManager->fn_recv_destroy(m_receiver);
        m_receiver = nullptr;
    }
#endif

    QMutexLocker lock(&m_queueMutex);
    m_frameQueue.clear();
}

} // namespace video
