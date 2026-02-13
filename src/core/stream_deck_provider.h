#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  StreamDeckProvider — Elgato Stream Deck USB HID communication
//
//  Handles all Stream Deck models via direct USB HID protocol:
//  - Original (PID 0x0060) — 15 keys, 72×72 BMP
//  - Mini (PID 0x0063) — 6 keys, 80×80 BMP
//  - XL (PID 0x006C) — 32 keys, 96×96 BMP
//  - MK.2 (PID 0x0080) — 15 keys, 72×72 JPEG
//  - + (PID 0x0084) — 8 keys + 4 encoders + LCD strip
//
//  Each device is opened via CreateFile (Windows HID) and communicates
//  using feature reports for LCD rendering and input reports for buttons.
//
//  Thread: reads run on a background QThread; button events are posted
//  to the Qt event loop via signal emission.
// ═══════════════════════════════════════════════════════════════════════════════

#include <QObject>
#include <QImage>
#include <QMutex>
#include <QThread>

#include <cstdint>
#include <memory>
#include <vector>
#include <atomic>

// Forward declare Windows HANDLE
#ifdef Q_OS_WIN
typedef void* HANDLE;
#endif

namespace core {

struct HIDDeviceInfo;
struct HIDControlEvent;
enum class HIDDeviceType : uint8_t;

// ─── Stream Deck model info ─────────────────────────────────────────────────

struct StreamDeckModelInfo {
    int keyCount      = 0;     ///< Number of LCD button keys
    int keyColumns    = 0;     ///< Keys per row
    int keyRows       = 0;     ///< Number of rows
    int iconSize      = 72;    ///< Pixel size for key icons (square)
    int encoderCount  = 0;     ///< Rotary encoders (Stream Deck + only)
    bool usesJPEG     = false; ///< true = JPEG, false = BMP
    bool hasLCDStrip  = false; ///< has touchscreen LCD strip (SD+)
};

// ─── Active Stream Deck device ──────────────────────────────────────────────

struct StreamDeckDevice {
    HIDDeviceType   type       = {};
    StreamDeckModelInfo model;
    QString         path;
    QString         serial;
#ifdef Q_OS_WIN
    HANDLE          hDevice    = nullptr;
#endif
    std::atomic<bool> reading{false};
    QThread*        readThread = nullptr;

    /// Button states (true = pressed)
    std::vector<bool> buttonStates;
};

// ═══════════════════════════════════════════════════════════════════════════════
//  StreamDeckProvider
// ═══════════════════════════════════════════════════════════════════════════════

class StreamDeckProvider : public QObject {
    Q_OBJECT

public:
    explicit StreamDeckProvider(QObject* parent = nullptr);
    ~StreamDeckProvider() override;

    /// Shutdown all open devices and stop reading.
    void shutdown();

    // ── Device lifecycle (called by HIDControllerManager) ────────
    void onDeviceConnected(const HIDDeviceInfo& info);
    void onDeviceDisconnected(const HIDDeviceInfo& info);

    // ── Button rendering ─────────────────────────────────────────
    /// Render a QImage to a specific button LCD on the specified device.
    /// The image is automatically scaled to the model's icon size.
    bool renderButtonImage(int deviceIndex, int buttonIndex,
                           const QImage& image);

    /// Set all buttons to black (clear display).
    bool clearAllButtons(int deviceIndex);

    /// Set brightness (0–100).
    bool setBrightness(int deviceIndex, int percent);

    // ── Status ───────────────────────────────────────────────────
    [[nodiscard]] int deviceCount() const;
    [[nodiscard]] bool hasDevices() const;
    [[nodiscard]] StreamDeckModelInfo modelInfo(int deviceIndex) const;

signals:
    /// Emitted when a button is pressed or released.
    void controlEvent(const HIDControlEvent& event);

    /// Emitted when a new device is opened and ready.
    void deviceReady(const QString& serial);

private:
    // ── HID communication ────────────────────────────────────────
    bool openDevice(StreamDeckDevice& dev);
    void closeDevice(StreamDeckDevice& dev);
    void startReading(StreamDeckDevice& dev);

    /// Background read loop for button input reports.
    void readLoop(int deviceIndex);

    // ── Image conversion ─────────────────────────────────────────
    QByteArray imageToPayload(const QImage& image,
                              const StreamDeckModelInfo& model) const;
    QByteArray imageToBMP(const QImage& image, int size) const;
    QByteArray imageToJPEG(const QImage& image, int size) const;

    // ── Model database ───────────────────────────────────────────
    static StreamDeckModelInfo modelForType(HIDDeviceType type);

    // ── Members ──────────────────────────────────────────────────
    mutable QMutex m_mutex;
    std::vector<std::unique_ptr<StreamDeckDevice>> m_devices;
};

} // namespace core
