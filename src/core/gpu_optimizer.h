// ═══════════════════════════════════════════════════════════════════════════════
//  GPUOptimizer — GPU series detection for NVIDIA RTX/Quadro, AMD Radeon/Pro
// ═══════════════════════════════════════════════════════════════════════════════

#pragma once

#include <QObject>
#include <QString>
#include <QStringList>

namespace gpu { struct AdapterInfo; enum class GPUVendor; enum class GPUTier; }

namespace core {

// ── NVIDIA Series ───────────────────────────────────────────────────────────
enum class NVIDIASeries {
    Unknown = 0,
    // GeForce
    GTX_10,          ///< Pascal — GTX 1060/1070/1080 (NVENC gen5)
    GTX_16,          ///< Turing (no RT) — GTX 1650/1660
    RTX_20,          ///< Turing — RTX 2060/2070/2080 (RT gen1, Tensor gen2)
    RTX_30,          ///< Ampere — RTX 3060/3070/3080/3090 (RT gen2, Tensor gen3)
    RTX_40,          ///< Ada Lovelace — RTX 4060/4070/4080/4090 (RT gen3, Tensor gen4, NVENC AV1)
    RTX_50,          ///< Blackwell — RTX 5070/5080/5090
    // Professional
    Quadro_RTX,      ///< Quadro RTX 4000/5000/6000/8000
    RTX_A,           ///< RTX A2000/A4000/A4500/A5000/A6000
    RTX_Ada_Pro,     ///< RTX 4000/5000/6000 Ada
    // Legacy
    Quadro_Pascal,   ///< Quadro P-series
    Tesla,           ///< Tesla / A100 / H100 (compute)
};

// ── AMD Radeon Series ───────────────────────────────────────────────────────
enum class RadeonSeries {
    Unknown = 0,
    // Consumer
    RX_5000,         ///< RDNA 1 — RX 5500XT / 5600XT / 5700XT
    RX_6000,         ///< RDNA 2 — RX 6400..6950XT (Ray Accel gen1)
    RX_7000,         ///< RDNA 3 — RX 7600..7900XTX (Ray Accel gen2, DP AV1)
    RX_9000,         ///< RDNA 4 — RX 9070/9070XT
    // Professional
    RadeonPro_W5000, ///< RDNA 1 Pro — W5500 / W5700
    RadeonPro_W6000, ///< RDNA 2 Pro — W6400..W6800
    RadeonPro_W7000, ///< RDNA 3 Pro — W7500..W7900
    // Legacy
    Vega,            ///< Vega 56/64
    Polaris,         ///< RX 480/580
};

// ── GPU Architecture Features ────────────────────────────────────────────────
struct GPUArchFeatures {
    // NVIDIA-specific
    int  rtCoreGen            = 0;    ///< 0=none, 1=Turing, 2=Ampere, 3=Ada, 4=Blackwell
    int  tensorCoreGen        = 0;    ///< 0=none, 2=Turing, 3=Ampere, 4=Ada, 5=Blackwell
    int  nvencGen             = 0;    ///< NVENC generation (5=Pascal, 7=Turing, 8=Ampere, 9=Ada, 10=Blackwell)
    bool nvencAV1             = false;///< NVENC AV1 support (Ada+)
    int  cudaCoreEstimate     = 0;    ///< Estimated CUDA core count
    int  smCount              = 0;    ///< Streaming multiprocessor count
    float computeCapability   = 0.0f; ///< CUDA compute capability (e.g. 8.9 for Ada)
    bool dlssSupport          = false;///< DLSS support
    bool opticalFlowSupport   = false;///< Optical flow accelerator

