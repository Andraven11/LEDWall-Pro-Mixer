#include "video/audio_input_source.h"
#include "core/logger.h"

#include <QFileInfo>
#include <cstring>
#include <cmath>
#include <algorithm>

#ifdef HAVE_FFMPEG
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/opt.h>
#include <libavutil/channel_layout.h>
}
#endif

namespace video {

// ─────────────────────────────────────────────────────────────────────────────
// Construction / Destruction
// ─────────────────────────────────────────────────────────────────────────────

AudioInputSource::AudioInputSource(QObject* parent)
    : InputSource(InputSourceType::AudioFile, parent) {}

AudioInputSource::~AudioInputSource() {
    close();
}

// ─────────────────────────────────────────────────────────────────────────────
// Configuration
// ─────────────────────────────────────────────────────────────────────────────

void AudioInputSource::setVisualizationSize(int width, int height) {
    m_visWidth  = qMax(64, width);
    m_visHeight = qMax(32, height);
}

QStringList AudioInputSource::supportedExtensions() {
    return {
        QStringLiteral("mp3"),  QStringLiteral("wav"),  QStringLiteral("aac"),
        QStringLiteral("flac"), QStringLiteral("ogg"),  QStringLiteral("opus"),
        QStringLiteral("wma"),  QStringLiteral("aiff"), QStringLiteral("aif"),
        QStringLiteral("m4a"),  QStringLiteral("alac"), QStringLiteral("ape"),
        QStringLiteral("ac3"),  QStringLiteral("dts"),  QStringLiteral("wv"),
        QStringLiteral("mka"),  QStringLiteral("oga"),  QStringLiteral("pcm"),
    };
}

// ─────────────────────────────────────────────────────────────────────────────
// Lifecycle
// ─────────────────────────────────────────────────────────────────────────────

bool AudioInputSource::open() {
    if (m_filePath.isEmpty()) {
        reportError("AudioInputSource: no file path set");
        return false;
    }

    QFileInfo fi(m_filePath);
    if (!fi.exists() || !fi.isFile()) {
        reportError(QStringLiteral("Audio file not found: '%1'").arg(m_filePath));
        return false;
    }

    setState(InputSourceState::Opening);

#ifdef HAVE_FFMPEG
    if (!openFFmpeg()) return false;
#else
    reportError("FFmpeg not available — audio decode disabled");
    return false;
#endif

    // Initialize visualization buffer
    m_visStride = m_visWidth * 4; // RGBA32
    m_visBuffer.resize(static_cast<size_t>(m_visStride) * static_cast<size_t>(m_visHeight), 0);

    // Initialize with dark background
    updateVisualization();

    if (m_name.isEmpty()) {
        m_name = fi.fileName();
    }

    // Generate thumbnail (dark with "AUDIO" text area)
    {
        QImage thumb(160, 90, QImage::Format_RGBA8888);
        thumb.fill(QColor(30, 30, 40));
        m_thumbnail = thumb;
    }

    resetMetrics();
    setState(InputSourceState::Ready);

    core::Logger::info(QStringLiteral("AudioInputSource: opened '%1' — %2, %3 Hz, %4 ch, %5s")
        .arg(fi.fileName(), m_codecName)
        .arg(m_sampleRate).arg(m_channels)
        .arg(m_durationSec, 0, 'f', 1));

    return true;
}

void AudioInputSource::close() {
    if (m_state == InputSourceState::Closed) return;

#ifdef HAVE_FFMPEG
    freeFFmpeg();
#endif

    m_visBuffer.clear();
    m_vuLeft.store(0.0f, std::memory_order_relaxed);
    m_vuRight.store(0.0f, std::memory_order_relaxed);
    m_durationSec = 0.0;
    std::memset(m_waveformLeft, 0, sizeof(m_waveformLeft));
    std::memset(m_waveformRight, 0, sizeof(m_waveformRight));
    m_waveformPos = 0;

    setState(InputSourceState::Closed);
}

bool AudioInputSource::start() {
    auto cur = m_state.load();
    if (cur != InputSourceState::Ready && cur != InputSourceState::Stopped) {
        return false;
    }

    resetMetrics();
    setState(InputSourceState::Streaming);
    return true;
}

void AudioInputSource::stop() {
    setState(InputSourceState::Stopped);
}

// ─────────────────────────────────────────────────────────────────────────────
// Frame production (visualization)
// ─────────────────────────────────────────────────────────────────────────────

VideoFrame AudioInputSource::nextFrame() {
    if (m_state != InputSourceState::Streaming) {
        return {};
    }

#ifdef HAVE_FFMPEG
    // Decode audio packets to update VU levels
    if (!decodeAudioPacket()) {
        if (m_looping) {
            // Loop: seek back to start
            if (m_fmtCtx) {
                av_seek_frame(m_fmtCtx, m_audioStreamIdx, 0, AVSEEK_FLAG_BACKWARD);
                if (m_codecCtx) avcodec_flush_buffers(m_codecCtx);
            }
            if (!decodeAudioPacket()) {
                emit endOfStream();
                return {};
            }
        } else {
            emit endOfStream();
            return {};
        }
    }

    // Update visualization frame with new VU data
    updateVisualization();
#endif

    VideoFrame frame;
    frame.width       = m_visWidth;
    frame.height      = m_visHeight;
    frame.format      = PixelFormat::RGBA32;
    frame.data[0]     = m_visBuffer.data();
    frame.linesize[0] = m_visStride;
    frame.keyFrame    = true;

    recordFrameDelivered();
    return frame;
}

bool AudioInputSource::seekTo(double seconds) {
#ifdef HAVE_FFMPEG
    if (!m_fmtCtx) return false;

    int64_t ts = static_cast<int64_t>(seconds * AV_TIME_BASE);
    int ret = av_seek_frame(m_fmtCtx, -1, ts, AVSEEK_FLAG_BACKWARD);
    if (ret >= 0 && m_codecCtx) {
        avcodec_flush_buffers(m_codecCtx);
    }
    return ret >= 0;
#else
    Q_UNUSED(seconds);
    return false;
#endif
}

// ─────────────────────────────────────────────────────────────────────────────
// FFmpeg implementation
// ─────────────────────────────────────────────────────────────────────────────

#ifdef HAVE_FFMPEG

bool AudioInputSource::openFFmpeg() {
    m_fmtCtx = avformat_alloc_context();
    if (!m_fmtCtx) {
        reportError("Failed to allocate AVFormatContext");
        return false;
    }

    int ret = avformat_open_input(&m_fmtCtx, m_filePath.toUtf8().constData(),
                                   nullptr, nullptr);
    if (ret < 0) {
        char errBuf[256]{};
        av_strerror(ret, errBuf, sizeof(errBuf));
        reportError(QStringLiteral("Cannot open audio file '%1': %2")
            .arg(m_filePath, QString::fromUtf8(errBuf)));
        m_fmtCtx = nullptr;
        return false;
    }

    ret = avformat_find_stream_info(m_fmtCtx, nullptr);
    if (ret < 0) {
        reportError("Cannot find stream info");
        freeFFmpeg();
        return false;
    }

    // Find audio stream
    m_audioStreamIdx = av_find_best_stream(m_fmtCtx, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    if (m_audioStreamIdx < 0) {
        reportError(QStringLiteral("No audio stream in '%1'").arg(m_filePath));
        freeFFmpeg();
        return false;
    }

    const auto* stream   = m_fmtCtx->streams[m_audioStreamIdx];
    const auto* codecPar = stream->codecpar;
    const auto* codec    = avcodec_find_decoder(codecPar->codec_id);

    if (!codec) {
        reportError("Unsupported audio codec");
        freeFFmpeg();
        return false;
    }

    m_codecCtx = avcodec_alloc_context3(codec);
    ret = avcodec_parameters_to_context(m_codecCtx, codecPar);
    if (ret < 0) {
        reportError("Failed to copy codec parameters");
        freeFFmpeg();
        return false;
    }

    ret = avcodec_open2(m_codecCtx, codec, nullptr);
    if (ret < 0) {
        reportError("Cannot open audio codec");
        freeFFmpeg();
        return false;
    }

    m_packet = av_packet_alloc();
    m_frame  = av_frame_alloc();

    m_codecName  = QString::fromUtf8(avcodec_get_name(codecPar->codec_id));
    m_sampleRate = codecPar->sample_rate;
    m_channels   = codecPar->ch_layout.nb_channels;

    if (m_fmtCtx->duration > 0) {
        m_durationSec = static_cast<double>(m_fmtCtx->duration) / AV_TIME_BASE;
    }

    // Update metrics
    {
        QMutexLocker lock(&m_metricsMutex);
        m_metrics.codecName = m_codecName;
    }

    return true;
}

void AudioInputSource::freeFFmpeg() {
    if (m_frame)    { av_frame_free(&m_frame); }
    if (m_packet)   { av_packet_free(&m_packet); }
    if (m_codecCtx) { avcodec_free_context(&m_codecCtx); }
    if (m_fmtCtx)   { avformat_close_input(&m_fmtCtx); }
    m_audioStreamIdx = -1;
}

bool AudioInputSource::decodeAudioPacket() {
    if (!m_fmtCtx || !m_codecCtx || !m_packet || !m_frame) return false;

    // Read packets until we get one from the audio stream
    while (true) {
        int ret = av_read_frame(m_fmtCtx, m_packet);
        if (ret < 0) return false; // EOF or error

        if (m_packet->stream_index != m_audioStreamIdx) {
            av_packet_unref(m_packet);
            continue;
        }

        ret = avcodec_send_packet(m_codecCtx, m_packet);
        av_packet_unref(m_packet);

        if (ret < 0 && ret != AVERROR(EAGAIN)) {
            return false;
        }

        ret = avcodec_receive_frame(m_codecCtx, m_frame);
        if (ret == AVERROR(EAGAIN)) continue;
        if (ret < 0) return false;

        // Compute RMS level from decoded samples
        float rmsLeft  = 0.0f;
        float rmsRight = 0.0f;
        int samples    = m_frame->nb_samples;

        if (samples > 0) {
            // Handle different sample formats
            if (m_frame->format == AV_SAMPLE_FMT_FLTP || m_frame->format == AV_SAMPLE_FMT_FLT) {
                // Float planar or interleaved
                bool planar = (m_frame->format == AV_SAMPLE_FMT_FLTP);

                if (planar) {
                    const float* left  = reinterpret_cast<const float*>(m_frame->data[0]);
                    const float* right = (m_channels > 1) ?
                        reinterpret_cast<const float*>(m_frame->data[1]) : left;

                    float sumL = 0.0f, sumR = 0.0f;
                    for (int i = 0; i < samples; ++i) {
                        sumL += left[i] * left[i];
                        sumR += right[i] * right[i];
                    }
                    rmsLeft  = std::sqrt(sumL / samples);
                    rmsRight = std::sqrt(sumR / samples);
                } else {
                    const float* data = reinterpret_cast<const float*>(m_frame->data[0]);
                    float sumL = 0.0f, sumR = 0.0f;
                    for (int i = 0; i < samples; ++i) {
                        float l = data[i * m_channels];
                        float r = (m_channels > 1) ? data[i * m_channels + 1] : l;
                        sumL += l * l;
                        sumR += r * r;
                    }
                    rmsLeft  = std::sqrt(sumL / samples);
                    rmsRight = std::sqrt(sumR / samples);
                }
            } else if (m_frame->format == AV_SAMPLE_FMT_S16P || m_frame->format == AV_SAMPLE_FMT_S16) {
                // 16-bit integer
                bool planar = (m_frame->format == AV_SAMPLE_FMT_S16P);
                constexpr float scale = 1.0f / 32768.0f;

                if (planar) {
                    const int16_t* left  = reinterpret_cast<const int16_t*>(m_frame->data[0]);
                    const int16_t* right = (m_channels > 1) ?
                        reinterpret_cast<const int16_t*>(m_frame->data[1]) : left;

                    float sumL = 0.0f, sumR = 0.0f;
                    for (int i = 0; i < samples; ++i) {
                        float l = left[i] * scale;
                        float r = right[i] * scale;
                        sumL += l * l;
                        sumR += r * r;
                    }
                    rmsLeft  = std::sqrt(sumL / samples);
                    rmsRight = std::sqrt(sumR / samples);
                } else {
                    const int16_t* data = reinterpret_cast<const int16_t*>(m_frame->data[0]);
                    float sumL = 0.0f, sumR = 0.0f;
                    for (int i = 0; i < samples; ++i) {
                        float l = data[i * m_channels] * scale;
                        float r = (m_channels > 1) ? data[i * m_channels + 1] * scale : l;
                        sumL += l * l;
                        sumR += r * r;
                    }
                    rmsLeft  = std::sqrt(sumL / samples);
                    rmsRight = std::sqrt(sumR / samples);
                }
            } else if (m_frame->format == AV_SAMPLE_FMT_S32P || m_frame->format == AV_SAMPLE_FMT_S32) {
                // 32-bit integer
                bool planar = (m_frame->format == AV_SAMPLE_FMT_S32P);
                constexpr float scale = 1.0f / 2147483648.0f;

                if (planar) {
                    const int32_t* left  = reinterpret_cast<const int32_t*>(m_frame->data[0]);
                    const int32_t* right = (m_channels > 1) ?
                        reinterpret_cast<const int32_t*>(m_frame->data[1]) : left;

                    float sumL = 0.0f, sumR = 0.0f;
                    for (int i = 0; i < samples; ++i) {
                        float l = left[i] * scale;
                        float r = right[i] * scale;
                        sumL += l * l;
                        sumR += r * r;
                    }
                    rmsLeft  = std::sqrt(sumL / samples);
                    rmsRight = std::sqrt(sumR / samples);
                } else {
                    const int32_t* data = reinterpret_cast<const int32_t*>(m_frame->data[0]);
                    float sumL = 0.0f, sumR = 0.0f;
                    for (int i = 0; i < samples; ++i) {
                        float l = data[i * m_channels] * scale;
                        float r = (m_channels > 1) ? data[i * m_channels + 1] * scale : l;
                        sumL += l * l;
                        sumR += r * r;
                    }
                    rmsLeft  = std::sqrt(sumL / samples);
                    rmsRight = std::sqrt(sumR / samples);
                }
            }
        }

        // Smooth VU levels (decay)
        float curLeft  = m_vuLeft.load(std::memory_order_relaxed);
        float curRight = m_vuRight.load(std::memory_order_relaxed);
        float newLeft  = std::max(rmsLeft,  curLeft  * 0.85f);
        float newRight = std::max(rmsRight, curRight * 0.85f);
        m_vuLeft.store(newLeft, std::memory_order_relaxed);
        m_vuRight.store(newRight, std::memory_order_relaxed);

        // Store in waveform history
        m_waveformLeft[m_waveformPos]  = newLeft;
        m_waveformRight[m_waveformPos] = newRight;
        m_waveformPos = (m_waveformPos + 1) % kWaveformHistory;

        emit vuLevelsChanged(newLeft, newRight);

        av_frame_unref(m_frame);
        return true;
    }
}

void AudioInputSource::updateVisualization() {
    // Clear to dark background
    const uint8_t bgColor[4] = {20, 20, 30, 255};
    for (int y = 0; y < m_visHeight; ++y) {
        uint8_t* row = m_visBuffer.data() + y * m_visStride;
        for (int x = 0; x < m_visWidth; ++x) {
            std::memcpy(row + x * 4, bgColor, 4);
        }
    }

    // Draw waveform history bars
    int barWidth = std::max(1, m_visWidth / (kWaveformHistory * 2 + 4));
    int gap      = 1;
    int startX   = 4;

    // Left channel (green bars)
    const uint8_t greenColor[4] = {76, 175, 80, 255};
    for (int i = 0; i < kWaveformHistory; ++i) {
        int idx = (m_waveformPos + i) % kWaveformHistory;
        float level = m_waveformLeft[idx];
        int x = startX + i * (barWidth + gap);
        renderWaveformBar(level, x, barWidth, greenColor);
    }

    // Right channel (blue bars)
    const uint8_t blueColor[4] = {66, 165, 245, 255};
    int rightStartX = startX + kWaveformHistory * (barWidth + gap) + 8;
    for (int i = 0; i < kWaveformHistory; ++i) {
        int idx = (m_waveformPos + i) % kWaveformHistory;
        float level = m_waveformRight[idx];
        int x = rightStartX + i * (barWidth + gap);
        renderWaveformBar(level, x, barWidth, blueColor);
    }
}

#endif // HAVE_FFMPEG

void AudioInputSource::renderWaveformBar(float level, int x, int barWidth, const uint8_t color[4]) {
    // Clamp level to [0, 1]
    level = std::clamp(level, 0.0f, 1.0f);

    int barHeight = static_cast<int>(level * (m_visHeight - 8));
    if (barHeight < 1) barHeight = 1;

    int yStart = m_visHeight - 4 - barHeight;
    int yEnd   = m_visHeight - 4;

    for (int y = yStart; y < yEnd; ++y) {
        if (y < 0 || y >= m_visHeight) continue;
        uint8_t* row = m_visBuffer.data() + y * m_visStride;
        for (int bx = 0; bx < barWidth; ++bx) {
            int px = x + bx;
            if (px < 0 || px >= m_visWidth) continue;

            // Color intensity based on position (brighter at top = louder)
            float intensity = static_cast<float>(yEnd - y) / static_cast<float>(barHeight);
            uint8_t r = static_cast<uint8_t>(color[0] * (0.5f + 0.5f * intensity));
            uint8_t g = static_cast<uint8_t>(color[1] * (0.5f + 0.5f * intensity));
            uint8_t b = static_cast<uint8_t>(color[2] * (0.5f + 0.5f * intensity));

            row[px * 4 + 0] = r;
            row[px * 4 + 1] = g;
            row[px * 4 + 2] = b;
            row[px * 4 + 3] = 255;
        }
    }
}

} // namespace video
