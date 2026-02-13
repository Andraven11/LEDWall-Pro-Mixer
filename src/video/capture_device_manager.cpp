#include "video/capture_device_manager.h"
#include "core/logger.h"

#ifdef Q_OS_WIN
#include <windows.h>
#include <dshow.h>
#include <comutil.h>
#include <wrl/client.h>  // Microsoft::WRL::ComPtr
#pragma comment(lib, "strmiids.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")
#endif

#ifdef HAVE_FFMPEG
extern "C" {
#include <libavdevice/avdevice.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
}
#endif

namespace video {

// ─────────────────────────────────────────────────────────────────────────────
// Construction / Destruction
// ─────────────────────────────────────────────────────────────────────────────

CaptureDeviceManager::CaptureDeviceManager(QObject* parent)
    : QObject(parent) {
    m_pollTimer.setTimerType(Qt::CoarseTimer);
    connect(&m_pollTimer, &QTimer::timeout, this, &CaptureDeviceManager::pollDevices);
}

CaptureDeviceManager::~CaptureDeviceManager() {
    shutdown();
}

// ─────────────────────────────────────────────────────────────────────────────
// Initialize / Shutdown
// ─────────────────────────────────────────────────────────────────────────────

bool CaptureDeviceManager::initialize() {
    if (m_initialized) return true;

#ifdef Q_OS_WIN
    // Initialize COM for DirectShow
    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (SUCCEEDED(hr) || hr == RPC_E_CHANGED_MODE) {
        m_comInitialized = (hr != RPC_E_CHANGED_MODE);
        // RPC_E_CHANGED_MODE means COM is already initialized (Qt does this)
    } else {
        core::Logger::warn("CaptureDeviceManager: COM initialization failed");
    }
#endif

#ifdef HAVE_FFMPEG
    // Register all devices (dshow, v4l2, etc.)
    avdevice_register_all();
#endif

    // Do initial scan
    enumerateDirectShow();

    // Start hot-plug polling
    m_pollTimer.setInterval(m_pollIntervalMs);
    m_pollTimer.start();

    m_initialized = true;

    core::Logger::info(QStringLiteral("CaptureDeviceManager: initialized, %1 device(s) found")
        .arg(m_devices.size()));

    return true;
}

void CaptureDeviceManager::shutdown() {
    if (!m_initialized) return;

    m_pollTimer.stop();

#ifdef Q_OS_WIN
    if (m_comInitialized) {
        CoUninitialize();
        m_comInitialized = false;
    }
#endif

    m_devices.clear();
    m_initialized = false;

    core::Logger::info("CaptureDeviceManager: shutdown");
}

// ─────────────────────────────────────────────────────────────────────────────
// Device queries
// ─────────────────────────────────────────────────────────────────────────────

void CaptureDeviceManager::rescanDevices() {
    enumerateDirectShow();
}

QVector<CaptureDeviceInfo> CaptureDeviceManager::devices() const {
    QMutexLocker lock(&m_mutex);
    return m_devices;
}

QVector<CaptureDeviceInfo> CaptureDeviceManager::connectedDevices() const {
    QMutexLocker lock(&m_mutex);
    QVector<CaptureDeviceInfo> result;
    for (const auto& d : m_devices) {
        if (d.connected) result.append(d);
    }
    return result;
}

CaptureDeviceInfo CaptureDeviceManager::deviceById(const QString& deviceId) const {
    QMutexLocker lock(&m_mutex);
    for (const auto& d : m_devices) {
        if (d.deviceId == deviceId) return d;
    }
    return {};
}

int CaptureDeviceManager::connectedCount() const {
    QMutexLocker lock(&m_mutex);
    int count = 0;
    for (const auto& d : m_devices) {
        if (d.connected) count++;
    }
    return count;
}

bool CaptureDeviceManager::isDeviceConnected(const QString& deviceId) const {
    QMutexLocker lock(&m_mutex);
    for (const auto& d : m_devices) {
        if (d.deviceId == deviceId) return d.connected;
    }
    return false;
}

QString CaptureDeviceManager::ffmpegDeviceName(const CaptureDeviceInfo& device) {
    // FFmpeg dshow uses: video="Device Name"
    // Use alternativeName if available (more reliable), otherwise displayName
    if (!device.alternativeName.isEmpty()) {
        return QStringLiteral("video=%1").arg(device.alternativeName);
    }
    return QStringLiteral("video=%1").arg(device.displayName);
}

QVector<CaptureDeviceInfo> CaptureDeviceManager::devicesByBrand(DeviceBrand brand) const {
    QMutexLocker lock(&m_mutex);
    QVector<CaptureDeviceInfo> result;
    for (const auto& d : m_devices) {
        if (d.connected && d.brand == brand) result.append(d);
    }
    return result;
}

CaptureDeviceProfile CaptureDeviceManager::profileForDevice(const CaptureDeviceInfo& device) {
    return DeviceProfileDatabase::instance().profileForDevice(device.displayName, device.deviceId);
}

void CaptureDeviceManager::classifyDevice(CaptureDeviceInfo& info) {
    auto& db = DeviceProfileDatabase::instance();
    info.brand    = db.detectBrand(info.displayName);
    info.category = db.detectCategory(info.displayName, info.brand);
}

void CaptureDeviceManager::setHotPlugPollInterval(int ms) {
    m_pollIntervalMs = qMax(500, ms);
    if (m_pollTimer.isActive()) {
        m_pollTimer.setInterval(m_pollIntervalMs);
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Hot-plug polling
// ─────────────────────────────────────────────────────────────────────────────

void CaptureDeviceManager::pollDevices() {
    enumerateDirectShow();
}

// ─────────────────────────────────────────────────────────────────────────────
// DirectShow enumeration (Windows)
// ─────────────────────────────────────────────────────────────────────────────

void CaptureDeviceManager::enumerateDirectShow() {
    QVector<CaptureDeviceInfo> freshDevices;

#ifdef Q_OS_WIN
    Microsoft::WRL::ComPtr<ICreateDevEnum> devEnum;
    HRESULT hr = CoCreateInstance(
        CLSID_SystemDeviceEnum, nullptr, CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(&devEnum));

    if (FAILED(hr) || !devEnum) {
        core::Logger::warn("CaptureDeviceManager: Cannot create device enumerator");
        return;
    }

    Microsoft::WRL::ComPtr<IEnumMoniker> enumMoniker;
    hr = devEnum->CreateClassEnumerator(CLSID_VideoInputDeviceCategory, &enumMoniker, 0);

    if (hr == S_OK && enumMoniker) {
        Microsoft::WRL::ComPtr<IMoniker> moniker;
        while (enumMoniker->Next(1, &moniker, nullptr) == S_OK) {
            CaptureDeviceInfo info;
            info.connected = true;

            // Get friendly name via property bag
            Microsoft::WRL::ComPtr<IPropertyBag> propBag;
#pragma warning(suppress: 6387)  // COM BindToStorage: nullptr bind context is valid
            hr = moniker->BindToStorage(nullptr, nullptr, IID_PPV_ARGS(&propBag));
            if (SUCCEEDED(hr) && propBag.Get() != nullptr) {
                VARIANT var;
                VariantInit(&var);

                // FriendlyName
                hr = propBag->Read(L"FriendlyName", &var, nullptr);
                if (SUCCEEDED(hr)) {
                    info.displayName = QString::fromWCharArray(var.bstrVal);
                    VariantClear(&var);
                }

                // DevicePath (unique ID)
                VariantInit(&var);
                hr = propBag->Read(L"DevicePath", &var, nullptr);
                if (SUCCEEDED(hr)) {
                    info.deviceId = QString::fromWCharArray(var.bstrVal);
                    info.alternativeName = info.displayName; // FFmpeg uses friendly name
                    info.interfaceType = detectInterfaceType(info.deviceId);
                    VariantClear(&var);
                } else {
                    // No DevicePath — use display name as ID
                    info.deviceId = info.displayName;
                    info.interfaceType = QStringLiteral("Unknown");
                }

                propBag.Reset();
            }

            moniker.Reset();

            if (!info.displayName.isEmpty()) {
                classifyDevice(info);
                freshDevices.append(std::move(info));
            }
        }
    }

#else
    // On Linux, would use V4L2 enumeration. For now, empty.
    Q_UNUSED(freshDevices);
#endif

    // Merge with existing list (detect connect/disconnect)
    mergeDeviceList(freshDevices);
}

// ─────────────────────────────────────────────────────────────────────────────
// Merge logic (hot-plug detection)
// ─────────────────────────────────────────────────────────────────────────────

void CaptureDeviceManager::mergeDeviceList(const QVector<CaptureDeviceInfo>& freshDevices) {
    // Collect signal data under lock, emit after releasing to avoid
    // iterator invalidation from re-entrant slot calls.
    QVector<QPair<QString, QString>> connectedDevices;
    QVector<QPair<QString, QString>> disconnectedDevices;
    bool changed = false;

    {
        QMutexLocker lock(&m_mutex);

        // Step 1: Mark all existing as disconnected
        for (auto& d : m_devices) {
            if (d.connected) {
                // Check if still in fresh list
                bool found = false;
                for (const auto& fresh : freshDevices) {
                    if (fresh.deviceId == d.deviceId) {
                        found = true;
                        break;
                    }
                }
                if (!found) {
                    d.connected = false;
                    changed = true;
                    core::Logger::info(QStringLiteral("CaptureDeviceManager: device disconnected — '%1'")
                        .arg(d.displayName));
                    disconnectedDevices.append({d.deviceId, d.displayName});
                }
            }
        }

        // Step 2: Add new devices or reconnect existing ones
        for (const auto& fresh : freshDevices) {
            bool found = false;
            for (auto& existing : m_devices) {
                if (existing.deviceId == fresh.deviceId) {
                    found = true;
                    if (!existing.connected) {
                        existing.connected = true;
                        existing.formats = fresh.formats; // Update capabilities
                        changed = true;
                        core::Logger::info(QStringLiteral("CaptureDeviceManager: device reconnected — '%1'")
                            .arg(existing.displayName));
                        connectedDevices.append({existing.deviceId, existing.displayName});
                    }
                    break;
                }
            }

            if (!found) {
                m_devices.append(fresh);
                changed = true;
                core::Logger::info(QStringLiteral("CaptureDeviceManager: new device — '%1' [%2]")
                    .arg(fresh.displayName, fresh.interfaceType));
                connectedDevices.append({fresh.deviceId, fresh.displayName});
            }
        }
    } // release lock before emitting signals

    // Emit all deferred signals
    for (const auto& dev : disconnectedDevices) {
        emit deviceDisconnected(dev.first, dev.second);
    }
    for (const auto& dev : connectedDevices) {
        emit deviceConnected(dev.first, dev.second);
    }

    if (changed) {
        emit devicesChanged();
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Interface type detection
// ─────────────────────────────────────────────────────────────────────────────

QString CaptureDeviceManager::detectInterfaceType(const QString& devicePath) const {
    QString lower = devicePath.toLower();

    if (lower.contains(QStringLiteral("usb")) ||
        lower.contains(QStringLiteral("vid_")) ||  // USB vendor ID prefix
        lower.contains(QStringLiteral("\\usb#"))) {
        return QStringLiteral("USB");
    }

    if (lower.contains(QStringLiteral("pci")) ||
        lower.contains(QStringLiteral("\\pci#")) ||
        lower.contains(QStringLiteral("decklink")) ||
        lower.contains(QStringLiteral("aja")) ||
        lower.contains(QStringLiteral("blackmagic"))) {
        return QStringLiteral("PCIe");
    }

    return QStringLiteral("Unknown");
}

} // namespace video
