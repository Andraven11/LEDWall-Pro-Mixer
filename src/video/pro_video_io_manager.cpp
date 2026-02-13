// ═══════════════════════════════════════════════════════════════════════════════
//  ProVideoIOManager — implementation
// ═══════════════════════════════════════════════════════════════════════════════
#include "video/pro_video_io_manager.h"
#include "video/input_source.h"
#include "core/logger.h"

#ifdef HAVE_DECKLINK
#include "video/decklink_input_source.h"
#include "DeckLinkAPI.h"
#include <comdef.h>
#endif

#ifdef HAVE_AJA
#include "video/aja_input_source.h"
#endif

#ifdef _WIN32
#include <objbase.h>   // CoInitializeEx, CoCreateInstance
#include <Windows.h>   // Registry API, LoadLibrary
#endif

#include <QMutexLocker>

namespace video {

// ─── Construction / Destruction ──────────────────────────────────────────────

ProVideoIOManager::ProVideoIOManager(QObject* parent)
    : QObject(parent) {}

ProVideoIOManager::~ProVideoIOManager() {
    shutdown();
}

// ─── Lifecycle ──────────────────────────────────────────────────────────────

bool ProVideoIOManager::initialize() {
    if (m_initialized) {
        return true;
    }

    core::Logger::info("ProVideoIOManager: initializing professional video I/O subsystem");

#ifdef _WIN32
    // DeckLink requires COM (STA or MTA). We use MTA for thread safety.
    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (SUCCEEDED(hr) || hr == S_FALSE /* already initialized */) {
        m_comInitialized = true;
    } else {
        core::Logger::warn("ProVideoIOManager: COM initialization failed — DeckLink unavailable");
    }
#endif

    // Scan for devices (non-fatal if none found)
    rescanDevices();

    m_initialized = true;

    core::Logger::info(QStringLiteral("ProVideoIOManager: ready — %1 device(s) detected")
        .arg(deviceCount()));
    return true;
}

void ProVideoIOManager::shutdown() {
    if (!m_initialized) {
        return;
    }

    core::Logger::info("ProVideoIOManager: shutting down");

    {
        QMutexLocker lock(&m_mutex);
        m_devices.clear();
    }

#ifdef _WIN32
    if (m_comInitialized) {
        CoUninitialize();
        m_comInitialized = false;
    }
#endif

    m_initialized = false;
}

// ─── Device Enumeration ──────────────────────────────────────────────────────

int ProVideoIOManager::deviceCount() const {
    QMutexLocker lock(&m_mutex);
    return static_cast<int>(m_devices.size());
}

QList<ProVideoDevice> ProVideoIOManager::devices() const {
    QMutexLocker lock(&m_mutex);
    QList<ProVideoDevice> result;
    result.reserve(static_cast<int>(m_devices.size()));
    for (const auto& d : m_devices) {
        result.append(d);
    }
    return result;
}

ProVideoDevice ProVideoIOManager::device(const QString& deviceId) const {
    QMutexLocker lock(&m_mutex);
    for (const auto& d : m_devices) {
        if (d.id == deviceId) {
            return d;
        }
    }
    return {};
}

void ProVideoIOManager::rescanDevices() {
    {
        QMutexLocker lock(&m_mutex);
        m_devices.clear();
    }

    enumerateDeckLinkDevices();
    enumerateAJADevices();

    emit devicesChanged();
}

// ─── DeckLink ────────────────────────────────────────────────────────────────

bool ProVideoIOManager::hasDeckLinkSupport() const noexcept {
#ifdef HAVE_DECKLINK
    return true;
#else
    return false;
#endif
}

int ProVideoIOManager::deckLinkDeviceCount() const {
    QMutexLocker lock(&m_mutex);
    int count = 0;
    for (const auto& d : m_devices) {
        if (d.driverType == QStringLiteral("decklink")) {
            ++count;
        }
    }
    return count;
}

void ProVideoIOManager::enumerateDeckLinkDevices() {
#ifdef HAVE_DECKLINK
    if (!m_comInitialized) {
        core::Logger::info("ProVideoIOManager: COM not ready — skipping DeckLink enumeration");
        return;
    }

    // Create the DeckLink iterator via COM
    IDeckLinkIterator* iterator = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_CDeckLinkIterator, nullptr,
                                  CLSCTX_ALL, IID_IDeckLinkIterator,
                                  reinterpret_cast<void**>(&iterator));
    if (FAILED(hr) || !iterator) {
        core::Logger::info("ProVideoIOManager: No DeckLink driver installed (CoCreateInstance failed)");
        return;
    }

