#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  RecordingEngine — manages recording of the Program output to local files.
//
//  Features:
//    • Start/stop/pause recording of composited Program output
//    • Auto-detect best encoder (NVENC → AMF → QSV → SW fallback)
//    • Multiple output formats (MP4, MKV, MOV)
//    • Quality presets (Low/Medium/High/Lossless)
//    • File splitting by duration or size
//    • Real-time recording stats (duration, file size, bitrate, dropped frames)
//    • Background encoding thread — never blocks the render loop
//
//  The RecordingEngine captures frames from the Compositor/MixBus and
//  submits them to the Encoder on a dedicated thread. The render loop
//  only needs to call submitFrame() which copies the frame data and
//  returns immediately.
//
//  Copyright © 2025 LEDWall Pro Mixer — All rights reserved.
// ═══════════════════════════════════════════════════════════════════════════════

#include <QObject>
#include <QString>
#include <QJsonObject>
#include <QMutex>
#include <QThread>
#include <QElapsedTimer>

#include <memory>
#include <atomic>
#include <deque>
#include <condition_variable>

#include "recording/encoder.h"

namespace recording {

// ─── Quality presets ─────────────────────────────────────────────────────────

enum class RecordingQuality : int {
    Low       = 0,   ///< 720p, CRF 28, fast preset — minimal CPU/GPU load
    Medium    = 1,   ///< Match output res, CRF 23, medium preset
    High      = 2,   ///< Match output res, CRF 18, slow preset
    VeryHigh  = 3,   ///< Match output res, CRF 16, slower preset
    Lossless  = 4    ///< Match output res, CRF 0 / lossless
};

// ─── Recording statistics ────────────────────────────────────────────────────

struct RecordingStats {
    double   durationSeconds  = 0.0;    ///< Time recorded
    int64_t  fileSize         = 0;      ///< Estimated file size in bytes
    int64_t  framesEncoded    = 0;      ///< Total frames encoded
    int64_t  framesDropped    = 0;      ///< Frames dropped (queue overflow)
    double   currentBitrate   = 0.0;    ///< Current bitrate kbps
    double   avgFPS           = 0.0;    ///< Average encoding FPS
    bool     isRecording      = false;
    bool     isPaused         = false;
    QString  outputPath;
};

// ─── Recording configuration ─────────────────────────────────────────────────

struct RecordingConfig {
    QString           outputDir;                      ///< Output directory
    QString           filePrefix = QStringLiteral("recording"); ///< File name prefix
    ContainerFormat   container  = ContainerFormat::MP4;
    RecordingQuality  quality    = RecordingQuality::High;
    VideoCodec        videoCodec = VideoCodec::H264_NVENC; ///< Preferred (falls back)
    AudioCodec        audioCodec = AudioCodec::AAC;
    int               fps        = 30;
    int               width      = 0;   ///< 0 = match program output
    int               height     = 0;   ///< 0 = match program output

    // Split settings
    bool     enableSplit       = false;
    int      splitDurationMin  = 0;     ///< Split every N minutes (0 = disable)
    int64_t  splitSizeMB       = 0;     ///< Split at N MB (0 = disable)

    // Advanced
    int      maxQueueFrames    = 30;    ///< Max frames in encode queue
    int      crf               = -1;    ///< Override CRF (-1 = use quality preset)
    int      videoBitrate      = -1;    ///< Override bitrate kbps (-1 = auto)

    [[nodiscard]] QJsonObject toJson() const;
    static RecordingConfig fromJson(const QJsonObject& json);
};

// ═══════════════════════════════════════════════════════════════════════════════
//  RecordingEngine
// ═══════════════════════════════════════════════════════════════════════════════

class RecordingEngine : public QObject {
    Q_OBJECT

public:
    enum class State {
        Idle,
        Starting,
        Recording,
        Paused,
        Stopping,
        Error
    };

    explicit RecordingEngine(QObject* parent = nullptr);
    ~RecordingEngine() override;

    /// Initialize the recording engine. Must be called before start.
    bool initialize();

    /// Shutdown and release all resources.
    void shutdown();

    /// Start recording with the given config. If width/height are 0, uses programW/H.
    bool startRecording(const RecordingConfig& config, int programWidth, int programHeight);

    /// Stop recording gracefully (flushes and finalizes the file).
    void stopRecording();

    /// Pause recording (frames are silently discarded).
    void pauseRecording();

    /// Resume from pause.
    void resumeRecording();

    /// Submit a video frame for recording. This copies the data and returns immediately.
    /// The encoding happens on a background thread.
    /// @param rgbaData  RGBA pixel data from compositor readback
    /// @param linesize  Bytes per row
    /// @param width     Frame width
    /// @param height    Frame height
    void submitFrame(const uint8_t* rgbaData, int linesize, int width, int height);

    /// Submit audio samples (interleaved float32, stereo).
    void submitAudio(const float* samples, int sampleCount);

    // ── State queries ────────────────────────────────────────────

    [[nodiscard]] State state() const noexcept { return m_state.load(); }
    [[nodiscard]] bool isRecording() const noexcept { return m_state == State::Recording; }
    [[nodiscard]] bool isPaused() const noexcept { return m_state == State::Paused; }
    [[nodiscard]] RecordingStats stats() const;
    [[nodiscard]] const RecordingConfig& config() const noexcept { return m_config; }

    /// Auto-detect best available video codec (NVENC > AMF > QSV > SW).
    static VideoCodec detectBestVideoCodec();

    /// Generate output file path from config + current timestamp.
    static QString generateOutputPath(const RecordingConfig& config);

signals:
    void stateChanged(State state);
    void recordingStarted(const QString& outputPath);
    void recordingStopped(const QString& outputPath, double durationSec);
    void recordingError(const QString& message);
    void statsUpdated(const RecordingStats& stats);

private:
    void encodeThreadFunc();
    EncoderConfig buildEncoderConfig(int w, int h) const;

    // ── Frame queue + free-list pool (avoids per-frame heap alloc) ─
    struct QueuedFrame {
        std::vector<uint8_t> data;
        int                  linesize = 0;
        int64_t              pts      = 0;
    };

    std::deque<QueuedFrame>    m_frameQueue;
    std::deque<QueuedFrame>    m_freeFrames;   ///< Recycled frame buffers
    QMutex                     m_queueMutex;
    std::condition_variable_any m_queueCV;

    // ── Audio queue + free-list pool ─────────────────────────────
    struct QueuedAudio {
        std::vector<float> data;
        int                sampleCount = 0;
        int64_t            pts         = 0;
    };

    std::deque<QueuedAudio>    m_audioQueue;
    std::deque<QueuedAudio>    m_freeAudio;    ///< Recycled audio buffers
    QMutex                     m_audioQueueMutex;

    // ── State ────────────────────────────────────────────────────
    std::atomic<State>         m_state{State::Idle};
    RecordingConfig            m_config;
    std::unique_ptr<Encoder>   m_encoder;
    std::unique_ptr<QThread>   m_encodeThread;

    QElapsedTimer              m_recordingTimer;
    std::atomic<int64_t>       m_framesSubmitted{0};
    std::atomic<int64_t>       m_framesDropped{0};
    std::atomic<int64_t>       m_framesEncoded{0};
    std::atomic<int64_t>       m_audioSamplesSubmitted{0};

    QString                    m_currentOutputPath;
    int                        m_programWidth  = 1920;
    int                        m_programHeight = 1080;
    bool                       m_initialized   = false;
};

} // namespace recording
