// ═══════════════════════════════════════════════════════════════════════════════
//  ShuttleProvider — Contour Design ShuttlePRO v2 HID support
// ═══════════════════════════════════════════════════════════════════════════════

#include "core/shuttle_provider.h"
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

ShuttleProvider::ShuttleProvider(QObject* parent)
    : QObject(parent)
{
    qDebug() << "[ShuttleProvider] Created";
}

ShuttleProvider::~ShuttleProvider()
{
    shutdown();
}

void ShuttleProvider::shutdown()
{
    QMutexLocker lock(&m_mutex);
    for (auto& dev : m_devices)
        closeDevice(*dev);
    m_devices.clear();
    qDebug() << "[ShuttleProvider] Shut down";
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Device lifecycle
// ═══════════════════════════════════════════════════════════════════════════════

void ShuttleProvider::onDeviceConnected(const HIDDeviceInfo& info)
{
    QMutexLocker lock(&m_mutex);

    for (const auto& d : m_devices) {
        if (d->path == info.path)
            return;
    }

    auto dev = std::make_unique<ShuttleDevice>();
    dev->path   = info.path;
    dev->serial = info.serialNumber;

    if (openDevice(*dev)) {
        qDebug() << "[ShuttleProvider] Opened: ShuttlePRO v2";
        const QString serial = dev->serial;
        m_devices.push_back(std::move(dev));
        lock.unlock();
        emit deviceReady(serial);
    } else {
        qWarning() << "[ShuttleProvider] Failed to open ShuttlePRO v2";
    }
}

void ShuttleProvider::onDeviceDisconnected(const HIDDeviceInfo& info)
{
    QMutexLocker lock(&m_mutex);
    for (auto it = m_devices.begin(); it != m_devices.end(); ++it) {
        if ((*it)->path == info.path) {
            closeDevice(**it);
            m_devices.erase(it);
            qDebug() << "[ShuttleProvider] Disconnected: ShuttlePRO v2";
            return;
        }
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  HID communication
// ═══════════════════════════════════════════════════════════════════════════════

bool ShuttleProvider::openDevice(ShuttleDevice& dev)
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

void ShuttleProvider::closeDevice(ShuttleDevice& dev)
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

void ShuttleProvider::startReading(ShuttleDevice& dev)
{
    const int idx = static_cast<int>(m_devices.size());
    dev.reading.store(true);

    dev.readThread = QThread::create([this, idx]() {
        readLoop(idx);
    });
    dev.readThread->setObjectName(QStringLiteral("Shuttle-Read-%1").arg(idx));
    dev.readThread->start();
}

void ShuttleProvider::readLoop(int deviceIndex)
{
#ifdef Q_OS_WIN
    QMutexLocker lock(&m_mutex);
    if (deviceIndex < 0 || deviceIndex >= static_cast<int>(m_devices.size()))
        return;
    auto& dev = *m_devices[static_cast<size_t>(deviceIndex)];
    HANDLE hDev = dev.hDevice;
    lock.unlock();

    if (!hDev) return;

    constexpr DWORD BUF_SIZE = 64;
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

        // ShuttlePRO v2 input report: at least 5 bytes
        if (bytesRead < 5) continue;

        // Parse report
        const uint16_t newButtons = static_cast<uint16_t>(
            buf[1] | (static_cast<uint16_t>(buf[2] & 0x7F) << 8));
        const int8_t newShuttle   = static_cast<int8_t>(buf[3]);
        const uint8_t newJog      = buf[4];

        QMutexLocker lk(&m_mutex);
        if (deviceIndex >= static_cast<int>(m_devices.size())) break;
        auto& d = *m_devices[static_cast<size_t>(deviceIndex)];

        // Check button changes
        const uint16_t changed = d.buttonState ^ newButtons;
        for (int i = 0; i < BUTTON_COUNT; ++i) {
            if (changed & (1u << i)) {
                const bool pressed = (newButtons & (1u << i)) != 0;
                lk.unlock();

                HIDControlEvent evt;
                evt.deviceType  = HIDDeviceType::ShuttlePROv2;
                evt.buttonIndex = i;
                evt.pressed     = pressed;
                emit controlEvent(evt);

                lk.relock();
                if (deviceIndex >= static_cast<int>(m_devices.size())) goto done;
            }
        }
        d.buttonState = newButtons;

        // Check shuttle ring change
        if (newShuttle != d.shuttlePos) {
            d.shuttlePos = newShuttle;
            lk.unlock();

            HIDControlEvent evt;
            evt.deviceType   = HIDDeviceType::ShuttlePROv2;
            evt.buttonIndex  = -1; // not a button
            evt.shuttleValue = static_cast<int>(newShuttle);
            emit controlEvent(evt);
            emit shuttleChanged(static_cast<int>(newShuttle));

            lk.relock();
            if (deviceIndex >= static_cast<int>(m_devices.size())) goto done;
        }

        // Check jog ring change
        if (newJog != d.jogPos) {
            // Calculate delta (handle wrapping)
            int delta = static_cast<int>(newJog) - static_cast<int>(d.jogPos);
            if (delta > 128) delta -= 256;
            if (delta < -128) delta += 256;
            d.jogPos = newJog;
            lk.unlock();

            HIDControlEvent evt;
            evt.deviceType  = HIDDeviceType::ShuttlePROv2;
            evt.buttonIndex = -2; // indicates jog
            evt.jogValue    = delta;
            emit controlEvent(evt);
            emit jogChanged(delta);

            lk.relock();
            if (deviceIndex >= static_cast<int>(m_devices.size())) goto done;
        }
    }
done:
    CloseHandle(ovl.hEvent);
#else
    Q_UNUSED(deviceIndex);
#endif
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Status
// ═══════════════════════════════════════════════════════════════════════════════

int ShuttleProvider::deviceCount() const
{
    QMutexLocker lock(&m_mutex);
    return static_cast<int>(m_devices.size());
}

bool ShuttleProvider::hasDevices() const
{
    QMutexLocker lock(&m_mutex);
    return !m_devices.empty();
}

} // namespace core
