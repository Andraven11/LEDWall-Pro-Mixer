#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  HIDControllerManager — USB HID controller discovery, polling, and dispatch
//
//  Core singleton that manages USB HID controllers (Elgato Stream Deck,
//  X-Keys panels, Contour ShuttlePRO) via Windows HID APIs.
//  Polls for device connection/disconnection every 2 seconds and
//  dispatches button presses / jog / shuttle events as Qt signals.
//
//  Device providers (StreamDeckProvider, XKeysProvider, ShuttleProvider)
//  handle protocol-specific communication; this manager owns their lifecycle.
//
//  Thread-safe: HID I/O runs on a background thread, events are posted
//  to the Qt event loop via QMetaObject::invokeMethod.
// ═══════════════════════════════════════════════════════════════════════════════

#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QMutex>
#include <QThread>
#include <QHash>

#include <cstdint>
#include <memory>
#include <vector>
#include <functional>

namespace core {

// ─── Forward declarations ───────────────────────────────────────────────────
class StreamDeckProvider;
class XKeysProvider;
class ShuttleProvider;

// ─── Device descriptor ──────────────────────────────────────────────────────

/// Known HID controller types.
enum class HIDDeviceType : uint8_t {
    Unknown = 0,
    StreamDeckOriginal,    ///< Elgato Stream Deck Original (15 keys)
    StreamDeckMini,        ///< Elgato Stream Deck Mini (6 keys)
    StreamDeckXL,          ///< Elgato Stream Deck XL (32 keys)
    StreamDeckMK2,         ///< Elgato Stream Deck MK.2 (15 keys)
    StreamDeckPlus,        ///< Elgato Stream Deck + (8 keys + 4 encoders)
    XKeys24,               ///< P.I. Engineering X-Keys XK-24
    XKeys60,               ///< P.I. Engineering X-Keys XK-60
    ShuttlePROv2           ///< Contour Design ShuttlePRO v2
};

/// Descriptor for a detected HID controller.
struct HIDDeviceInfo {
    HIDDeviceType type        = HIDDeviceType::Unknown;
    uint16_t      vendorId    = 0;
    uint16_t      productId   = 0;
    QString       displayName;               ///< Human-readable name
    QString       serialNumber;              ///< USB serial string
    QString       path;                      ///< System device path
    bool          connected   = false;       ///< Currently connected?
};

/// HID button/control event.
struct HIDControlEvent {
    HIDDeviceType deviceType = HIDDeviceType::Unknown;
    int           buttonIndex = -1;          ///< Button/key index (0-based)
    bool          pressed     = false;       ///< true = press, false = release
    int           jogValue    = 0;           ///< Jog ring delta (ShuttlePRO)
    int           shuttleValue = 0;          ///< Shuttle ring position (-7..+7)
    int           encoderIndex = -1;         ///< Encoder index (Stream Deck +)
    int           encoderDelta = 0;          ///< Encoder rotation delta
};

// ─── Well-known VID / PID constants ─────────────────────────────────────────

namespace hid {
    // Elgato Stream Deck
    constexpr uint16_t VID_ELGATO             = 0x0FD9;
    constexpr uint16_t PID_STREAMDECK_ORIGINAL = 0x0060;
    constexpr uint16_t PID_STREAMDECK_MINI     = 0x0063;
    constexpr uint16_t PID_STREAMDECK_XL       = 0x006C;
    constexpr uint16_t PID_STREAMDECK_MK2      = 0x0080;
    constexpr uint16_t PID_STREAMDECK_PLUS     = 0x0084;

    // P.I. Engineering X-Keys
    constexpr uint16_t VID_PI_ENGINEERING     = 0x05F3;
    constexpr uint16_t PID_XKEYS_24           = 0x0405;
    constexpr uint16_t PID_XKEYS_60           = 0x0407;

    // Contour Design ShuttlePRO
    constexpr uint16_t VID_CONTOUR            = 0x0B33;
    constexpr uint16_t PID_SHUTTLEPRO_V2      = 0x0030;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  HIDControllerManager
// ═══════════════════════════════════════════════════════════════════════════════

class HIDControllerManager : public QObject {
    Q_OBJECT

public:
    explicit HIDControllerManager(QObject* parent = nullptr);
    ~HIDControllerManager() override;

    /// Initialize HID subsystem and start device polling.
    bool initialize();

    /// Shutdown all providers and stop polling.
    void shutdown();

    // ── Status ───────────────────────────────────────────────────
    [[nodiscard]] bool isInitialized() const noexcept { return m_initialized; }
    [[nodiscard]] QString statusSummary() const;

    // ── Device enumeration ───────────────────────────────────────
    [[nodiscard]] QList<HIDDeviceInfo> connectedDevices() const;
    [[nodiscard]] int connectedDeviceCount() const;

    // ── Provider access ──────────────────────────────────────────
    [[nodiscard]] StreamDeckProvider*  streamDeckProvider() const { return m_streamDeck.get(); }
    [[nodiscard]] XKeysProvider*       xKeysProvider()     const { return m_xKeys.get(); }
    [[nodiscard]] ShuttleProvider*     shuttleProvider()   const { return m_shuttle.get(); }

    // ── Action mapping ───────────────────────────────────────────
    /// Maps a device button to a named action.
    void mapButtonToAction(HIDDeviceType device, int buttonIndex,
                           const QString& actionId);

    /// Get current action mapped to a button.
    [[nodiscard]] QString actionForButton(HIDDeviceType device,
                                          int buttonIndex) const;

    /// Load / save button mappings from JSON config.
    bool loadMappings(const QString& filePath);
    bool saveMappings(const QString& filePath) const;

signals:
    /// Emitted when a HID controller is connected or disconnected.
    void deviceConnected(const HIDDeviceInfo& device);
    void deviceDisconnected(const HIDDeviceInfo& device);

    /// Emitted for any button/control event from any provider.
    void controlEvent(const HIDControlEvent& event);

    /// Emitted when a mapped action should fire.
    void actionTriggered(const QString& actionId, int value);

    /// Emitted when device list changes (for UI refresh).
    void devicesChanged();

    /// Emitted on initialization status change.
    void statusChanged(const QString& status);

private slots:
    void onPollTimer();

private:
    // ── Device detection ─────────────────────────────────────────
    void enumerateDevices();
    HIDDeviceType classifyDevice(uint16_t vid, uint16_t pid) const;
    QString deviceTypeName(HIDDeviceType type) const;

    // ── Event routing ────────────────────────────────────────────
    void handleProviderEvent(const HIDControlEvent& event);
    void dispatchAction(const HIDControlEvent& event);

    // ── Members ──────────────────────────────────────────────────
    bool m_initialized = false;

    // Polling
    QTimer* m_pollTimer = nullptr;
    static constexpr int POLL_INTERVAL_MS = 2000;

    // Providers
    std::unique_ptr<StreamDeckProvider> m_streamDeck;
    std::unique_ptr<XKeysProvider>      m_xKeys;
    std::unique_ptr<ShuttleProvider>    m_shuttle;

    // Connected devices
    mutable QMutex m_deviceMutex;
    QList<HIDDeviceInfo> m_devices;

    // Action mappings: key = "DeviceType:ButtonIndex" → actionId
    mutable QMutex m_mappingMutex;
    QHash<QString, QString> m_actionMap;
};

} // namespace core
