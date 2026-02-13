#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  XKeysProvider — P.I. Engineering X-Keys HID controller support
//
//  Supports X-Keys panels via Windows HID:
//  - XK-24 (PID 0x0405) — 24 programmable keys
//  - XK-60 (PID 0x0407) — 60 programmable keys
//
//  Features:
//  - Button press/release detection via input reports
//  - Individual blue/red LED backlighting per key
//  - Background read thread for non-blocking input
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

// ─── X-Keys model info ──────────────────────────────────────────────────────

struct XKeysModelInfo {
    int keyCount    = 0;
    int keyColumns  = 0;
    int keyRows     = 0;
    bool hasBlue    = true;   ///< blue backlight LEDs
    bool hasRed     = true;   ///< red backlight LEDs
};

// ─── Active X-Keys device ───────────────────────────────────────────────────

struct XKeysDevice {
    HIDDeviceType   type = {};
    XKeysModelInfo  model;
    QString         path;
    QString         serial;
#ifdef Q_OS_WIN
    HANDLE          hDevice = nullptr;
#endif
    std::atomic<bool> reading{false};
    QThread*        readThread = nullptr;
    std::vector<bool> buttonStates;
};

// ═══════════════════════════════════════════════════════════════════════════════
//  XKeysProvider
// ═══════════════════════════════════════════════════════════════════════════════

class XKeysProvider : public QObject {
    Q_OBJECT

public:
    explicit XKeysProvider(QObject* parent = nullptr);
    ~XKeysProvider() override;

    /// Shutdown all open devices and stop reading.
    void shutdown();

    // ── Device lifecycle ─────────────────────────────────────────
    void onDeviceConnected(const HIDDeviceInfo& info);
    void onDeviceDisconnected(const HIDDeviceInfo& info);

    // ── LED control ──────────────────────────────────────────────
    /// Set blue backlight LED for a specific key.
    bool setBlueBacklight(int deviceIndex, int keyIndex, bool on);

    /// Set red backlight LED for a specific key.
    bool setRedBacklight(int deviceIndex, int keyIndex, bool on);

    /// Set all blue LEDs on or off.
    bool setAllBlueLEDs(int deviceIndex, bool on);

    /// Set all red LEDs on or off.
    bool setAllRedLEDs(int deviceIndex, bool on);

    // ── Status ───────────────────────────────────────────────────
    [[nodiscard]] int deviceCount() const;
    [[nodiscard]] bool hasDevices() const;

signals:
    void controlEvent(const HIDControlEvent& event);
    void deviceReady(const QString& serial);

private:
    bool openDevice(XKeysDevice& dev);
    void closeDevice(XKeysDevice& dev);
    void startReading(XKeysDevice& dev);
    void readLoop(int deviceIndex);

    bool sendOutputReport(XKeysDevice& dev, const uint8_t* data, int size);

    static XKeysModelInfo modelForType(HIDDeviceType type);

    mutable QMutex m_mutex;
    std::vector<std::unique_ptr<XKeysDevice>> m_devices;
};

} // namespace core
