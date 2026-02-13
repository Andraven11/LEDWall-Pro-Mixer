#pragma once

#include "video/input_source.h"
#include "video/video_decoder.h"

#include <memory>
#include <atomic>

namespace video {

/**
 * @brief File-based video input source — plays any codec FFmpeg supports.
 *
 * Uses the existing VideoDecoder for demux/decode. Supports:
 * - All FFmpeg-supported codecs (H.264, HEVC, AV1, VP9, MPEG-2, ProRes, DNxHD, etc.)
 * - Seek, pause, resume, loop
 * - Multi-threaded decode (FF_THREAD_FRAME | FF_THREAD_SLICE)
 * - HW-accelerated decode when available
 *
 * Lifecycle:
 *   open(filePath) → start() → [nextFrame() loop on decode thread] → stop() → close()
 */
class FileInputSource : public InputSource {
    Q_OBJECT

public:
    explicit FileInputSource(QObject* parent = nullptr);
    ~FileInputSource() override;

    /// Set the file path before calling open()
    void setFilePath(const QString& path) { m_filePath = path; }
    [[nodiscard]] QString filePath() const { return m_filePath; }

    // ── InputSource interface ────────────────────────────────────
    bool open() override;
    void close() override;
    bool start() override;
    void stop() override;
    void pause() override;
    void resume() override;

    [[nodiscard]] VideoFrame nextFrame() override;

    [[nodiscard]] bool isLooping() const override { return m_looping.load(); }
    void setLooping(bool loop) override { m_looping = loop; }

    [[nodiscard]] bool canSeek() const override { return true; }
    bool seekTo(double seconds) override;

    [[nodiscard]] int width() const override;
    [[nodiscard]] int height() const override;
    [[nodiscard]] double fps() const override;
    [[nodiscard]] double durationSeconds() const override;
    [[nodiscard]] QString codecName() const override;
    [[nodiscard]] bool isLive() const override { return false; }

    /// Access the underlying decoder (for advanced operations)
    [[nodiscard]] VideoDecoder* decoder() const { return m_decoder.get(); }

    /// Access stream info
    [[nodiscard]] const StreamInfo& streamInfo() const;

private:
    QString m_filePath;
    std::unique_ptr<VideoDecoder> m_decoder;
    std::atomic<bool> m_looping{false};
    StreamInfo m_cachedStreamInfo;
};

} // namespace video
