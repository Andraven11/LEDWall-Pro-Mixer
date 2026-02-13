// ═══════════════════════════════════════════════════════════════════════════════
//  StreamDeckProvider — Elgato Stream Deck USB HID communication
// ═══════════════════════════════════════════════════════════════════════════════

#include "core/stream_deck_provider.h"
#include "core/hid_controller_manager.h"

#include <QBuffer>
#include <QDebug>

#ifdef Q_OS_WIN
#  include <windows.h>
#  include <hidsdi.h>
#endif

namespace core {

// ═══════════════════════════════════════════════════════════════════════════════
//  Construction / Destruction
// ═══════════════════════════════════════════════════════════════════════════════

StreamDeckProvider::StreamDeckProvider(QObject* parent)
    : QObject(parent)
{
    qDebug() << "[StreamDeckProvider] Created";
}

StreamDeckProvider::~StreamDeckProvider()
{
    shutdown();
}

void StreamDeckProvider::shutdown()
{
    QMutexLocker lock(&m_mutex);
    for (auto& dev : m_devices)
        closeDevice(*dev);
    m_devices.clear();
    qDebug() << "[StreamDeckProvider] Shut down";
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Device lifecycle
// ═══════════════════════════════════════════════════════════════════════════════

void StreamDeckProvider::onDeviceConnected(const HIDDeviceInfo& info)
{
    QMutexLocker lock(&m_mutex);

    // Check if already tracked
    for (const auto& d : m_devices) {
        if (d->path == info.path)
            return;
    }

    auto dev = std::make_unique<StreamDeckDevice>();
    dev->type   = info.type;
    dev->path   = info.path;
    dev->serial = info.serialNumber;
    dev->model  = modelForType(info.type);
    dev->buttonStates.resize(static_cast<size_t>(dev->model.keyCount), false);

    if (openDevice(*dev)) {
        qDebug() << "[StreamDeckProvider] Opened:" << info.displayName
                 << "serial:" << info.serialNumber;
        const QString serial = dev->serial;
        m_devices.push_back(std::move(dev));
        lock.unlock();
        emit deviceReady(serial);
    } else {
        qWarning() << "[StreamDeckProvider] Failed to open:" << info.displayName;
    }
}

void StreamDeckProvider::onDeviceDisconnected(const HIDDeviceInfo& info)
{
    QMutexLocker lock(&m_mutex);
    for (auto it = m_devices.begin(); it != m_devices.end(); ++it) {
        if ((*it)->path == info.path) {
            closeDevice(**it);
            m_devices.erase(it);
            qDebug() << "[StreamDeckProvider] Disconnected:" << info.displayName;
            return;
        }
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  HID communication
// ═══════════════════════════════════════════════════════════════════════════════

bool StreamDeckProvider::openDevice(StreamDeckDevice& dev)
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

    // Start background read thread
    startReading(dev);
    return true;
#else
    Q_UNUSED(dev);
    return false;
#endif
}

void StreamDeckProvider::closeDevice(StreamDeckDevice& dev)
{
    // Stop reading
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

void StreamDeckProvider::startReading(StreamDeckDevice& dev)
{
    const int idx = static_cast<int>(m_devices.size()); // index will be after push_back
    dev.reading.store(true);

    dev.readThread = QThread::create([this, idx]() {
        readLoop(idx);
    });
    dev.readThread->setObjectName(QStringLiteral("StreamDeck-Read-%1").arg(idx));
    dev.readThread->start();
}

void StreamDeckProvider::readLoop(int deviceIndex)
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

    // Allocate read buffer (input report)
    constexpr DWORD BUF_SIZE = 512;
    auto buf = std::make_unique<uint8_t[]>(BUF_SIZE);

    OVERLAPPED ovl = {};
    ovl.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!ovl.hEvent) return;

    while (dev.reading.load()) {
        DWORD bytesRead = 0;
        ResetEvent(ovl.hEvent);

        BOOL ok = ReadFile(hDev, buf.get(), BUF_SIZE, &bytesRead, &ovl);
        if (!ok && GetLastError() == ERROR_IO_PENDING) {
            // Wait up to 100ms for data
            DWORD wait = WaitForSingleObject(ovl.hEvent, 100);
            if (wait == WAIT_TIMEOUT) continue;
            if (wait != WAIT_OBJECT_0) break;
            if (!GetOverlappedResult(hDev, &ovl, &bytesRead, FALSE))
                break;
        } else if (!ok) {
            break;
        }

        if (bytesRead < 2) continue;

        // Parse button states from input report
        // Stream Deck input report: byte 0 = report ID, bytes 1..N = button states
        // (1 = pressed, 0 = released)
        QMutexLocker lk(&m_mutex);
        if (deviceIndex >= static_cast<int>(m_devices.size())) break;
        auto& d = *m_devices[static_cast<size_t>(deviceIndex)];

        for (int i = 0; i < keyCount && (i + 1) < static_cast<int>(bytesRead); ++i) {
            const bool pressed = (buf[static_cast<size_t>(i + 1)] != 0);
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
//  Button rendering
// ═══════════════════════════════════════════════════════════════════════════════

bool StreamDeckProvider::renderButtonImage(int deviceIndex, int buttonIndex,
                                            const QImage& image)
{
#ifdef Q_OS_WIN
    QMutexLocker lock(&m_mutex);
    if (deviceIndex < 0 || deviceIndex >= static_cast<int>(m_devices.size()))
        return false;

    auto& dev = *m_devices[static_cast<size_t>(deviceIndex)];
    if (!dev.hDevice || buttonIndex < 0 || buttonIndex >= dev.model.keyCount)
        return false;

    const QByteArray payload = imageToPayload(image, dev.model);
    if (payload.isEmpty()) return false;

    // Build output report with button image data
    // Header: report ID + page + button index + is_last + padding
    constexpr int HEADER_SIZE = 16;
    constexpr int PAGE_SIZE = 1024;

    int offset = 0;
    int pageNum = 0;
    while (offset < payload.size()) {
        const int remaining = payload.size() - offset;
        const int chunkSize = qMin(remaining, PAGE_SIZE - HEADER_SIZE);
        const bool isLast   = (offset + chunkSize >= payload.size());

        QByteArray report(PAGE_SIZE, '\0');
        // Report header (varies by model, simplified)
        report[0] = 0x02;  // Report ID
        report[1] = 0x07;  // Command: set key image
        report[2] = static_cast<char>(buttonIndex);
        report[3] = static_cast<char>(isLast ? 1 : 0);
        report[4] = static_cast<char>(chunkSize & 0xFF);
        report[5] = static_cast<char>((chunkSize >> 8) & 0xFF);
        report[6] = static_cast<char>(pageNum & 0xFF);
        report[7] = static_cast<char>((pageNum >> 8) & 0xFF);

        memcpy(report.data() + HEADER_SIZE,
               payload.constData() + offset, static_cast<size_t>(chunkSize));

        DWORD written = 0;
        OVERLAPPED ovlW = {};
        ovlW.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        BOOL ok = WriteFile(dev.hDevice, report.constData(),
                            static_cast<DWORD>(report.size()), &written, &ovlW);
        if (!ok && GetLastError() == ERROR_IO_PENDING)
            ok = GetOverlappedResult(dev.hDevice, &ovlW, &written, TRUE);
        if (ovlW.hEvent) CloseHandle(ovlW.hEvent);
        if (!ok) return false;

        offset += chunkSize;
        ++pageNum;
    }
    return true;
#else
    Q_UNUSED(deviceIndex);
    Q_UNUSED(buttonIndex);
    Q_UNUSED(image);
    return false;
#endif
}

bool StreamDeckProvider::clearAllButtons(int deviceIndex)
{
    QMutexLocker lock(&m_mutex);
    if (deviceIndex < 0 || deviceIndex >= static_cast<int>(m_devices.size()))
        return false;

    const auto& model = m_devices[static_cast<size_t>(deviceIndex)]->model;
    const int keys = model.keyCount;
    const int iconSz = model.iconSize;
    lock.unlock();

    QImage black(iconSz, iconSz, QImage::Format_RGB888);
    black.fill(Qt::black);

    for (int i = 0; i < keys; ++i) {
        if (!renderButtonImage(deviceIndex, i, black))
            return false;
    }
    return true;
}

bool StreamDeckProvider::setBrightness(int deviceIndex, int percent)
{
#ifdef Q_OS_WIN
    QMutexLocker lock(&m_mutex);
    if (deviceIndex < 0 || deviceIndex >= static_cast<int>(m_devices.size()))
        return false;

    auto& dev = *m_devices[static_cast<size_t>(deviceIndex)];
    if (!dev.hDevice) return false;

    const uint8_t brightness = static_cast<uint8_t>(qBound(0, percent, 100));

    // Send brightness feature report
    uint8_t report[32] = {};
    report[0] = 0x03;  // Feature report ID
    report[1] = 0x08;  // Brightness command
    report[2] = brightness;

    DWORD written = 0;
    OVERLAPPED ovlW = {};
    ovlW.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    BOOL ok = WriteFile(dev.hDevice, report, sizeof(report), &written, &ovlW);
    if (!ok && GetLastError() == ERROR_IO_PENDING)
        ok = GetOverlappedResult(dev.hDevice, &ovlW, &written, TRUE);
    if (ovlW.hEvent) CloseHandle(ovlW.hEvent);
    return ok != FALSE;
#else
    Q_UNUSED(deviceIndex);
    Q_UNUSED(percent);
    return false;
#endif
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Status
// ═══════════════════════════════════════════════════════════════════════════════

int StreamDeckProvider::deviceCount() const
{
    QMutexLocker lock(&m_mutex);
    return static_cast<int>(m_devices.size());
}

bool StreamDeckProvider::hasDevices() const
{
    QMutexLocker lock(&m_mutex);
    return !m_devices.empty();
}

StreamDeckModelInfo StreamDeckProvider::modelInfo(int deviceIndex) const
{
    QMutexLocker lock(&m_mutex);
    if (deviceIndex < 0 || deviceIndex >= static_cast<int>(m_devices.size()))
        return {};
    return m_devices[static_cast<size_t>(deviceIndex)]->model;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Image conversion
// ═══════════════════════════════════════════════════════════════════════════════

QByteArray StreamDeckProvider::imageToPayload(const QImage& image,
                                               const StreamDeckModelInfo& model) const
{
    if (model.usesJPEG)
        return imageToJPEG(image, model.iconSize);
    else
        return imageToBMP(image, model.iconSize);
}

QByteArray StreamDeckProvider::imageToBMP(const QImage& image, int size) const
{
    // Scale and convert to BGR format (Stream Deck expects mirrored BMP)
    QImage scaled = image.scaled(size, size, Qt::IgnoreAspectRatio,
                                 Qt::SmoothTransformation)
                        .mirrored(true, true)
                        .convertToFormat(QImage::Format_RGB888);

    // Convert RGB to BGR
    for (int y = 0; y < scaled.height(); ++y) {
        uint8_t* line = scaled.scanLine(y);
        for (int x = 0; x < scaled.width(); ++x) {
            std::swap(line[x * 3], line[x * 3 + 2]);
        }
    }

    // Build BMP file
    const int dataSize = size * size * 3;
    const int fileSize = 54 + dataSize;  // BMP header + pixel data

    QByteArray bmp;
    bmp.reserve(fileSize);
    QBuffer buf(&bmp);
    buf.open(QIODevice::WriteOnly);

    // BMP header (14 bytes)
    buf.write("BM", 2);
    uint32_t val = static_cast<uint32_t>(fileSize);
    buf.write(reinterpret_cast<const char*>(&val), 4);
    val = 0;
    buf.write(reinterpret_cast<const char*>(&val), 4); // reserved
    val = 54;
    buf.write(reinterpret_cast<const char*>(&val), 4); // pixel data offset

    // DIB header (40 bytes — BITMAPINFOHEADER)
    val = 40;
    buf.write(reinterpret_cast<const char*>(&val), 4); // header size
    int32_t dim = static_cast<int32_t>(size);
    buf.write(reinterpret_cast<const char*>(&dim), 4); // width
    buf.write(reinterpret_cast<const char*>(&dim), 4); // height
    uint16_t planes = 1;
    buf.write(reinterpret_cast<const char*>(&planes), 2);
    uint16_t bpp = 24;
    buf.write(reinterpret_cast<const char*>(&bpp), 2);
    val = 0;
    buf.write(reinterpret_cast<const char*>(&val), 4); // compression
    val = static_cast<uint32_t>(dataSize);
    buf.write(reinterpret_cast<const char*>(&val), 4); // image size
    int32_t ppm = 2835; // 72 DPI
    buf.write(reinterpret_cast<const char*>(&ppm), 4);
    buf.write(reinterpret_cast<const char*>(&ppm), 4);
    val = 0;
    buf.write(reinterpret_cast<const char*>(&val), 4); // colors
    buf.write(reinterpret_cast<const char*>(&val), 4); // important colors

    // Pixel data (BGR, bottom-up)
    buf.write(reinterpret_cast<const char*>(scaled.constBits()), dataSize);

    return bmp;
}

QByteArray StreamDeckProvider::imageToJPEG(const QImage& image, int size) const
{
    QImage scaled = image.scaled(size, size, Qt::IgnoreAspectRatio,
                                 Qt::SmoothTransformation)
                        .convertToFormat(QImage::Format_RGB888);

    QByteArray jpeg;
    QBuffer buf(&jpeg);
    buf.open(QIODevice::WriteOnly);
    scaled.save(&buf, "JPEG", 85);
    return jpeg;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Model database
// ═══════════════════════════════════════════════════════════════════════════════

StreamDeckModelInfo StreamDeckProvider::modelForType(HIDDeviceType type)
{
    StreamDeckModelInfo info;
    switch (type) {
    case HIDDeviceType::StreamDeckOriginal:
        info.keyCount = 15; info.keyColumns = 5; info.keyRows = 3;
        info.iconSize = 72; info.usesJPEG = false;
        break;
    case HIDDeviceType::StreamDeckMini:
        info.keyCount = 6; info.keyColumns = 3; info.keyRows = 2;
        info.iconSize = 80; info.usesJPEG = false;
        break;
    case HIDDeviceType::StreamDeckXL:
        info.keyCount = 32; info.keyColumns = 8; info.keyRows = 4;
        info.iconSize = 96; info.usesJPEG = true;
        break;
    case HIDDeviceType::StreamDeckMK2:
        info.keyCount = 15; info.keyColumns = 5; info.keyRows = 3;
        info.iconSize = 72; info.usesJPEG = true;
        break;
    case HIDDeviceType::StreamDeckPlus:
        info.keyCount = 8; info.keyColumns = 4; info.keyRows = 2;
        info.iconSize = 120; info.usesJPEG = true;
        info.encoderCount = 4; info.hasLCDStrip = true;
        break;
    default:
        break;
    }
    return info;
}

} // namespace core
