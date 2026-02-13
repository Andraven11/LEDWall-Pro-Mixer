#pragma once

#include "video/input_source.h"

#include <atomic>
#include <QMutex>
#include <vector>

#ifdef HAVE_FFMPEG
struct AVFormatContext;
struct AVCodecContext;
struct AVFrame;
struct AVPacket;
#endif

namespace video {

/**
 * @brief Audio-only input source — decodes any audio format via FFmpeg.
 *
 * Supported formats (via FFmpeg):
 * - Lossy: MP3, AAC, OGG/Vorbis, WMA, AC3, DTS, OPUS
 * - Lossless: WAV, FLAC, ALAC, AIFF, APE
 * - Container: M4A, OGA, WV, MKA
 *
 * Since a video mixer needs visual output for every source, AudioInputSource
 * generates a VU-meter / waveform visualization frame in RGBA32 format.
 * The actual audio PCM data is available for the audio pipeline.
 *
 * Design:
 * - FFmpeg decodes audio packets → PCM samples
 * - A persistent RGBA32 buffer is maintained for visualization
 * - nextFrame() returns the visualization + updates VU levels
 * - Audio PCM is stored in a ring buffer for the audio mixer
 *
 * Lifecycle:
 *   setFilePath() → open() → start() → [nextFrame() loop] → stop() → close()
 */
class AudioInputSource : public InputSource {
    Q_OBJECT

public:
    explicit AudioInputSource(QObject* parent = nullptr);
    ~AudioInputSource() override;

    void setFilePath(const QString& path) { m_filePath = path; }
    [[nodiscard]] QString filePath() const { return m_filePath; }

    /// Set visualization frame size (default 320x180)
    void setVisualizationSize(int width, int height);

    // ── InputSource interface ────────────────────────────────────
    bool open() override;
    void close() override;
    bool start() override;
    void stop() override;

    [[nodiscard]] VideoFrame nextFrame() override;

    [[nodiscard]] bool isLooping() const override { return m_looping; }
    void setLooping(bool loop) override { m_looping = loop; }

    [[nodiscard]] bool canSeek() const override { return true; }
    bool seekTo(double seconds) override;

    [[nodiscard]] int width() const override { return m_visWidth; }
    [[nodiscard]] int height() const override { return m_visHeight; }
    [[nodiscard]] double fps() const override { return 30.0; } // Vis refresh rate
    [[nodiscard]] double durationSeconds() const override { return m_durationSec; }
    [[nodiscard]] QString codecName() const override { return m_codecName; }
    [[nodiscard]] bool isLive() const override { return false; }

    /// Current VU level (0.0 - 1.0) per channel
    [[nodiscard]] float vuLevelLeft() const { return m_vuLeft.load(std::memory_order_relaxed); }
    [[nodiscard]] float vuLevelRight() const { return m_vuRight.load(std::memory_order_relaxed); }

    /// Static list of supported audio extensions
    static QStringList supportedExtensions();

signals:
    /// Emitted with new PCM data for the audio pipeline
    void audioDataReady(const QByteArray& pcmData, int sampleRate, int channels);

    /// Emitted when VU levels change
    void vuLevelsChanged(float left, float right);

private:
#ifdef HAVE_FFMPEG
    bool openFFmpeg();
    void freeFFmpeg();
    bool decodeAudioPacket();
    void updateVisualization();
#endif

    void renderWaveformBar(float level, int x, int barWidth, const uint8_t color[4]);

    QString m_filePath;
    QString m_codecName;
    double m_durationSec = 0.0;
    bool m_looping = false;

    // Visualization
    int m_visWidth  = 320;
    int m_visHeight = 180;
    std::vector<uint8_t> m_visBuffer; ///< RGBA32 visualization frame
    int m_visStride = 0;

    // VU levels (atomic — written from decode thread, read from UI)
    std::atomic<float> m_vuLeft{0.0f};
    std::atomic<float> m_vuRight{0.0f};

    // Waveform history (recent RMS values for drawing)
    static constexpr int kWaveformHistory = 64;
    float m_waveformLeft[kWaveformHistory]{};
    float m_waveformRight[kWaveformHistory]{};
    int m_waveformPos = 0;

    int m_sampleRate     = 0;
    int m_channels       = 0;

#ifdef HAVE_FFMPEG
    AVFormatContext* m_fmtCtx   = nullptr;
    AVCodecContext*  m_codecCtx = nullptr;
    AVFrame*         m_frame    = nullptr;
    AVPacket*        m_packet   = nullptr;
    int m_audioStreamIdx = -1;
#endif
};

} // namespace video
