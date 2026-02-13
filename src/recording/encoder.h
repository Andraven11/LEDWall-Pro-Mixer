#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  Encoder — FFmpeg-based video/audio encoding wrapper.
//
//  Supports:
//    • Software encoding (libx264, libx265, libvpx, libaom)
//    • Hardware encoding (NVENC H.264/H.265, AMF, QSV, VAAPI)
//    • Audio encoding (AAC, OPUS, MP3, PCM)
//    • Quality presets (CRF / CBR / VBR)
//    • Multi-pass encoding
//    • Thread-safe frame submission
//
//  Copyright © 2025 LEDWall Pro Mixer — All rights reserved.
// ═══════════════════════════════════════════════════════════════════════════════

#include <QObject>
#include <QString>
#include <QJsonObject>
#include <QMutex>

#include <memory>
#include <vector>
#include <functional>
#include <map>
#include <string>

#ifdef HAVE_FFMPEG
struct AVCodecContext;
struct AVFormatContext;
struct AVStream;
struct AVPacket;
struct AVFrame;
struct SwsContext;
struct SwrContext;
struct AVAudioFifo;
#endif

namespace recording {

// ─── Enums ───────────────────────────────────────────────────────────────────

/// Video codec selection.
enum class VideoCodec : int {
    H264_Software = 0,   ///< libx264
    H265_Software = 1,   ///< libx265
    H264_NVENC    = 2,   ///< NVIDIA NVENC H.264
    H265_NVENC    = 3,   ///< NVIDIA NVENC H.265/HEVC
    H264_AMF      = 4,   ///< AMD AMF H.264
    H265_AMF      = 5,   ///< AMD AMF H.265
    H264_QSV      = 6,   ///< Intel QSV H.264
    H265_QSV      = 7,   ///< Intel QSV H.265
    VP9           = 8,   ///< libvpx-vp9
    AV1           = 9,   ///< libaom-av1 / SVT-AV1
    ProRes        = 10   ///< Apple ProRes (for mastering)
};

/// Audio codec selection.
enum class AudioCodec : int {
    AAC           = 0,   ///< AAC-LC (default)
    OPUS          = 1,   ///< Opus
    MP3           = 2,   ///< LAME MP3
    PCM_S16       = 3,   ///< Uncompressed 16-bit PCM
    PCM_S24       = 4,   ///< Uncompressed 24-bit PCM
    FLAC          = 5    ///< FLAC lossless
};

/// Rate control mode.
enum class RateControl : int {
    CRF           = 0,   ///< Constant Rate Factor (quality-based)
    CBR           = 1,   ///< Constant Bitrate
    VBR           = 2    ///< Variable Bitrate
};

/// Encoding speed/quality preset.
enum class EncoderPreset : int {
    UltraFast     = 0,
    SuperFast     = 1,
    VeryFast      = 2,
    Faster        = 3,
    Fast          = 4,
    Medium        = 5,   ///< Default — balanced
    Slow          = 6,
    Slower        = 7,
    VerySlow      = 8
};

/// Output container format.
enum class ContainerFormat : int {
    MP4           = 0,
    MKV           = 1,
    MOV           = 2,
    TS            = 3,   ///< MPEG-TS (for streaming / SRT)
    FLV           = 4    ///< FLV (for RTMP)
};

/// Protocol-specific options passed through to AVFormatContext before writeHeader.
/// Used for SRT caller/listener mode, latency, encryption, etc.
struct ProtocolOptions {
    std::map<std::string, std::string> entries;   ///< Key-value pairs for av_dict_set
    [[nodiscard]] bool empty() const noexcept { return entries.empty(); }
};

/// Full encoder configuration.
struct EncoderConfig {
    // ── Video ────────────────────────────────────────────────────
    VideoCodec     videoCodec     = VideoCodec::H264_Software;
    int            width          = 1920;
    int            height         = 1080;
    int            fps            = 30;
    RateControl    rateControl    = RateControl::CRF;
    int            crf            = 23;           ///< CRF value (0-51, lower=better)
    int            videoBitrate   = 8000;         ///< kbps (for CBR/VBR)
    int            maxBitrate     = 12000;        ///< kbps max (for VBR)
    int            gopSize        = 60;           ///< Keyframe interval (frames)
    int            bFrames        = 2;            ///< B-frames count
    EncoderPreset  preset         = EncoderPreset::Medium;
    QString        pixelFormat;                   ///< e.g. "yuv420p", "nv12"

