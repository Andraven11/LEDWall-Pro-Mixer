#include "video/file_input_source.h"
#include "core/logger.h"

#include <QFileInfo>

namespace video {

// ─────────────────────────────────────────────────────────────────────────────
// Construction / Destruction
// ─────────────────────────────────────────────────────────────────────────────

FileInputSource::FileInputSource(QObject* parent)
    : InputSource(InputSourceType::VideoFile, parent) {}

FileInputSource::~FileInputSource() {
    close();
}

// ─────────────────────────────────────────────────────────────────────────────
// Lifecycle
// ─────────────────────────────────────────────────────────────────────────────

bool FileInputSource::open() {
    if (m_filePath.isEmpty()) {
        reportError("FileInputSource: no file path set");
        return false;
    }

    QFileInfo fi(m_filePath);
    if (!fi.exists() || !fi.isFile()) {
        reportError(QStringLiteral("File not found: '%1'").arg(m_filePath));
        return false;
    }

    setState(InputSourceState::Opening);

    // Create decoder
    m_decoder = std::make_unique<VideoDecoder>(nullptr);

    connect(m_decoder.get(), &VideoDecoder::errorOccurred,
            this, [this](const QString& msg) {
                reportError(QStringLiteral("Decoder error: %1").arg(msg));
            });

    connect(m_decoder.get(), &VideoDecoder::streamInfoReady,
            this, [this](const StreamInfo& info) {
                m_cachedStreamInfo = info;

                // Update metrics codec name
                QMutexLocker lock(&m_metricsMutex);
                m_metrics.codecName = info.codecName;
            });

    if (!m_decoder->open(m_filePath)) {
        reportError(QStringLiteral("Failed to open file: '%1'").arg(m_filePath));
        m_decoder.reset();
        return false;
    }

    // Cache stream info immediately
    m_cachedStreamInfo = m_decoder->streamInfo();

    // Set display name if not set
    if (m_name.isEmpty()) {
        m_name = fi.fileName();
    }

    resetMetrics();
    setState(InputSourceState::Ready);

    core::Logger::info(QStringLiteral("FileInputSource: opened '%1' — %2x%3 @ %4fps, codec=%5")
        .arg(fi.fileName())
        .arg(m_cachedStreamInfo.width)
        .arg(m_cachedStreamInfo.height)
        .arg(m_cachedStreamInfo.fps, 0, 'f', 2)
        .arg(m_cachedStreamInfo.codecName));

    return true;
}

void FileInputSource::close() {
    if (m_state == InputSourceState::Closed) return;

    if (m_decoder) {
        m_decoder->close();
        m_decoder.reset();
    }

    m_cachedStreamInfo = {};
    setState(InputSourceState::Closed);
}

bool FileInputSource::start() {
    auto cur = m_state.load();
    if (cur != InputSourceState::Ready && cur != InputSourceState::Stopped) {
        core::Logger::warn(QStringLiteral("FileInputSource: cannot start from state %1")
            .arg(stateToString(cur)));
        return false;
    }

    if (m_decoder) {
        m_decoder->resume();
    }

    resetMetrics();
    setState(InputSourceState::Streaming);
    return true;
}

void FileInputSource::stop() {
    if (m_decoder) {
        m_decoder->pause();
    }
    setState(InputSourceState::Stopped);
}

void FileInputSource::pause() {
    if (m_state == InputSourceState::Streaming) {
        if (m_decoder) m_decoder->pause();
        setState(InputSourceState::Paused);
    }
}

void FileInputSource::resume() {
    if (m_state == InputSourceState::Paused) {
        if (m_decoder) m_decoder->resume();
        setState(InputSourceState::Streaming);
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Frame production
// ─────────────────────────────────────────────────────────────────────────────

VideoFrame FileInputSource::nextFrame() {
    if (!m_decoder || m_state != InputSourceState::Streaming) {
        return {};
    }

    VideoFrame frame = m_decoder->decodeNextFrame();

    if (!frame.isValid()) {
        // Check for end-of-stream
        if (m_decoder->state() == DecoderState::EndOfStream) {
            if (m_looping.load()) {
                // Loop: seek back to start and try again
                m_decoder->seekToTimestamp(0.0);
                frame = m_decoder->decodeNextFrame();
                if (frame.isValid()) {
                    recordFrameDelivered();
                    return frame;
                }
            }
            emit endOfStream();
        }
        return {};
    }

    recordFrameDelivered();
    return frame;
}

// ─────────────────────────────────────────────────────────────────────────────
// Seek
// ─────────────────────────────────────────────────────────────────────────────

bool FileInputSource::seekTo(double seconds) {
    if (!m_decoder || !m_decoder->isOpen()) return false;
    return m_decoder->seekToTimestamp(seconds);
}

// ─────────────────────────────────────────────────────────────────────────────
// Stream info accessors
// ─────────────────────────────────────────────────────────────────────────────

int FileInputSource::width() const {
    return m_cachedStreamInfo.width;
}

int FileInputSource::height() const {
    return m_cachedStreamInfo.height;
}

double FileInputSource::fps() const {
    return m_cachedStreamInfo.fps;
}

double FileInputSource::durationSeconds() const {
    return m_cachedStreamInfo.durationSec;
}

QString FileInputSource::codecName() const {
    return m_cachedStreamInfo.codecName;
}

const StreamInfo& FileInputSource::streamInfo() const {
    return m_cachedStreamInfo;
}

} // namespace video
