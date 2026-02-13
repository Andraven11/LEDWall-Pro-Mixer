#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QMutex>

#include "gpu/gpu_manager.h"

#ifdef HAVE_FFMPEG
struct AVCodecContext;
struct AVBufferRef;
struct AVFrame;
#endif

namespace video {

/// Describes a HW accelerated decoder capability
struct HWDecoderInfo {
    QString codecName;          ///< e.g. "h264_cuvid", "hevc_d3d11va"
    QString hwTypeName;         ///< e.g. "cuda", "d3d11va", "qsv"
    gpu::HWDecodeAPI api = gpu::HWDecodeAPI::None;
    bool isAvailable   = false; ///< Decoder was found in FFmpeg
    int  priority      = 0;     ///< Higher = more preferred (vendor-specific)
};

/**
 * @brief Manages FFmpeg hardware-accelerated decoding.
 *
 * Selects the best HW decoder based on the GPU vendor (NVIDIA/AMD/Intel)
 * and codec. Handles HW device context creation and frame transfer.
 *
 * Priority chain:
 *   NVIDIA: NVDEC (_cuvid) → D3D11VA → Software
 *   AMD:    D3D11VA → AMF → Software
 *   Intel:  QSV → D3D11VA → Software
 *
 * Usage:
 *   1. Call initialize() with GPU performance hints
 *   2. Call findBestHWDecoder() to get the best decoder name for a codec
 *   3. Call createHWContext() to create HW device context
 *   4. Call transferHWFrame() to copy HW frames to CPU if needed
 */
class HWAccelManager : public QObject {
    Q_OBJECT

public:
    explicit HWAccelManager(QObject* parent = nullptr);
    ~HWAccelManager() override;

    /// Initialize with GPU performance hints (determines which HW APIs to try)
    bool initialize(const gpu::PerformanceHints& hints);

    /// Shutdown and release HW contexts
    void shutdown();

    [[nodiscard]] bool isInitialized() const noexcept { return m_initialized; }

    /// Find the best HW-accelerated decoder name for a given codec ID.
    /// Returns empty string if no HW decoder is available (fall back to software).
    /// @param codecId  FFmpeg AVCodecID
    /// @return FFmpeg decoder name (e.g. "h264_cuvid") or empty
    [[nodiscard]] QString findBestHWDecoder(int codecId) const;

    /// Find the best HW-accelerated decoder name given a base codec name.
    /// @param baseCodecName  e.g. "h264", "hevc", "vp9", "av1"
    /// @return FFmpeg decoder name (e.g. "h264_cuvid") or empty
    [[nodiscard]] QString findBestHWDecoderByName(const QString& baseCodecName) const;

    /// Get all available HW decoders (for diagnostics)
    [[nodiscard]] QVector<HWDecoderInfo> availableDecoders() const;

    /// Check if HW decode is enabled and available
    [[nodiscard]] bool isHWDecodeAvailable() const;

    /// Get the HW device type enum for FFmpeg (AV_HWDEVICE_TYPE_xxx)
    [[nodiscard]] int preferredHWDeviceType() const;

    /// Get the HW pixel format for FFmpeg (AV_PIX_FMT_xxx)
    [[nodiscard]] int preferredHWPixelFormat() const;

#ifdef HAVE_FFMPEG
    /// Create a HW device context for the preferred API
    /// @param codecCtx  The codec context to attach the HW device to
    /// @return true on success
    bool setupHWContext(AVCodecContext* codecCtx);

    /// Transfer a HW frame to a CPU frame (NV12/YUV420P output)
    /// @param hwFrame  HW-surface frame from the decoder
    /// @param swFrame  Pre-allocated CPU frame to receive the data
    /// @return true on success
    static bool transferHWFrame(AVFrame* hwFrame, AVFrame* swFrame);

    /// Release the HW device context
    void releaseHWContext();
#endif

    /// Get the vendor this manager is configured for
    [[nodiscard]] gpu::GPUVendor vendor() const { return m_vendor; }

signals:
    void hwAccelStatusChanged(bool available);

private:
    void probeAvailableDecoders();

    gpu::PerformanceHints m_hints;
    gpu::GPUVendor m_vendor = gpu::GPUVendor::Unknown;
    QVector<HWDecoderInfo> m_availableDecoders;
    QStringList m_decoderSuffixes;

    mutable QMutex m_mutex;
    bool m_initialized = false;

#ifdef HAVE_FFMPEG
    AVBufferRef* m_hwDeviceCtx = nullptr;
    int m_hwDeviceType   = 0;   // AV_HWDEVICE_TYPE_xxx
    int m_hwPixelFormat  = -1;  // AV_PIX_FMT_xxx for HW surfaces
#endif
};

} // namespace video
