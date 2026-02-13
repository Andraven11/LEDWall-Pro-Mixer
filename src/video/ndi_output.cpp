// ═══════════════════════════════════════════════════════════════════════════════
//  NDISender — implementation
// ═══════════════════════════════════════════════════════════════════════════════
#include "video/ndi_output.h"
#include "video/ndi_manager.h"
#include "core/logger.h"

#include <QMutexLocker>
#include <cstring>

namespace video {

// ─── Construction / Destruction ─────────────────────────────────────────────

NDISender::NDISender(NDIManager* ndiManager,
                     const QString& sendName,
                     QObject* parent)
    : display::OutputTarget(QStringLiteral("ndi_output"), parent)
    , m_ndiManager(ndiManager)
    , m_sendName(sendName)
{
    setName(sendName);
}

NDISender::~NDISender()
{
    closeOutput();
}

// ─── Open / Close ───────────────────────────────────────────────────────────

bool NDISender::openOutput()
{
#ifdef HAVE_NDI
    if (m_outputActive.load())
        return true;

    if (!m_ndiManager || !m_ndiManager->isNDIAvailable()) {
        core::Logger::warn("NDISender: NDI Runtime not available — cannot open sender");
        emit outputError(QStringLiteral("NDI Runtime not available"));
        return false;
    }

    if (!m_ndiManager->fn_send_create) {
        core::Logger::warn("NDISender: NDI send_create function not available");
        emit outputError(QStringLiteral("NDI send functions not loaded"));
        return false;
    }

    NDIlib_send_create_t sendCreate;
    QByteArray nameUtf8 = m_sendName.toUtf8();
    sendCreate.p_ndi_name  = nameUtf8.constData();
    sendCreate.p_groups    = nullptr;
    sendCreate.clock_video = true;
    sendCreate.clock_audio = true;

    m_sender = m_ndiManager->fn_send_create(&sendCreate);
    if (!m_sender) {
        core::Logger::error(QStringLiteral("NDISender: failed to create NDI sender '%1'")
            .arg(m_sendName));
        emit outputError(QStringLiteral("Failed to create NDI sender"));
        return false;
    }

    m_outputActive.store(true);

    core::Logger::info(QStringLiteral("NDISender: sender '%1' active — visible on network")
        .arg(m_sendName));
    emit outputStarted();
    return true;

#else
    core::Logger::info("NDISender: NDI not compiled (ENABLE_NDI=OFF)");
    return false;
#endif
}

void NDISender::closeOutput()
{
    if (!m_outputActive.load())
        return;

    m_outputActive.store(false);
    releaseResources();

    core::Logger::info(QStringLiteral("NDISender: sender '%1' closed").arg(m_sendName));
    emit outputStopped();
}

// ─── Frame delivery ─────────────────────────────────────────────────────────

bool NDISender::deliverFrame(const uint8_t* frameData, int w, int h, int stride,
                             int fpsN, int fpsD)
{
#ifdef HAVE_NDI
    if (!m_outputActive.load() || !m_sender || !m_ndiManager)
        return false;

    if (!m_ndiManager->fn_send_video)
        return false;

    QMutexLocker lock(&m_sendMutex);

    NDIlib_video_frame_v2_t videoFrame;
    videoFrame.xres                = w;
    videoFrame.yres                = h;
    videoFrame.FourCC              = NDIlib_FourCC_video_type_BGRA;
    videoFrame.frame_rate_N        = fpsN;
    videoFrame.frame_rate_D        = fpsD;
    videoFrame.picture_aspect_ratio = (h > 0) ? static_cast<float>(w) / static_cast<float>(h) : 1.0f;
    videoFrame.frame_format_type   = NDIlib_frame_format_type_progressive;
    videoFrame.timecode            = 0;  // auto-timestamp
    videoFrame.p_data              = const_cast<uint8_t*>(frameData);
    videoFrame.line_stride_in_bytes = stride;
    videoFrame.p_metadata          = nullptr;
    videoFrame.timestamp           = 0;

    m_ndiManager->fn_send_video(m_sender, &videoFrame);
    return true;

#else
    Q_UNUSED(frameData); Q_UNUSED(w); Q_UNUSED(h); Q_UNUSED(stride);
    Q_UNUSED(fpsN); Q_UNUSED(fpsD);
    return false;
#endif
}

bool NDISender::sendAudio(const float* data, int channels, int samples, int sampleRate)
{
#ifdef HAVE_NDI
    if (!m_outputActive.load() || !m_sender || !m_ndiManager)
        return false;

    if (!m_ndiManager->fn_send_audio)
        return false;

    QMutexLocker lock(&m_sendMutex);

    NDIlib_audio_frame_v3_t audioFrame;
    audioFrame.sample_rate            = sampleRate;
    audioFrame.no_channels            = channels;
    audioFrame.no_samples             = samples;
    audioFrame.timecode               = 0;  // auto
    audioFrame.FourCC                 = NDIlib_FourCC_audio_type_FLTI; // interleaved
    audioFrame.channel_stride_in_bytes = samples * static_cast<int>(sizeof(float));
    audioFrame.p_data                 = const_cast<float*>(data);
    audioFrame.p_metadata             = nullptr;
    audioFrame.timestamp              = 0;

    m_ndiManager->fn_send_audio(m_sender, &audioFrame);
    return true;

#else
    Q_UNUSED(data); Q_UNUSED(channels); Q_UNUSED(samples); Q_UNUSED(sampleRate);
    return false;
#endif
}

// ─── Cleanup ────────────────────────────────────────────────────────────────

void NDISender::releaseResources()
{
#ifdef HAVE_NDI
    if (m_sender && m_ndiManager && m_ndiManager->fn_send_destroy) {
        m_ndiManager->fn_send_destroy(m_sender);
        m_sender = nullptr;
    }
#endif
}

} // namespace video
