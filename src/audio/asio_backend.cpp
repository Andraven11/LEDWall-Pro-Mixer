// ═══════════════════════════════════════════════════════════════════════════════
//  ASIOBackend — ASIO driver integration (Windows registry + COM)
//
//  Dynamically discovers and loads ASIO drivers without requiring the
//  Steinberg ASIO SDK at compile time. The ASIO interface is accessed
//  through a COM object whose CLSID is stored in the Windows registry
//  under HKLM\SOFTWARE\ASIO\<DriverName>.
//
//  Supported drivers (auto-detected by manufacturer):
//    Focusrite  — Scarlett, Clarett, RedNet series
//    Behringer  — X32, XR18, WING, UMC series
//    ASIO4ALL   — Generic WDM-to-ASIO wrapper
//    RME        — Fireface, Babyface, MADIface
//    Steinberg  — UR series, Generic Low Latency ASIO
//    Universal Audio — Apollo, Arrow
//    MOTU       — M2, M4, UltraLite
//    Any ASIO-compliant driver
// ═══════════════════════════════════════════════════════════════════════════════

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "audio/asio_backend.h"
#include "core/logger.h"

#ifdef _WIN32
#include <Windows.h>
#include <combaseapi.h>
#include <objbase.h>
#endif

#include <QMutexLocker>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace audio {

// ── Singleton instance for ASIO static callbacks ─────────────────────────────
ASIOBackend* ASIOBackend::s_instance = nullptr;

// ═══════════════════════════════════════════════════════════════════════════════
//  ASIO SDK type definitions (loaded dynamically — no SDK headers required)
//
//  These mirror the Steinberg ASIO SDK types. The ASIO specification is an
//  open standard; these type definitions are interoperable, not copied.
// ═══════════════════════════════════════════════════════════════════════════════

#ifdef _WIN32

// ASIO bool type
using ASIOBool = long;
constexpr ASIOBool ASIOTrue = 1;
constexpr ASIOBool ASIOFalse = 0;

// ASIO time info (simplified — we only need basic fields).
// WARNING (W-10): The exact binary layout MUST match the Steinberg ASIO SDK's
//   ASIOTime struct. If linking against a real ASIO driver that uses
//   bufferSwitchTimeInfo, a layout mismatch will cause undefined behaviour.
//   In practice we return kAsioSupportsTimeInfo=0 and do not rely on this path.
struct ASIOTime {
    long reserved[4];
    struct {
        double speed;
        long   samplePosition_hi;
        long   samplePosition_lo;
        long   sampleRate_hi;
        long   sampleRate_lo;
        long   flags;
        char   reserved[12];
    } timeInfo;
    struct {
        double speed;
        long   tcPosition_hi;
        long   tcPosition_lo;
        long   flags;
        char   reserved[64];
    } timeCode;
};

// ASIO callbacks structure passed to createBuffers
struct ASIOCallbacks {
    void  (*bufferSwitch)(long doubleBufferIndex, ASIOBool directProcess);
    void  (*sampleRateDidChange)(double sRate);
    long  (*asioMessage)(long selector, long value, void* message, double* opt);
    ASIOTime* (*bufferSwitchTimeInfo)(ASIOTime* params, long doubleBufferIndex, ASIOBool directProcess);
};

// ASIO buffer info passed to createBuffers (per channel)
struct ASIOBufferInfo {
    ASIOBool isInput;
    long     channelNum;
    void*    buffers[2];
};

// ASIO channel info
struct ASIOChannelInfo {
    long channel;
    ASIOBool isInput;
    ASIOBool isActive;
    long channelGroup;
    long type;  // ASIOSampleType
    char name[32];
};

// ASIO driver info
struct ASIODriverInfo {
    long asioVersion;
    long driverVersion;
    char name[32];
    char errorMessage[124];
    void* sysRef;  // HWND on Windows
};

