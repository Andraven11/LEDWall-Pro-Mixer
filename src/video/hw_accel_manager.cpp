#include "video/hw_accel_manager.h"
#include "core/logger.h"

#ifdef HAVE_FFMPEG
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/hwcontext.h>
#include <libavutil/pixdesc.h>
#include <libavutil/avutil.h>
}
#endif

namespace video {

// ─────────────────────────────────────────────────────────────────────────────
// Construction / Destruction
// ─────────────────────────────────────────────────────────────────────────────

HWAccelManager::HWAccelManager(QObject* parent)
    : QObject(parent) {}

HWAccelManager::~HWAccelManager() {
    shutdown();
}

// ─────────────────────────────────────────────────────────────────────────────
// Initialize / Shutdown
// ─────────────────────────────────────────────────────────────────────────────

bool HWAccelManager::initialize(const gpu::PerformanceHints& hints) {
    if (m_initialized) return true;

    m_hints  = hints;
    m_vendor = hints.vendor;
    m_decoderSuffixes = hints.hwDecoderSuffixes;

    if (!hints.useHardwareDecode) {
        core::Logger::info("HWAccelManager: HW decode disabled by GPU tier");
        m_initialized = true;
        return true;
    }

#ifdef HAVE_FFMPEG
    // Determine HW device type based on vendor preference
    switch (hints.preferredHWDecode) {
        case gpu::HWDecodeAPI::CUDA:
        case gpu::HWDecodeAPI::NVDEC:
            m_hwDeviceType  = AV_HWDEVICE_TYPE_CUDA;
            m_hwPixelFormat = AV_PIX_FMT_CUDA;
            break;
        case gpu::HWDecodeAPI::D3D11VA:
            m_hwDeviceType  = AV_HWDEVICE_TYPE_D3D11VA;
            m_hwPixelFormat = AV_PIX_FMT_D3D11;
            break;
        case gpu::HWDecodeAPI::DXVA2:
            m_hwDeviceType  = AV_HWDEVICE_TYPE_DXVA2;
            m_hwPixelFormat = AV_PIX_FMT_DXVA2_VLD;
            break;
        case gpu::HWDecodeAPI::QSV:
            m_hwDeviceType  = AV_HWDEVICE_TYPE_QSV;
            m_hwPixelFormat = AV_PIX_FMT_QSV;
            break;
        case gpu::HWDecodeAPI::AMF:
            // AMF uses D3D11 surfaces
            m_hwDeviceType  = AV_HWDEVICE_TYPE_D3D11VA;
            m_hwPixelFormat = AV_PIX_FMT_D3D11;
            break;
        case gpu::HWDecodeAPI::Vulkan:
            m_hwDeviceType  = AV_HWDEVICE_TYPE_VULKAN;
            m_hwPixelFormat = AV_PIX_FMT_VULKAN;
            break;
        default:
            m_hwDeviceType  = AV_HWDEVICE_TYPE_NONE;
            m_hwPixelFormat = -1;
            break;
    }

    // Probe available HW decoders in FFmpeg
    probeAvailableDecoders();

    core::Logger::info(QStringLiteral("HWAccelManager: initialized for %1 — %2 HW decoders available, "
                                      "preferred API: %3")
        .arg(gpu::GPUManager::vendorName(m_vendor))
        .arg(m_availableDecoders.size())
        .arg(av_hwdevice_get_type_name(static_cast<AVHWDeviceType>(m_hwDeviceType))));
#endif

    m_initialized = true;
    return true;
}

void HWAccelManager::shutdown() {
    if (!m_initialized) return;

#ifdef HAVE_FFMPEG
    releaseHWContext();
#endif

    m_availableDecoders.clear();
    m_initialized = false;
}

// ─────────────────────────────────────────────────────────────────────────────
// Probe available HW decoders
// ─────────────────────────────────────────────────────────────────────────────

void HWAccelManager::probeAvailableDecoders() {
#ifdef HAVE_FFMPEG
    m_availableDecoders.clear();

    // Common base codec names that support HW acceleration
    static const char* hwCodecBases[] = {
        "h264", "hevc", "vp9", "av1", "mpeg2video", "vc1", "vp8", "mjpeg"
    };

    for (const char* base : hwCodecBases) {
        for (const auto& suffix : m_decoderSuffixes) {
            QString decoderName = QStringLiteral("%1%2").arg(QString::fromUtf8(base), suffix);
            const AVCodec* codec = avcodec_find_decoder_by_name(decoderName.toUtf8().constData());

            if (codec) {
                HWDecoderInfo info;
                info.codecName   = decoderName;
                info.isAvailable = true;

                // Determine HW type and priority
                if (suffix == QStringLiteral("_cuvid")) {
                    info.hwTypeName = QStringLiteral("cuda");
                    info.api = gpu::HWDecodeAPI::NVDEC;
                    info.priority = 100;  // Highest for NVIDIA
                } else if (suffix == QStringLiteral("_d3d11va")) {
                    info.hwTypeName = QStringLiteral("d3d11va");
                    info.api = gpu::HWDecodeAPI::D3D11VA;
                    info.priority = (m_vendor == gpu::GPUVendor::AMD) ? 100 : 80;
                } else if (suffix == QStringLiteral("_qsv")) {
                    info.hwTypeName = QStringLiteral("qsv");
                    info.api = gpu::HWDecodeAPI::QSV;
                    info.priority = (m_vendor == gpu::GPUVendor::Intel) ? 100 : 60;
                } else if (suffix == QStringLiteral("_amf")) {
                    info.hwTypeName = QStringLiteral("amf");
                    info.api = gpu::HWDecodeAPI::AMF;
                    info.priority = (m_vendor == gpu::GPUVendor::AMD) ? 90 : 50;
                } else {
                    info.hwTypeName = suffix.mid(1); // Remove leading _
                    info.priority = 40;
                }

                m_availableDecoders.append(info);

                core::Logger::info(QStringLiteral("HWAccelManager: found HW decoder '%1' (type=%2, priority=%3)")
                    .arg(decoderName, info.hwTypeName)
                    .arg(info.priority));
            }
        }
    }
#endif
}

// ─────────────────────────────────────────────────────────────────────────────
// Find best HW decoder
// ─────────────────────────────────────────────────────────────────────────────

QString HWAccelManager::findBestHWDecoder(int codecId) const {
#ifdef HAVE_FFMPEG
    if (!m_hints.useHardwareDecode || m_availableDecoders.isEmpty()) {
        return {};
    }

    // Get base codec name from FFmpeg
    const char* baseName = avcodec_get_name(static_cast<AVCodecID>(codecId));
    if (!baseName) return {};

    return findBestHWDecoderByName(QString::fromUtf8(baseName));
#else
    Q_UNUSED(codecId);
    return {};
#endif
}

QString HWAccelManager::findBestHWDecoderByName(const QString& baseCodecName) const {
    QMutexLocker lock(&m_mutex);

    if (!m_hints.useHardwareDecode || m_availableDecoders.isEmpty()) {
        return {};
    }

    // Find all matching decoders for this base codec, pick highest priority
    QString bestName;
    int bestPriority = -1;

    for (const auto& dec : m_availableDecoders) {
        if (dec.codecName.startsWith(baseCodecName) && dec.isAvailable) {
            if (dec.priority > bestPriority) {
                bestPriority = dec.priority;
                bestName = dec.codecName;
            }
        }
    }

    if (!bestName.isEmpty()) {
        core::Logger::info(QStringLiteral("HWAccelManager: selected '%1' for codec '%2' (priority=%3)")
            .arg(bestName, baseCodecName)
            .arg(bestPriority));
    }

    return bestName;
}

// ─────────────────────────────────────────────────────────────────────────────
// Query methods
// ─────────────────────────────────────────────────────────────────────────────

QVector<HWDecoderInfo> HWAccelManager::availableDecoders() const {
    QMutexLocker lock(&m_mutex);
    return m_availableDecoders;
}

bool HWAccelManager::isHWDecodeAvailable() const {
    return m_initialized && m_hints.useHardwareDecode && !m_availableDecoders.isEmpty();
}

int HWAccelManager::preferredHWDeviceType() const {
#ifdef HAVE_FFMPEG
    return m_hwDeviceType;
#else
    return 0;
#endif
}

int HWAccelManager::preferredHWPixelFormat() const {
#ifdef HAVE_FFMPEG
    return m_hwPixelFormat;
#else
    return -1;
#endif
}

// ─────────────────────────────────────────────────────────────────────────────
// HW context management
// ─────────────────────────────────────────────────────────────────────────────

#ifdef HAVE_FFMPEG

bool HWAccelManager::setupHWContext(AVCodecContext* codecCtx) {
    if (!codecCtx || m_hwDeviceType == AV_HWDEVICE_TYPE_NONE) {
        return false;
    }

    // Create HW device context if not already created
    if (!m_hwDeviceCtx) {
        int ret = av_hwdevice_ctx_create(&m_hwDeviceCtx,
                                          static_cast<AVHWDeviceType>(m_hwDeviceType),
                                          nullptr, nullptr, 0);
        if (ret < 0) {
            char errBuf[256]{};
            av_strerror(ret, errBuf, sizeof(errBuf));
            core::Logger::warn(QStringLiteral("HWAccelManager: failed to create HW device context (%1): %2")
                .arg(av_hwdevice_get_type_name(static_cast<AVHWDeviceType>(m_hwDeviceType)))
                .arg(QString::fromUtf8(errBuf)));
            return false;
        }

        core::Logger::info(QStringLiteral("HWAccelManager: created HW device context: %1")
            .arg(av_hwdevice_get_type_name(static_cast<AVHWDeviceType>(m_hwDeviceType))));
    }

    // Attach to codec context
    codecCtx->hw_device_ctx = av_buffer_ref(m_hwDeviceCtx);
    if (!codecCtx->hw_device_ctx) {
        core::Logger::warn("HWAccelManager: failed to reference HW device context");
        return false;
    }

    return true;
}

bool HWAccelManager::transferHWFrame(AVFrame* hwFrame, AVFrame* swFrame) {
    if (!hwFrame || !swFrame) return false;

    // Check if this frame is actually a HW frame
    if (hwFrame->format != AV_PIX_FMT_CUDA
        && hwFrame->format != AV_PIX_FMT_D3D11
        && hwFrame->format != AV_PIX_FMT_DXVA2_VLD
        && hwFrame->format != AV_PIX_FMT_QSV
        && hwFrame->format != AV_PIX_FMT_VULKAN) {
        // Not a HW frame — it's already in CPU memory
        return false;
    }

    int ret = av_hwframe_transfer_data(swFrame, hwFrame, 0);
    if (ret < 0) {
        char errBuf[256]{};
        av_strerror(ret, errBuf, sizeof(errBuf));
        core::Logger::warn(QStringLiteral("HWAccelManager: frame transfer failed: %1")
            .arg(QString::fromUtf8(errBuf)));
        return false;
    }

    // Copy metadata
    swFrame->pts      = hwFrame->pts;
    swFrame->duration = hwFrame->duration;
    swFrame->flags    = hwFrame->flags;

    return true;
}

void HWAccelManager::releaseHWContext() {
    if (m_hwDeviceCtx) {
        av_buffer_unref(&m_hwDeviceCtx);
        m_hwDeviceCtx = nullptr;
        core::Logger::info("HWAccelManager: released HW device context");
    }
}

#endif // HAVE_FFMPEG

} // namespace video
