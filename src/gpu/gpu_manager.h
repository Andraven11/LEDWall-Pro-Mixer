#pragma once

#include <QString>
#include <QStringList>
#include <vector>

namespace gpu {

/// GPU vendor identification
enum class GPUVendor {
    Unknown = 0,
    NVIDIA,        ///< NVIDIA Corporation (NVDEC/NVENC, CUDA)
    AMD,           ///< Advanced Micro Devices (AMF, VCE/VCN)
    Intel,         ///< Intel Corporation (QSV)
    Microsoft,     ///< Microsoft (software rasterizer)
};

/// Performance tier derived from GPU capabilities.
/// Used to auto-configure decode threads, texture quality, buffer sizes, etc.
enum class GPUTier {
    Low,       ///< Integrated / < 2 GB VRAM
    Medium,    ///< Entry-level discrete / 2–4 GB VRAM
    High,      ///< Mid-range discrete / 4–8 GB VRAM
    Ultra      ///< High-end / > 8 GB VRAM
};

/// Preferred HW decode API — ordered by priority per vendor
enum class HWDecodeAPI {
    None = 0,
    D3D11VA,       ///< DirectX 11 Video Acceleration (universal Windows)
    DXVA2,         ///< DirectX 9 VA (legacy fallback)
    CUDA,          ///< NVIDIA CUDA (NVDEC) — lowest latency on NVIDIA
    NVDEC,         ///< NVIDIA NVDEC via FFmpeg cuvid decoders
    AMF,           ///< AMD Advanced Media Framework
    QSV,           ///< Intel Quick Sync Video
    Vulkan,        ///< Vulkan Video (future)
};

/// Auto-calculated performance hints based on detected GPU tier.
struct PerformanceHints {
    GPUTier      tier              = GPUTier::Low;
    GPUVendor    vendor            = GPUVendor::Unknown;
    HWDecodeAPI  preferredHWDecode = HWDecodeAPI::None;  ///< Best HW decode API for this GPU
    int          decodeThreads     = 2;    ///< FFmpeg decode threads
    int          maxPendingFrames  = 2;    ///< Presentation queue depth
    int          texturePoolSizeMB = 128;  ///< GPU texture pool budget
    bool         useHardwareDecode = false; ///< Enable HW-accelerated decode
    bool         useAsyncUpload    = false; ///< PBO async texture upload
    bool         supportsNVDEC     = false; ///< NVIDIA NVDEC available
    bool         supportsAMF      = false; ///< AMD AMF available
    bool         supportsQSV      = false; ///< Intel QSV available
    bool         supportsD3D11VA  = false; ///< D3D11VA available (almost always on Windows)
    int          maxHWDecodeSessions = 2;  ///< Max concurrent HW decode sessions
    QStringList  hwDecoderSuffixes;        ///< FFmpeg decoder suffixes to try (e.g. "_cuvid", "_qsv")
};

struct AdapterInfo {
    int id = 0;
    QString name;
    bool isPrimary = false;
    quint64 dedicatedVideoMemoryMB = 0;   ///< VRAM in megabytes (0 = unknown)
    quint64 sharedSystemMemoryMB   = 0;   ///< Shared system memory in MB
    GPUVendor vendor = GPUVendor::Unknown; ///< GPU vendor
    quint32 vendorId = 0;                  ///< PCI vendor ID (0x10DE = NVIDIA, 0x1002 = AMD, 0x8086 = Intel)
    quint32 deviceId = 0;                  ///< PCI device ID
};

class GPUManager {
public:
    GPUManager();
    ~GPUManager();

    bool initialize();
    void shutdown();

    bool isInitialized() const { return m_initialized; }

    const std::vector<AdapterInfo>& adapters() const { return m_adapters; }
    int adapterCount() const { return static_cast<int>(m_adapters.size()); }
    AdapterInfo primaryAdapter() const;
    QString primaryAdapterName() const;

    void setPrimaryGPU(int adapterId);

    /// Performance hints auto-calculated from the primary adapter.
    const PerformanceHints& performanceHints() const { return m_perfHints; }

    /// Get the vendor of the primary GPU
    [[nodiscard]] GPUVendor primaryVendor() const;

    /// Check if the primary GPU is NVIDIA
    [[nodiscard]] bool isNVIDIA() const { return primaryVendor() == GPUVendor::NVIDIA; }

    /// Check if the primary GPU is AMD
    [[nodiscard]] bool isAMD() const { return primaryVendor() == GPUVendor::AMD; }

    /// Get the preferred FFmpeg HW pixel format name for the primary GPU
    /// e.g. "cuda" for NVIDIA, "d3d11va_vld" for AMD/Intel
    [[nodiscard]] QString preferredHWPixelFormatName() const;

    /// Get ordered list of FFmpeg decoder suffixes to try for HW decode
    /// e.g. {"_cuvid", "_d3d11va"} for NVIDIA, {"_amf", "_d3d11va"} for AMD
    [[nodiscard]] QStringList hwDecoderSuffixes() const { return m_perfHints.hwDecoderSuffixes; }

    /// Vendor name as string
    [[nodiscard]] static QString vendorName(GPUVendor v);

private:
    void detectAdapters();
    void autoConfigurePerformance();
    static GPUVendor detectVendor(quint32 vendorId, const QString& name);

    std::vector<AdapterInfo> m_adapters;
    PerformanceHints         m_perfHints;
    int  m_primaryAdapterId = 0;
    bool m_initialized      = false;
};

} // namespace gpu