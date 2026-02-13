// ═══════════════════════════════════════════════════════════════════════════════
//  XKeysProvider — P.I. Engineering X-Keys HID controller support
// ═══════════════════════════════════════════════════════════════════════════════

#include "core/xkeys_provider.h"
#include "core/hid_controller_manager.h"

#include <QDebug>

#ifdef Q_OS_WIN
#  include <windows.h>
#  include <hidsdi.h>
#endif

namespace core {

// ═══════════════════════════════════════════════════════════════════════════════
//  Construction / Destruction
// ═══════════════════════════════════════════════════════════════════════════════

XKeysProvider::XKeysProvider(QObject* parent)
    : QObject(parent)
{
    qDebug() << "[XKeysProvider] Created";
}

XKeysProvider::~XKeysProvider()
{
    shutdown();
}

void XKeysProvider::shutdown()
{
    QMutexLocker lock(&m_mutex);
    for (auto& dev : m_devices)
        closeDevice(*dev);
    m_devices.clear();
    qDebug() << "[XKeysProvider] Shut down";
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Device lifecycle
// ═══════════════════════════════════════════════════════════════════════════════

void XKeysProvider::onDeviceConnected(const HIDDeviceInfo& info)
{
    QMutexLocker lock(&m_mutex);

    for (const auto& d : m_devices) {
        if (d->path == info.path)
            return;
    }

    auto dev = std::make_unique<XKeysDevice>();
    dev->type   = info.type;
    dev->path   = info.path;
    dev->serial = info.serialNumber;
    dev->model  = modelForType(info.type);
    dev->buttonStates.resize(static_cast<size_t>(dev->model.keyCount), false);

    if (openDevice(*dev)) {
        qDebug() << "[XKeysProvider] Opened:" << info.displayName;
        const QString serial = dev->serial;
        m_devices.push_back(std::move(dev));
        lock.unlock();
        emit deviceReady(serial);
    } else {
        qWarning() << "[XKeysProvider] Failed to open:" << info.displayName;
    }
}

void XKeysProvider::onDeviceDisconnected(const HIDDeviceInfo& info)
{
    QMutexLocker lock(&m_mutex);
    for (auto it = m_devices.begin(); it != m_devices.end(); ++it) {
        if ((*it)->path == info.path) {
            closeDevice(**it);
            m_devices.erase(it);
            qDebug() << "[XKeysProvider] Disconnected:" << info.displayName;
            return;
        }
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  HID communication
// ═══════════════════════════════════════════════════════════════════════════════

bool XKeysProvider::openDevice(XKeysDevice& dev)
{
#ifdef Q_OS_WIN
    dev.hDevice = CreateFileW(
        reinterpret_cast<LPCWSTR>(dev.path.utf16()),
        GENERIC_READ | GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);

    if (dev.hDevice == INVALID_HANDLE_VALUE) {
        dev.hDevice = nullptr;
        return false;
    }

    startReading(dev);
    return true;
#else
    Q_UNUSED(dev);
    return false;
#endif
}

void XKeysProvider::closeDevice(XKeysDevice& dev)
{
    dev.reading.store(false);
    if (dev.readThread) {
        dev.readThread->quit();
        dev.readThread->wait(1000);
        delete dev.readThread;
        dev.readThread = nullptr;
    }

#ifdef Q_OS_WIN
    if (dev.hDevice && dev.hDevice != INVALID_HANDLE_VALUE) {
        CloseHandle(dev.hDevice);
        dev.hDevice = nullptr;
    }
#endif
}

void XKeysProvider::startReading(XKeysDevice& dev)
{
    const int idx = static_cast<int>(m_devices.size());
    dev.reading.store(true);

    dev.readThread = QThread::create([this, idx]() {
        readLoop(idx);
    });
    dev.readThread->setObjectName(QStringLiteral("XKeys-Read-%1").arg(idx));
    dev.readThread->start();
}

void XKeysProvider::readLoop(int deviceIndex)
{
#ifdef Q_OS_WIN
    QMutexLocker lock(&m_mutex);
    if (deviceIndex < 0 || deviceIndex >= static_cast<int>(m_devices.size()))
        return;
    auto& dev = *m_devices[static_cast<size_t>(deviceIndex)];
    HANDLE hDev = dev.hDevice;
    const int keyCount = dev.model.keyCount;
    const HIDDeviceType devType = dev.type;
    lock.unlock();

    if (!hDev) return;

    constexpr DWORD BUF_SIZE = 256;
    auto buf = std::make_unique<uint8_t[]>(BUF_SIZE);

    OVERLAPPED ovl = {};
    ovl.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!ovl.hEvent) return;

    while (dev.reading.load()) {
        DWORD bytesRead = 0;
        ResetEvent(ovl.hEvent);

        BOOL ok = ReadFile(hDev, buf.get(), BUF_SIZE, &bytesRead, &ovl);
        if (!ok && GetLastError() == ERROR_IO_PENDING) {
            DWORD wait = WaitForSingleObject(ovl.hEvent, 100);
            if (wait == WAIT_TIMEOUT) continue;
            if (wait != WAIT_OBJECT_0) break;
            if (!GetOverlappedResult(hDev, &ovl, &bytesRead, FALSE))
                break;
        } else if (!ok) {
            break;
        }

        if (bytesRead < 4) continue;

        // X-Keys input report format:
        // Byte 0: Report ID
        // Byte 1: Unit ID
        // Bytes 2+: button bitmap (each bit = one key, 1 = pressed)
        QMutexLocker lk(&m_mutex);
        if (deviceIndex >= static_cast<int>(m_devices.size())) break;
        auto& d = *m_devices[static_cast<size_t>(deviceIndex)];

        for (int i = 0; i < keyCount; ++i) {
            const int byteIdx = 2 + (i / 8);
            const int bitIdx  = i % 8;
            if (byteIdx >= static_cast<int>(bytesRead)) break;

            const bool pressed = (buf[static_cast<size_t>(byteIdx)] >> bitIdx) & 1;
            const bool wasPressed = d.buttonStates[static_cast<size_t>(i)];

            if (pressed != wasPressed) {
                d.buttonStates[static_cast<size_t>(i)] = pressed;
                lk.unlock();

                HIDControlEvent evt;
                evt.deviceType  = devType;
                evt.buttonIndex = i;
                evt.pressed     = pressed;
                emit controlEvent(evt);

                lk.relock();
                if (deviceIndex >= static_cast<int>(m_devices.size())) goto done;
            }
        }
    }
done:
    CloseHandle(ovl.hEvent);
#else
    Q_UNUSED(deviceIndex);
#endif
}

// ═══════════════════════════════════════════════════════════════════════════════
//  LED control
// ═══════════════════════════════════════════════════════════════════════════════

bool XKeysProvider::sendOutputReport(XKeysDevice& dev, const uint8_t* data, int size)
{
#ifdef Q_OS_WIN
    if (!dev.hDevice) return false;
    DWORD written = 0;
    OVERLAPPED ovlW = {};
    ovlW.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    BOOL ok = WriteFile(dev.hDevice, data, static_cast<DWORD>(size),
                        &written, &ovlW);
    if (!ok && GetLastError() == ERROR_IO_PENDING)
        ok = GetOverlappedResult(dev.hDevice, &ovlW, &written, TRUE);
    if (ovlW.hEvent) CloseHandle(ovlW.hEvent);
    return ok != FALSE;
#else
    Q_UNUSED(dev);
    Q_UNUSED(data);
    Q_UNUSED(size);
    return false;
#endif
}

bool XKeysProvider::setBlueBacklight(int deviceIndex, int keyIndex, bool on)
{
    QMutexLocker lock(&m_mutex);
    if (deviceIndex < 0 || deviceIndex >= static_cast<int>(m_devices.size()))
        return false;
    auto& dev = *m_devices[static_cast<size_t>(deviceIndex)];
    if (keyIndex < 0 || keyIndex >= dev.model.keyCount) return false;

    // X-Keys LED output report: set individual backlight
    uint8_t report[36] = {};
    report[0] = 0x00;  // Report ID
    report[1] = 0xB5;  // Set LED command
    report[2] = static_cast<uint8_t>(keyIndex);
    report[3] = on ? 0x01 : 0x00;  // Blue LED: on/off
    return sendOutputReport(dev, report, sizeof(report));
}

bool XKeysProvider::setRedBacklight(int deviceIndex, int keyIndex, bool on)
{
    QMutexLocker lock(&m_mutex);
    if (deviceIndex < 0 || deviceIndex >= static_cast<int>(m_devices.size()))
        return false;
    auto& dev = *m_devices[static_cast<size_t>(deviceIndex)];
    if (keyIndex < 0 || keyIndex >= dev.model.keyCount) return false;

    uint8_t report[36] = {};
    report[0] = 0x00;
    report[1] = 0xB6;  // Set red LED command
    report[2] = static_cast<uint8_t>(keyIndex);
    report[3] = on ? 0x01 : 0x00;
    return sendOutputReport(dev, report, sizeof(report));
}

bool XKeysProvider::setAllBlueLEDs(int deviceIndex, bool on)
{
    QMutexLocker lock(&m_mutex);
    if (deviceIndex < 0 || deviceIndex >= static_cast<int>(m_devices.size()))
        return false;
    auto& dev = *m_devices[static_cast<size_t>(deviceIndex)];

    uint8_t report[36] = {};
    report[0] = 0x00;
    report[1] = 0xB5;
    report[2] = 0xFF;  // All keys
    report[3] = on ? 0x01 : 0x00;
    return sendOutputReport(dev, report, sizeof(report));
}

bool XKeysProvider::setAllRedLEDs(int deviceIndex, bool on)
{
    QMutexLocker lock(&m_mutex);
    if (deviceIndex < 0 || deviceIndex >= static_cast<int>(m_devices.size()))
        return false;
    auto& dev = *m_devices[static_cast<size_t>(deviceIndex)];

    uint8_t report[36] = {};
    report[0] = 0x00;
    report[1] = 0xB6;
    report[2] = 0xFF;
    report[3] = on ? 0x01 : 0x00;
    return sendOutputReport(dev, report, sizeof(report));
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Status
// ═══════════════════════════════════════════════════════════════════════════════

int XKeysProvider::deviceCount() const
{
    QMutexLocker lock(&m_mutex);
    return static_cast<int>(m_devices.size());
}

bool XKeysProvider::hasDevices() const
{
    QMutexLocker lock(&m_mutex);
    return !m_devices.empty();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Model database
// ═══════════════════════════════════════════════════════════════════════════════

XKeysModelInfo XKeysProvider::modelForType(HIDDeviceType type)
{
    XKeysModelInfo info;
    switch (type) {
    case HIDDeviceType::XKeys24:
        info.keyCount = 24; info.keyColumns = 6; info.keyRows = 4;
        break;
    case HIDDeviceType::XKeys60:
        info.keyCount = 60; info.keyColumns = 10; info.keyRows = 6;
        break;
    default:
        break;
    }
    return info;
}

} // namespace core
