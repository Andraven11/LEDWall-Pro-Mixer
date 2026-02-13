// ═══════════════════════════════════════════════════════════════════════════════
//  GPUOptimizer — GPU series classification & optimization hints
// ═══════════════════════════════════════════════════════════════════════════════

#include "core/gpu_optimizer.h"
#include "core/logger.h"
#include "gpu/gpu_manager.h"

namespace core {

GPUOptimizer::GPUOptimizer(QObject* parent)
    : QObject(parent)
{
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Initialize — from an already-detected AdapterInfo
// ═══════════════════════════════════════════════════════════════════════════════

bool GPUOptimizer::initialize(const gpu::AdapterInfo& adapter)
{
    if (m_initialized) return true;

    m_adapterName = adapter.name;
    Logger::info(QStringLiteral("GPUOptimizer: classifying %1 (VRAM=%2 MB, VendorID=0x%3, DeviceID=0x%4)")
                 .arg(adapter.name)
                 .arg(adapter.dedicatedVideoMemoryMB)
                 .arg(adapter.vendorId, 4, 16, QLatin1Char('0'))
                 .arg(adapter.deviceId, 4, 16, QLatin1Char('0')));

    // Classify by vendor
    if (adapter.vendor == gpu::GPUVendor::NVIDIA) {
        classifyNVIDIA(adapter.name, adapter.dedicatedVideoMemoryMB);
    } else if (adapter.vendor == gpu::GPUVendor::AMD) {
        classifyAMD(adapter.name, adapter.dedicatedVideoMemoryMB);
    }

    // Determine existing tier for hint computation
    gpu::GPUTier tier;
    if (adapter.dedicatedVideoMemoryMB >= 8192)
        tier = gpu::GPUTier::Ultra;
    else if (adapter.dedicatedVideoMemoryMB >= 4096)
        tier = gpu::GPUTier::High;
    else if (adapter.dedicatedVideoMemoryMB >= 2048)
        tier = gpu::GPUTier::Medium;
    else
        tier = gpu::GPUTier::Low;

    computeOptimizationHints(adapter.vendor, tier, adapter.dedicatedVideoMemoryMB);

    m_initialized = true;
    Logger::info(summary());
    emit initialized(m_arch);
    return true;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  NVIDIA Classification
// ═══════════════════════════════════════════════════════════════════════════════

void GPUOptimizer::classifyNVIDIA(const QString& name, quint64 vramMB)
{
    const QString n = name.toUpper();

    // ── RTX 50 series (Blackwell) — exclude "RTX 5000" (professional Ada card) ──
    if ((n.contains(QLatin1String("RTX 50")) || n.contains(QLatin1String("RTX5")))
        && !n.contains(QLatin1String("RTX 5000"))) {
        m_nvSeries = NVIDIASeries::RTX_50;
        m_arch.rtCoreGen       = 4;
        m_arch.tensorCoreGen   = 5;
        m_arch.nvencGen        = 10;
        m_arch.nvencAV1        = true;
        m_arch.computeCapability = 10.0f;
        m_arch.dlssSupport     = true;
        m_arch.opticalFlowSupport = true;

        if (n.contains(QLatin1String("5090"))) {
            m_arch.cudaCoreEstimate = 21760;
            m_arch.smCount = 170;
        } else if (n.contains(QLatin1String("5080"))) {
            m_arch.cudaCoreEstimate = 10752;
            m_arch.smCount = 84;
        } else if (n.contains(QLatin1String("5070 TI"))) {
            m_arch.cudaCoreEstimate = 8960;
            m_arch.smCount = 70;
        } else if (n.contains(QLatin1String("5070"))) {
            m_arch.cudaCoreEstimate = 6144;
            m_arch.smCount = 48;
        }

    // ── RTX 40 series (Ada Lovelace) ──
    } else if (n.contains(QLatin1String("RTX 40")) || n.contains(QLatin1String("RTX4"))) {
        m_nvSeries = NVIDIASeries::RTX_40;
        m_arch.rtCoreGen       = 3;
        m_arch.tensorCoreGen   = 4;
        m_arch.nvencGen        = 9;
        m_arch.nvencAV1        = true;
        m_arch.computeCapability = 8.9f;
        m_arch.dlssSupport     = true;
        m_arch.opticalFlowSupport = true;

        if (n.contains(QLatin1String("4090"))) {
            m_arch.cudaCoreEstimate = 16384;
            m_arch.smCount = 128;
        } else if (n.contains(QLatin1String("4080 SUPER"))) {
            m_arch.cudaCoreEstimate = 10240;
            m_arch.smCount = 80;
        } else if (n.contains(QLatin1String("4080"))) {
            m_arch.cudaCoreEstimate = 9728;
            m_arch.smCount = 76;
        } else if (n.contains(QLatin1String("4070 TI SUPER"))) {
            m_arch.cudaCoreEstimate = 8448;
            m_arch.smCount = 66;
        } else if (n.contains(QLatin1String("4070 TI"))) {
            m_arch.cudaCoreEstimate = 7680;
            m_arch.smCount = 60;
        } else if (n.contains(QLatin1String("4070 SUPER"))) {
            m_arch.cudaCoreEstimate = 7168;
            m_arch.smCount = 56;
        } else if (n.contains(QLatin1String("4070"))) {
            m_arch.cudaCoreEstimate = 5888;
            m_arch.smCount = 46;
        } else if (n.contains(QLatin1String("4060 TI"))) {
            m_arch.cudaCoreEstimate = 4352;
            m_arch.smCount = 34;
        } else if (n.contains(QLatin1String("4060"))) {
            m_arch.cudaCoreEstimate = 3072;
            m_arch.smCount = 24;
        }

    // ── RTX 30 series (Ampere) ──
    } else if (n.contains(QLatin1String("RTX 30")) || n.contains(QLatin1String("RTX3"))) {
        m_nvSeries = NVIDIASeries::RTX_30;
        m_arch.rtCoreGen       = 2;
        m_arch.tensorCoreGen   = 3;
        m_arch.nvencGen        = 8;
        m_arch.nvencAV1        = false;
        m_arch.computeCapability = 8.6f;
        m_arch.dlssSupport     = true;
        m_arch.opticalFlowSupport = true;

        if (n.contains(QLatin1String("3090 TI"))) {
            m_arch.cudaCoreEstimate = 10752;
            m_arch.smCount = 84;
        } else if (n.contains(QLatin1String("3090"))) {
            m_arch.cudaCoreEstimate = 10496;
            m_arch.smCount = 82;
        } else if (n.contains(QLatin1String("3080 TI"))) {
            m_arch.cudaCoreEstimate = 10240;
            m_arch.smCount = 80;
        } else if (n.contains(QLatin1String("3080"))) {
            m_arch.cudaCoreEstimate = 8704;
            m_arch.smCount = 68;
        } else if (n.contains(QLatin1String("3070 TI"))) {
            m_arch.cudaCoreEstimate = 6144;
            m_arch.smCount = 48;
        } else if (n.contains(QLatin1String("3070"))) {
            m_arch.cudaCoreEstimate = 5888;
            m_arch.smCount = 46;
        } else if (n.contains(QLatin1String("3060 TI"))) {
            m_arch.cudaCoreEstimate = 4864;
            m_arch.smCount = 38;
        } else if (n.contains(QLatin1String("3060"))) {
            m_arch.cudaCoreEstimate = 3584;
            m_arch.smCount = 28;
        }

    // ── RTX 20 series (Turing) ──
    } else if (n.contains(QLatin1String("RTX 20")) || n.contains(QLatin1String("RTX2"))) {
        m_nvSeries = NVIDIASeries::RTX_20;
        m_arch.rtCoreGen       = 1;
        m_arch.tensorCoreGen   = 2;
        m_arch.nvencGen        = 7;
        m_arch.computeCapability = 7.5f;
        m_arch.dlssSupport     = true;

        if (n.contains(QLatin1String("2080 TI"))) {
            m_arch.cudaCoreEstimate = 4352;
            m_arch.smCount = 68;
        } else if (n.contains(QLatin1String("2080 SUPER"))) {
            m_arch.cudaCoreEstimate = 3072;
            m_arch.smCount = 48;
        } else if (n.contains(QLatin1String("2080"))) {
            m_arch.cudaCoreEstimate = 2944;
            m_arch.smCount = 46;
        } else if (n.contains(QLatin1String("2070 SUPER"))) {
            m_arch.cudaCoreEstimate = 2560;
            m_arch.smCount = 40;
        } else if (n.contains(QLatin1String("2070"))) {
            m_arch.cudaCoreEstimate = 2304;
            m_arch.smCount = 36;
        } else if (n.contains(QLatin1String("2060 SUPER"))) {
            m_arch.cudaCoreEstimate = 2176;
            m_arch.smCount = 34;
        } else if (n.contains(QLatin1String("2060"))) {
            m_arch.cudaCoreEstimate = 1920;
            m_arch.smCount = 30;
        }

    // ── GTX 16 series (Turing, no RT) ──
    } else if (n.contains(QLatin1String("GTX 16")) || n.contains(QLatin1String("GTX16"))) {
        m_nvSeries = NVIDIASeries::GTX_16;
        m_arch.rtCoreGen = 0; // no RT cores
        m_arch.tensorCoreGen = 0;
        m_arch.nvencGen = 7;
        m_arch.computeCapability = 7.5f;

    // ── GTX 10 series (Pascal) ──
    } else if (n.contains(QLatin1String("GTX 10")) || n.contains(QLatin1String("GTX10"))) {
        m_nvSeries = NVIDIASeries::GTX_10;
        m_arch.nvencGen = 5;
        m_arch.computeCapability = 6.1f;

    // ── Professional: RTX Ada Generation ──
    } else if ((n.contains(QLatin1String("RTX")) && n.contains(QLatin1String("ADA"))) ||
               (n.contains(QLatin1String("RTX 6000")) && !n.contains(QLatin1String("QUADRO"))) ||
               (n.contains(QLatin1String("RTX 5000")) && !n.contains(QLatin1String("GEFORCE")))) {
        m_nvSeries = NVIDIASeries::RTX_Ada_Pro;
        m_arch.rtCoreGen = 3;
        m_arch.tensorCoreGen = 4;
        m_arch.nvencGen = 9;
        m_arch.nvencAV1 = true;
        m_arch.computeCapability = 8.9f;
        m_arch.dlssSupport = true;

    // ── Professional: RTX A-series ──
    } else if (n.contains(QLatin1String("RTX A"))) {
        m_nvSeries = NVIDIASeries::RTX_A;
        m_arch.rtCoreGen = 2;
        m_arch.tensorCoreGen = 3;
        m_arch.nvencGen = 8;
        m_arch.computeCapability = 8.6f;
        m_arch.dlssSupport = true;

        if (n.contains(QLatin1String("A6000"))) {
            m_arch.cudaCoreEstimate = 10752;
        } else if (n.contains(QLatin1String("A5000"))) {
            m_arch.cudaCoreEstimate = 8192;
        } else if (n.contains(QLatin1String("A4500"))) {
            m_arch.cudaCoreEstimate = 7168;
        } else if (n.contains(QLatin1String("A4000"))) {
            m_arch.cudaCoreEstimate = 6144;
        } else if (n.contains(QLatin1String("A2000"))) {
            m_arch.cudaCoreEstimate = 3328;
        }

    // ── Professional: Quadro RTX ──
    } else if (n.contains(QLatin1String("QUADRO RTX"))) {
        m_nvSeries = NVIDIASeries::Quadro_RTX;
        m_arch.rtCoreGen = 1;
        m_arch.tensorCoreGen = 2;
        m_arch.nvencGen = 7;
        m_arch.computeCapability = 7.5f;

    // ── Professional: Quadro Pascal ──
    } else if (n.contains(QLatin1String("QUADRO P"))) {
        m_nvSeries = NVIDIASeries::Quadro_Pascal;
        m_arch.nvencGen = 5;
        m_arch.computeCapability = 6.1f;

    // ── Tesla / Data center ──
    } else if (n.contains(QLatin1String("TESLA")) || n.contains(QLatin1String("A100")) ||
               n.contains(QLatin1String("H100")) || n.contains(QLatin1String("L40"))) {
        m_nvSeries = NVIDIASeries::Tesla;
        m_arch.nvencGen = 9;
        m_arch.nvencAV1 = true;
        m_arch.computeCapability = 9.0f;
    }

    // ── Common NVIDIA encode/decode capabilities based on NVENC gen ──
    m_arch.hwH264Encode = (m_arch.nvencGen >= 5);
    m_arch.hwH265Encode = (m_arch.nvencGen >= 7);
    m_arch.hwAV1Encode  = m_arch.nvencAV1;
    m_arch.hwH264Decode = true;
    m_arch.hwH265Decode = true;
    m_arch.hwAV1Decode  = (m_arch.computeCapability >= 8.0f);

    // Max streams: Turing+ can do 3 encode, Ada+ can do unlimited
    if (m_arch.nvencGen >= 9)
        m_arch.maxEncodeStreams = 8;
    else if (m_arch.nvencGen >= 7)
        m_arch.maxEncodeStreams = 3;
    else
        m_arch.maxEncodeStreams = 2;

    // Decode streams based on VRAM
    m_arch.maxDecodeStreams = std::min(16, static_cast<int>(vramMB / 512));
    m_arch.maxDecodeStreams = std::max(2, m_arch.maxDecodeStreams);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  AMD Radeon Classification
// ═══════════════════════════════════════════════════════════════════════════════

void GPUOptimizer::classifyAMD(const QString& name, quint64 vramMB)
{
    const QString n = name.toUpper();

    // ── RX 9000 (RDNA 4) ──
    if (n.contains(QLatin1String("RX 9")) || n.contains(QLatin1String("RX9"))) {
        m_rxSeries = RadeonSeries::RX_9000;
        m_arch.rayAccelGen    = 3;
        m_arch.vcnGen         = 5;
        m_arch.vcnAV1Encode   = true;
        m_arch.vcnAV1Decode   = true;
        m_arch.hasInfinityCache = true;

        if (n.contains(QLatin1String("9070 XT"))) {
            m_arch.computeUnitEstimate = 56;
        } else if (n.contains(QLatin1String("9070"))) {
            m_arch.computeUnitEstimate = 48;
        }

    // ── RX 7000 (RDNA 3) ──
    } else if (n.contains(QLatin1String("RX 7")) || n.contains(QLatin1String("RX7"))) {
        m_rxSeries = RadeonSeries::RX_7000;
        m_arch.rayAccelGen    = 2;
        m_arch.vcnGen         = 4;
        m_arch.vcnAV1Encode   = true;
        m_arch.vcnAV1Decode   = true;
        m_arch.hasInfinityCache = true;

        if (n.contains(QLatin1String("7900 XTX"))) {
            m_arch.computeUnitEstimate = 96;
        } else if (n.contains(QLatin1String("7900 XT"))) {
            m_arch.computeUnitEstimate = 84;
        } else if (n.contains(QLatin1String("7900 GRE"))) {
            m_arch.computeUnitEstimate = 80;
        } else if (n.contains(QLatin1String("7800 XT"))) {
            m_arch.computeUnitEstimate = 60;
        } else if (n.contains(QLatin1String("7700 XT"))) {
            m_arch.computeUnitEstimate = 54;
        } else if (n.contains(QLatin1String("7600"))) {
            m_arch.computeUnitEstimate = 32;
        }

    // ── RX 6000 (RDNA 2) ──
    } else if (n.contains(QLatin1String("RX 6")) || n.contains(QLatin1String("RX6"))) {
        m_rxSeries = RadeonSeries::RX_6000;
        m_arch.rayAccelGen    = 1;
        m_arch.vcnGen         = 3;
        m_arch.vcnAV1Decode   = true;
        m_arch.hasInfinityCache = true;

        if (n.contains(QLatin1String("6950 XT"))) {
            m_arch.computeUnitEstimate = 80;
        } else if (n.contains(QLatin1String("6900 XT"))) {
            m_arch.computeUnitEstimate = 80;
        } else if (n.contains(QLatin1String("6800 XT"))) {
            m_arch.computeUnitEstimate = 72;
        } else if (n.contains(QLatin1String("6800"))) {
            m_arch.computeUnitEstimate = 60;
        } else if (n.contains(QLatin1String("6700 XT"))) {
            m_arch.computeUnitEstimate = 40;
        } else if (n.contains(QLatin1String("6600 XT"))) {
            m_arch.computeUnitEstimate = 32;
        } else if (n.contains(QLatin1String("6600"))) {
            m_arch.computeUnitEstimate = 28;
        } else if (n.contains(QLatin1String("6500 XT"))) {
            m_arch.computeUnitEstimate = 16;
        } else if (n.contains(QLatin1String("6400"))) {
            m_arch.computeUnitEstimate = 12;
        }

    // ── RX 5000 (RDNA 1) — use 4-digit model identifiers to avoid matching Polaris RX 5xx ──
    } else if (n.contains(QLatin1String("RX 5500")) || n.contains(QLatin1String("RX 5600")) ||
               n.contains(QLatin1String("RX 5700"))) {
        m_rxSeries = RadeonSeries::RX_5000;
        m_arch.vcnGen = 1;

        if (n.contains(QLatin1String("5700 XT"))) {
            m_arch.computeUnitEstimate = 40;
        } else if (n.contains(QLatin1String("5700"))) {
            m_arch.computeUnitEstimate = 36;
        } else if (n.contains(QLatin1String("5600 XT"))) {
            m_arch.computeUnitEstimate = 36;
        } else if (n.contains(QLatin1String("5500 XT"))) {
            m_arch.computeUnitEstimate = 22;
        }

    // ── Radeon Pro W7000 (RDNA 3 Pro) ──
    } else if (n.contains(QLatin1String("PRO W7")) || n.contains(QLatin1String("PRO W 7"))) {
        m_rxSeries = RadeonSeries::RadeonPro_W7000;
        m_arch.rayAccelGen  = 2;
        m_arch.vcnGen       = 4;
        m_arch.vcnAV1Encode = true;
        m_arch.vcnAV1Decode = true;

        if (n.contains(QLatin1String("W7900"))) {
            m_arch.computeUnitEstimate = 96;
        } else if (n.contains(QLatin1String("W7800"))) {
            m_arch.computeUnitEstimate = 70;
        } else if (n.contains(QLatin1String("W7600"))) {
            m_arch.computeUnitEstimate = 32;
        } else if (n.contains(QLatin1String("W7500"))) {
            m_arch.computeUnitEstimate = 28;
        }

    // ── Radeon Pro W6000 (RDNA 2 Pro) ──
    } else if (n.contains(QLatin1String("PRO W6")) || n.contains(QLatin1String("PRO W 6"))) {
        m_rxSeries = RadeonSeries::RadeonPro_W6000;
        m_arch.rayAccelGen  = 1;
        m_arch.vcnGen       = 3;
        m_arch.vcnAV1Decode = true;

    // ── Radeon Pro W5000 (RDNA 1 Pro) ──
    } else if (n.contains(QLatin1String("PRO W5")) || n.contains(QLatin1String("PRO W 5"))) {
        m_rxSeries = RadeonSeries::RadeonPro_W5000;
        m_arch.vcnGen = 1;

    // ── Vega ──
    } else if (n.contains(QLatin1String("VEGA"))) {
        m_rxSeries = RadeonSeries::Vega;

    // ── Polaris (RX 400/500 series — 3-digit model numbers) ──
    } else if (n.contains(QLatin1String("POLARIS")) ||
               n.contains(QLatin1String("RX 4")) || n.contains(QLatin1String("RX 58")) ||
               n.contains(QLatin1String("RX 57")) || n.contains(QLatin1String("RX 59"))) {
        m_rxSeries = RadeonSeries::Polaris;
    }

    // ── Common AMD encode/decode capabilities ──
    m_arch.hwH264Encode = true;
    m_arch.hwH265Encode = (m_arch.vcnGen >= 1);
    m_arch.hwAV1Encode  = m_arch.vcnAV1Encode;
    m_arch.hwH264Decode = true;
    m_arch.hwH265Decode = true;
    m_arch.hwAV1Decode  = m_arch.vcnAV1Decode;

    m_arch.maxEncodeStreams = (m_arch.vcnGen >= 4) ? 4 : 2;
    m_arch.maxDecodeStreams = std::min(12, std::max(2, static_cast<int>(vramMB / 512)));
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Compute Optimization Hints
// ═══════════════════════════════════════════════════════════════════════════════

void GPUOptimizer::computeOptimizationHints(gpu::GPUVendor vendor, gpu::GPUTier tier, quint64 vramMB)
{
    auto& h = m_hints;

    Q_UNUSED(vendor);

    // ── Preferred encode codec ──
    if (m_arch.hwAV1Encode)
        h.preferredEncodeCodec = 2; // AV1
    else if (m_arch.hwH265Encode)
        h.preferredEncodeCodec = 1; // H265
    else
        h.preferredEncodeCodec = 0; // H264

    // ── Quality preset (higher is better, vendor-normalized 1-10) ──
    switch (tier) {
    case gpu::GPUTier::Ultra:
        h.encodeQualityPreset = 8;
        h.texturePoolMB       = static_cast<int>(vramMB / 4);    // 25% of VRAM
        h.uploadBufferMB      = 128;
        h.max4KDecodeStreams   = std::min(8, m_arch.maxDecodeStreams);
        h.max8KDecodeStreams   = std::min(2, m_arch.maxDecodeStreams / 4);
        h.maxLiveEffects       = 12;
        h.maxCompositorLayers  = 24;
        h.enableHDROutput      = true;
        break;
    case gpu::GPUTier::High:
        h.encodeQualityPreset = 6;
        h.texturePoolMB       = static_cast<int>(vramMB / 4);
        h.uploadBufferMB      = 96;
        h.max4KDecodeStreams   = std::min(4, m_arch.maxDecodeStreams);
        h.max8KDecodeStreams   = 1;
        h.maxLiveEffects       = 8;
        h.maxCompositorLayers  = 16;
        h.enableHDROutput      = true;
        break;
    case gpu::GPUTier::Medium:
        h.encodeQualityPreset = 4;
        h.texturePoolMB       = static_cast<int>(vramMB / 3);
        h.uploadBufferMB      = 48;
        h.max4KDecodeStreams   = 2;
        h.max8KDecodeStreams   = 0;
        h.maxLiveEffects       = 4;
        h.maxCompositorLayers  = 8;
        break;
    case gpu::GPUTier::Low:
    default:
        h.encodeQualityPreset = 2;
        h.texturePoolMB       = std::min(128, static_cast<int>(vramMB / 2));
        h.uploadBufferMB      = 32;
        h.max4KDecodeStreams   = 1;
        h.max8KDecodeStreams   = 0;
        h.maxLiveEffects       = 2;
        h.maxCompositorLayers  = 4;
        break;
    }

    // ── RT effects (only NVIDIA with RT cores gen2+ or AMD RDNA2+) ──
    h.enableRTEffects = (m_arch.rtCoreGen >= 2) || (m_arch.rayAccelGen >= 2);

    // ── AI Upscaling (DLSS for NVIDIA, FSR for AMD RDNA2+) ──
    h.enableAIUpscaling = m_arch.dlssSupport || (m_arch.rayAccelGen >= 1);

    // ── Optical flow (NVIDIA Turing+) ──
    h.enableOpticalFlow = m_arch.opticalFlowSupport;

    // ── Async compute (benefit on AMD RDNA+ and NVIDIA Ampere+) ──
    h.useAsyncCompute = (m_arch.computeCapability >= 8.0f) || (m_arch.vcnGen >= 3);

    // ── Persistent mapping (for modern GPUs with large VRAM) ──
    h.usePersistentMapping = (vramMB >= 4096);

    // ── Compute dispatch size ──
    if (m_arch.computeCapability >= 8.9f) {
        h.computeDispatchSize = 1024; // Ada/Blackwell: very wide warps
    } else if (m_arch.computeCapability >= 8.0f || m_arch.computeUnitEstimate >= 60) {
        h.computeDispatchSize = 512;
    } else if (m_arch.computeUnitEstimate >= 32 || m_arch.smCount >= 30) {
        h.computeDispatchSize = 256;
    } else {
        h.computeDispatchSize = 128;
    }

    // ── Driver hint ──
    if (m_nvSeries == NVIDIASeries::Quadro_RTX || m_nvSeries == NVIDIASeries::RTX_A ||
        m_nvSeries == NVIDIASeries::RTX_Ada_Pro) {
        h.recommendedDriverHint = QStringLiteral("NVIDIA Studio Driver recommended");
    } else if (m_nvSeries != NVIDIASeries::Unknown) {
        h.recommendedDriverHint = QStringLiteral("NVIDIA Game Ready or Studio Driver");
    } else if (m_rxSeries == RadeonSeries::RadeonPro_W7000 ||
               m_rxSeries == RadeonSeries::RadeonPro_W6000) {
        h.recommendedDriverHint = QStringLiteral("AMD Pro Driver recommended");
    } else if (m_rxSeries != RadeonSeries::Unknown) {
        h.recommendedDriverHint = QStringLiteral("AMD Adrenalin Driver");
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Name Helpers
// ═══════════════════════════════════════════════════════════════════════════════

QString GPUOptimizer::nvidiaSeriesName(NVIDIASeries s)
{
    switch (s) {
    case NVIDIASeries::GTX_10:        return QStringLiteral("GeForce GTX 10 (Pascal)");
    case NVIDIASeries::GTX_16:        return QStringLiteral("GeForce GTX 16 (Turing)");
    case NVIDIASeries::RTX_20:        return QStringLiteral("GeForce RTX 20 (Turing)");
    case NVIDIASeries::RTX_30:        return QStringLiteral("GeForce RTX 30 (Ampere)");
    case NVIDIASeries::RTX_40:        return QStringLiteral("GeForce RTX 40 (Ada Lovelace)");
    case NVIDIASeries::RTX_50:        return QStringLiteral("GeForce RTX 50 (Blackwell)");
    case NVIDIASeries::Quadro_RTX:    return QStringLiteral("Quadro RTX (Turing)");
    case NVIDIASeries::RTX_A:         return QStringLiteral("RTX A-series (Ampere)");
    case NVIDIASeries::RTX_Ada_Pro:   return QStringLiteral("RTX Pro (Ada Lovelace)");
    case NVIDIASeries::Quadro_Pascal: return QStringLiteral("Quadro P (Pascal)");
    case NVIDIASeries::Tesla:         return QStringLiteral("Tesla / Data Center");
    default:                          return QStringLiteral("Unknown NVIDIA");
    }
}

QString GPUOptimizer::radeonSeriesName(RadeonSeries s)
{
    switch (s) {
    case RadeonSeries::RX_5000:         return QStringLiteral("Radeon RX 5000 (RDNA 1)");
    case RadeonSeries::RX_6000:         return QStringLiteral("Radeon RX 6000 (RDNA 2)");
    case RadeonSeries::RX_7000:         return QStringLiteral("Radeon RX 7000 (RDNA 3)");
    case RadeonSeries::RX_9000:         return QStringLiteral("Radeon RX 9000 (RDNA 4)");
    case RadeonSeries::RadeonPro_W5000: return QStringLiteral("Radeon Pro W5000 (RDNA 1)");
    case RadeonSeries::RadeonPro_W6000: return QStringLiteral("Radeon Pro W6000 (RDNA 2)");
    case RadeonSeries::RadeonPro_W7000: return QStringLiteral("Radeon Pro W7000 (RDNA 3)");
    case RadeonSeries::Vega:            return QStringLiteral("Radeon Vega");
    case RadeonSeries::Polaris:         return QStringLiteral("Radeon RX Polaris");
    default:                            return QStringLiteral("Unknown Radeon");
    }
}

QString GPUOptimizer::seriesName() const
{
    if (m_nvSeries != NVIDIASeries::Unknown)
        return nvidiaSeriesName(m_nvSeries);
    if (m_rxSeries != RadeonSeries::Unknown)
        return radeonSeriesName(m_rxSeries);
    return QStringLiteral("Unknown GPU");
}

QString GPUOptimizer::summary() const
{
    const auto& h = m_hints;
    const auto& a = m_arch;

    QString archInfo;
    if (m_nvSeries != NVIDIASeries::Unknown) {
        archInfo = QStringLiteral("CUDA≈%1, SM=%2, CC=%3, RT-gen=%4, Tensor-gen=%5, NVENC-gen=%6")
            .arg(a.cudaCoreEstimate).arg(a.smCount)
            .arg(static_cast<double>(a.computeCapability), 0, 'f', 1)
            .arg(a.rtCoreGen).arg(a.tensorCoreGen).arg(a.nvencGen);
    } else if (m_rxSeries != RadeonSeries::Unknown) {
        archInfo = QStringLiteral("CU≈%1, RayAccel-gen=%2, VCN-gen=%3")
            .arg(a.computeUnitEstimate).arg(a.rayAccelGen).arg(a.vcnGen);
    } else {
        archInfo = QStringLiteral("(no detailed arch info)");
    }

    return QStringLiteral(
        "GPU: %1 | Series=%2 | %3 | Encode: H264=%4 H265=%5 AV1=%6 | "
        "Decode4K=%7 Decode8K=%8 | TexPool=%9MB | "
        "Effects=%10, Layers=%11 | RT=%12, AI=%13, OptFlow=%14 | %15")
        .arg(m_adapterName, seriesName(), archInfo)
        .arg(a.hwH264Encode ? "Y" : "N")
        .arg(a.hwH265Encode ? "Y" : "N")
        .arg(a.hwAV1Encode  ? "Y" : "N")
        .arg(h.max4KDecodeStreams).arg(h.max8KDecodeStreams)
        .arg(h.texturePoolMB)
        .arg(h.maxLiveEffects).arg(h.maxCompositorLayers)
        .arg(h.enableRTEffects ? "Y" : "N")
        .arg(h.enableAIUpscaling ? "Y" : "N")
        .arg(h.enableOpticalFlow ? "Y" : "N")
        .arg(h.recommendedDriverHint);
}

} // namespace core