// Minimum IASIO COM interface vtable (matches Steinberg's IASIO)
// Method indices for the COM interface virtual function table
enum ASIOMethodIndex {
    kASIOInit = 3,              // after IUnknown: QI, AddRef, Release
    kASIOGetDriverName,
    kASIOGetDriverVersion,
    kASIOGetErrorMessage,
    kASIOStart,
    kASIOStop,
    kASIOGetChannels,
    kASIOGetLatencies,
    kASIOGetBufferSize,
    kASIOCanSampleRate,
    kASIOGetSampleRate,
    kASIOSetSampleRate,
    kASIOGetClockSources,
    kASIOSetClockSource,
    kASIOGetSamplePosition,
    kASIOGetChannelInfo,
    kASIOCreateBuffers,
    kASIODisposeBuffers,
    kASIOControlPanel,
    kASIOFuture,
    kASIOOutputReady
};

// Helper: call a COM method by vtable index
template<typename Ret, typename... Args>
Ret callASIO(void* driver, int methodIndex, Args... args)
{
    // COM vtable: pointer to array of function pointers
    auto** vtable = *reinterpret_cast<void***>(driver);
    using FuncType = Ret(__stdcall*)(void*, Args...);
    auto func = reinterpret_cast<FuncType>(vtable[methodIndex]);
    return func(driver, args...);
}

// ASIO message selectors
constexpr long kAsioSelectorSupported       = 1;
constexpr long kAsioEngineVersion           = 2;
constexpr long kAsioResetRequest            = 3;
constexpr long kAsioBufferSizeChange        = 4;
constexpr long kAsioResyncRequest           = 5;
constexpr long kAsioLatenciesChanged        = 6;
constexpr long kAsioSupportsTimeInfo        = 7;
constexpr long kAsioSupportsTimeCode        = 8;
constexpr long kAsioSupportsInputMonitor    = 9;

#endif // _WIN32

// ═══════════════════════════════════════════════════════════════════════════════
//  Construction / Destruction
// ═══════════════════════════════════════════════════════════════════════════════

ASIOBackend::ASIOBackend(QObject* parent)
    : QObject(parent)
    , m_format{kDefaultSampleRate, kDefaultChannels, SampleFormat::Float32}
{
}

