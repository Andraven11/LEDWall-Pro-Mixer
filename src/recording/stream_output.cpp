#include "recording/stream_output.h"
#include "core/logger.h"

#include <QMutexLocker>
#include <QJsonObject>
#include <QThread>

#include <cstring>
#include <algorithm>

namespace recording {

// ═══════════════════════════════════════════════════════════════════════════════
//  StreamConfig
// ═══════════════════════════════════════════════════════════════════════════════

QString StreamConfig::fullUrl() const {
    if (streamKey.isEmpty() || !url.startsWith(QStringLiteral("rtmp"))) {
        return url;
    }
    // RTMP: rtmp://server/app/stream_key
    QString base = url;
    if (!base.endsWith('/')) base += '/';
    return base + streamKey;
}

ContainerFormat StreamConfig::containerFormat() const {
    if (url.startsWith(QStringLiteral("srt://"))) return ContainerFormat::TS;
    return ContainerFormat::FLV; // RTMP default
}

QJsonObject StreamConfig::toJson() const {
    QJsonObject j;
    j[QStringLiteral("url")]           = url;
    j[QStringLiteral("streamKey")]     = streamKey;
    j[QStringLiteral("platform")]      = static_cast<int>(platform);
    j[QStringLiteral("videoCodec")]    = static_cast<int>(videoCodec);
    j[QStringLiteral("width")]         = width;
    j[QStringLiteral("height")]        = height;
    j[QStringLiteral("fps")]           = fps;
    j[QStringLiteral("videoBitrate")]  = videoBitrate;
    j[QStringLiteral("preset")]        = static_cast<int>(preset);
    j[QStringLiteral("audioCodec")]    = static_cast<int>(audioCodec);
    j[QStringLiteral("audioSampleRate")]= audioSampleRate;
    j[QStringLiteral("audioChannels")] = audioChannels;
    j[QStringLiteral("audioBitrate")]  = audioBitrate;
    j[QStringLiteral("autoReconnect")] = autoReconnect;
    j[QStringLiteral("reconnectDelaySec")] = reconnectDelaySec;
    j[QStringLiteral("maxReconnects")] = maxReconnects;
    j[QStringLiteral("maxQueueFrames")]= maxQueueFrames;

    // SRT-specific
    j[QStringLiteral("srtMode")]       = static_cast<int>(srtMode);
    j[QStringLiteral("srtLatencyMs")]  = srtLatencyMs;
    if (!srtPassphrase.isEmpty())
        j[QStringLiteral("srtPassphrase")] = srtPassphrase;
    if (!srtStreamId.isEmpty())
        j[QStringLiteral("srtStreamId")]   = srtStreamId;

    return j;
}

StreamConfig StreamConfig::fromJson(const QJsonObject& json) {
    StreamConfig c;
    c.url              = json[QStringLiteral("url")].toString();
    c.streamKey        = json[QStringLiteral("streamKey")].toString();
    c.platform         = static_cast<StreamPlatform>(json[QStringLiteral("platform")].toInt(0));
    c.videoCodec       = static_cast<VideoCodec>(json[QStringLiteral("videoCodec")].toInt(0));
    c.width            = json[QStringLiteral("width")].toInt(1920);
    c.height           = json[QStringLiteral("height")].toInt(1080);
    c.fps              = json[QStringLiteral("fps")].toInt(30);
    c.videoBitrate     = json[QStringLiteral("videoBitrate")].toInt(6000);
    c.preset           = static_cast<EncoderPreset>(json[QStringLiteral("preset")].toInt(4));
    c.audioCodec       = static_cast<AudioCodec>(json[QStringLiteral("audioCodec")].toInt(0));
    c.audioSampleRate  = json[QStringLiteral("audioSampleRate")].toInt(48000);
    c.audioChannels    = json[QStringLiteral("audioChannels")].toInt(2);
    c.audioBitrate     = json[QStringLiteral("audioBitrate")].toInt(160);
    c.autoReconnect    = json[QStringLiteral("autoReconnect")].toBool(true);
    c.reconnectDelaySec= json[QStringLiteral("reconnectDelaySec")].toInt(5);
    c.maxReconnects    = json[QStringLiteral("maxReconnects")].toInt(10);
    c.maxQueueFrames   = json[QStringLiteral("maxQueueFrames")].toInt(15);

    // SRT-specific
    c.srtMode          = static_cast<SRTMode>(json[QStringLiteral("srtMode")].toInt(0));
    c.srtLatencyMs     = json[QStringLiteral("srtLatencyMs")].toInt(120);
    c.srtPassphrase    = json[QStringLiteral("srtPassphrase")].toString();
    c.srtStreamId      = json[QStringLiteral("srtStreamId")].toString();

    return c;
}

StreamConfig StreamConfig::platformPreset(StreamPlatform platform) {
    StreamConfig c;
    switch (platform) {
    case StreamPlatform::YouTube:
        c.platform      = StreamPlatform::YouTube;
        c.url           = QStringLiteral("rtmp://a.rtmp.youtube.com/live2");
        c.width         = 1920; c.height = 1080; c.fps = 30;
        c.videoBitrate  = 6000;
        c.audioCodec    = AudioCodec::AAC;
        c.audioBitrate  = 128;
        c.preset        = EncoderPreset::VeryFast;
        break;
    case StreamPlatform::Twitch:
        c.platform      = StreamPlatform::Twitch;
        c.url           = QStringLiteral("rtmp://live.twitch.tv/app");
        c.width         = 1920; c.height = 1080; c.fps = 30;
        c.videoBitrate  = 6000;
        c.audioCodec    = AudioCodec::AAC;
        c.audioBitrate  = 160;
        c.preset        = EncoderPreset::VeryFast;
        break;
    case StreamPlatform::Facebook:
        c.platform      = StreamPlatform::Facebook;
        c.url           = QStringLiteral("rtmps://live-api-s.facebook.com:443/rtmp/");
        c.width         = 1920; c.height = 1080; c.fps = 30;
        c.videoBitrate  = 4000;
        c.audioCodec    = AudioCodec::AAC;
        c.audioBitrate  = 128;
        c.preset        = EncoderPreset::VeryFast;
        break;
    case StreamPlatform::SRT:
        c.platform       = StreamPlatform::SRT;
        c.url            = QStringLiteral("srt://");
        c.width          = 1920; c.height = 1080; c.fps = 30;
        c.videoBitrate   = 8000;
        c.videoCodec     = VideoCodec::H264_Software;
        c.audioCodec     = AudioCodec::AAC;
        c.audioBitrate   = 192;
        c.preset         = EncoderPreset::VeryFast;
        c.srtMode        = SRTMode::Caller;
        c.srtLatencyMs   = 120;
        break;
    default:
        c.platform = StreamPlatform::Custom;
        break;
    }
    return c;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Construction / Destruction
// ═══════════════════════════════════════════════════════════════════════════════

StreamOutput::StreamOutput(QObject* parent)
    : QObject(parent) {
}

StreamOutput::~StreamOutput() {
    stopStream();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Start / Stop
// ═══════════════════════════════════════════════════════════════════════════════

bool StreamOutput::startStream(const StreamConfig& config,
                                int programWidth, int programHeight) {
    if (m_state == State::Streaming || m_state == State::Connecting) {
        core::Logger::warn(QStringLiteral("StreamOutput: already streaming"));
        return false;
    }

    m_config = config;
    m_outputWidth  = (config.width > 0) ? config.width : programWidth;
    m_outputHeight = (config.height > 0) ? config.height : programHeight;

    core::Logger::info(QStringLiteral("StreamOutput: starting stream to %1")
                           .arg(config.fullUrl()));

    m_state = State::Connecting;
    emit stateChanged(m_state);

    // Reset counters
    m_framesSubmitted = 0;
    m_framesDropped   = 0;
    m_framesStreamed   = 0;
    m_audioSamplesSubmitted = 0;
    m_reconnectCount   = 0;

    // Clear queues and pre-allocate frame pool (avoids per-frame heap alloc)
    {
        QMutexLocker lock(&m_queueMutex);
        m_frameQueue.clear();
        m_freeFrames.clear();

        const size_t frameBytes = static_cast<size_t>(m_outputWidth) * 4 * m_outputHeight;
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

    // Open connection
    if (!openConnection()) {
        m_state = State::Error;
        emit stateChanged(m_state);
        emit streamError(QStringLiteral("Failed to open stream connection"));
        return false;
    }

    // Start stream thread — QThread::create runs the lambda on the new thread
    m_streamThread.reset(QThread::create([this]() {
        streamThreadFunc();
    }));
    m_streamThread->setObjectName(QStringLiteral("StreamOutputThread"));
    m_streamThread->start(QThread::HighPriority);

    m_streamTimer.start();

    m_state = State::Streaming;
    emit stateChanged(m_state);
    emit streamStarted(m_config.fullUrl());

    core::Logger::info(QStringLiteral("StreamOutput: stream started — %1x%2@%3fps %4kbps")
                           .arg(m_outputWidth).arg(m_outputHeight)
                           .arg(m_config.fps).arg(m_config.videoBitrate));
    return true;
}

void StreamOutput::stopStream() {
    if (m_state != State::Streaming && m_state != State::Reconnecting &&
        m_state != State::Connecting) {
        return;
    }

    core::Logger::info(QStringLiteral("StreamOutput: stopping stream..."));

    m_state = State::Stopping;
    emit stateChanged(m_state);

    // Wake up encode thread
    m_queueCV.notify_all();

    // Wait for thread to finish
    if (m_streamThread && m_streamThread->isRunning()) {
        if (!m_streamThread->wait(10000)) {
            core::Logger::error("StreamOutput: stream thread did not stop within timeout — terminating");
            m_streamThread->terminate();
            m_streamThread->wait(2000);
        }
    }
    m_streamThread.reset();

    closeConnection();

    m_audioSamplesSubmitted.store(0);

    const double duration = m_streamTimer.elapsed() / 1000.0;

    m_state = State::Idle;
    emit stateChanged(m_state);
    emit streamStopped(duration);

    core::Logger::info(QStringLiteral("StreamOutput: stream stopped — %1s, %2 frames")
                           .arg(duration, 0, 'f', 1)
                           .arg(m_framesStreamed.load()));
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Frame submission
// ═══════════════════════════════════════════════════════════════════════════════

void StreamOutput::submitFrame(const uint8_t* rgbaData, int linesize,
                                int width, int height) {
    if (m_state != State::Streaming) return;

    const int64_t pts = m_framesSubmitted.load();
    const size_t dataSize = static_cast<size_t>(linesize * height);

    {
        QMutexLocker lock(&m_queueMutex);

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

void StreamOutput::submitAudio(const float* samples, int sampleCount) {
    if (m_state != State::Streaming) return;

    QMutexLocker lock(&m_audioQueueMutex);

    // Recycle a buffer from the free list
    QueuedAudio audio;
    if (!m_freeAudio.empty()) {
        audio = std::move(m_freeAudio.back());
        m_freeAudio.pop_back();
    }

    const size_t byteCount = static_cast<size_t>(sampleCount) * 2 * sizeof(float);
    audio.data.resize(sampleCount * 2);
    std::memcpy(audio.data.data(), samples, byteCount);
    audio.sampleCount = sampleCount;
    audio.pts = m_audioSamplesSubmitted.load();

    m_audioQueue.push_back(std::move(audio));
    m_audioSamplesSubmitted.fetch_add(sampleCount);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Stream thread
// ═══════════════════════════════════════════════════════════════════════════════

void StreamOutput::streamThreadFunc() {
    core::Logger::info(QStringLiteral("StreamOutput: stream thread started"));

    static constexpr int kMaxConsecutiveFailures = 3;
    int consecutiveFailures = 0;

    while (m_state == State::Streaming || m_state == State::Connecting ||
           m_state == State::Reconnecting) {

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
                m_framesStreamed.fetch_add(1);
                consecutiveFailures = 0;
            } else {
                core::Logger::warn(QStringLiteral("StreamOutput: frame submission failed"));
                ++consecutiveFailures;

                // After several consecutive failures, attempt reconnection
                // using the existing retry infrastructure.
                if (consecutiveFailures >= kMaxConsecutiveFailures) {
                    core::Logger::warn(QStringLiteral("StreamOutput: %1 consecutive failures — triggering reconnect")
                                           .arg(consecutiveFailures));
                    consecutiveFailures = 0;

                    // Recycle the failed frame before reconnecting
                    {
                        QMutexLocker lock(&m_queueMutex);
                        m_freeFrames.push_back(std::move(frame));
                    }

                    attemptReconnect();
                    // If reconnect set state to Error, the outer loop will exit
                    if (m_state == State::Error || m_state == State::Idle) goto exit_loop;
                    continue; // resume streaming after successful reconnect
                }
            }

            // Recycle frame buffer back to free list
            {
                QMutexLocker lock(&m_queueMutex);
                m_freeFrames.push_back(std::move(frame));
            }
        }

        // Process audio
        {
            QMutexLocker lock(&m_audioQueueMutex);
            while (!m_audioQueue.empty() && m_encoder && m_encoder->isOpen()) {
                auto audio = std::move(m_audioQueue.front());
                m_audioQueue.pop_front();
                m_encoder->submitAudioSamples(audio.data.data(), audio.sampleCount, audio.pts);
                m_freeAudio.push_back(std::move(audio));
            }
        }

        // Stats every 30 frames
        if (m_framesStreamed.load() % 30 == 0) {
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
                m_framesStreamed.fetch_add(1);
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

    core::Logger::info(QStringLiteral("StreamOutput: stream thread exiting (%1 frames)")
                           .arg(m_framesStreamed.load()));
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Connection management
// ═══════════════════════════════════════════════════════════════════════════════

bool StreamOutput::openConnection() {
    m_encoder = std::make_unique<Encoder>(nullptr);

    EncoderConfig enc = buildStreamEncoderConfig();

    // For streaming, open to URL instead of file
    const QString outputUrl = m_config.fullUrl();

    // Build protocol-level options (SRT latency, mode, passphrase, etc.)
    ProtocolOptions protoOpts;
    if (m_config.url.startsWith(QStringLiteral("srt://"))) {
        // SRT mode: caller (default), listener, or rendezvous
        switch (m_config.srtMode) {
        case StreamConfig::SRTMode::Caller:     protoOpts.entries["mode"] = "caller";     break;
        case StreamConfig::SRTMode::Listener:   protoOpts.entries["mode"] = "listener";   break;
        case StreamConfig::SRTMode::Rendezvous: protoOpts.entries["mode"] = "rendezvous"; break;
        }
        protoOpts.entries["latency"] = std::to_string(m_config.srtLatencyMs * 1000); // SRT uses µs
        if (!m_config.srtPassphrase.isEmpty())
            protoOpts.entries["passphrase"] = m_config.srtPassphrase.toStdString();
        if (!m_config.srtStreamId.isEmpty())
            protoOpts.entries["streamid"] = m_config.srtStreamId.toStdString();

        core::Logger::info(QStringLiteral("StreamOutput: SRT mode=%1, latency=%2ms")
                               .arg(QString::fromStdString(protoOpts.entries["mode"]))
                               .arg(m_config.srtLatencyMs));
    }

    if (!m_encoder->open(outputUrl, enc, protoOpts)) {
        core::Logger::error(QStringLiteral("StreamOutput: failed to open stream to %1")
                                .arg(outputUrl));

        // Fallback to software encoder if HW failed
        if (enc.isHWAccelerated()) {
            core::Logger::info(QStringLiteral("StreamOutput: retrying with software encoder"));
            enc.videoCodec = VideoCodec::H264_Software;
            m_encoder = std::make_unique<Encoder>(nullptr);
            if (!m_encoder->open(outputUrl, enc, protoOpts)) {
                return false;
            }
        } else {
            return false;
        }
    }

    return true;
}

void StreamOutput::closeConnection() {
    if (m_encoder) {
        m_encoder->close();
        m_encoder.reset();
    }
}

void StreamOutput::attemptReconnect() {
    if (!m_config.autoReconnect) {
        m_state = State::Error;
        emit stateChanged(m_state);
        emit streamError(QStringLiteral("Stream disconnected (no auto-reconnect)"));
        return;
    }

    m_state = State::Reconnecting;
    emit stateChanged(m_state);

    closeConnection();

    // Iterative reconnect loop (no recursion)
    while (m_reconnectCount.load() < m_config.maxReconnects &&
           m_state == State::Reconnecting) {

        m_reconnectCount.fetch_add(1);

        core::Logger::info(QStringLiteral("StreamOutput: reconnecting (attempt %1/%2)...")
                               .arg(m_reconnectCount.load()).arg(m_config.maxReconnects));

        QThread::sleep(m_config.reconnectDelaySec);

        // Bail if we were stopped externally while sleeping
        if (m_state != State::Reconnecting) return;

        if (openConnection()) {
            m_state = State::Streaming;
            emit stateChanged(m_state);
            core::Logger::info(QStringLiteral("StreamOutput: reconnected successfully"));
            return;
        }
    }

    m_state = State::Error;
    emit stateChanged(m_state);
    emit streamError(QStringLiteral("Stream disconnected (max reconnects exceeded)"));
}

EncoderConfig StreamOutput::buildStreamEncoderConfig() const {
    EncoderConfig enc;
    enc.videoCodec    = m_config.videoCodec;
    enc.audioCodec    = m_config.audioCodec;
    enc.container     = m_config.containerFormat();
    enc.width         = m_outputWidth;
    enc.height        = m_outputHeight;
    enc.fps           = m_config.fps;
    enc.videoBitrate  = m_config.videoBitrate;
    enc.maxBitrate    = m_config.videoBitrate * 2;
    enc.rateControl   = RateControl::CBR; // CBR is standard for streaming
    enc.preset        = m_config.preset;
    enc.audioBitrate  = m_config.audioBitrate;
    enc.audioSampleRate = m_config.audioSampleRate;
    enc.audioChannels = m_config.audioChannels;

    // Streaming-specific: low latency, no B-frames, 2-second GOP
    enc.gopSize   = enc.fps * 2;
    enc.bFrames   = 0;

    return enc;
}

StreamStats StreamOutput::stats() const {
    StreamStats s;
    s.framesStreamed    = m_framesStreamed.load();
    s.framesDropped    = m_framesDropped.load();
    s.reconnectCount   = m_reconnectCount.load();
    s.connected        = (m_state == State::Streaming);
    s.uptimeSeconds    = m_streamTimer.isValid()
                             ? m_streamTimer.elapsed() / 1000.0 : 0.0;

    if (s.uptimeSeconds > 0.1) {
        s.avgFPS = static_cast<double>(s.framesStreamed) / s.uptimeSeconds;
        s.currentBitrateKbps = static_cast<double>(m_config.videoBitrate); // approximate
    }

    if (s.connected) {
        s.statusText = QStringLiteral("Live (%1 fps)")
                           .arg(s.avgFPS, 0, 'f', 1);
    } else if (m_state == State::Reconnecting) {
        s.statusText = QStringLiteral("Reconnecting...");
    } else {
        s.statusText = QStringLiteral("Offline");
    }

    return s;
}

} // namespace recording
