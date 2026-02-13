#include "video/codec_manager.h"
#include "core/logger.h"

#ifdef HAVE_FFMPEG
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/avutil.h>
#include <libavutil/hwcontext.h>
}
#endif

namespace video {

// ─────────────────────────────────────────────────────────────────────────────
// Construction / Destruction
// ─────────────────────────────────────────────────────────────────────────────

CodecManager::CodecManager(QObject* parent)
    : QObject(parent) {}

CodecManager::~CodecManager() = default;

// ─────────────────────────────────────────────────────────────────────────────
// Initialization
// ─────────────────────────────────────────────────────────────────────────────

bool CodecManager::initialize() {
    if (m_initialized) return true;

#ifdef HAVE_FFMPEG
    enumerateCodecs();
    enumerateHWAccel();
    m_initialized = true;

    core::Logger::info(QStringLiteral("CodecManager: %1 video decoders, %2 audio decoders, "
                                       "%3 HW-accelerated, FFmpeg %4")
        .arg(m_report.totalVideoDecoders)
        .arg(m_report.totalAudioDecoders)
        .arg(m_report.hwAcceleratedDecoders)
        .arg(m_report.ffmpegVersion));

    emit codecsUpdated(m_report);
    return true;
#else
    core::Logger::warn("CodecManager: FFmpeg not available — no codecs");
    return false;
#endif
}

// ─────────────────────────────────────────────────────────────────────────────
// Re-scan (for "Update Codecs" button)
// ─────────────────────────────────────────────────────────────────────────────

void CodecManager::rescanCodecs() {
    QMutexLocker lock(&m_mutex);

    m_report = {};
    m_hwAccelTypes.clear();

#ifdef HAVE_FFMPEG
    enumerateCodecs();
    enumerateHWAccel();

    core::Logger::info(QStringLiteral("CodecManager: Re-scan complete — %1 video decoders, "
                                       "%2 HW-accelerated")
        .arg(m_report.totalVideoDecoders)
        .arg(m_report.hwAcceleratedDecoders));
#endif

    emit codecsUpdated(m_report);
}

// ─────────────────────────────────────────────────────────────────────────────
// Queries (all thread-safe)
// ─────────────────────────────────────────────────────────────────────────────

CodecReport CodecManager::report() const {
    QMutexLocker lock(&m_mutex);
    return m_report;
}

QVector<CodecInfo> CodecManager::videoDecoders() const {
    QMutexLocker lock(&m_mutex);
    QVector<CodecInfo> result;
    for (const auto& c : m_report.codecs) {
        if (c.isDecoder && c.isVideo) {
            result.append(c);
        }
    }
    return result;
}

QVector<CodecInfo> CodecManager::hwAccelDecoders() const {
    QMutexLocker lock(&m_mutex);
    QVector<CodecInfo> result;
    for (const auto& c : m_report.codecs) {
        if (c.isDecoder && c.hwAccel) {
            result.append(c);
        }
    }
    return result;
}

bool CodecManager::isCodecAvailable(const QString& codecName) const {
    QMutexLocker lock(&m_mutex);
    for (const auto& c : m_report.codecs) {
        if (c.isDecoder && c.name == codecName) {
            return true;
        }
    }
    return false;
}

QString CodecManager::ffmpegVersion() const {
    QMutexLocker lock(&m_mutex);
    return m_report.ffmpegVersion;
}

QStringList CodecManager::availableHWAccelTypes() const {
    QMutexLocker lock(&m_mutex);
    return m_hwAccelTypes;
}

int CodecManager::decoderCount() const {
    QMutexLocker lock(&m_mutex);
    return m_report.totalVideoDecoders + m_report.totalAudioDecoders;
}

// ─────────────────────────────────────────────────────────────────────────────
// FFmpeg enumeration (private, no lock — caller holds mutex or init)
// ─────────────────────────────────────────────────────────────────────────────

void CodecManager::enumerateCodecs() {
#ifdef HAVE_FFMPEG
    m_report.ffmpegVersion = QString::fromUtf8(av_version_info());

    void* opaque = nullptr;
    const AVCodec* codec = nullptr;

    while ((codec = av_codec_iterate(&opaque)) != nullptr) {
        CodecInfo info;
        info.name     = QString::fromUtf8(codec->name);
        info.longName = QString::fromUtf8(codec->long_name ? codec->long_name : "");
        info.isDecoder = av_codec_is_decoder(codec) != 0;

        // Determine if video or audio
        if (codec->type == AVMEDIA_TYPE_VIDEO) {
            info.isVideo = true;
        } else if (codec->type == AVMEDIA_TYPE_AUDIO) {
            info.isVideo = false;
        } else {
            continue; // Skip subtitle, data, etc.
        }

        // Check for HW acceleration
        // HW-accelerated decoders typically have "_cuvid", "_qsv", "_dxva2", etc. in name
        if (info.name.contains(QStringLiteral("_cuvid")) ||
            info.name.contains(QStringLiteral("_cuda"))) {
            info.hwAccel = true;
            info.hwType = QStringLiteral("cuda");
        } else if (info.name.contains(QStringLiteral("_qsv"))) {
            info.hwAccel = true;
            info.hwType = QStringLiteral("qsv");
        } else if (info.name.contains(QStringLiteral("_dxva2"))) {
            info.hwAccel = true;
            info.hwType = QStringLiteral("dxva2");
        } else if (info.name.contains(QStringLiteral("_d3d11va"))) {
            info.hwAccel = true;
            info.hwType = QStringLiteral("d3d11va");
        } else if (info.name.contains(QStringLiteral("_vulkan"))) {
            info.hwAccel = true;
            info.hwType = QStringLiteral("vulkan");
        } else if (info.name.contains(QStringLiteral("_amf"))) {
            info.hwAccel = true;
            info.hwType = QStringLiteral("amf");
        } else if (info.name.contains(QStringLiteral("_nvenc"))) {
            info.hwAccel = true;
            info.hwType = QStringLiteral("nvenc");
        } else if (info.name.contains(QStringLiteral("_mf"))) {
            info.hwAccel = true;
            info.hwType = QStringLiteral("mediafoundation");
        }

        // Also check for the capabilities flag
        if (codec->capabilities & AV_CODEC_CAP_HARDWARE) {
            info.hwAccel = true;
        }

        m_report.codecs.append(info);

        // Update counters
        if (info.isDecoder) {
            if (info.isVideo) {
                m_report.totalVideoDecoders++;
            } else {
                m_report.totalAudioDecoders++;
            }
            if (info.hwAccel) {
                m_report.hwAcceleratedDecoders++;
            }
        } else {
            if (info.isVideo) {
                m_report.totalVideoEncoders++;
            }
        }
    }
#endif
}

void CodecManager::enumerateHWAccel() {
#ifdef HAVE_FFMPEG
    m_hwAccelTypes.clear();

    enum AVHWDeviceType type = AV_HWDEVICE_TYPE_NONE;
    while ((type = av_hwdevice_iterate_types(type)) != AV_HWDEVICE_TYPE_NONE) {
        const char* name = av_hwdevice_get_type_name(type);
        if (name) {
            m_hwAccelTypes.append(QString::fromUtf8(name));
        }
    }

    if (!m_hwAccelTypes.isEmpty()) {
        core::Logger::info(QStringLiteral("CodecManager: HW accel types available: %1")
            .arg(m_hwAccelTypes.join(QStringLiteral(", "))));
    }
#endif
}

} // namespace video