ASIOBackend::~ASIOBackend()
{
    shutdown();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Initialize / Shutdown
// ═══════════════════════════════════════════════════════════════════════════════

bool ASIOBackend::initialize()
{
    if (m_initialized) return true;

#ifdef _WIN32
    core::Logger::info("ASIOBackend: scanning for ASIO drivers...");
    scanASIODrivers();

    core::Logger::info(QStringLiteral("ASIOBackend: found %1 ASIO driver(s)").arg(m_devices.size()));
    for (const auto& dev : m_devices) {
        core::Logger::info(QStringLiteral("  ASIO: '%1' [%2] — %3")
            .arg(dev.name, dev.id, dev.manufacturer));
    }

    m_initialized = true;
    return true;
#else
    core::Logger::warn("ASIOBackend: ASIO is only available on Windows");
    m_initialized = true;
    return true;
#endif
}

void ASIOBackend::shutdown()
{
    if (!m_initialized) return;

    stop();
    unloadDriver();
    m_devices.clear();
    m_initialized = false;
    core::Logger::info("ASIOBackend: shutdown");
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Device Enumeration
// ═══════════════════════════════════════════════════════════════════════════════

std::vector<ASIODeviceInfo> ASIOBackend::availableDevices() const
{
    QMutexLocker lock(&m_mutex);
    return m_devices;
}

int ASIOBackend::deviceCount() const
{
    QMutexLocker lock(&m_mutex);
    return static_cast<int>(m_devices.size());
}

ASIODeviceInfo ASIOBackend::currentDevice() const
{
    QMutexLocker lock(&m_mutex);
    return m_currentDevice;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Registry Scanning — enumerate ASIO drivers from Windows registry
// ═══════════════════════════════════════════════════════════════════════════════

void ASIOBackend::scanASIODrivers()
{
#ifdef _WIN32
    QMutexLocker lock(&m_mutex);
    m_devices.clear();

    // ASIO drivers register under HKLM\SOFTWARE\ASIO\<DriverName>
    // Each key has a "CLSID" string value containing the COM class identifier
    HKEY asioKey = nullptr;
    LONG result = RegOpenKeyExW(HKEY_LOCAL_MACHINE,
                                L"SOFTWARE\\ASIO",
                                0, KEY_READ, &asioKey);

    if (result != ERROR_SUCCESS) {
        core::Logger::info("ASIOBackend: no ASIO registry key found (no ASIO drivers installed)");
        return;
    }

    wchar_t subKeyName[256];
    DWORD subKeyNameSize;
    DWORD index = 0;

    while (true) {
        subKeyNameSize = 256;
        result = RegEnumKeyExW(asioKey, index, subKeyName, &subKeyNameSize,
                               nullptr, nullptr, nullptr, nullptr);
        if (result != ERROR_SUCCESS) break;
        ++index;

        // Open the driver subkey
        HKEY driverKey = nullptr;
        if (RegOpenKeyExW(asioKey, subKeyName, 0, KEY_READ, &driverKey) != ERROR_SUCCESS)
            continue;

        // Read the CLSID value
        wchar_t clsidStr[128] = {};
        DWORD clsidSize = sizeof(clsidStr);
        DWORD type = 0;
        if (RegQueryValueExW(driverKey, L"CLSID", nullptr, &type,
                             reinterpret_cast<LPBYTE>(clsidStr), &clsidSize) == ERROR_SUCCESS
            && type == REG_SZ) {

            ASIODeviceInfo info;
            info.name = QString::fromWCharArray(subKeyName);
            info.id   = QString::fromWCharArray(clsidStr);
            info.manufacturer = detectManufacturer(info.name);

            // Read optional Description value
            wchar_t descStr[256] = {};
            DWORD descSize = sizeof(descStr);
            if (RegQueryValueExW(driverKey, L"Description", nullptr, &type,
                                 reinterpret_cast<LPBYTE>(descStr), &descSize) == ERROR_SUCCESS
                && type == REG_SZ) {
                // description available but we use name as primary identifier
            }

            m_devices.push_back(std::move(info));
        }

        RegCloseKey(driverKey);
    }

    RegCloseKey(asioKey);
#endif
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Manufacturer Detection
// ═══════════════════════════════════════════════════════════════════════════════

QString ASIOBackend::detectManufacturer(const QString& driverName)
{
    const QString lower = driverName.toLower();

    // Focusrite — Scarlett, Clarett, RedNet
    if (lower.contains(QLatin1String("focusrite")) ||
        lower.contains(QLatin1String("scarlett"))  ||
        lower.contains(QLatin1String("clarett"))   ||
        lower.contains(QLatin1String("rednet")))
        return QStringLiteral("Focusrite");

    // Behringer / Music Tribe — X32, XR, WING, UMC, X-Touch
    if (lower.contains(QLatin1String("behringer")) ||
        lower.contains(QLatin1String("x32"))       ||
        lower.contains(QLatin1String("xr18"))      ||
        lower.contains(QLatin1String("wing"))      ||
        lower.contains(QLatin1String("umc"))       ||
        lower.contains(QLatin1String("music tribe")))
        return QStringLiteral("Behringer");

    // ASIO4ALL
    if (lower.contains(QLatin1String("asio4all")))
        return QStringLiteral("ASIO4ALL");

    // RME — Fireface, Babyface, MADIface, HDSPe
    if (lower.contains(QLatin1String("rme"))       ||
        lower.contains(QLatin1String("fireface"))  ||
        lower.contains(QLatin1String("babyface"))  ||
        lower.contains(QLatin1String("madiface"))  ||
        lower.contains(QLatin1String("hdspe")))
        return QStringLiteral("RME");

    // Steinberg — UR series, Generic Low Latency
    if (lower.contains(QLatin1String("steinberg")) ||
        lower.contains(QLatin1String("yamaha steinberg")) ||
        lower.contains(QLatin1String("generic low latency")))
        return QStringLiteral("Steinberg");

    // Universal Audio — Apollo, Arrow
    if (lower.contains(QLatin1String("universal audio")) ||
        lower.contains(QLatin1String("apollo"))          ||
        lower.contains(QLatin1String("ua ")))
        return QStringLiteral("Universal Audio");

    // MOTU — M2, M4, UltraLite, 828
    if (lower.contains(QLatin1String("motu")))
        return QStringLiteral("MOTU");

    // PreSonus — Studio, Quantum, AudioBox
    if (lower.contains(QLatin1String("presonus")))
        return QStringLiteral("PreSonus");

    // Audient — iD, EVO, ASP
    if (lower.contains(QLatin1String("audient")))
        return QStringLiteral("Audient");

    // Arturia — AudioFuse
    if (lower.contains(QLatin1String("arturia")))
        return QStringLiteral("Arturia");

    // SSL — SSL 2, SSL 2+
    if (lower.contains(QLatin1String("ssl")) || lower.contains(QLatin1String("solid state logic")))
        return QStringLiteral("SSL");

    // Native Instruments — Komplete Audio
    if (lower.contains(QLatin1String("native instruments")) ||
        lower.contains(QLatin1String("komplete audio")))
        return QStringLiteral("Native Instruments");

    return QStringLiteral("Unknown");
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Driver Loading / Unloading
// ═══════════════════════════════════════════════════════════════════════════════

bool ASIOBackend::loadDriver(const QString& deviceId)
{
#ifdef _WIN32
    if (m_playing.load(std::memory_order_relaxed)) {
        core::Logger::warn("ASIOBackend: cannot load driver while playing");
        return false;
    }

    unloadDriver();

    // Find the device info
    ASIODeviceInfo targetDevice;
    {
        QMutexLocker lock(&m_mutex);
        bool found = false;
        for (const auto& dev : m_devices) {
            if (dev.id == deviceId) {
                targetDevice = dev;
                found = true;
                break;
            }
        }
        if (!found) {
            core::Logger::error(QStringLiteral("ASIOBackend: driver '%1' not found").arg(deviceId));
            return false;
        }
    }

    // Convert CLSID string to GUID
    CLSID clsid;
    std::wstring wideClsid = deviceId.toStdWString();
    HRESULT hr = CLSIDFromString(wideClsid.c_str(), &clsid);
    if (FAILED(hr)) {
        core::Logger::error(QStringLiteral("ASIOBackend: invalid CLSID '%1'").arg(deviceId));
        return false;
    }

    // Create the ASIO driver COM object
    void* asioDriver = nullptr;
    hr = CoCreateInstance(clsid, nullptr, CLSCTX_INPROC_SERVER,
                          clsid, // ASIO uses CLSID as IID
                          &asioDriver);
    if (FAILED(hr) || !asioDriver) {
        core::Logger::error(QStringLiteral("ASIOBackend: CoCreateInstance failed for '%1' (0x%2)")
            .arg(targetDevice.name)
            .arg(static_cast<uint32_t>(hr), 8, 16, QChar('0')));
        return false;
    }

    m_asioDriver = asioDriver;
    s_instance = this;

    // Initialize the ASIO driver
    if (!asioInit()) {
        core::Logger::error(QStringLiteral("ASIOBackend: ASIOInit failed for '%1'")
            .arg(targetDevice.name));
        unloadDriver();
        return false;
    }

    // Query capabilities
    int numIn = 0, numOut = 0;
    if (asioGetChannels(numIn, numOut)) {
        targetDevice.maxInputChannels  = numIn;
        targetDevice.maxOutputChannels = numOut;
    }

    int minBuf = 0, maxBuf = 0, prefBuf = 0, gran = 0;
    if (asioGetBufferSize(minBuf, maxBuf, prefBuf, gran)) {
        targetDevice.minBufferSize     = minBuf;
        targetDevice.maxBufferSize     = maxBuf;
        targetDevice.preferredBufferSize = prefBuf;
    }

    targetDevice.isActive = true;
    m_numOutputChannels = std::min(numOut, m_format.channels);

    {
        QMutexLocker lock(&m_mutex);
        m_currentDevice = targetDevice;
    }

    core::Logger::info(QStringLiteral("ASIOBackend: loaded '%1' — %2 in, %3 out channels, buffer %4-%5-%6")
        .arg(targetDevice.name)
        .arg(numIn).arg(numOut)
        .arg(minBuf).arg(prefBuf).arg(maxBuf));

    emit deviceLoaded(targetDevice.name);
    return true;
#else
    Q_UNUSED(deviceId);
    return false;
#endif
}

void ASIOBackend::unloadDriver()
{
#ifdef _WIN32
    if (!m_asioDriver) return;

    stop();
    asioExit();

    // Release COM object
    auto* unknown = static_cast<IUnknown*>(m_asioDriver);
    unknown->Release();
    m_asioDriver = nullptr;

    if (s_instance == this) {
        s_instance = nullptr;
    }

    {
        QMutexLocker lock(&m_mutex);
        m_currentDevice = {};
    }

    m_numOutputChannels = 0;
    core::Logger::info("ASIOBackend: driver unloaded");
    emit deviceUnloaded();
#endif
}

bool ASIOBackend::showControlPanel()
{
#ifdef _WIN32
    if (!m_asioDriver) return false;

    auto result = callASIO<long>(m_asioDriver, kASIOControlPanel);
    return result == 0; // ASE_OK
#else
    return false;
#endif
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Configuration
// ═══════════════════════════════════════════════════════════════════════════════

void ASIOBackend::setFormat(const AudioFormat& format)
{
    QMutexLocker lock(&m_mutex);
    m_format = format;
}

void ASIOBackend::setBufferSize(int frames)
{
    m_bufferSize = std::max(64, frames);
}

void ASIOBackend::setRenderCallback(RenderCallback callback)
{
    Q_ASSERT(!m_playing.load(std::memory_order_relaxed));
    m_renderCallback = std::move(callback);
}

QList<double> ASIOBackend::supportedSampleRates() const
{
    QList<double> rates;
    if (!m_asioDriver) return rates;

    static const double commonRates[] = {
        44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0
    };

    for (double rate : commonRates) {
        if (asioCanSampleRate(rate)) {
            rates.append(rate);
        }
    }
    return rates;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Playback Control
// ═══════════════════════════════════════════════════════════════════════════════

bool ASIOBackend::start()
{
#ifdef _WIN32
    if (m_playing.load(std::memory_order_relaxed)) return true;
    if (!m_asioDriver) {
        core::Logger::error("ASIOBackend: no driver loaded — cannot start");
        return false;
    }

    // Set sample rate
    if (!asioSetSampleRate(static_cast<double>(m_format.sampleRate))) {
        core::Logger::warn(QStringLiteral("ASIOBackend: could not set sample rate %1 Hz")
            .arg(m_format.sampleRate));
    }

    // Negotiate buffer size
    int minBuf = 0, maxBuf = 0, prefBuf = 0, gran = 0;
    asioGetBufferSize(minBuf, maxBuf, prefBuf, gran);
    m_bufferSize = std::clamp(m_bufferSize, minBuf, maxBuf);

    // Create ASIO buffers
    if (!asioCreateBuffers()) {
        core::Logger::error("ASIOBackend: failed to create ASIO buffers");
        return false;
    }

    // Get actual latency
    int inLat = 0, outLat = 0;
    if (asioGetLatencies(inLat, outLat)) {
        m_latencyMs = 1000.0 * outLat / m_format.sampleRate;
        emit latencyChanged(m_latencyMs);
    }

    // Pre-allocate interleaved buffer
    m_interleavedBuffer.resize(
        static_cast<size_t>(m_bufferSize * m_format.channels), 0.0f);

    // Start streaming
    auto result = callASIO<long>(m_asioDriver, kASIOStart);
    if (result != 0) {
        core::Logger::error("ASIOBackend: ASIOStart failed");
        asioDisposeBuffers();
        return false;
    }

    m_playing.store(true, std::memory_order_release);
    m_callbackCount.store(0, std::memory_order_relaxed);
    m_xrunCount.store(0, std::memory_order_relaxed);

    core::Logger::info(QStringLiteral("ASIOBackend: streaming started — %1 Hz, %2 ch, buffer %3 frames (%4 ms)")
        .arg(m_format.sampleRate)
        .arg(m_numOutputChannels)
        .arg(m_bufferSize)
        .arg(m_latencyMs, 0, 'f', 1));

    emit playbackStateChanged(true);
    return true;
#else
    return false;
#endif
}

void ASIOBackend::stop()
{
#ifdef _WIN32
    if (!m_playing.load(std::memory_order_relaxed)) return;

    m_playing.store(false, std::memory_order_release);

    if (m_asioDriver) {
        callASIO<long>(m_asioDriver, kASIOStop);
        asioDisposeBuffers();
    }

    core::Logger::info("ASIOBackend: streaming stopped");
    emit playbackStateChanged(false);
#endif
}

// ═══════════════════════════════════════════════════════════════════════════════
//  ASIO Driver Interface Wrappers
// ═══════════════════════════════════════════════════════════════════════════════

#ifdef _WIN32

bool ASIOBackend::asioInit()
{
    if (!m_asioDriver) return false;

    ASIODriverInfo info = {};
    info.asioVersion = 2;
    info.sysRef = nullptr; // No HWND needed

    auto result = callASIO<long>(m_asioDriver, kASIOInit, &info);
    if (result != 0) {
        core::Logger::error(QStringLiteral("ASIOBackend: ASIOInit error: %1")
            .arg(QString::fromLatin1(info.errorMessage)));
        return false;
    }

    core::Logger::info(QStringLiteral("ASIOBackend: driver '%1' v%2 initialized")
        .arg(QString::fromLatin1(info.name))
        .arg(info.driverVersion));
    return true;
}

void ASIOBackend::asioExit()
{
    if (!m_asioDriver) return;
    // ASIO SDK doesn't have an explicit exit — cleanup is done by releasing COM object
}

bool ASIOBackend::asioCreateBuffers()
{
    if (!m_asioDriver) return false;

    // We only create output buffers (playback only)
    const int numChannels = std::min(m_numOutputChannels, m_format.channels);
    if (numChannels <= 0) {
        core::Logger::error("ASIOBackend: no output channels available");
        return false;
    }

    // Prepare buffer info array
    std::vector<ASIOBufferInfo> bufferInfos(static_cast<size_t>(numChannels));
    for (int i = 0; i < numChannels; ++i) {
        bufferInfos[i].isInput    = ASIOFalse;
        bufferInfos[i].channelNum = i;
        bufferInfos[i].buffers[0] = nullptr;
        bufferInfos[i].buffers[1] = nullptr;
    }

    // Set up callbacks.
    // bufferSwitchTimeInfo: our portable signature uses void* instead of ASIOTime*;
    // reinterpret_cast is safe because ABI-compatible (both are pointer-sized).
    static ASIOCallbacks callbacks = {};
    callbacks.bufferSwitch          = &ASIOBackend::bufferSwitchCallback;
    callbacks.sampleRateDidChange   = &ASIOBackend::sampleRateChangedCallback;
    callbacks.asioMessage           = &ASIOBackend::asioMessageCallback;
    callbacks.bufferSwitchTimeInfo  = reinterpret_cast<decltype(callbacks.bufferSwitchTimeInfo)>(
                                         &ASIOBackend::bufferSwitchTimeInfoCallback);

    auto result = callASIO<long>(m_asioDriver, kASIOCreateBuffers,
                                  bufferInfos.data(),
                                  static_cast<long>(numChannels),
                                  static_cast<long>(m_bufferSize),
                                  &callbacks);
    if (result != 0) {
        core::Logger::error("ASIOBackend: createBuffers failed");
        return false;
    }

    // Store buffer pointers
    m_bufferInfos.resize(static_cast<size_t>(numChannels));
    for (int i = 0; i < numChannels; ++i) {
        m_bufferInfos[i].isInput    = false;
        m_bufferInfos[i].channelNum = i;
        m_bufferInfos[i].buffers[0] = bufferInfos[i].buffers[0];
        m_bufferInfos[i].buffers[1] = bufferInfos[i].buffers[1];
    }

    core::Logger::info(QStringLiteral("ASIOBackend: created %1 output buffer(s), %2 frames each")
        .arg(numChannels).arg(m_bufferSize));
    return true;
}

void ASIOBackend::asioDisposeBuffers()
{
    if (!m_asioDriver) return;
    callASIO<long>(m_asioDriver, kASIODisposeBuffers);
    m_bufferInfos.clear();
}

bool ASIOBackend::asioCanSampleRate(double rate) const
{
    if (!m_asioDriver) return false;
    // The COM call does not mutate the driver; const_cast is safe here because
    // the vtable helper requires a non-const void*.
    auto result = callASIO<long>(const_cast<void*>(m_asioDriver), kASIOCanSampleRate, rate);
    return result == 0;
}

bool ASIOBackend::asioSetSampleRate(double rate)
{
    if (!m_asioDriver) return false;
    auto result = callASIO<long>(m_asioDriver, kASIOSetSampleRate, rate);
    return result == 0;
}

bool ASIOBackend::asioGetChannels(int& numInput, int& numOutput) const
{
    if (!m_asioDriver) return false;
    long nIn = 0, nOut = 0;
    auto result = callASIO<long>(const_cast<void*>(m_asioDriver), kASIOGetChannels, &nIn, &nOut);
    if (result == 0) {
        numInput  = static_cast<int>(nIn);
        numOutput = static_cast<int>(nOut);
        return true;
    }
    return false;
}

bool ASIOBackend::asioGetBufferSize(int& minSize, int& maxSize, int& preferredSize, int& granularity) const
{
    if (!m_asioDriver) return false;
    long mn = 0, mx = 0, pref = 0, gran = 0;
    auto result = callASIO<long>(const_cast<void*>(m_asioDriver), kASIOGetBufferSize, &mn, &mx, &pref, &gran);
    if (result == 0) {
        minSize       = static_cast<int>(mn);
        maxSize       = static_cast<int>(mx);
        preferredSize = static_cast<int>(pref);
        granularity   = static_cast<int>(gran);
        return true;
    }
    return false;
}

bool ASIOBackend::asioGetLatencies(int& inputLatency, int& outputLatency) const
{
    if (!m_asioDriver) return false;
    long inLat = 0, outLat = 0;
    auto result = callASIO<long>(const_cast<void*>(m_asioDriver), kASIOGetLatencies, &inLat, &outLat);
    if (result == 0) {
        inputLatency  = static_cast<int>(inLat);
        outputLatency = static_cast<int>(outLat);
        return true;
    }
    return false;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  ASIO Static Callbacks (driver RT thread)
// ═══════════════════════════════════════════════════════════════════════════════

void ASIOBackend::bufferSwitchCallback(long doubleBufferIndex, long /*directProcess*/)
{
    if (s_instance) {
        s_instance->processBufferSwitch(static_cast<int>(doubleBufferIndex));
    }
}

void ASIOBackend::sampleRateChangedCallback(double sRate)
{
    if (s_instance) {
        core::Logger::info(QStringLiteral("ASIOBackend: sample rate changed to %1 Hz")
            .arg(sRate, 0, 'f', 0));
        QMetaObject::invokeMethod(s_instance, [sRate]() {
            emit s_instance->sampleRateChanged(sRate);
        }, Qt::QueuedConnection);
    }
}

long ASIOBackend::asioMessageCallback(long selector, long value, void* /*message*/, double* /*opt*/)
{
    switch (selector) {
    case kAsioSelectorSupported:
        switch (value) {
        case kAsioEngineVersion:
        case kAsioResetRequest:
        case kAsioBufferSizeChange:
        case kAsioResyncRequest:
        case kAsioLatenciesChanged:
        case kAsioSupportsTimeInfo:
            return 1; // supported
        default:
            return 0;
        }
    case kAsioEngineVersion:
        return 2; // ASIO 2.0
    case kAsioResetRequest:
        // Driver requests a reset — typically after control panel changes
        core::Logger::warn("ASIOBackend: driver requested reset");
        return 1;
    case kAsioBufferSizeChange:
        core::Logger::info(QStringLiteral("ASIOBackend: buffer size changed to %1").arg(value));
        return 1;
    case kAsioResyncRequest:
        core::Logger::warn("ASIOBackend: driver requested resync");
        if (s_instance) {
            s_instance->m_xrunCount.fetch_add(1, std::memory_order_relaxed);
        }
        return 1;
    case kAsioLatenciesChanged:
        core::Logger::info("ASIOBackend: latencies changed");
        return 1;
    case kAsioSupportsTimeInfo:
        return 0; // We don't use time info callback variant
    default:
        return 0;
    }
}

void* ASIOBackend::bufferSwitchTimeInfoCallback(void* params, long doubleBufferIndex, long directProcess)
{
    bufferSwitchCallback(doubleBufferIndex, directProcess);
    return params;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Buffer Processing (RT thread — HOT PATH)
//
//  NOTE (W-4): m_format and m_renderCallback are read here without a lock.
//  This is intentional: the RT audio thread must not block. The contract is
//  that setFormat() and setRenderCallback() must only be called while the
//  driver is stopped (m_playing == false). start() issues a memory fence
//  (store-release on m_playing) ensuring the RT thread sees the latest values.
//
//  NOTE (W-9): There is a benign race between stop() setting m_playing=false
//  and an in-flight callback. The acquire-load of m_playing at the top of
//  processBufferSwitch guards this; at worst one extra silent buffer is
//  written after stop(), which is harmless.
// ═══════════════════════════════════════════════════════════════════════════════

void ASIOBackend::processBufferSwitch(int bufferIndex)
{
    m_callbackCount.fetch_add(1, std::memory_order_relaxed);

    if (!m_playing.load(std::memory_order_acquire)) return;

    const int numChannels = static_cast<int>(m_bufferInfos.size());
    if (numChannels <= 0) return;

    // Call the mixer render callback to fill our interleaved buffer
    if (m_renderCallback) {
        m_renderCallback(m_interleavedBuffer.data(), m_bufferSize, m_format.channels);
    } else {
        std::memset(m_interleavedBuffer.data(), 0,
                    static_cast<size_t>(m_bufferSize * m_format.channels) * sizeof(float));
    }

    // De-interleave into per-channel ASIO buffers (Float32 LSB → driver's native format)
    // Most modern ASIO drivers accept Float32 LSB (type 19). We write Float32 directly.
    for (int ch = 0; ch < numChannels; ++ch) {
        auto* dest = static_cast<float*>(m_bufferInfos[ch].buffers[bufferIndex]);
        if (!dest) continue;

        // De-interleave: pick every Nth sample
        const int stride = m_format.channels;
        for (int i = 0; i < m_bufferSize; ++i) {
            dest[i] = m_interleavedBuffer[static_cast<size_t>(i * stride + ch)];
        }
    }

    // Signal the driver that output is ready (for drivers that support it)
    callASIO<long>(m_asioDriver, kASIOOutputReady);
}

#else
// ── Stub for non-Windows ─────────────────────────────────────────────────────

bool ASIOBackend::loadDriver(const QString&) { return false; }
void ASIOBackend::unloadDriver() {}
bool ASIOBackend::showControlPanel() { return false; }
bool ASIOBackend::start() { return false; }
void ASIOBackend::stop() {}
QList<double> ASIOBackend::supportedSampleRates() const { return {}; }

void ASIOBackend::scanASIODrivers() {}
bool ASIOBackend::asioInit() { return false; }
void ASIOBackend::asioExit() {}
bool ASIOBackend::asioCreateBuffers() { return false; }
void ASIOBackend::asioDisposeBuffers() {}
bool ASIOBackend::asioCanSampleRate(double) const { return false; }
bool ASIOBackend::asioSetSampleRate(double) { return false; }
bool ASIOBackend::asioGetChannels(int&, int&) const { return false; }
bool ASIOBackend::asioGetBufferSize(int&, int&, int&, int&) const { return false; }
bool ASIOBackend::asioGetLatencies(int&, int&) const { return false; }
void ASIOBackend::processBufferSwitch(int) {}
void ASIOBackend::bufferSwitchCallback(long, long) {}
void ASIOBackend::sampleRateChangedCallback(double) {}
long ASIOBackend::asioMessageCallback(long, long, void*, double*) { return 0; }
void* ASIOBackend::bufferSwitchTimeInfoCallback(void* p, long, long) { return p; }

#endif // _WIN32

} // namespace audio
