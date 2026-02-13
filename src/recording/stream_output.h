#pragma once

#include "recording/encoder.h"

#include <QObject>
#include <QString>
#include <QThread>
#include <QMutex>
#include <QElapsedTimer>
#include <QTimer>

#include <deque>
#include <memory>
#include <atomic>
#include <condition_variable>
#include <vector>

namespace recording {

// ═══════════════════════════════════════════════════════════════════════════════
//  Stream platform presets
// ═══════════════════════════════════════════════════════════════════════════════

enum class StreamPlatform {
    Custom = 0,
    YouTube,
    Twitch,
    Facebook,
    SRT,        // SRT caller/listener
    NDI         // future
};

// ═══════════════════════════════════════════════════════════════════════════════
//  StreamConfig
// ═══════════════════════════════════════════════════════════════════════════════

struct StreamConfig {
    // Connection
    QString         url;            // rtmp://..., srt://...
    QString         streamKey;      // appended to URL for RTMP
    StreamPlatform  platform      = StreamPlatform::Custom;

    // Video
    VideoCodec      videoCodec    = VideoCodec::H264_Software;
    int             width         = 1920;
    int             height        = 1080;
    int             fps           = 30;
    int             videoBitrate  = 6000;     // kbps
    EncoderPreset   preset        = EncoderPreset::VeryFast;

    // Audio
    AudioCodec      audioCodec    = AudioCodec::AAC;
    int             audioSampleRate = 48000;
    int             audioChannels   = 2;
    int             audioBitrate   = 160;     // kbps

    // SRT-specific (used when url starts with srt://)
    enum class SRTMode { Caller = 0, Listener, Rendezvous };
    SRTMode         srtMode       = SRTMode::Caller;
    int             srtLatencyMs  = 120;          // SRT latency in ms
    QString         srtPassphrase;                 // Encryption passphrase (empty = none)
    QString         srtStreamId;                   // SRT stream ID for routing

    // Reconnect
    bool            autoReconnect  = true;
    int             reconnectDelaySec = 5;
    int             maxReconnects  = 10;

    // Queue
    int             maxQueueFrames = 15;      // smaller for streaming

    // Helpers
    QString fullUrl() const;
    ContainerFormat containerFormat() const;

    QJsonObject toJson() const;
    static StreamConfig fromJson(const QJsonObject& json);

    // Return a preset for a given platform
    static StreamConfig platformPreset(StreamPlatform platform);
};

// ═══════════════════════════════════════════════════════════════════════════════
//  StreamStats
// ═══════════════════════════════════════════════════════════════════════════════

struct StreamStats {
    double  uptimeSeconds      = 0.0;
    int64_t framesStreamed      = 0;
    int64_t framesDropped       = 0;
    double  currentBitrateKbps  = 0.0;
    double  avgFPS              = 0.0;
    int     reconnectCount      = 0;
    bool    connected           = false;
    QString statusText;
};

// ═══════════════════════════════════════════════════════════════════════════════
//  StreamOutput
// ═══════════════════════════════════════════════════════════════════════════════

class StreamOutput : public QObject {
    Q_OBJECT
public:
    enum class State { Idle, Connecting, Streaming, Reconnecting, Stopping, Error };
    Q_ENUM(State)

    explicit StreamOutput(QObject* parent = nullptr);
    ~StreamOutput() override;

    // Lifecycle
    bool startStream(const StreamConfig& config, int programWidth, int programHeight);
    void stopStream();

    // Frame submission (from render thread)
    void submitFrame(const uint8_t* rgbaData, int linesize, int width, int height);
    void submitAudio(const float* samples, int sampleCount);

    // Queries
    State       state()  const { return m_state; }
    StreamStats stats()  const;
    bool        isLive() const { return m_state == State::Streaming; }

signals:
    void stateChanged(StreamOutput::State state);
    void streamStarted(const QString& url);
    void streamStopped(double durationSeconds);
    void streamError(const QString& message);
    void statsUpdated(const StreamStats& stats);

private:
    // Background encode/stream thread
    void streamThreadFunc();

    // Connect / Reconnect
    bool openConnection();
    void closeConnection();
    void attemptReconnect();

    EncoderConfig buildStreamEncoderConfig() const;

    // State
    std::atomic<State>  m_state{State::Idle};
    StreamConfig        m_config;
    int                 m_outputWidth   = 1920;
    int                 m_outputHeight  = 1080;

    // Encoder
    std::unique_ptr<Encoder>  m_encoder;

    // Thread
    std::unique_ptr<QThread>  m_streamThread;

    // Frame queue + free-list pool (avoids per-frame heap alloc)
    struct QueuedFrame {
        std::vector<uint8_t> data;
        int     linesize = 0;
        int64_t pts      = 0;
    };
    std::deque<QueuedFrame>       m_frameQueue;
    std::deque<QueuedFrame>       m_freeFrames;   ///< Recycled frame buffers
    QMutex                        m_queueMutex;
    std::condition_variable_any   m_queueCV;

    // Audio queue + free-list pool
    struct QueuedAudio {
        std::vector<float> data;
        int     sampleCount = 0;
        int64_t pts         = 0;
    };
    std::deque<QueuedAudio>  m_audioQueue;
    std::deque<QueuedAudio>  m_freeAudio;    ///< Recycled audio buffers
    QMutex                   m_audioQueueMutex;

    // Counters
    std::atomic<int64_t> m_framesSubmitted{0};
    std::atomic<int64_t> m_framesDropped{0};
    std::atomic<int64_t> m_framesStreamed{0};
    std::atomic<int64_t> m_audioSamplesSubmitted{0};
    std::atomic<int>     m_reconnectCount{0};

    QElapsedTimer m_streamTimer;
};

} // namespace recording