    // AMD-specific
    int  rayAccelGen          = 0;    ///< 0=none, 1=RDNA2, 2=RDNA3, 3=RDNA4
    int  computeUnitEstimate  = 0;    ///< CU estimate
    int  vcnGen               = 0;    ///< VCN generation (1=RDNA1, 3=RDNA2, 4=RDNA3)
    bool vcnAV1Encode         = false;///< VCN AV1 encode (RDNA3+)
    bool vcnAV1Decode         = false;///< VCN AV1 decode (RDNA2+)
    bool hasInfinityCache     = false;///< Has Infinity Cache (RDNA2+)

    // Common
    bool hwH264Encode         = true;
    bool hwH265Encode         = false;
    bool hwAV1Encode          = false;
    bool hwH264Decode         = true;
    bool hwH265Decode         = false;
    bool hwAV1Decode          = false;
    int  maxEncodeStreams      = 2;   ///< Max simultaneous HW encode sessions
    int  maxDecodeStreams      = 4;   ///< Max simultaneous HW decode sessions
};

// ── GPU Optimization Hints ───────────────────────────────────────────────────
struct GPUOptimizationHints {
    // Encode/decode tuning
    int  preferredEncodeCodec   = 0;  ///< 0=H264, 1=H265, 2=AV1
    int  encodeQualityPreset    = 5;  ///< 1–10 vendor-specific
    int  max4KDecodeStreams     = 2;
    int  max8KDecodeStreams     = 0;

    // Texture / memory
    int  texturePoolMB          = 256;
    int  uploadBufferMB         = 64;
    bool useAsyncCompute        = false;
    bool usePersistentMapping   = false;

    // Compositing / effects
    int  maxLiveEffects         = 4;
    int  maxCompositorLayers    = 8;
    int  computeDispatchSize    = 256; ///< Optimal compute shader work-group total size

    // RT / advanced
    bool enableRTEffects        = false; ///< Raytracing-powered effects
    bool enableAIUpscaling      = false; ///< DLSS / FSR driven upscaling
    bool enableOpticalFlow      = false; ///< Frame interpolation
    bool enableHDROutput        = false; ///< 10-bit pipeline

    // Power
    QString recommendedDriverHint; ///< e.g. "Max Performance" for studio drivers
};

// ═══════════════════════════════════════════════════════════════════════════════
//  GPUOptimizer class
// ═══════════════════════════════════════════════════════════════════════════════

class GPUOptimizer : public QObject {
    Q_OBJECT

public:
    explicit GPUOptimizer(QObject* parent = nullptr);

    /// Initialize from an already-enumerated adapter.
    /// Call after GPUManager::initialize().
    bool initialize(const gpu::AdapterInfo& adapter);

    [[nodiscard]] bool isInitialized() const noexcept { return m_initialized; }

    // ── Accessors ──
    [[nodiscard]] const GPUArchFeatures&       archFeatures()       const noexcept { return m_arch; }
    [[nodiscard]] const GPUOptimizationHints&  optimizationHints()  const noexcept { return m_hints; }
    [[nodiscard]] NVIDIASeries                 nvidiaSeries()       const noexcept { return m_nvSeries; }
    [[nodiscard]] RadeonSeries                 radeonSeries()       const noexcept { return m_rxSeries; }
    [[nodiscard]] QString                      seriesName()         const;

    /// Detailed summary for logging.
    [[nodiscard]] QString summary() const;

    // ── Static helpers ──
    static QString nvidiaSeriesName(NVIDIASeries s);
    static QString radeonSeriesName(RadeonSeries s);

signals:
    void initialized(const GPUArchFeatures& features);

private:
    void classifyNVIDIA(const QString& name, quint64 vramMB);
    void classifyAMD(const QString& name, quint64 vramMB);
    void computeOptimizationHints(gpu::GPUVendor vendor, gpu::GPUTier tier, quint64 vramMB);

    GPUArchFeatures       m_arch;
    GPUOptimizationHints  m_hints;
    NVIDIASeries          m_nvSeries  = NVIDIASeries::Unknown;
    RadeonSeries          m_rxSeries  = RadeonSeries::Unknown;
    QString               m_adapterName;
    bool                  m_initialized = false;
};

} // namespace core
