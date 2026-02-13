#include "compositing/stinger_player.h"
#include "video/video_decoder.h"
#include "core/logger.h"

#include <algorithm>

namespace compositing {

// ─── Construction / destruction ──────────────────────────────────

StingerPlayer::StingerPlayer(QObject* parent)
    : QObject(parent)
    , m_decoder(std::make_unique<video::VideoDecoder>(this))
{
}

StingerPlayer::~StingerPlayer()
{
    stop();
}

// ─── Configuration ───────────────────────────────────────────────

void StingerPlayer::setFilePath(const QString& path)
{
    if (m_filePath == path) return;

    // If currently loaded/playing, stop first
    if (m_playing) stop();
    if (m_loaded)  reset();

    m_filePath = path;
}

void StingerPlayer::setHWAccelManager(video::HWAccelManager* mgr)
{
    m_hwAccelMgr = mgr;
    if (m_decoder)
        m_decoder->setHWAccelManager(mgr);
}

void StingerPlayer::setCutPoint(float point)
{
    m_cutPoint = std::clamp(point, 0.0f, 1.0f);
}

// ─── Playback ────────────────────────────────────────────────────

bool StingerPlayer::load()
{
    if (m_filePath.isEmpty()) {
        emit errorOccurred("Stinger file path is empty");
        return false;
    }

    reset();

    // Apply HW accel if available
    if (m_hwAccelMgr)
        m_decoder->setHWAccelManager(m_hwAccelMgr);

    if (!m_decoder->open(m_filePath)) {
        const QString msg = QString("Failed to open stinger file: %1").arg(m_filePath);
        core::Logger::error(msg);
        emit errorOccurred(msg);
        return false;
    }

    // Cache stream info
    const auto& info = m_decoder->streamInfo();
    m_width       = info.width;
    m_height      = info.height;
    m_fps         = info.fps;
    m_durationSec = info.durationSec;
    m_hasAlpha    = detectAlpha(info.pixelFormat);

    if (m_durationSec <= 0.0) {
        const QString msg = QString("Stinger file has zero/unknown duration: %1").arg(m_filePath);
        core::Logger::warn(msg);
        emit errorOccurred(msg);
        m_decoder->close();
        return false;
    }

    m_loaded = true;
    core::Logger::info(QString("Stinger loaded: %1 (%2x%3, %4s, alpha=%5)")
                           .arg(m_filePath)
                           .arg(m_width)
                           .arg(m_height)
                           .arg(m_durationSec, 0, 'f', 2)
                           .arg(m_hasAlpha ? "yes" : "no"));
    return true;
}

void StingerPlayer::start()
{
    if (!m_loaded) {
        core::Logger::warn("StingerPlayer::start() called but not loaded");
        return;
    }

    // Seek back to the beginning
    m_decoder->seekToTimestamp(0.0);

    m_playing         = true;
    m_cutPointReached = false;
    m_progress        = 0.0f;
    m_nextFrameTimeSec = 0.0;
    m_playbackTimer.start();

    core::Logger::debug("Stinger playback started");
}

void StingerPlayer::stop()
{
    if (!m_playing) return;

    m_playing         = false;
    m_cutPointReached = false;
    m_progress        = 0.0f;

    core::Logger::debug("Stinger playback stopped");
}

video::OwnedVideoFrame StingerPlayer::tick()
{
    if (!m_playing || !m_loaded)
        return {};

    // Update progress from elapsed wall-clock time
    const double elapsedSec = m_playbackTimer.elapsed() / 1000.0;
    m_progress = static_cast<float>(
        std::clamp(elapsedSec / m_durationSec, 0.0, 1.0));

    // Check if stinger duration exceeded
    if (elapsedSec >= m_durationSec) {
        m_playing  = false;
        m_progress = 1.0f;
        core::Logger::debug("Stinger playback finished (duration exceeded)");
        emit finished();
        return {};
    }

    // Frame-rate pacing: only decode when enough time has elapsed
    const double frameDuration = (m_fps > 0.0) ? (1.0 / m_fps) : (1.0 / 30.0);
    if (elapsedSec < m_nextFrameTimeSec) {
        // Not yet time for a new frame — caller should reuse last frame
        return {};
    }
    m_nextFrameTimeSec += frameDuration;

    // Decode next frame
    video::VideoFrame raw = m_decoder->decodeNextFrame();
    if (!raw.isValid()) {
        // End of stinger video
        m_playing  = false;
        m_progress = 1.0f;
        core::Logger::debug("Stinger playback finished (EOF)");
        emit finished();
        return {};
    }

    // Check cut point crossing
    if (!m_cutPointReached && m_progress >= m_cutPoint) {
        m_cutPointReached = true;
        core::Logger::debug(QString("Stinger cut point reached at progress=%1")
                                .arg(m_progress, 0, 'f', 3));
        emit cutPointReached();
    }

    // Emit raw frame signal (for external consumers — valid only in direct connection)
    emit frameReady(raw);

    // Return owned copy so caller can hold it beyond decoder lifetime
    return video::OwnedVideoFrame(raw);
}

// ─── State helpers ───────────────────────────────────────────────

void StingerPlayer::reset()
{
    m_playing         = false;
    m_loaded          = false;
    m_cutPointReached = false;
    m_progress        = 0.0f;
    m_width           = 0;
    m_height          = 0;
    m_durationSec     = 0.0;
    m_fps             = 0.0;
    m_hasAlpha        = false;
    m_nextFrameTimeSec = 0.0;

    if (m_decoder)
        m_decoder->close();
}

bool StingerPlayer::detectAlpha(video::PixelFormat fmt)
{
    switch (fmt) {
        case video::PixelFormat::RGBA32:
        case video::PixelFormat::BGRA32:
            return true;
        default:
            return false;
    }
}

} // namespace compositing
