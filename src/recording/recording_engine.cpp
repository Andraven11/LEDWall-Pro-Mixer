#include "recording/recording_engine.h"
#include "core/logger.h"

#include <QMutexLocker>
#include <QDir>
#include <QDateTime>
#include <QCoreApplication>

#include <algorithm>
#include <cstring>

namespace recording {

// ═══════════════════════════════════════════════════════════════════════════════
//  RecordingConfig
// ═══════════════════════════════════════════════════════════════════════════════

QJsonObject RecordingConfig::toJson() const {
    QJsonObject j;
    j[QStringLiteral("outputDir")]       = outputDir;
    j[QStringLiteral("filePrefix")]      = filePrefix;
    j[QStringLiteral("container")]       = static_cast<int>(container);
    j[QStringLiteral("quality")]         = static_cast<int>(quality);
    j[QStringLiteral("videoCodec")]      = static_cast<int>(videoCodec);
    j[QStringLiteral("audioCodec")]      = static_cast<int>(audioCodec);
    j[QStringLiteral("fps")]             = fps;
    j[QStringLiteral("width")]           = width;
    j[QStringLiteral("height")]          = height;
    j[QStringLiteral("enableSplit")]     = enableSplit;
    j[QStringLiteral("splitDurationMin")]= splitDurationMin;
    j[QStringLiteral("splitSizeMB")]     = static_cast<int>(splitSizeMB);
    j[QStringLiteral("maxQueueFrames")]  = maxQueueFrames;
    j[QStringLiteral("crf")]             = crf;
    j[QStringLiteral("videoBitrate")]    = videoBitrate;
    return j;
}

RecordingConfig RecordingConfig::fromJson(const QJsonObject& json) {
    RecordingConfig c;
    c.outputDir       = json[QStringLiteral("outputDir")].toString();
    c.filePrefix      = json[QStringLiteral("filePrefix")].toString(QStringLiteral("recording"));
    c.container       = static_cast<ContainerFormat>(json[QStringLiteral("container")].toInt(0));
    c.quality         = static_cast<RecordingQuality>(json[QStringLiteral("quality")].toInt(2));
    c.videoCodec      = static_cast<VideoCodec>(json[QStringLiteral("videoCodec")].toInt(0));
    c.audioCodec      = static_cast<AudioCodec>(json[QStringLiteral("audioCodec")].toInt(0));
    c.fps             = json[QStringLiteral("fps")].toInt(30);
    c.width           = json[QStringLiteral("width")].toInt(0);
    c.height          = json[QStringLiteral("height")].toInt(0);
    c.enableSplit     = json[QStringLiteral("enableSplit")].toBool(false);
    c.splitDurationMin= json[QStringLiteral("splitDurationMin")].toInt(0);
    c.splitSizeMB     = json[QStringLiteral("splitSizeMB")].toInt(0);
    c.maxQueueFrames  = json[QStringLiteral("maxQueueFrames")].toInt(30);
    c.crf             = json[QStringLiteral("crf")].toInt(-1);
    c.videoBitrate    = json[QStringLiteral("videoBitrate")].toInt(-1);
    return c;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Construction / Destruction
// ═══════════════════════════════════════════════════════════════════════════════

RecordingEngine::RecordingEngine(QObject* parent)
    : QObject(parent) {
}

RecordingEngine::~RecordingEngine() {
    shutdown();
}

bool RecordingEngine::initialize() {
    if (m_initialized) return true;

    core::Logger::info(QStringLiteral("RecordingEngine: initializing"));

    // Probe available HW encoders
    const auto hwEncoders = Encoder::availableHWEncoders();
    if (hwEncoders.isEmpty()) {
        core::Logger::info(QStringLiteral("RecordingEngine: no HW encoders found, will use software"));
    } else {
        core::Logger::info(QStringLiteral("RecordingEngine: HW encoders available: %1")
                               .arg(hwEncoders.join(QStringLiteral(", "))));
    }

    m_initialized = true;
    return true;
}

void RecordingEngine::shutdown() {
    if (m_state == State::Recording || m_state == State::Paused) {
        stopRecording();
    }

    m_initialized = false;
    core::Logger::info(QStringLiteral("RecordingEngine: shutdown"));
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Start / Stop / Pause
// ═══════════════════════════════════════════════════════════════════════════════

bool RecordingEngine::startRecording(const RecordingConfig& config,
                                      int programWidth, int programHeight) {
    if (m_state == State::Recording || m_state == State::Paused) {
        core::Logger::warn(QStringLiteral("RecordingEngine: already recording"));
        return false;
    }

    m_config = config;
    m_programWidth  = (config.width > 0) ? config.width : programWidth;
    m_programHeight = (config.height > 0) ? config.height : programHeight;

    // Generate output path
    m_currentOutputPath = generateOutputPath(config);

    core::Logger::info(QStringLiteral("RecordingEngine: starting recording to %1")
                           .arg(m_currentOutputPath));

    m_state = State::Starting;
    emit stateChanged(m_state);

    // Build encoder config
    EncoderConfig encConfig = buildEncoderConfig(m_programWidth, m_programHeight);

    // Create encoder
    m_encoder = std::make_unique<Encoder>(nullptr);

    if (!m_encoder->open(m_currentOutputPath, encConfig)) {
        core::Logger::error(QStringLiteral("RecordingEngine: failed to open encoder"));

        // Try fallback to software encoder
        if (encConfig.isHWAccelerated()) {
            core::Logger::info(QStringLiteral("RecordingEngine: falling back to software encoder"));
            encConfig.videoCodec = VideoCodec::H264_Software;
            m_encoder = std::make_unique<Encoder>(nullptr);
            if (!m_encoder->open(m_currentOutputPath, encConfig)) {
                m_state = State::Error;
                emit stateChanged(m_state);
                emit recordingError(QStringLiteral("Failed to open encoder (HW and SW)"));
                return false;
            }
        } else {
            m_state = State::Error;
            emit stateChanged(m_state);
            emit recordingError(QStringLiteral("Failed to open software encoder"));
            return false;
        }
    }

    // Reset counters
    m_framesSubmitted = 0;
    m_framesDropped   = 0;
    m_framesEncoded   = 0;
    m_audioSamplesSubmitted = 0;

    // Clear queues and pre-allocate frame pool (avoids per-frame heap alloc)
    {
        QMutexLocker lock(&m_queueMutex);
        m_frameQueue.clear();
        m_freeFrames.clear();

        // Pre-allocate maxQueueFrames buffers at expected frame size
        const size_t frameBytes = static_cast<size_t>(m_programWidth) * 4 * m_programHeight;
        for (int i = 0; i < m_config.maxQueueFrames; ++i) {
            QueuedFrame f;
            f.data.reserve(frameBytes);
            m_freeFrames.push_back(std::move(f));
        }
    }
    {
        QMutexLocker lock(&m_audioQueueMutex);
        m_audioQueue.clear();
        m_freeAudio.clear();
    }

    // Start encode thread
    m_state = State::Recording;

    m_encodeThread.reset(QThread::create([this]() {
        encodeThreadFunc();
    }));
    m_encodeThread->setObjectName(QStringLiteral("RecordingEncodeThread"));
    m_encodeThread->start(QThread::HighPriority);

    m_recordingTimer.start();
    emit stateChanged(m_state);
    emit recordingStarted(m_currentOutputPath);

    core::Logger::info(QStringLiteral("RecordingEngine: recording started — %1x%2@%3fps %4")
                           .arg(m_programWidth).arg(m_programHeight)
                           .arg(m_config.fps)
                           .arg(encConfig.videoCodecName()));
    return true;
}

void RecordingEngine::stopRecording() {
    if (m_state != State::Recording && m_state != State::Paused) {
        return;
    }

    core::Logger::info(QStringLiteral("RecordingEngine: stopping recording..."));

    m_state = State::Stopping;
    emit stateChanged(m_state);

    // Wake up encode thread so it can exit
    m_queueCV.notify_all();

    // Wait for encode thread to finish
    if (m_encodeThread && m_encodeThread->isRunning()) {
        if (!m_encodeThread->wait(10000)) {
            core::Logger::error("RecordingEngine: encode thread did not stop within timeout — terminating");
            m_encodeThread->terminate();
            m_encodeThread->wait(2000);
        }
    }
    m_encodeThread.reset();

    // Close encoder (flush + write trailer)
    if (m_encoder) {
        m_encoder->close();
        m_encoder.reset();
    }

    const double duration = m_recordingTimer.elapsed() / 1000.0;

    m_state = State::Idle;
    emit stateChanged(m_state);
    emit recordingStopped(m_currentOutputPath, duration);

    core::Logger::info(QStringLiteral("RecordingEngine: recording stopped — %1s, %2 frames, %3 dropped")
                           .arg(duration, 0, 'f', 1)
                           .arg(m_framesEncoded.load())
                           .arg(m_framesDropped.load()));
}

void RecordingEngine::pauseRecording() {
    if (m_state != State::Recording) return;
    m_state = State::Paused;
    emit stateChanged(m_state);
    core::Logger::info(QStringLiteral("RecordingEngine: paused"));
}

void RecordingEngine::resumeRecording() {
    if (m_state != State::Paused) return;
    m_state = State::Recording;
    emit stateChanged(m_state);
    core::Logger::info(QStringLiteral("RecordingEngine: resumed"));
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Frame submission (called from render thread — must be fast)
// ═══════════════════════════════════════════════════════════════════════════════

void RecordingEngine::submitFrame(const uint8_t* rgbaData, int linesize,
                                   int width, int height) {
    if (m_state != State::Recording) return;

    const int64_t pts = m_framesSubmitted.load();

    // Copy frame data
    const size_t dataSize = static_cast<size_t>(linesize * height);

    {
        QMutexLocker lock(&m_queueMutex);

        // Drop frame if queue is full
        if (static_cast<int>(m_frameQueue.size()) >= m_config.maxQueueFrames) {
            m_framesDropped.fetch_add(1);
            return;
        }

        // Recycle a buffer from the free list (avoids heap alloc when size matches)
        QueuedFrame frame;
        if (!m_freeFrames.empty()) {
            frame = std::move(m_freeFrames.back());
            m_freeFrames.pop_back();
        }

        frame.data.resize(dataSize);
        std::memcpy(frame.data.data(), rgbaData, dataSize);
        frame.linesize = linesize;
        frame.pts = pts;

        m_frameQueue.push_back(std::move(frame));
    }

    m_framesSubmitted.fetch_add(1);
    m_queueCV.notify_one();

    Q_UNUSED(width);
    Q_UNUSED(height);
}

void RecordingEngine::submitAudio(const float* samples, int sampleCount) {
    if (m_state != State::Recording) return;

    const int64_t pts = m_audioSamplesSubmitted.load();

    QMutexLocker lock(&m_audioQueueMutex);

    // Recycle a buffer from the free list
    QueuedAudio audio;
    if (!m_freeAudio.empty()) {
        audio = std::move(m_freeAudio.back());
        m_freeAudio.pop_back();
    }

    const int channels = 2; // stereo
    const size_t floatCount = static_cast<size_t>(sampleCount) * channels;
    audio.data.resize(floatCount);
    std::memcpy(audio.data.data(), samples, floatCount * sizeof(float));
    audio.sampleCount = sampleCount;
    audio.pts = pts;

    m_audioQueue.push_back(std::move(audio));
    m_audioSamplesSubmitted.fetch_add(sampleCount);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Encode thread
// ═══════════════════════════════════════════════════════════════════════════════

void RecordingEngine::encodeThreadFunc() {
    core::Logger::info(QStringLiteral("RecordingEngine: encode thread started"));

    while (m_state == State::Recording || m_state == State::Paused) {

        // Wait for frames
        QueuedFrame frame;
        bool hasFrame = false;

        {
            QMutexLocker lock(&m_queueMutex);
            while (m_frameQueue.empty()) {
                if (m_state == State::Stopping || m_state == State::Idle ||
                    m_state == State::Error) {
                    goto exit_loop;
                }
                m_queueCV.wait(m_queueMutex, [this]() {
                    return !m_frameQueue.empty() ||
                           m_state == State::Stopping ||
                           m_state == State::Idle ||
                           m_state == State::Error;
                });
                if (m_frameQueue.empty()) continue;
            }

            frame = std::move(m_frameQueue.front());
            m_frameQueue.pop_front();
            hasFrame = true;
        }

        if (hasFrame && m_encoder && m_encoder->isOpen()) {
            if (m_encoder->submitVideoFrame(frame.data.data(), frame.linesize, frame.pts)) {
                m_framesEncoded.fetch_add(1);
            } else {
                core::Logger::warn("RecordingEngine: video frame encode failed");
                m_framesDropped.fetch_add(1);
            }

            // Recycle frame buffer back to free list
            {
                QMutexLocker lock(&m_queueMutex);
                m_freeFrames.push_back(std::move(frame));
            }
        }

        // Process audio queue
        {
            QMutexLocker lock(&m_audioQueueMutex);
            while (!m_audioQueue.empty() && m_encoder && m_encoder->isOpen()) {
                auto audio = std::move(m_audioQueue.front());
                m_audioQueue.pop_front();
                m_encoder->submitAudioSamples(audio.data.data(), audio.sampleCount, audio.pts);
                m_freeAudio.push_back(std::move(audio));
            }
        }

        // Emit stats periodically
        if (m_framesEncoded.load() % 60 == 0) {
            emit statsUpdated(stats());
        }
    }

exit_loop:
    // Drain remaining video frames
    {
        QMutexLocker lock(&m_queueMutex);
        while (!m_frameQueue.empty() && m_encoder && m_encoder->isOpen()) {
            auto drainFrame = std::move(m_frameQueue.front());
            m_frameQueue.pop_front();
            if (m_encoder->submitVideoFrame(drainFrame.data.data(), drainFrame.linesize, drainFrame.pts)) {
                m_framesEncoded.fetch_add(1);
            }
            m_freeFrames.push_back(std::move(drainFrame));
        }
    }

    // Drain remaining audio samples
    {
        QMutexLocker lock(&m_audioQueueMutex);
        while (!m_audioQueue.empty() && m_encoder && m_encoder->isOpen()) {
            auto drainAudio = std::move(m_audioQueue.front());
            m_audioQueue.pop_front();
            m_encoder->submitAudioSamples(drainAudio.data.data(), drainAudio.sampleCount, drainAudio.pts);
            m_freeAudio.push_back(std::move(drainAudio));
        }
    }

    core::Logger::info(QStringLiteral("RecordingEngine: encode thread exiting (%1 frames)")
                           .arg(m_framesEncoded.load()));
}

// ═══════════════════════════════════════════════════════════════════════════════
//  State queries
// ═══════════════════════════════════════════════════════════════════════════════

RecordingStats RecordingEngine::stats() const {
    RecordingStats s;
    s.framesEncoded   = m_framesEncoded.load();
    s.framesDropped   = m_framesDropped.load();
    s.durationSeconds = m_recordingTimer.isValid()
                            ? m_recordingTimer.elapsed() / 1000.0 : 0.0;
    s.fileSize        = m_encoder ? m_encoder->estimatedFileSize() : 0;
    s.isRecording     = (m_state == State::Recording);
    s.isPaused        = (m_state == State::Paused);
    s.outputPath      = m_currentOutputPath;

    if (s.durationSeconds > 0.1) {
        s.avgFPS       = static_cast<double>(s.framesEncoded) / s.durationSeconds;
        s.currentBitrate = (s.fileSize * 8.0) / (s.durationSeconds * 1000.0); // kbps
    }

    return s;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Static helpers
// ═══════════════════════════════════════════════════════════════════════════════

VideoCodec RecordingEngine::detectBestVideoCodec() {
    // Priority: NVENC (NVIDIA) > AMF (AMD) > QSV (Intel) > Software
    if (Encoder::isCodecAvailable(VideoCodec::H264_NVENC)) {
        core::Logger::info(QStringLiteral("RecordingEngine: detected NVENC H.264"));
        return VideoCodec::H264_NVENC;
    }
    if (Encoder::isCodecAvailable(VideoCodec::H264_AMF)) {
        core::Logger::info(QStringLiteral("RecordingEngine: detected AMF H.264"));
        return VideoCodec::H264_AMF;
    }
    if (Encoder::isCodecAvailable(VideoCodec::H264_QSV)) {
        core::Logger::info(QStringLiteral("RecordingEngine: detected QSV H.264"));
        return VideoCodec::H264_QSV;
    }

    core::Logger::info(QStringLiteral("RecordingEngine: using software H.264 (libx264)"));
    return VideoCodec::H264_Software;
}

QString RecordingEngine::generateOutputPath(const RecordingConfig& config) {
    const QString dir = config.outputDir.isEmpty()
                            ? QDir::homePath() + QStringLiteral("/Videos")
                            : config.outputDir;

    QDir().mkpath(dir);

    const QString timestamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd_HH-mm-ss"));

    // Container extension
    EncoderConfig tmp;
    tmp.container = config.container;
    const QString ext = tmp.containerExtension();

    return QStringLiteral("%1/%2_%3.%4")
        .arg(dir, config.filePrefix, timestamp, ext);
}

EncoderConfig RecordingEngine::buildEncoderConfig(int w, int h) const {
    EncoderConfig enc;
    enc.videoCodec  = m_config.videoCodec;
    enc.audioCodec  = m_config.audioCodec;
    enc.container   = m_config.container;
    enc.width       = w;
    enc.height      = h;
    enc.fps         = m_config.fps;

    // Quality preset → CRF + preset + bitrate
    switch (m_config.quality) {
    case RecordingQuality::Low:
        enc.crf     = 28;
        enc.preset  = EncoderPreset::VeryFast;
        enc.videoBitrate = 3000;
        if (w > 1280) { enc.width = 1280; enc.height = 720; }
        break;
    case RecordingQuality::Medium:
        enc.crf     = 23;
        enc.preset  = EncoderPreset::Medium;
        enc.videoBitrate = 8000;
        break;
    case RecordingQuality::High:
        enc.crf     = 18;
        enc.preset  = EncoderPreset::Slow;
        enc.videoBitrate = 15000;
        break;
    case RecordingQuality::VeryHigh:
        enc.crf     = 16;
        enc.preset  = EncoderPreset::Slower;
        enc.videoBitrate = 25000;
        break;
    case RecordingQuality::Lossless:
        enc.crf     = 0;
        enc.preset  = EncoderPreset::UltraFast;
        enc.videoBitrate = 50000;
        enc.rateControl = RateControl::CRF; // CRF 0 = lossless for x264
        break;
    }

    // Override CRF if explicitly set
    if (m_config.crf >= 0) {
        enc.crf = m_config.crf;
    }

    // Override bitrate if explicitly set
    if (m_config.videoBitrate > 0) {
        enc.videoBitrate = m_config.videoBitrate;
    }

    enc.maxBitrate = enc.videoBitrate * 2;

    return enc;
}

} // namespace recording