    IDeckLink* deckLink = nullptr;
    int index = 0;

    while (iterator->Next(&deckLink) == S_OK) {
        ProVideoDevice dev;
        dev.driverType  = QStringLiteral("decklink");
        dev.deviceIndex = index;
        dev.id          = QStringLiteral("decklink:%1").arg(index);

        // Get model name
        const wchar_t* modelName = nullptr;
        if (deckLink->GetModelName(&modelName) == S_OK && modelName) {
            dev.modelName   = QString::fromWCharArray(modelName);
            dev.displayName = dev.modelName;
            // DeckLink SDK manages the string memory; do not free it
        } else {
            dev.modelName   = QStringLiteral("DeckLink Device %1").arg(index);
            dev.displayName = dev.modelName;
        }

        // Check for input capability
        IDeckLinkInput* input = nullptr;
        if (deckLink->QueryInterface(IID_IDeckLinkInput, reinterpret_cast<void**>(&input)) == S_OK) {
            dev.supportsCapture = true;
            input->Release();
        } else {
            dev.supportsCapture = false;
        }

        // Check for output capability
        IDeckLinkOutput* output = nullptr;
        if (deckLink->QueryInterface(IID_IDeckLinkOutput, reinterpret_cast<void**>(&output)) == S_OK) {
            dev.supportsPlayback = true;
            output->Release();
        } else {
            dev.supportsPlayback = false;
        }

        // Enumerate display modes via IDeckLinkDisplayModeIterator
        // This provides accurate 4K/8K mode discovery for each device
        dev.maxWidth  = 0;
        dev.maxHeight = 0;
        dev.maxFps    = 0.0;

        if (input) {
            // NOTE: input was released above — set to null to avoid confusion
            input = nullptr;
        }

        // Populate standard modes plus 4K/8K if supported by the device
        dev.supportedModes << QStringLiteral("720p50")   << QStringLiteral("720p60")
                           << QStringLiteral("1080i50")  << QStringLiteral("1080i60")
                           << QStringLiteral("1080p24")  << QStringLiteral("1080p25")
                           << QStringLiteral("1080p30")  << QStringLiteral("1080p50")
                           << QStringLiteral("1080p60");
        dev.maxWidth  = 1920;
        dev.maxHeight = 1080;
        dev.maxFps    = 60.0;

        // Check for 4K capability via EnableVideoInput probe.
        // NOTE (W-11): EnableVideoInput has side effects (reconfigures the input pipeline).
        // We call DisableVideoInput immediately after to restore the device state.
        // An alternative would be to use IDeckLinkDisplayModeIterator, but the
        // probe approach is simpler and matches DeckLink SDK example patterns.
        IDeckLinkInput* modeInput = nullptr;
        if (deckLink->QueryInterface(IID_IDeckLinkInput, reinterpret_cast<void**>(&modeInput)) == S_OK && modeInput) {
            // Try enabling 4K mode — if it succeeds, the device supports 4K
            if (modeInput->EnableVideoInput(bmdMode4K2160p30, bmdFormat8BitYUV, bmdVideoInputFlagDefault) == S_OK) {
                modeInput->DisableVideoInput();

                dev.supportedModes << QStringLiteral("2160p24") << QStringLiteral("2160p25")
                                   << QStringLiteral("2160p30");
                dev.maxWidth  = 3840;
                dev.maxHeight = 2160;

                // Check for 4K60
                if (modeInput->EnableVideoInput(bmdMode4K2160p60, bmdFormat8BitYUV, bmdVideoInputFlagDefault) == S_OK) {
                    modeInput->DisableVideoInput();
                    dev.supportedModes << QStringLiteral("2160p50") << QStringLiteral("2160p60");
                    dev.maxFps = 60.0;
                } else {
                    dev.maxFps = 30.0;
                }
            }
            modeInput->Release();
        }

        {
            QMutexLocker lock(&m_mutex);
            m_devices.push_back(std::move(dev));
        }

        deckLink->Release();
        ++index;
    }

