#include "gpu/gpu_manager.h"

#include <QGuiApplication>
#include <QScreen>
#include <QSysInfo>
#include <QString>

#ifdef Q_OS_WIN
#include <dxgi.h>
#include <wrl/client.h>
#pragma comment(lib, "dxgi.lib")
#endif

#include "core/logger.h"

namespace gpu {

// ── PCI Vendor IDs ──────────────────────────────────────────────────────────
static constexpr quint32 kVendorNVIDIA = 0x10DE;
static constexpr quint32 kVendorAMD    = 0x1002;
static constexpr quint32 kVendorIntel  = 0x8086;

GPUManager::GPUManager() = default;

GPUManager::~GPUManager() {
    shutdown();
}

bool GPUManager::initialize() {
    if (m_initialized) {
        return true;
    }

    detectAdapters();
    if (m_adapters.empty()) {
        core::Logger::warn("No GPU adapters detected; using placeholder adapter");
        AdapterInfo placeholder;
        placeholder.id = 0;
        placeholder.name = QStringLiteral("Generic GPU (%1)").arg(QSysInfo::prettyProductName());
        placeholder.isPrimary = true;
        m_adapters.push_back(placeholder);
    }

    // Auto-configure performance hints based on the primary adapter
    autoConfigurePerformance();

    m_initialized = true;

    for (const auto& a : m_adapters) {
        core::Logger::info(QStringLiteral("GPU #%1: %2%3 — %4 MB VRAM")
                               .arg(a.id)
                               .arg(a.name)
                               .arg(a.isPrimary ? QStringLiteral(" [PRIMARY]") : QString())
                               .arg(a.dedicatedVideoMemoryMB));
    }
    core::Logger::info(QStringLiteral("Detected %1 GPU adapter(s)").arg(m_adapters.size()));
    return true;
}

void GPUManager::shutdown() {
    if (!m_initialized) {
        return;
    }

    m_adapters.clear();
    m_primaryAdapterId = 0;
    m_initialized = false;
}

AdapterInfo GPUManager::primaryAdapter() const {
    for (const auto& adapter : m_adapters) {
        if (adapter.isPrimary) {
            return adapter;
        }
    }

    if (!m_adapters.empty()) {
        return m_adapters.front();
    }

    return {};
}

QString GPUManager::primaryAdapterName() const {
    return primaryAdapter().name;
}

void GPUManager::setPrimaryGPU(int adapterId) {
    for (auto& adapter : m_adapters) {
        adapter.isPrimary = adapter.id == adapterId;
    }
    m_primaryAdapterId = adapterId;
}

void GPUManager::detectAdapters() {
    m_adapters.clear();

#ifdef Q_OS_WIN
    // ── DXGI enumeration — real GPU names ────────────────────────
    Microsoft::WRL::ComPtr<IDXGIFactory1> factory;
    HRESULT hr = CreateDXGIFactory1(__uuidof(IDXGIFactory1),
                                    reinterpret_cast<void**>(factory.GetAddressOf()));
    if (SUCCEEDED(hr)) {
        UINT idx = 0;
        Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
        while (factory->EnumAdapters1(idx, adapter.ReleaseAndGetAddressOf()) != DXGI_ERROR_NOT_FOUND) {
            DXGI_ADAPTER_DESC1 desc{};
            if (SUCCEEDED(adapter->GetDesc1(&desc))) {
                // Skip the Microsoft Basic Render Driver (software rasterizer)
                if (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) {
                    ++idx;
                    continue;
                }

                AdapterInfo info;
                info.id        = static_cast<int>(idx);
                info.name      = QString::fromWCharArray(desc.Description);
                info.isPrimary = false;   // will be selected below
                info.dedicatedVideoMemoryMB = static_cast<quint64>(desc.DedicatedVideoMemory / (1024 * 1024));
                info.sharedSystemMemoryMB   = static_cast<quint64>(desc.SharedSystemMemory / (1024 * 1024));
                info.vendorId  = static_cast<quint32>(desc.VendorId);
                info.deviceId  = static_cast<quint32>(desc.DeviceId);
                info.vendor    = detectVendor(info.vendorId, info.name);
                m_adapters.push_back(info);
            }
            ++idx;
        }

        // ── Auto-select discrete GPU as primary ──────────────────
        // Prefer the adapter with the highest dedicated VRAM.
        // On a system with both an integrated Intel/AMD iGPU and a
        // discrete NVIDIA/AMD GPU, the discrete GPU always has more VRAM.
        if (!m_adapters.empty()) {
            int bestIdx = 0;
            quint64 bestVRAM = m_adapters[0].dedicatedVideoMemoryMB;
            for (int i = 1; i < static_cast<int>(m_adapters.size()); ++i) {
                if (m_adapters[i].dedicatedVideoMemoryMB > bestVRAM) {
                    bestVRAM = m_adapters[i].dedicatedVideoMemoryMB;
                    bestIdx  = i;
                }
            }
            m_adapters[bestIdx].isPrimary = true;
            m_primaryAdapterId = m_adapters[bestIdx].id;

            if (m_adapters.size() > 1) {
                core::Logger::info(QStringLiteral("GPU auto-selection: preferred discrete GPU '%1' (%2 MB VRAM) over %3 other adapter(s)")
                                       .arg(m_adapters[bestIdx].name)
                                       .arg(bestVRAM)
                                       .arg(m_adapters.size() - 1));
            }
        }
    } else {
        core::Logger::warn(QStringLiteral("DXGI factory creation failed (0x%1); falling back to generic detection")
                               .arg(static_cast<unsigned long>(hr), 8, 16, QChar('0')));
    }
#endif

    // Fallback if DXGI found nothing
    if (m_adapters.empty()) {
        AdapterInfo adapter;
        adapter.id = 0;
        adapter.name = QSysInfo::prettyProductName();
        adapter.isPrimary = true;

        const auto screens = QGuiApplication::screens();
        if (!screens.isEmpty()) {
            adapter.name = QStringLiteral("%1 (%2)").arg(screens.front()->name(), adapter.name);
        }
        m_adapters.push_back(adapter);
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  GPU vendor detection
// ═══════════════════════════════════════════════════════════════════════════════

GPUVendor GPUManager::detectVendor(quint32 vendorId, const QString& name) {
    // Primary: PCI vendor ID
    switch (vendorId) {
        case kVendorNVIDIA: return GPUVendor::NVIDIA;
        case kVendorAMD:    return GPUVendor::AMD;
        case kVendorIntel:  return GPUVendor::Intel;
    }

    // Fallback: name heuristics
    const QString lower = name.toLower();
    if (lower.contains(QStringLiteral("nvidia")) || lower.contains(QStringLiteral("geforce"))
        || lower.contains(QStringLiteral("quadro")) || lower.contains(QStringLiteral("rtx"))
        || lower.contains(QStringLiteral("gtx")))
        return GPUVendor::NVIDIA;

    if (lower.contains(QStringLiteral("amd")) || lower.contains(QStringLiteral("radeon"))
        || lower.contains(QStringLiteral("rx ")) || lower.contains(QStringLiteral("vega")))
        return GPUVendor::AMD;

    if (lower.contains(QStringLiteral("intel")) || lower.contains(QStringLiteral("iris"))
        || lower.contains(QStringLiteral("uhd graphics")))
        return GPUVendor::Intel;

    return GPUVendor::Unknown;
}

GPUVendor GPUManager::primaryVendor() const {
    return primaryAdapter().vendor;
}

QString GPUManager::vendorName(GPUVendor v) {
    switch (v) {
        case GPUVendor::NVIDIA:    return QStringLiteral("NVIDIA");
        case GPUVendor::AMD:       return QStringLiteral("AMD");
        case GPUVendor::Intel:     return QStringLiteral("Intel");
        case GPUVendor::Microsoft: return QStringLiteral("Microsoft");
        default:                   return QStringLiteral("Unknown");
    }
}

QString GPUManager::preferredHWPixelFormatName() const {
    switch (m_perfHints.preferredHWDecode) {
        case HWDecodeAPI::CUDA:
        case HWDecodeAPI::NVDEC:    return QStringLiteral("cuda");
        case HWDecodeAPI::D3D11VA:  return QStringLiteral("d3d11va");
        case HWDecodeAPI::DXVA2:    return QStringLiteral("dxva2");
        case HWDecodeAPI::AMF:      return QStringLiteral("d3d11va"); // AMF uses D3D11 surfaces
        case HWDecodeAPI::QSV:      return QStringLiteral("qsv");
        case HWDecodeAPI::Vulkan:   return QStringLiteral("vulkan");
        default:                    return {};
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Auto-configure performance hints based on primary adapter capabilities
// ═══════════════════════════════════════════════════════════════════════════════

void GPUManager::autoConfigurePerformance() {
    const auto primary = primaryAdapter();
    const quint64 vram = primary.dedicatedVideoMemoryMB;
    const GPUVendor vendor = primary.vendor;

    auto& h = m_perfHints;
    h.vendor = vendor;

    // ── Determine GPU tier ──────────────────────────────────────
    if (vram >= 8192) {           // 8+ GB — high-end (RTX 3070+, RX 6800+)
        h.tier              = GPUTier::Ultra;
        h.decodeThreads     = 8;
        h.maxPendingFrames  = 4;
        h.texturePoolSizeMB = 1024;
        h.useHardwareDecode = true;
        h.useAsyncUpload    = true;
        h.maxHWDecodeSessions = 4;
    } else if (vram >= 4096) {    // 4–8 GB — mid-range (GTX 1650+, RX 580+)
        h.tier              = GPUTier::High;
        h.decodeThreads     = 6;
        h.maxPendingFrames  = 3;
        h.texturePoolSizeMB = 512;
        h.useHardwareDecode = true;
        h.useAsyncUpload    = true;
        h.maxHWDecodeSessions = 3;
    } else if (vram >= 2048) {    // 2–4 GB — entry discrete
        h.tier              = GPUTier::Medium;
        h.decodeThreads     = 4;
        h.maxPendingFrames  = 2;
        h.texturePoolSizeMB = 256;
        h.useHardwareDecode = true;
        h.useAsyncUpload    = false;
        h.maxHWDecodeSessions = 2;
    } else {                      // < 2 GB — integrated
        h.tier              = GPUTier::Low;
        h.decodeThreads     = 2;
        h.maxPendingFrames  = 2;
        h.texturePoolSizeMB = 128;
        h.useHardwareDecode = false;
        h.useAsyncUpload    = false;
        h.maxHWDecodeSessions = 1;
    }

    // ── Vendor-specific HW decode configuration ─────────────────
    switch (vendor) {
        case GPUVendor::NVIDIA:
            // NVIDIA: NVDEC is best, then D3D11VA
            // NVDEC supports H.264, HEVC, VP9, AV1 (RTX 3000+), MPEG-2, VC-1
            h.supportsNVDEC    = true;
            h.supportsD3D11VA  = true;
            h.preferredHWDecode = HWDecodeAPI::NVDEC;
            h.hwDecoderSuffixes = { QStringLiteral("_cuvid"), QStringLiteral("_d3d11va") };

            // NVIDIA GPUs can handle more concurrent decode sessions
            if (h.tier >= GPUTier::High) {
                h.maxHWDecodeSessions = 8;  // Modern NVIDIA supports many sessions
            }

            core::Logger::info(QStringLiteral("GPU vendor: NVIDIA — enabling NVDEC + D3D11VA decode"));
            break;

        case GPUVendor::AMD:
            // AMD: AMF/VCN is best, then D3D11VA
            // VCN supports H.264, HEVC, VP9, AV1 (RX 7000+)
            h.supportsAMF      = true;
            h.supportsD3D11VA  = true;
            h.preferredHWDecode = HWDecodeAPI::D3D11VA; // AMF uses D3D11 surfaces
            h.hwDecoderSuffixes = { QStringLiteral("_d3d11va"), QStringLiteral("_amf") };

            core::Logger::info(QStringLiteral("GPU vendor: AMD — enabling AMF + D3D11VA decode"));
            break;

        case GPUVendor::Intel:
            // Intel: QSV is best, then D3D11VA
            h.supportsQSV     = true;
            h.supportsD3D11VA = true;
            h.preferredHWDecode = HWDecodeAPI::QSV;
            h.hwDecoderSuffixes = { QStringLiteral("_qsv"), QStringLiteral("_d3d11va") };

            core::Logger::info(QStringLiteral("GPU vendor: Intel — enabling QSV + D3D11VA decode"));
            break;

        default:
            // Unknown vendor — try D3D11VA as universal fallback on Windows
            h.supportsD3D11VA = true;
            h.preferredHWDecode = HWDecodeAPI::D3D11VA;
            h.hwDecoderSuffixes = { QStringLiteral("_d3d11va") };

            core::Logger::info(QStringLiteral("GPU vendor: Unknown — using D3D11VA fallback"));
            break;
    }

    // ── Log performance profile ─────────────────────────────────
    static const char* tierNames[] = { "Low", "Medium", "High", "Ultra" };
    core::Logger::info(QStringLiteral("GPU Performance auto-config (%1, %2): decodeThreads=%3, "
                                      "queueDepth=%4, texPool=%5 MB, hwDecode=%6 (%7), asyncUpload=%8, "
                                      "maxHWSessions=%9")
                           .arg(tierNames[static_cast<int>(h.tier)])
                           .arg(vendorName(vendor))
                           .arg(h.decodeThreads)
                           .arg(h.maxPendingFrames)
                           .arg(h.texturePoolSizeMB)
                           .arg(h.useHardwareDecode ? "ON" : "OFF")
                           .arg(h.hwDecoderSuffixes.join(QStringLiteral(", ")))
                           .arg(h.useAsyncUpload ? "ON" : "OFF")
                           .arg(h.maxHWDecodeSessions));
}

} // namespace gpu
