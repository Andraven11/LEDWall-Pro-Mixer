#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  ShuttleProvider — Contour Design ShuttlePRO v2 HID support
//
//  Supports the Contour ShuttlePRO v2 (VID 0x0B33, PID 0x0030):
//  - Jog ring: optical encoder for scrubbing / T-Bar control
//  - Shuttle ring: spring-loaded positions (-7 to +7) for speed control
//  - 15 programmable buttons
//
//  The device sends 5-byte input reports:
//  Byte 0: Report ID (0x00)
//  Byte 1: Button bitmap (lower 8 buttons)
//  Byte 2: Button bitmap (upper 7 buttons)
//  Byte 3: Shuttle position (signed: -7 to +7)
//  Byte 4: Jog position (unsigned, wrapping 0–255)
// ═══════════════════════════════════════════════════════════════════════════════

#include <QObject>
#include <QMutex>
#include <QThread>

#include <cstdint>
#include <memory>
#include <vector>
#include <atomic>

#ifdef Q_OS_WIN
typedef void* HANDLE;
#endif

namespace core {

struct HIDDeviceInfo;
struct HIDControlEvent;
enum class HIDDeviceType : uint8_t;

// ─── Active Shuttle device ──────────────────────────────────────────────────

struct ShuttleDevice {
    QString         path;
    QString         serial;
#ifdef Q_OS_WIN
    HANDLE          hDevice = nullptr;
#endif
    std::atomic<bool> reading{false};
    QThread*        readThread = nullptr;

    // State tracking
    uint16_t        buttonState = 0;     ///< 15-bit button bitmap
    int8_t          shuttlePos  = 0;     ///< -7 to +7
    uint8_t         jogPos      = 0;     ///< 0–255 wrapping counter
};

// ═══════════════════════════════════════════════════════════════════════════════
//  ShuttleProvider
// ═══════════════════════════════════════════════════════════════════════════════

class ShuttleProvider : public QObject {
    Q_OBJECT

public:
    explicit ShuttleProvider(QObject* parent = nullptr);
    ~ShuttleProvider() override;

    /// Shutdown all open devices and stop reading.
    void shutdown();

    // ── Device lifecycle ─────────────────────────────────────────
    void onDeviceConnected(const HIDDeviceInfo& info);
    void onDeviceDisconnected(const HIDDeviceInfo& info);

    // ── Status ───────────────────────────────────────────────────
    [[nodiscard]] int deviceCount() const;
    [[nodiscard]] bool hasDevices() const;

    static constexpr int BUTTON_COUNT = 15;
    static constexpr int SHUTTLE_MIN  = -7;
    static constexpr int SHUTTLE_MAX  = 7;

signals:
    void controlEvent(const HIDControlEvent& event);
    void deviceReady(const QString& serial);

    /// Emitted specifically for jog changes (for T-Bar / scrub binding).
    void jogChanged(int delta);

    /// Emitted specifically for shuttle ring changes (for speed control).
    void shuttleChanged(int position);

private:
    bool openDevice(ShuttleDevice& dev);
    void closeDevice(ShuttleDevice& dev);
    void startReading(ShuttleDevice& dev);
    void readLoop(int deviceIndex);

    mutable QMutex m_mutex;
    std::vector<std::unique_ptr<ShuttleDevice>> m_devices;
};

} // namespace core
