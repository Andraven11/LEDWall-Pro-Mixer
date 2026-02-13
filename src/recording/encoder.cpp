#include "recording/encoder.h"
#include "core/logger.h"

#include <algorithm>
#include <thread>

#ifdef HAVE_FFMPEG
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/opt.h>
#include <libavutil/imgutils.h>
#include <libavutil/channel_layout.h>
#include <libavutil/mathematics.h>
#include <libavutil/audio_fifo.h>
#include <libswscale/swscale.h>
#include <libswresample/swresample.h>
}
#endif

#include <QMutexLocker>

namespace recording {

// ═══════════════════════════════════════════════════════════════════════════════
//  EncoderConfig helpers
// ═══════════════════════════════════════════════════════════════════════════════

QString EncoderConfig::videoCodecName() const {
    switch (videoCodec) {
    case VideoCodec::H264_Software: return QStringLiteral("libx264");
    case VideoCodec::H265_Software: return QStringLiteral("libx265");
    case VideoCodec::H264_NVENC:    return QStringLiteral("h264_nvenc");
    case VideoCodec::H265_NVENC:    return QStringLiteral("hevc_nvenc");
    case VideoCodec::H264_AMF:      return QStringLiteral("h264_amf");
    case VideoCodec::H265_AMF:      return QStringLiteral("hevc_amf");
    case VideoCodec::H264_QSV:      return QStringLiteral("h264_qsv");
    case VideoCodec::H265_QSV:      return QStringLiteral("hevc_qsv");
    case VideoCodec::VP9:           return QStringLiteral("libvpx-vp9");
    case VideoCodec::AV1:           return QStringLiteral("libsvtav1");
    case VideoCodec::ProRes:        return QStringLiteral("prores_ks");
    }
    return QStringLiteral("libx264");
}

QString EncoderConfig::audioCodecName() const {
    switch (audioCodec) {
    case AudioCodec::AAC:      return QStringLiteral("aac");
    case AudioCodec::OPUS:     return QStringLiteral("libopus");
    case AudioCodec::MP3:      return QStringLiteral("libmp3lame");
    case AudioCodec::PCM_S16:  return QStringLiteral("pcm_s16le");
    case AudioCodec::PCM_S24:  return QStringLiteral("pcm_s24le");
    case AudioCodec::FLAC:     return QStringLiteral("flac");
    }
    return QStringLiteral("aac");
}

QString EncoderConfig::containerExtension() const {
    switch (container) {
    case ContainerFormat::MP4: return QStringLiteral("mp4");
    case ContainerFormat::MKV: return QStringLiteral("mkv");
    case ContainerFormat::MOV: return QStringLiteral("mov");
    case ContainerFormat::TS:  return QStringLiteral("ts");
    case ContainerFormat::FLV: return QStringLiteral("flv");
    }
    return QStringLiteral("mp4");
}

QString EncoderConfig::containerFormatName() const {
    switch (container) {
    case ContainerFormat::MP4: return QStringLiteral("mp4");
    case ContainerFormat::MKV: return QStringLiteral("matroska");
    case ContainerFormat::MOV: return QStringLiteral("mov");
    case ContainerFormat::TS:  return QStringLiteral("mpegts");
    case ContainerFormat::FLV: return QStringLiteral("flv");
    }
    return QStringLiteral("mp4");
}

QString EncoderConfig::presetName() const {
    static const char* names[] = {
        "ultrafast", "superfast", "veryfast", "faster", "fast",
        "medium", "slow", "slower", "veryslow"
    };
    const int idx = static_cast<int>(preset);
    if (idx >= 0 && idx < 9) return QString::fromLatin1(names[idx]);
    return QStringLiteral("medium");
}

bool EncoderConfig::isHWAccelerated() const noexcept {
    switch (videoCodec) {
    case VideoCodec::H264_NVENC:
    case VideoCodec::H265_NVENC:
    case VideoCodec::H264_AMF:
    case VideoCodec::H265_AMF:
    case VideoCodec::H264_QSV:
    case VideoCodec::H265_QSV:
        return true;
    default:
        return false;
    }
}

QJsonObject EncoderConfig::toJson() const {
    QJsonObject j;
    j[QStringLiteral("videoCodec")]      = static_cast<int>(videoCodec);
    j[QStringLiteral("width")]           = width;
    j[QStringLiteral("height")]          = height;
    j[QStringLiteral("fps")]             = fps;
    j[QStringLiteral("rateControl")]     = static_cast<int>(rateControl);
    j[QStringLiteral("crf")]             = crf;
    j[QStringLiteral("videoBitrate")]    = videoBitrate;
    j[QStringLiteral("maxBitrate")]      = maxBitrate;
    j[QStringLiteral("gopSize")]         = gopSize;
    j[QStringLiteral("bFrames")]         = bFrames;
    j[QStringLiteral("preset")]          = static_cast<int>(preset);
    j[QStringLiteral("audioCodec")]      = static_cast<int>(audioCodec);
    j[QStringLiteral("audioSampleRate")] = audioSampleRate;
    j[QStringLiteral("audioChannels")]   = audioChannels;
    j[QStringLiteral("audioBitrate")]    = audioBitrate;
    j[QStringLiteral("container")]       = static_cast<int>(container);
    return j;
}

EncoderConfig EncoderConfig::fromJson(const QJsonObject& json) {
    EncoderConfig c;
    c.videoCodec      = static_cast<VideoCodec>(json[QStringLiteral("videoCodec")].toInt(0));
    c.width           = json[QStringLiteral("width")].toInt(1920);
    c.height          = json[QStringLiteral("height")].toInt(1080);
    c.fps             = json[QStringLiteral("fps")].toInt(30);
    c.rateControl     = static_cast<RateControl>(json[QStringLiteral("rateControl")].toInt(0));
    c.crf             = json[QStringLiteral("crf")].toInt(23);
    c.videoBitrate    = json[QStringLiteral("videoBitrate")].toInt(8000);
    c.maxBitrate      = json[QStringLiteral("maxBitrate")].toInt(12000);
    c.gopSize         = json[QStringLiteral("gopSize")].toInt(60);
    c.bFrames         = json[QStringLiteral("bFrames")].toInt(2);
    c.preset          = static_cast<EncoderPreset>(json[QStringLiteral("preset")].toInt(5));
    c.audioCodec      = static_cast<AudioCodec>(json[QStringLiteral("audioCodec")].toInt(0));
    c.audioSampleRate = json[QStringLiteral("audioSampleRate")].toInt(48000);
    c.audioChannels   = json[QStringLiteral("audioChannels")].toInt(2);
    c.audioBitrate    = json[QStringLiteral("audioBitrate")].toInt(192);
    c.container       = static_cast<ContainerFormat>(json[QStringLiteral("container")].toInt(0));
    return c;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Encoder — Construction / Destruction
// ═══════════════════════════════════════════════════════════════════════════════

Encoder::Encoder(QObject* parent)
    : QObject(parent) {
}

Encoder::~Encoder() {
    if (m_state == State::Encoding || m_state == State::Flushing) {
        close();
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Static helpers
// ═══════════════════════════════════════════════════════════════════════════════

QStringList Encoder::availableHWEncoders() {
    QStringList result;
#ifdef HAVE_FFMPEG
    static const char* hwCodecs[] = {
        "h264_nvenc", "hevc_nvenc",
        "h264_amf",   "hevc_amf",
        "h264_qsv",   "hevc_qsv"
    };
    for (const char* name : hwCodecs) {
        const AVCodec* codec = avcodec_find_encoder_by_name(name);
        if (codec) {
            result.append(QString::fromUtf8(name));
        }
    }
#endif
    return result;
}

bool Encoder::isCodecAvailable(VideoCodec codec) {
#ifdef HAVE_FFMPEG
    EncoderConfig tmp;
    tmp.videoCodec = codec;
    const QByteArray name = tmp.videoCodecName().toUtf8();
    return avcodec_find_encoder_by_name(name.constData()) != nullptr;
#else
    Q_UNUSED(codec);
    return false;
#endif
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Open / Close
// ═══════════════════════════════════════════════════════════════════════════════

bool Encoder::open(const QString& outputPath, const EncoderConfig& config,
                   const ProtocolOptions& protoOpts) {
#ifdef HAVE_FFMPEG
    {
        QMutexLocker lock(&m_mutex);

        if (m_state == State::Encoding) {
            core::Logger::warn(QStringLiteral("Encoder: already encoding, close first"));
            return false;
        }

        m_config     = config;
        m_protoOpts  = protoOpts;
        m_outputPath = outputPath;
        m_state      = State::Opening;
        m_framesEncoded = 0;
        m_audioSamplesWritten = 0;
        m_headerWritten = false;

        core::Logger::info(QStringLiteral("Encoder: opening %1 (%2 %3x%4@%5fps, %6)")
                               .arg(outputPath, config.videoCodecName())
                               .arg(config.width).arg(config.height).arg(config.fps)
                               .arg(config.containerExtension()));

        // Allocate output format context
        const QByteArray fmtName = config.containerFormatName().toUtf8();
        const QByteArray outPath = outputPath.toUtf8();

        int ret = avformat_alloc_output_context2(&m_fmtCtx, nullptr,
                                                  fmtName.constData(),
                                                  outPath.constData());
        if (ret < 0 || !m_fmtCtx) {
            core::Logger::error(QStringLiteral("Encoder: failed to allocate format context"));
            cleanup();
            m_state = State::Error;
            lock.unlock();
            emit stateChanged(m_state);
            return false;
        }

        // Open video stream
        if (!openVideoStream()) {
            cleanup();
            m_state = State::Error;
            lock.unlock();
            emit stateChanged(m_state);
            return false;
        }

        // Open audio stream
        if (!openAudioStream()) {
            cleanup();
            m_state = State::Error;
            lock.unlock();
            emit stateChanged(m_state);
            return false;
        }

        // Write header
        if (!writeHeader()) {
            cleanup();
            m_state = State::Error;
            lock.unlock();
            emit stateChanged(m_state);
            return false;
        }

        m_state = State::Encoding;
    } // release mutex before emitting

    emit stateChanged(m_state);

    core::Logger::info(QStringLiteral("Encoder: ready — %1 (%2)")
                           .arg(config.videoCodecName(),
                                config.isHWAccelerated() ? QStringLiteral("HW") : QStringLiteral("SW")));
    return true;

#else
    Q_UNUSED(outputPath);
    Q_UNUSED(config);
    core::Logger::error(QStringLiteral("Encoder: FFmpeg not available"));
    m_state = State::Error;
    emit stateChanged(m_state);
    return false;
#endif
}

bool Encoder::close() {
#ifdef HAVE_FFMPEG
    {
        QMutexLocker lock(&m_mutex);

        if (m_state != State::Encoding && m_state != State::Flushing) {
            return false;
        }

        m_state = State::Flushing;

        core::Logger::info(QStringLiteral("Encoder: flushing %1 frames...").arg(m_framesEncoded));

        // Flush video encoder
        if (m_videoCtx) {
            encodeVideoFrame(nullptr); // flush
        }

        // Drain remaining audio FIFO samples (pad with silence for final frame)
        if (m_audioFifo && m_audioCtx && m_audioFrame) {
            const int frameSize = m_audioCtx->frame_size;
            const int remaining = av_audio_fifo_size(m_audioFifo);
            if (remaining > 0 && frameSize > 0) {
                if (av_frame_make_writable(m_audioFrame) >= 0) {
                    // Zero the frame to pad with silence
                    av_samples_set_silence(m_audioFrame->data, 0, frameSize,
                                           m_audioCtx->ch_layout.nb_channels,
                                           m_audioCtx->sample_fmt);
                    m_audioFrame->nb_samples = frameSize;
                    av_audio_fifo_read(m_audioFifo,
                                       reinterpret_cast<void**>(m_audioFrame->data),
                                       remaining);
                    m_audioFrame->pts = m_audioSamplesWritten;
                    encodeAudioFrame(m_audioFrame);
                    m_audioSamplesWritten += remaining;
                }
            }
        }

        // Flush audio encoder
        if (m_audioCtx) {
            encodeAudioFrame(nullptr); // flush
        }

        // Write trailer
        if (m_fmtCtx && m_headerWritten) {
            int ret = av_write_trailer(m_fmtCtx);
            if (ret < 0) {
                core::Logger::warn(QStringLiteral("Encoder: av_write_trailer failed"));
            }
        }

        cleanup();

        m_state = State::Closed;
    } // release mutex before emitting

    emit stateChanged(m_state);

    core::Logger::info(QStringLiteral("Encoder: closed — %1 frames encoded")
                           .arg(m_framesEncoded));
    return true;

#else
    return false;
#endif
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Frame submission
// ═══════════════════════════════════════════════════════════════════════════════

bool Encoder::submitVideoFrame(const uint8_t* data, int linesize, int64_t pts) {
#ifdef HAVE_FFMPEG
    QMutexLocker lock(&m_mutex);

    if (m_state != State::Encoding || !m_videoCtx || !m_videoFrame) {
        return false;
    }

    // Ensure exclusive ownership of the frame buffer — the codec may hold
    // an internal reference for B-frame lookahead. Without this call,
    // sws_scale overwrites referenced data, corrupting reference frames.
    int ret = av_frame_make_writable(m_videoFrame);
    if (ret < 0) {
        core::Logger::warn(QStringLiteral("Encoder: av_frame_make_writable failed (video)"));
        return false;
    }

    // Copy RGB/RGBA data into the conversion frame and convert to target format
    const uint8_t* srcSlice[] = { data };
    const int srcStride[] = { linesize };

    // If no sws context, assume data is already in target format (YUV420P)
    if (m_swsCtx) {
        sws_scale(m_swsCtx, srcSlice, srcStride, 0, m_config.height,
                  m_videoFrame->data, m_videoFrame->linesize);
    } else {
        // Direct copy for matching formats
        av_image_copy(m_videoFrame->data, m_videoFrame->linesize,
                      srcSlice, srcStride,
                      m_videoCtx->pix_fmt, m_config.width, m_config.height);
    }

    m_videoFrame->pts = pts;

    if (!encodeVideoFrame(m_videoFrame)) {
        return false;
    }

    m_framesEncoded++;

    if (m_framesEncoded % 300 == 0) {
        const double elapsed = static_cast<double>(m_framesEncoded) / m_config.fps;
        emit encodingProgress(m_framesEncoded, elapsed);
    }

    return true;

#else
    Q_UNUSED(data); Q_UNUSED(linesize); Q_UNUSED(pts);
    return false;
#endif
}

bool Encoder::submitAudioSamples(const float* samples, int sampleCount, int64_t pts) {
#ifdef HAVE_FFMPEG
    QMutexLocker lock(&m_mutex);

    if (m_state != State::Encoding || !m_audioCtx || !m_audioFrame) {
        return false;
    }

    // ── Convert float interleaved → codec sample format via swresample ──
    // Use a temporary buffer for conversion before pushing into FIFO.
    const int frameSize = m_audioCtx->frame_size > 0 ? m_audioCtx->frame_size : sampleCount;

    // Allocate a temporary frame for the conversion output
    AVFrame* tmpFrame = av_frame_alloc();
    if (!tmpFrame) return false;

    tmpFrame->format      = m_audioCtx->sample_fmt;
    av_channel_layout_copy(&tmpFrame->ch_layout, &m_audioCtx->ch_layout);
    tmpFrame->sample_rate = m_audioCtx->sample_rate;
    tmpFrame->nb_samples  = sampleCount; // worst case: 1:1 sample rate

    int ret = av_frame_get_buffer(tmpFrame, 0);
    if (ret < 0) {
        av_frame_free(&tmpFrame);
        return false;
    }

    int converted = 0;
    if (m_swrCtx) {
        const uint8_t* input[] = { reinterpret_cast<const uint8_t*>(samples) };
        converted = swr_convert(m_swrCtx, tmpFrame->data, tmpFrame->nb_samples,
                                input, sampleCount);
        if (converted < 0) {
            core::Logger::warn(QStringLiteral("Encoder: audio resample failed"));
            av_frame_free(&tmpFrame);
            return false;
        }
    } else {
        // Direct copy
        const int dataSize = sampleCount * m_config.audioChannels * static_cast<int>(sizeof(float));
        memcpy(tmpFrame->data[0], samples, static_cast<size_t>(dataSize));
        converted = sampleCount;
    }

    // ── Push into FIFO and drain in frame_size chunks ──
    if (m_audioFifo && m_audioCtx->frame_size > 0) {
        // Write converted samples into the FIFO
        int written = av_audio_fifo_write(m_audioFifo,
                                           reinterpret_cast<void**>(tmpFrame->data),
                                           converted);
        av_frame_free(&tmpFrame);

        if (written < converted) {
            core::Logger::warn(QStringLiteral("Encoder: audio FIFO write underrun (%1/%2)")
                                   .arg(written).arg(converted));
        }

        // Drain complete frames from FIFO
        while (av_audio_fifo_size(m_audioFifo) >= frameSize) {
            ret = av_frame_make_writable(m_audioFrame);
            if (ret < 0) break;

            m_audioFrame->nb_samples = frameSize;
            int readSamples = av_audio_fifo_read(m_audioFifo,
                                                  reinterpret_cast<void**>(m_audioFrame->data),
                                                  frameSize);
            if (readSamples < frameSize) break;

            m_audioFrame->pts = m_audioSamplesWritten;
            if (!encodeAudioFrame(m_audioFrame)) {
                return false;
            }
            m_audioSamplesWritten += readSamples;
        }
    } else {
        // No FIFO needed (PCM / variable frame_size) — encode directly
        av_frame_free(&tmpFrame);

        ret = av_frame_make_writable(m_audioFrame);
        if (ret < 0) return false;

        if (m_swrCtx) {
            const uint8_t* input[] = { reinterpret_cast<const uint8_t*>(samples) };
            converted = swr_convert(m_swrCtx, m_audioFrame->data, m_audioFrame->nb_samples,
                                    input, sampleCount);
            if (converted < 0) return false;
            m_audioFrame->nb_samples = converted;
        } else {
            const int dataSize = sampleCount * m_config.audioChannels * static_cast<int>(sizeof(float));
            memcpy(m_audioFrame->data[0], samples, static_cast<size_t>(dataSize));
            m_audioFrame->nb_samples = sampleCount;
        }

        m_audioFrame->pts = pts;
        if (!encodeAudioFrame(m_audioFrame)) return false;
        m_audioSamplesWritten += sampleCount;
    }

    return true;

#else
    Q_UNUSED(samples); Q_UNUSED(sampleCount); Q_UNUSED(pts);
    return false;
#endif
}

int64_t Encoder::estimatedFileSize() const {
    QMutexLocker lock(&m_mutex);
    if (m_framesEncoded <= 0) return 0;
    const double seconds = static_cast<double>(m_framesEncoded) / m_config.fps;
    // Rough estimate from bitrate
    const double bitsPerSec = m_config.videoBitrate * 1000.0 + m_config.audioBitrate * 1000.0;
    return static_cast<int64_t>(bitsPerSec * seconds / 8.0);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  FFmpeg internals
// ═══════════════════════════════════════════════════════════════════════════════

#ifdef HAVE_FFMPEG

bool Encoder::openVideoStream() {
    const QByteArray codecName = m_config.videoCodecName().toUtf8();
    const AVCodec* codec = avcodec_find_encoder_by_name(codecName.constData());

    if (!codec) {
        core::Logger::error(QStringLiteral("Encoder: video codec '%1' not found, trying libx264 fallback")
                                .arg(m_config.videoCodecName()));
        codec = avcodec_find_encoder_by_name("libx264");
        if (!codec) {
            core::Logger::error(QStringLiteral("Encoder: no video encoder available"));
            return false;
        }
    }

    m_videoStream = avformat_new_stream(m_fmtCtx, nullptr);
    if (!m_videoStream) {
        core::Logger::error(QStringLiteral("Encoder: failed to create video stream"));
        return false;
    }

    m_videoCtx = avcodec_alloc_context3(codec);
    if (!m_videoCtx) {
        core::Logger::error(QStringLiteral("Encoder: failed to allocate video codec context"));
        return false;
    }

    // Configure codec
    m_videoCtx->codec_id   = codec->id;
    m_videoCtx->width      = m_config.width;
    m_videoCtx->height     = m_config.height;
    m_videoCtx->time_base  = {1, m_config.fps};
    m_videoCtx->framerate  = {m_config.fps, 1};
    m_videoCtx->gop_size   = m_config.gopSize;
    m_videoCtx->max_b_frames = m_config.bFrames;

    // Pixel format — NVENC uses NV12/P010, software uses YUV420P
    if (m_config.isHWAccelerated()) {
        m_videoCtx->pix_fmt = AV_PIX_FMT_NV12;
    } else {
        m_videoCtx->pix_fmt = AV_PIX_FMT_YUV420P;
    }

    // Rate control
    switch (m_config.rateControl) {
    case RateControl::CRF:
        if (m_config.isHWAccelerated()) {
            // NVENC uses -cq for CRF-like
            av_opt_set(m_videoCtx->priv_data, "rc", "constqp", 0);
            av_opt_set_int(m_videoCtx->priv_data, "qp", m_config.crf, 0);
        } else {
            av_opt_set_int(m_videoCtx->priv_data, "crf", m_config.crf, 0);
        }
        break;

    case RateControl::CBR:
        m_videoCtx->bit_rate = static_cast<int64_t>(m_config.videoBitrate) * 1000;
        m_videoCtx->rc_max_rate = m_videoCtx->bit_rate;
        m_videoCtx->rc_min_rate = m_videoCtx->bit_rate;
        m_videoCtx->rc_buffer_size = static_cast<int>(m_videoCtx->bit_rate * 2);
        if (m_config.isHWAccelerated()) {
            av_opt_set(m_videoCtx->priv_data, "rc", "cbr", 0);
        }
        break;

    case RateControl::VBR:
        m_videoCtx->bit_rate = static_cast<int64_t>(m_config.videoBitrate) * 1000;
        m_videoCtx->rc_max_rate = static_cast<int64_t>(m_config.maxBitrate) * 1000;
        m_videoCtx->rc_buffer_size = static_cast<int>(m_videoCtx->rc_max_rate * 2);
        if (m_config.isHWAccelerated()) {
            av_opt_set(m_videoCtx->priv_data, "rc", "vbr", 0);
        }
        break;
    }

    // Preset
    const QByteArray presetStr = m_config.presetName().toUtf8();
    if (m_config.isHWAccelerated()) {
        // NVENC uses its own presets: p1-p7
        static const char* nvencPresets[] = {
            "p1", "p1", "p2", "p3", "p4", "p5", "p6", "p7", "p7"
        };
        const int pidx = std::clamp(static_cast<int>(m_config.preset), 0, 8);
        av_opt_set(m_videoCtx->priv_data, "preset", nvencPresets[pidx], 0);
    } else {
        av_opt_set(m_videoCtx->priv_data, "preset", presetStr.constData(), 0);
    }

    // Thread count for software encoding
    if (!m_config.isHWAccelerated()) {
        m_videoCtx->thread_count = std::max(1, static_cast<int>(std::thread::hardware_concurrency() / 2));
    }

    // Flags for global header (required for MP4/MOV)
    if (m_fmtCtx->oformat->flags & AVFMT_GLOBALHEADER) {
        m_videoCtx->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    }

    // Open the codec
    int ret = avcodec_open2(m_videoCtx, codec, nullptr);
    if (ret < 0) {
        char errbuf[AV_ERROR_MAX_STRING_SIZE];
        av_strerror(ret, errbuf, sizeof(errbuf));
        core::Logger::error(QStringLiteral("Encoder: failed to open video codec: %1")
                                .arg(QString::fromUtf8(errbuf)));
        return false;
    }

    // Copy codec params to stream
    ret = avcodec_parameters_from_context(m_videoStream->codecpar, m_videoCtx);
    if (ret < 0) {
        core::Logger::error(QStringLiteral("Encoder: failed to copy video codec params"));
        return false;
    }

    m_videoStream->time_base = m_videoCtx->time_base;

    // Allocate video frame
    m_videoFrame = av_frame_alloc();
    if (!m_videoFrame) return false;

    m_videoFrame->format = m_videoCtx->pix_fmt;
    m_videoFrame->width  = m_config.width;
    m_videoFrame->height = m_config.height;

    ret = av_frame_get_buffer(m_videoFrame, 32);
    if (ret < 0) {
        core::Logger::error(QStringLiteral("Encoder: failed to allocate video frame buffer"));
        return false;
    }

    // Create SWS context for RGB→YUV conversion (input is RGBA from compositor readback)
    m_swsCtx = sws_getContext(
        m_config.width, m_config.height, AV_PIX_FMT_RGBA,
        m_config.width, m_config.height, m_videoCtx->pix_fmt,
        SWS_FAST_BILINEAR, nullptr, nullptr, nullptr);
    if (!m_swsCtx) {
        core::Logger::warn(QStringLiteral("Encoder: SWS context creation failed, assuming direct format"));
    }

    core::Logger::info(QStringLiteral("Encoder: video stream ready — %1 %2x%3@%4fps pix_fmt=%5")
                           .arg(m_config.videoCodecName())
                           .arg(m_config.width).arg(m_config.height).arg(m_config.fps)
                           .arg(m_videoCtx->pix_fmt));
    return true;
}

bool Encoder::openAudioStream() {
    const QByteArray codecName = m_config.audioCodecName().toUtf8();
    const AVCodec* codec = avcodec_find_encoder_by_name(codecName.constData());

    if (!codec) {
        // Try by ID
        if (m_config.audioCodec == AudioCodec::AAC) {
            codec = avcodec_find_encoder(AV_CODEC_ID_AAC);
        }
    }

    if (!codec) {
        core::Logger::warn(QStringLiteral("Encoder: audio codec '%1' not found, skipping audio")
                               .arg(m_config.audioCodecName()));
        return true; // Non-fatal — continue without audio
    }

    m_audioStream = avformat_new_stream(m_fmtCtx, nullptr);
    if (!m_audioStream) {
        core::Logger::error(QStringLiteral("Encoder: failed to create audio stream"));
        return false;
    }

    m_audioCtx = avcodec_alloc_context3(codec);
    if (!m_audioCtx) {
        core::Logger::error(QStringLiteral("Encoder: failed to allocate audio codec context"));
        return false;
    }

    // Configure audio codec
    m_audioCtx->codec_id    = codec->id;
    m_audioCtx->sample_rate = m_config.audioSampleRate;
    m_audioCtx->bit_rate    = static_cast<int64_t>(m_config.audioBitrate) * 1000;
    m_audioCtx->time_base   = {1, m_config.audioSampleRate};

    // Channel layout
    AVChannelLayout chLayout;
    if (m_config.audioChannels == 1) {
        chLayout = AV_CHANNEL_LAYOUT_MONO;
    } else {
        chLayout = AV_CHANNEL_LAYOUT_STEREO;
    }
    av_channel_layout_copy(&m_audioCtx->ch_layout, &chLayout);

    // Sample format — try FLTP first (float planar, most codecs prefer this)
    const enum AVSampleFormat* sampleFmts = nullptr;
    if (avcodec_get_supported_config(m_audioCtx, codec, AV_CODEC_CONFIG_SAMPLE_FORMAT,
                                     0, reinterpret_cast<const void**>(&sampleFmts), nullptr) >= 0
        && sampleFmts && sampleFmts[0] != AV_SAMPLE_FMT_NONE) {
        m_audioCtx->sample_fmt = sampleFmts[0];
    } else {
        m_audioCtx->sample_fmt = AV_SAMPLE_FMT_FLTP;
    }

    if (m_fmtCtx->oformat->flags & AVFMT_GLOBALHEADER) {
        m_audioCtx->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    }

    int ret = avcodec_open2(m_audioCtx, codec, nullptr);
    if (ret < 0) {
        char errbuf[AV_ERROR_MAX_STRING_SIZE];
        av_strerror(ret, errbuf, sizeof(errbuf));
        core::Logger::warn(QStringLiteral("Encoder: failed to open audio codec: %1")
                               .arg(QString::fromUtf8(errbuf)));
        avcodec_free_context(&m_audioCtx);
        m_audioCtx = nullptr;
        return true; // Non-fatal
    }

    ret = avcodec_parameters_from_context(m_audioStream->codecpar, m_audioCtx);
    if (ret < 0) {
        core::Logger::error(QStringLiteral("Encoder: failed to copy audio codec params"));
        return false;
    }

    m_audioStream->time_base = m_audioCtx->time_base;

    // Allocate audio frame
    m_audioFrame = av_frame_alloc();
    if (!m_audioFrame) return false;

    m_audioFrame->format      = m_audioCtx->sample_fmt;
    av_channel_layout_copy(&m_audioFrame->ch_layout, &m_audioCtx->ch_layout);
    m_audioFrame->sample_rate = m_audioCtx->sample_rate;
    m_audioFrame->nb_samples  = m_audioCtx->frame_size > 0 ? m_audioCtx->frame_size : 1024;

    ret = av_frame_get_buffer(m_audioFrame, 0);
    if (ret < 0) {
        core::Logger::error(QStringLiteral("Encoder: failed to allocate audio frame buffer"));
        return false;
    }

    // Create SWR context for Float32 interleaved → codec format conversion
    m_swrCtx = nullptr;
    ret = swr_alloc_set_opts2(&m_swrCtx,
                               &m_audioCtx->ch_layout, m_audioCtx->sample_fmt, m_audioCtx->sample_rate,
                               &chLayout, AV_SAMPLE_FMT_FLT, m_config.audioSampleRate,
                               0, nullptr);
    if (ret < 0 || !m_swrCtx) {
        core::Logger::warn(QStringLiteral("Encoder: SWR context creation failed"));
        m_swrCtx = nullptr;
    } else {
        ret = swr_init(m_swrCtx);
        if (ret < 0) {
            swr_free(&m_swrCtx);
            m_swrCtx = nullptr;
        }
    }

    core::Logger::info(QStringLiteral("Encoder: audio stream ready — %1 %2Hz %3ch %4kbps")
                           .arg(m_config.audioCodecName())
                           .arg(m_config.audioSampleRate)
                           .arg(m_config.audioChannels)
                           .arg(m_config.audioBitrate));

    // Create AVAudioFifo to buffer resampled audio into exact frame_size chunks.
    // Required because incoming WASAPI chunks (480-4096 samples) rarely match
    // the codec's required frame_size (AAC=1024, Opus=960).
    // Skip for PCM codecs where frame_size is 0 (variable).
    if (m_audioCtx->frame_size > 0) {
        m_audioFifo = av_audio_fifo_alloc(m_audioCtx->sample_fmt,
                                           m_audioCtx->ch_layout.nb_channels,
                                           m_audioCtx->frame_size * 4);
        if (!m_audioFifo) {
            core::Logger::warn(QStringLiteral("Encoder: AVAudioFifo allocation failed — audio may glitch"));
        }
    }

    return true;
}

bool Encoder::writeHeader() {
    if (!m_fmtCtx) return false;

    // Open output file / stream connection
    if (!(m_fmtCtx->oformat->flags & AVFMT_NOFILE)) {
        const QByteArray outPath = m_outputPath.toUtf8();

        // Build protocol-level AVDictionary (e.g. SRT latency, mode, passphrase)
        AVDictionary* ioOpts = nullptr;
        for (const auto& [k, v] : m_protoOpts.entries) {
            av_dict_set(&ioOpts, k.c_str(), v.c_str(), 0);
        }

        int ret = avio_open2(&m_fmtCtx->pb, outPath.constData(),
                              AVIO_FLAG_WRITE, nullptr, &ioOpts);
        av_dict_free(&ioOpts);
        if (ret < 0) {
            char errbuf[AV_ERROR_MAX_STRING_SIZE];
            av_strerror(ret, errbuf, sizeof(errbuf));
            core::Logger::error(QStringLiteral("Encoder: failed to open output: %1")
                                    .arg(QString::fromUtf8(errbuf)));
            return false;
        }
    }

    int ret = avformat_write_header(m_fmtCtx, nullptr);
    if (ret < 0) {
        char errbuf[AV_ERROR_MAX_STRING_SIZE];
        av_strerror(ret, errbuf, sizeof(errbuf));
        core::Logger::error(QStringLiteral("Encoder: failed to write header: %1")
                                .arg(QString::fromUtf8(errbuf)));
        return false;
    }

    m_headerWritten = true;
    return true;
}

bool Encoder::encodeVideoFrame(AVFrame* frame) {
    if (!m_videoCtx) return false;

    int ret = avcodec_send_frame(m_videoCtx, frame);
    if (ret < 0) {
        core::Logger::warn(QStringLiteral("Encoder: avcodec_send_frame (video) failed"));
        return false;
    }

    AVPacket* pkt = av_packet_alloc();
    if (!pkt) return false;

    while (ret >= 0) {
        ret = avcodec_receive_packet(m_videoCtx, pkt);
        if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) {
            break;
        }
        if (ret < 0) {
            av_packet_free(&pkt);
            return false;
        }

        writePacket(pkt, m_videoStream);
        av_packet_unref(pkt);
    }

    av_packet_free(&pkt);
    return true;
}

bool Encoder::encodeAudioFrame(AVFrame* frame) {
    if (!m_audioCtx) return false;

    int ret = avcodec_send_frame(m_audioCtx, frame);
    if (ret < 0) {
        return false;
    }

    AVPacket* pkt = av_packet_alloc();
    if (!pkt) return false;

    while (ret >= 0) {
        ret = avcodec_receive_packet(m_audioCtx, pkt);
        if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) {
            break;
        }
        if (ret < 0) {
            av_packet_free(&pkt);
            return false;
        }

        writePacket(pkt, m_audioStream);
        av_packet_unref(pkt);
    }

    av_packet_free(&pkt);
    return true;
}

bool Encoder::writePacket(AVPacket* pkt, AVStream* stream) {
    if (!m_fmtCtx || !pkt || !stream) return false;

    // Rescale timestamps from codec time_base to stream time_base
    if (stream == m_videoStream && m_videoCtx) {
        av_packet_rescale_ts(pkt, m_videoCtx->time_base, stream->time_base);
    } else if (stream == m_audioStream && m_audioCtx) {
        av_packet_rescale_ts(pkt, m_audioCtx->time_base, stream->time_base);
    }
    pkt->stream_index = stream->index;

    int ret = av_interleaved_write_frame(m_fmtCtx, pkt);
    if (ret < 0) {
        core::Logger::warn(QStringLiteral("Encoder: write frame failed"));
        return false;
    }

    return true;
}

void Encoder::cleanup() {
    if (m_swsCtx) {
        sws_freeContext(m_swsCtx);
        m_swsCtx = nullptr;
    }

    if (m_swrCtx) {
        swr_free(&m_swrCtx);
        m_swrCtx = nullptr;
    }

    if (m_audioFifo) {
        av_audio_fifo_free(m_audioFifo);
        m_audioFifo = nullptr;
    }

    if (m_videoFrame) {
        av_frame_free(&m_videoFrame);
        m_videoFrame = nullptr;
    }

    if (m_audioFrame) {
        av_frame_free(&m_audioFrame);
        m_audioFrame = nullptr;
    }

    if (m_videoCtx) {
        avcodec_free_context(&m_videoCtx);
        m_videoCtx = nullptr;
    }

    if (m_audioCtx) {
        avcodec_free_context(&m_audioCtx);
        m_audioCtx = nullptr;
    }

    if (m_fmtCtx) {
        if (m_fmtCtx->pb && !(m_fmtCtx->oformat->flags & AVFMT_NOFILE)) {
            avio_closep(&m_fmtCtx->pb);
        }
        avformat_free_context(m_fmtCtx);
        m_fmtCtx = nullptr;
    }

    m_videoStream = nullptr;
    m_audioStream = nullptr;
    m_headerWritten = false;
}

#endif // HAVE_FFMPEG

} // namespace recording
