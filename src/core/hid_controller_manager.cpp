// ═══════════════════════════════════════════════════════════════════════════════
//  HIDControllerManager — USB HID controller discovery, polling, and dispatch
// ═══════════════════════════════════════════════════════════════════════════════

#include "core/hid_controller_manager.h"
#include "core/stream_deck_provider.h"
#include "core/xkeys_provider.h"
#include "core/shuttle_provider.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QFile>
#include <QDebug>

#ifdef Q_OS_WIN
#  include <windows.h>
#  include <setupapi.h>
#  include <hidsdi.h>
#endif

namespace core {

// ═══════════════════════════════════════════════════════════════════════════════
//  Construction / Destruction
// ═══════════════════════════════════════════════════════════════════════════════

HIDControllerManager::HIDControllerManager(QObject* parent)
    : QObject(parent)
{
    qDebug() << "[HIDControllerManager] Created";
}

HIDControllerManager::~HIDControllerManager()
{
    shutdown();
    qDebug() << "[HIDControllerManager] Destroyed";
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Initialize / Shutdown
// ═══════════════════════════════════════════════════════════════════════════════

bool HIDControllerManager::initialize()
{
    if (m_initialized)
        return true;

    qDebug() << "[HIDControllerManager] Initializing...";

    // Create providers
    m_streamDeck = std::make_unique<StreamDeckProvider>(this);
    m_xKeys      = std::make_unique<XKeysProvider>(this);
    m_shuttle    = std::make_unique<ShuttleProvider>(this);

    // Connect provider signals
    connect(m_streamDeck.get(), &StreamDeckProvider::controlEvent,
            this, &HIDControllerManager::handleProviderEvent);
    connect(m_xKeys.get(), &XKeysProvider::controlEvent,
            this, &HIDControllerManager::handleProviderEvent);
    connect(m_shuttle.get(), &ShuttleProvider::controlEvent,
            this, &HIDControllerManager::handleProviderEvent);

    // Initial device scan
    enumerateDevices();

    // Start polling timer for hot-plug detection
    m_pollTimer = new QTimer(this);
    m_pollTimer->setInterval(POLL_INTERVAL_MS);
    connect(m_pollTimer, &QTimer::timeout, this, &HIDControllerManager::onPollTimer);
    m_pollTimer->start();

    m_initialized = true;
    emit statusChanged(QStringLiteral("HID Controller Manager initialized"));
    qDebug() << "[HIDControllerManager] Initialized —" << m_devices.size() << "device(s) found";
    return true;
}

void HIDControllerManager::shutdown()
{
    if (!m_initialized)
        return;

    qDebug() << "[HIDControllerManager] Shutting down...";

    // Stop polling
    if (m_pollTimer) {
        m_pollTimer->stop();
        m_pollTimer->deleteLater();
        m_pollTimer = nullptr;
    }

    // Shutdown providers
    if (m_streamDeck)
        m_streamDeck->shutdown();
    if (m_xKeys)
        m_xKeys->shutdown();
    if (m_shuttle)
        m_shuttle->shutdown();

    // Release providers
    m_streamDeck.reset();
    m_xKeys.reset();
    m_shuttle.reset();

    {
        QMutexLocker lock(&m_deviceMutex);
        m_devices.clear();
    }

    m_initialized = false;
    emit statusChanged(QStringLiteral("HID Controller Manager shut down"));
    qDebug() << "[HIDControllerManager] Shut down";
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Status
// ═══════════════════════════════════════════════════════════════════════════════

QString HIDControllerManager::statusSummary() const
{
    if (!m_initialized)
        return QStringLiteral("Not initialized");

    QMutexLocker lock(&m_deviceMutex);
    const int count = static_cast<int>(m_devices.size());
    if (count == 0)
        return QStringLiteral("No HID controllers detected");

    QStringList names;
    for (const auto& d : m_devices)
        names << d.displayName;
    return QStringLiteral("%1 controller(s): %2").arg(count).arg(names.join(", "));
}

QList<HIDDeviceInfo> HIDControllerManager::connectedDevices() const
{
    QMutexLocker lock(&m_deviceMutex);
    return m_devices;
}

int HIDControllerManager::connectedDeviceCount() const
{
    QMutexLocker lock(&m_deviceMutex);
    return static_cast<int>(m_devices.size());
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Action mapping
// ═══════════════════════════════════════════════════════════════════════════════

static QString mappingKey(HIDDeviceType device, int buttonIndex)
{
    return QStringLiteral("%1:%2")
        .arg(static_cast<int>(device))
        .arg(buttonIndex);
}

void HIDControllerManager::mapButtonToAction(HIDDeviceType device, int buttonIndex,
                                              const QString& actionId)
{
    QMutexLocker lock(&m_mappingMutex);
    const QString key = mappingKey(device, buttonIndex);
    if (actionId.isEmpty())
        m_actionMap.remove(key);
    else
        m_actionMap[key] = actionId;
}

QString HIDControllerManager::actionForButton(HIDDeviceType device,
                                               int buttonIndex) const
{
    QMutexLocker lock(&m_mappingMutex);
    return m_actionMap.value(mappingKey(device, buttonIndex));
}

bool HIDControllerManager::loadMappings(const QString& filePath)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning() << "[HIDControllerManager] Cannot open mapping file:" << filePath;
        return false;
    }

    QJsonParseError err;
    const auto doc = QJsonDocument::fromJson(file.readAll(), &err);
    if (err.error != QJsonParseError::NoError) {
        qWarning() << "[HIDControllerManager] JSON parse error:" << err.errorString();
        return false;
    }

    QMutexLocker lock(&m_mappingMutex);
    m_actionMap.clear();

    const auto obj = doc.object();
    const auto mappings = obj[QStringLiteral("mappings")].toArray();
    for (const auto& entry : mappings) {
        const auto m = entry.toObject();
        const int deviceType = m[QStringLiteral("device")].toInt();
        const int button     = m[QStringLiteral("button")].toInt();
        const QString action = m[QStringLiteral("action")].toString();
        m_actionMap[mappingKey(static_cast<HIDDeviceType>(deviceType), button)] = action;
    }

    qDebug() << "[HIDControllerManager] Loaded" << m_actionMap.size() << "mapping(s) from" << filePath;
    return true;
}

bool HIDControllerManager::saveMappings(const QString& filePath) const
{
    QMutexLocker lock(&m_mappingMutex);

    QJsonArray mappings;
    for (auto it = m_actionMap.cbegin(); it != m_actionMap.cend(); ++it) {
        const auto parts = it.key().split(':');
        if (parts.size() != 2) continue;

        QJsonObject entry;
        entry[QStringLiteral("device")] = parts[0].toInt();
        entry[QStringLiteral("button")] = parts[1].toInt();
        entry[QStringLiteral("action")] = it.value();
        mappings.append(entry);
    }

    QJsonObject root;
    root[QStringLiteral("version")]  = 1;
    root[QStringLiteral("mappings")] = mappings;

    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly)) {
        qWarning() << "[HIDControllerManager] Cannot write mapping file:" << filePath;
        return false;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    qDebug() << "[HIDControllerManager] Saved" << m_actionMap.size() << "mapping(s) to" << filePath;
    return true;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Polling & Detection
// ═══════════════════════════════════════════════════════════════════════════════

void HIDControllerManager::onPollTimer()
{
    enumerateDevices();
}

void HIDControllerManager::enumerateDevices()
{
#ifdef Q_OS_WIN
    // Use Windows SetupAPI + HID to enumerate USB HID devices
    GUID hidGuid;
    HidD_GetHidGuid(&hidGuid);

    HDEVINFO devInfo = SetupDiGetClassDevsW(&hidGuid, nullptr, nullptr,
                                             DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (devInfo == INVALID_HANDLE_VALUE)
        return;

    QList<HIDDeviceInfo> newDevices;

    SP_DEVICE_INTERFACE_DATA ifData;
    ifData.cbSize = sizeof(SP_DEVICE_INTERFACE_DATA);

    for (DWORD idx = 0;
         SetupDiEnumDeviceInterfaces(devInfo, nullptr, &hidGuid, idx, &ifData);
         ++idx)
    {
        // Get required buffer size
        DWORD requiredSize = 0;
        SetupDiGetDeviceInterfaceDetailW(devInfo, &ifData, nullptr, 0,
                                          &requiredSize, nullptr);
        if (requiredSize == 0) continue;

        // Allocate detail buffer
        auto detailBuf = std::make_unique<uint8_t[]>(requiredSize);
        auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(detailBuf.get());
        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);

        if (!SetupDiGetDeviceInterfaceDetailW(devInfo, &ifData, detail,
                                               requiredSize, nullptr, nullptr))
            continue;

        // Open device to query attributes
        HANDLE hDevice = CreateFileW(detail->DevicePath,
                                      0,  // no read/write needed for attributes
                                      FILE_SHARE_READ | FILE_SHARE_WRITE,
                                      nullptr, OPEN_EXISTING, 0, nullptr);
        if (hDevice == INVALID_HANDLE_VALUE) continue;

        HIDD_ATTRIBUTES attrs;
        attrs.Size = sizeof(HIDD_ATTRIBUTES);
        if (HidD_GetAttributes(hDevice, &attrs)) {
            HIDDeviceType dtype = classifyDevice(attrs.VendorID, attrs.ProductID);
            if (dtype != HIDDeviceType::Unknown) {
                HIDDeviceInfo info;
                info.type      = dtype;
                info.vendorId  = attrs.VendorID;
                info.productId = attrs.ProductID;
                info.displayName = deviceTypeName(dtype);
                info.path      = QString::fromWCharArray(detail->DevicePath);
                info.connected = true;

                // Try to get serial number
                wchar_t serial[256] = {};
                if (HidD_GetSerialNumberString(hDevice, serial, sizeof(serial)))
                    info.serialNumber = QString::fromWCharArray(serial);

                newDevices.append(info);
            }
        }
        CloseHandle(hDevice);
    }

    SetupDiDestroyDeviceInfoList(devInfo);

    // Compare with current device list — collect changes under lock,
    // then emit signals AFTER releasing the mutex to avoid deadlock
    // (slots may call connectedDevices() which also locks m_deviceMutex).
    QList<HIDDeviceInfo> connected;
    QList<HIDDeviceInfo> disconnected;
    bool changed = false;

    {
        QMutexLocker lock(&m_deviceMutex);

        // Find newly connected devices
        for (const auto& nd : newDevices) {
            bool found = false;
            for (const auto& od : m_devices) {
                if (od.path == nd.path) { found = true; break; }
            }
            if (!found)
                connected.append(nd);
        }

        // Find disconnected devices
        for (const auto& od : m_devices) {
            bool found = false;
            for (const auto& nd : newDevices) {
                if (od.path == nd.path) { found = true; break; }
            }
            if (!found)
                disconnected.append(od);
        }

        changed = !connected.isEmpty() || !disconnected.isEmpty();
        m_devices = newDevices;
    } // mutex released here

    // Notify providers and emit signals outside the lock
    for (const auto& nd : connected) {
        qDebug() << "[HIDControllerManager] Device connected:" << nd.displayName;
        switch (nd.type) {
        case HIDDeviceType::StreamDeckOriginal:
        case HIDDeviceType::StreamDeckMini:
        case HIDDeviceType::StreamDeckXL:
        case HIDDeviceType::StreamDeckMK2:
        case HIDDeviceType::StreamDeckPlus:
            if (m_streamDeck) m_streamDeck->onDeviceConnected(nd);
            break;
        case HIDDeviceType::XKeys24:
        case HIDDeviceType::XKeys60:
            if (m_xKeys) m_xKeys->onDeviceConnected(nd);
            break;
        case HIDDeviceType::ShuttlePROv2:
            if (m_shuttle) m_shuttle->onDeviceConnected(nd);
            break;
        default:
            break;
        }
        emit deviceConnected(nd);
    }

    for (const auto& od : disconnected) {
        qDebug() << "[HIDControllerManager] Device disconnected:" << od.displayName;
        switch (od.type) {
        case HIDDeviceType::StreamDeckOriginal:
        case HIDDeviceType::StreamDeckMini:
        case HIDDeviceType::StreamDeckXL:
        case HIDDeviceType::StreamDeckMK2:
        case HIDDeviceType::StreamDeckPlus:
            if (m_streamDeck) m_streamDeck->onDeviceDisconnected(od);
            break;
        case HIDDeviceType::XKeys24:
        case HIDDeviceType::XKeys60:
            if (m_xKeys) m_xKeys->onDeviceDisconnected(od);
            break;
        case HIDDeviceType::ShuttlePROv2:
            if (m_shuttle) m_shuttle->onDeviceDisconnected(od);
            break;
        default:
            break;
        }
        emit deviceDisconnected(od);
    }

    if (changed)
        emit devicesChanged();

#else
    // Non-Windows stub — no HID support yet
#endif
}

HIDDeviceType HIDControllerManager::classifyDevice(uint16_t vid, uint16_t pid) const
{
    // Elgato Stream Deck
    if (vid == hid::VID_ELGATO) {
        switch (pid) {
        case hid::PID_STREAMDECK_ORIGINAL: return HIDDeviceType::StreamDeckOriginal;
        case hid::PID_STREAMDECK_MINI:     return HIDDeviceType::StreamDeckMini;
        case hid::PID_STREAMDECK_XL:       return HIDDeviceType::StreamDeckXL;
        case hid::PID_STREAMDECK_MK2:      return HIDDeviceType::StreamDeckMK2;
        case hid::PID_STREAMDECK_PLUS:     return HIDDeviceType::StreamDeckPlus;
        default: break;
        }
    }

    // P.I. Engineering X-Keys
    if (vid == hid::VID_PI_ENGINEERING) {
        switch (pid) {
        case hid::PID_XKEYS_24: return HIDDeviceType::XKeys24;
        case hid::PID_XKEYS_60: return HIDDeviceType::XKeys60;
        default: break;
        }
    }

    // Contour Design Shuttle
    if (vid == hid::VID_CONTOUR) {
        if (pid == hid::PID_SHUTTLEPRO_V2) return HIDDeviceType::ShuttlePROv2;
    }

    return HIDDeviceType::Unknown;
}

QString HIDControllerManager::deviceTypeName(HIDDeviceType type) const
{
    switch (type) {
    case HIDDeviceType::StreamDeckOriginal: return QStringLiteral("Stream Deck Original");
    case HIDDeviceType::StreamDeckMini:     return QStringLiteral("Stream Deck Mini");
    case HIDDeviceType::StreamDeckXL:       return QStringLiteral("Stream Deck XL");
    case HIDDeviceType::StreamDeckMK2:      return QStringLiteral("Stream Deck MK.2");
    case HIDDeviceType::StreamDeckPlus:     return QStringLiteral("Stream Deck +");
    case HIDDeviceType::XKeys24:            return QStringLiteral("X-Keys XK-24");
    case HIDDeviceType::XKeys60:            return QStringLiteral("X-Keys XK-60");
    case HIDDeviceType::ShuttlePROv2:       return QStringLiteral("ShuttlePRO v2");
    case HIDDeviceType::Unknown:            return QStringLiteral("Unknown");
    }
    return QStringLiteral("Unknown");
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Event routing
// ═══════════════════════════════════════════════════════════════════════════════

void HIDControllerManager::handleProviderEvent(const HIDControlEvent& event)
{
    emit controlEvent(event);
    dispatchAction(event);
}

void HIDControllerManager::dispatchAction(const HIDControlEvent& event)
{
    if (!event.pressed && event.jogValue == 0 && event.shuttleValue == 0
        && event.encoderDelta == 0)
        return;  // Only dispatch on press / jog / shuttle / encoder

    QMutexLocker lock(&m_mappingMutex);
    const QString key = mappingKey(event.deviceType, event.buttonIndex);
    const QString action = m_actionMap.value(key);
    lock.unlock();

    if (!action.isEmpty()) {
        int value = event.pressed ? 127 : 0;
        if (event.jogValue != 0) value = event.jogValue;
        if (event.shuttleValue != 0) value = event.shuttleValue;
        if (event.encoderDelta != 0) value = event.encoderDelta;
        emit actionTriggered(action, value);
    }
}

} // namespace core