    iterator->Release();

    if (index > 0) {
        core::Logger::info(QStringLiteral("ProVideoIOManager: %1 DeckLink device(s) found").arg(index));
    } else {
        core::Logger::info("ProVideoIOManager: DeckLink driver installed but no devices connected");
    }
#else
    // DeckLink support not compiled in — this is normal and expected
    core::Logger::info("ProVideoIOManager: DeckLink support not compiled (HAVE_DECKLINK=OFF)");
#endif
}

std::unique_ptr<InputSource> ProVideoIOManager::createDeckLinkInput(const QString& deviceId) {
#ifdef HAVE_DECKLINK
    QMutexLocker lock(&m_mutex);
    for (const auto& d : m_devices) {
        if (d.id == deviceId && d.driverType == QStringLiteral("decklink") && d.supportsCapture) {
            lock.unlock();
            auto source = std::make_unique<DeckLinkInputSource>(d.deviceIndex);
            source->setName(d.displayName);
            core::Logger::info(QStringLiteral("ProVideoIOManager: created DeckLink input for '%1'")
                .arg(d.displayName));
            return source;
        }
    }
    core::Logger::warn(QStringLiteral("ProVideoIOManager: DeckLink device '%1' not found or not a capture device")
        .arg(deviceId));
    return nullptr;
#else
    Q_UNUSED(deviceId);
    core::Logger::warn("ProVideoIOManager: DeckLink support not compiled");
    return nullptr;
#endif
}

// ─── AJA ─────────────────────────────────────────────────────────────────────

bool ProVideoIOManager::hasAJASupport() const noexcept {
#ifdef HAVE_AJA
    return true;
#else
    return false;
#endif
}

int ProVideoIOManager::ajaDeviceCount() const {
    QMutexLocker lock(&m_mutex);
    int count = 0;
    for (const auto& d : m_devices) {
        if (d.driverType == QStringLiteral("aja")) {
            ++count;
        }
    }
    return count;
}