    // ── Audio ────────────────────────────────────────────────────
    AudioCodec     audioCodec     = AudioCodec::AAC;
    int            audioSampleRate= 48000;
    int            audioChannels  = 2;
    int            audioBitrate   = 192;          ///< kbps

    // ── Container ────────────────────────────────────────────────
    ContainerFormat container     = ContainerFormat::MP4;

    // ── Convenience ──────────────────────────────────────────────
    [[nodiscard]] QString videoCodecName() const;
    [[nodiscard]] QString audioCodecName() const;
    [[nodiscard]] QString containerExtension() const;
    [[nodiscard]] QString containerFormatName() const;
    [[nodiscard]] QString presetName() const;
    [[nodiscard]] bool isHWAccelerated() const noexcept;

    [[nodiscard]] QJsonObject toJson() const;
    static EncoderConfig fromJson(const QJsonObject& json);
};

// ═══════════════════════════════════════════════════════════════════════════════
//  Encoder
// ═══════════════════════════════════════════════════════════════════════════════

class Encoder : public QObject {
    Q_OBJECT

public:
    enum class State {
        Idle,
        Opening,
        Encoding,
        Flushing,
        Closed,
        Error
    };

    explicit Encoder(QObject* parent = nullptr);
    ~Encoder() override;

    /// Open output file/stream for writing with the given configuration.
    /// @param protoOpts  Optional protocol-level options (e.g. SRT latency, mode).
    bool open(const QString& outputPath, const EncoderConfig& config,
              const ProtocolOptions& protoOpts = {});

    /// Submit a video frame (RGB or YUV pixel data).
    /// Data must be in the format specified by config. Returns false on error.
    bool submitVideoFrame(const uint8_t* data, int linesize, int64_t pts);

    /// Submit audio samples (interleaved float32).
    bool submitAudioSamples(const float* samples, int sampleCount, int64_t pts);

    /// Flush remaining frames and close the file.
    bool close();

    /// Current state.
    [[nodiscard]] State state() const noexcept { return m_state; }

    /// Whether the encoder is currently open and accepting frames.
    [[nodiscard]] bool isOpen() const noexcept { return m_state == State::Encoding; }

    /// Current configuration.
    [[nodiscard]] const EncoderConfig& config() const noexcept { return m_config; }

    /// Frame counter.
    [[nodiscard]] int64_t framesEncoded() const noexcept { return m_framesEncoded; }

    /// Estimated output file size in bytes.
    [[nodiscard]] int64_t estimatedFileSize() const;

    /// Probe available HW encoders on this system.
    static QStringList availableHWEncoders();

    /// Check if a specific video codec is available.
    static bool isCodecAvailable(VideoCodec codec);

signals:
    void stateChanged(State state);
    void encodingProgress(int64_t framesEncoded, double elapsedSeconds);
    void errorOccurred(const QString& message);

private:
#ifdef HAVE_FFMPEG
    bool openVideoStream();
    bool openAudioStream();
    bool writeHeader();
    bool encodeVideoFrame(AVFrame* frame);
    bool encodeAudioFrame(AVFrame* frame);
    bool writePacket(AVPacket* pkt, AVStream* stream);
    void cleanup();

    AVFormatContext* m_fmtCtx     = nullptr;
    AVCodecContext*  m_videoCtx   = nullptr;
    AVCodecContext*  m_audioCtx   = nullptr;
    AVStream*        m_videoStream = nullptr;
    AVStream*        m_audioStream = nullptr;
    AVFrame*         m_videoFrame  = nullptr;
    AVFrame*         m_audioFrame  = nullptr;
    SwsContext*      m_swsCtx     = nullptr;
    SwrContext*      m_swrCtx     = nullptr;
    AVAudioFifo*     m_audioFifo  = nullptr;  ///< Buffers resampled audio into codec frame_size chunks
#endif

    mutable QMutex m_mutex;
    State          m_state         = State::Idle;
    EncoderConfig  m_config;
    ProtocolOptions m_protoOpts;   ///< SRT / protocol-level options
    QString        m_outputPath;
    int64_t        m_framesEncoded = 0;
    int64_t        m_audioSamplesWritten = 0;
    bool           m_headerWritten = false;
};

} // namespace recording