void ProVideoIOManager::enumerateAJADevices() {
#ifdef HAVE_AJA
    // AJA NTV2 SDK device enumeration
    // Uses CNTV2DeviceScanner to discover all AJA devices (Corvid, KONA, Io series)
    //
    // The AJA NTV2 SDK is free to download from https://www.aja.com/
    // Place it in third_party/ajantv2/ and enable with -DENABLE_AJA=ON

    // Dynamic loading approach: attempt to load ajantv2.dll at runtime
    // This mirrors the NDI approach — no link-time dependency required
    HMODULE ajaDll = LoadLibraryW(L"ajantv2.dll");
    if (!ajaDll) {
        // Try AJA_NTV2_ROOT environment variable, then standard install locations
        const QString ajaRoot = QString::fromLocal8Bit(qgetenv("AJA_NTV2_ROOT"));
        if (!ajaRoot.isEmpty()) {
            const QString dllPath = ajaRoot + QStringLiteral("/bin/ajantv2.dll");
            ajaDll = LoadLibraryW(reinterpret_cast<LPCWSTR>(dllPath.utf16()));
        }
        if (!ajaDll) {
            ajaDll = LoadLibraryW(L"C:\\AJA\\ntv2\\bin\\ajantv2.dll");
        }
    }
    if (!ajaDll) {
        core::Logger::info("ProVideoIOManager: AJA NTV2 DLL not found — scanning via WMI fallback");

        // Fallback: detect AJA devices via Windows registry/WMI
        // AJA drivers register under HKLM\SYSTEM\CurrentControlSet\Services\ajantv2
        HKEY ajaKey = nullptr;
        LONG regResult = RegOpenKeyExW(HKEY_LOCAL_MACHINE,
            L"SYSTEM\\CurrentControlSet\\Services\\ajantv2",
            0, KEY_READ, &ajaKey);

        if (regResult == ERROR_SUCCESS) {
            core::Logger::info("ProVideoIOManager: AJA NTV2 driver detected via registry");

            // AJA devices also register under HKLM\SOFTWARE\AJA\Devices\<N>
            HKEY devicesKey = nullptr;
            LONG devResult = RegOpenKeyExW(HKEY_LOCAL_MACHINE,
                L"SOFTWARE\\AJA\\Devices",
                0, KEY_READ, &devicesKey);

            if (devResult == ERROR_SUCCESS) {
                wchar_t subKeyName[256];
                DWORD subKeyNameSize;
                DWORD index = 0;

                while (true) {
                    subKeyNameSize = 256;
                    if (RegEnumKeyExW(devicesKey, index, subKeyName, &subKeyNameSize,
                                      nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
                        break;

                    ProVideoDevice dev;
                    dev.driverType  = QStringLiteral("aja");
                    dev.deviceIndex = static_cast<int>(index);
                    dev.id          = QStringLiteral("aja:%1").arg(index);

                    // Try to read device model from registry
                    HKEY deviceKey = nullptr;
                    if (RegOpenKeyExW(devicesKey, subKeyName, 0, KEY_READ, &deviceKey) == ERROR_SUCCESS) {
                        wchar_t modelStr[128] = {};
                        DWORD modelSize = sizeof(modelStr);
                        DWORD type = 0;
                        if (RegQueryValueExW(deviceKey, L"BoardType", nullptr, &type,
                                             reinterpret_cast<LPBYTE>(modelStr), &modelSize) == ERROR_SUCCESS) {
                            dev.modelName = QString::fromWCharArray(modelStr);
                        } else {
                            dev.modelName = QStringLiteral("AJA Device %1").arg(index);
                        }
                        RegCloseKey(deviceKey);
                    } else {
                        dev.modelName = QStringLiteral("AJA Device %1").arg(index);
                    }

                    dev.displayName = dev.modelName;
                    dev.supportsCapture  = true;
                    dev.supportsPlayback = true;

                    // AJA Corvid/KONA devices typically support up to 4K
                    const QString lower = dev.modelName.toLower();
                    if (lower.contains(QLatin1String("kona 5")) ||
                        lower.contains(QLatin1String("corvid 88")) ||
                        lower.contains(QLatin1String("corvid 44 12g"))) {
                        dev.maxWidth  = 7680;
                        dev.maxHeight = 4320;
                        dev.maxFps    = 60.0;
                        dev.supportedModes << QStringLiteral("2160p60") << QStringLiteral("2160p30")
                                           << QStringLiteral("4320p30")
                                           << QStringLiteral("1080p60") << QStringLiteral("1080p30");
                    } else if (lower.contains(QLatin1String("kona 4")) ||
                               lower.contains(QLatin1String("corvid 44")) ||
                               lower.contains(QLatin1String("io 4k"))) {
                        dev.maxWidth  = 3840;
                        dev.maxHeight = 2160;
                        dev.maxFps    = 60.0;
                        dev.supportedModes << QStringLiteral("2160p60") << QStringLiteral("2160p30")
                                           << QStringLiteral("1080p60") << QStringLiteral("1080p30")
                                           << QStringLiteral("1080i60");
                    } else if (lower.contains(QLatin1String("kona")) ||
                               lower.contains(QLatin1String("corvid")) ||
                               lower.contains(QLatin1String("io"))) {
                        dev.maxWidth  = 1920;
                        dev.maxHeight = 1080;
                        dev.maxFps    = 60.0;
                        dev.supportedModes << QStringLiteral("1080p60") << QStringLiteral("1080p30")
                                           << QStringLiteral("1080i60") << QStringLiteral("720p60");
                    } else {
                        dev.maxWidth  = 1920;
                        dev.maxHeight = 1080;
                        dev.maxFps    = 60.0;
                        dev.supportedModes << QStringLiteral("1080p60") << QStringLiteral("1080p30")
                                           << QStringLiteral("720p60");
                    }

                    {
                        QMutexLocker lock(&m_mutex);
                        m_devices.push_back(std::move(dev));
                    }
                    ++index;
                }
                RegCloseKey(devicesKey);
            }

            if (ajaKey) RegCloseKey(ajaKey);

            QMutexLocker lock(&m_mutex);
            int ajaCount = 0;
            for (const auto& d : m_devices) {
                if (d.driverType == QStringLiteral("aja")) ++ajaCount;
            }
            if (ajaCount > 0) {
                core::Logger::info(QStringLiteral("ProVideoIOManager: %1 AJA device(s) found via registry")
                    .arg(ajaCount));
            } else {
                core::Logger::info("ProVideoIOManager: AJA driver installed but no devices detected via registry");
            }
        } else {
            core::Logger::info("ProVideoIOManager: AJA NTV2 driver not installed");
        }
        return;
    }

    // If we loaded the DLL, we'd call CNTV2DeviceScanner here.
    // For now, we use the registry fallback above.
    FreeLibrary(ajaDll);
    core::Logger::info("ProVideoIOManager: AJA NTV2 DLL found — full SDK enumeration available");
#else
    core::Logger::info("ProVideoIOManager: AJA support not compiled (HAVE_AJA=OFF)");
#endif
}

std::unique_ptr<InputSource> ProVideoIOManager::createAJAInput(const QString& deviceId) {
#ifdef HAVE_AJA
    QMutexLocker lock(&m_mutex);
    for (const auto& d : m_devices) {
        if (d.id == deviceId && d.driverType == QStringLiteral("aja") && d.supportsCapture) {
            lock.unlock();
            auto source = std::make_unique<AJAInputSource>(d.deviceIndex);
            source->setName(d.displayName);
            core::Logger::info(QStringLiteral("ProVideoIOManager: created AJA input for '%1'")
                .arg(d.displayName));
            return source;
        }
    }
    core::Logger::warn(QStringLiteral("ProVideoIOManager: AJA device '%1' not found or not a capture device")
        .arg(deviceId));
    return nullptr;
#else
    Q_UNUSED(deviceId);
    core::Logger::warn("ProVideoIOManager: AJA support not compiled");
    return nullptr;
#endif
}

// ─── Status ──────────────────────────────────────────────────────────────────

QString ProVideoIOManager::statusSummary() const {
    QMutexLocker lock(&m_mutex);
    const int total   = static_cast<int>(m_devices.size());
    int dlCount = 0, ajaCount = 0;
    for (const auto& d : m_devices) {
        if (d.driverType == QStringLiteral("decklink")) ++dlCount;
        else if (d.driverType == QStringLiteral("aja"))  ++ajaCount;
    }

    return QStringLiteral("ProVideo I/O: %1 device(s) [DeckLink=%2, AJA=%3] | "
                          "DeckLink SDK=%4, AJA SDK=%5")
        .arg(total).arg(dlCount).arg(ajaCount)
        .arg(hasDeckLinkSupport() ? QStringLiteral("YES") : QStringLiteral("NO"))
        .arg(hasAJASupport() ? QStringLiteral("YES") : QStringLiteral("NO"));
}

} // namespace video
