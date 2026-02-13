#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  NovastarAPIController — runtime TCP/IP communication with Novastar
//  LED sending boxes (MCTRL300/600/660/4K, NovaPro HD/UHD, VX series).
//
//  Provides:
//    • Device discovery on the local network (Novastar Cloud or direct IP)
//    • Brightness control (0-255, master + per-output)
//    • Preset switching (store/recall up to 16 user presets)
//    • Input source selection (HDMI/DVI/DP/SDI)
//    • Status monitoring (temperature, voltage, fan speed, signal lock)
//    • Test pattern generation for calibration
//    • Firmware version query
//
//  Protocol: proprietary binary over TCP port 5200 (default Novastar control).
//  Works with: V-Can, NovaLCT, SmartLCT — same wire protocol.
//
//  Copyright © 2025 LEDWall Pro Mixer — All rights reserved.
// ═══════════════════════════════════════════════════════════════════════════════

#include <QObject>
#include <QString>
#include <QStringList>
#include <QHostAddress>
#include <QTcpSocket>
#include <QTimer>
#include <QByteArray>
#include <QUdpSocket>

#include <cstdint>
#include <vector>
#include <optional>

namespace display {

// ─── Enums ───────────────────────────────────────────────────────────────────

/// Novastar input source selector
enum class NovastarInputSource : uint8_t {
    HDMI_1   = 0x00,
    HDMI_2   = 0x01,
    DVI      = 0x02,
    DisplayPort = 0x03,
    SDI      = 0x04,
    Auto     = 0xFF
};

/// Test pattern for calibration / troubleshooting
enum class NovastarTestPattern : uint8_t {
    Off         = 0x00,
    White       = 0x01,
    Red         = 0x02,
    Green       = 0x03,
    Blue        = 0x04,
    Gradient_H  = 0x05,   ///< Horizontal gradient
    Gradient_V  = 0x06,   ///< Vertical gradient
    Grid        = 0x07,
    Checkerboard= 0x08,
    ColorBars   = 0x09,
    Custom      = 0x0A
};

/// Connection state
enum class NovastarConnectionState {
    Disconnected,
    Connecting,
    Connected,
    Error
};

// ─── Device status ───────────────────────────────────────────────────────────

/// Real-time status of a Novastar controller.
struct NovastarDeviceStatus {
    QString firmwareVersion;
    QString serialNumber;
    QString model;

    // ── Signal status ──
    bool    inputSignalLocked = false;
    int     inputWidth        = 0;
    int     inputHeight       = 0;
    double  inputRefreshRate  = 0.0;
    NovastarInputSource activeInput = NovastarInputSource::Auto;

    // ── Hardware health ──
    double  temperature_C     = 0.0;   ///< Board temperature (°C)
    double  voltage_V         = 0.0;   ///< Supply voltage (V)
    int     fanRPM            = 0;     ///< Fan speed (RPM), 0 = no fan / no sensor

    // ── Brightness ──
    int     masterBrightness  = 255;   ///< 0-255
    int     redBrightness     = 255;
    int     greenBrightness   = 255;
    int     blueBrightness    = 255;

    // ── Preset ──
    int     activePreset      = 0;     ///< Currently loaded preset index (0-based)
};

// ─── Discovered device info ──────────────────────────────────────────────────

struct NovastarDeviceInfo {
    QString     name;
    QString     model;           ///< e.g. "MCTRL4K", "VX6S"
    QString     serialNumber;
    QHostAddress ipAddress;
    uint16_t    port = 5200;
    QString     firmwareVersion;
};

// ═══════════════════════════════════════════════════════════════════════════════
//  NovastarAPIController
// ═══════════════════════════════════════════════════════════════════════════════

class NovastarAPIController : public QObject {
    Q_OBJECT

public:
    explicit NovastarAPIController(QObject* parent = nullptr);
    ~NovastarAPIController() override;

    // ── Connection ──────────────────────────────────────────────
    /// Connect to a Novastar controller at the given address.
    void connectToDevice(const QHostAddress& address, uint16_t port = 5200);

    /// Disconnect from the currently connected device.
    void disconnectFromDevice();

    /// Current connection state.
    [[nodiscard]] NovastarConnectionState connectionState() const { return m_connectionState; }

    /// Whether connected and ready.
    [[nodiscard]] bool isConnected() const { return m_connectionState == NovastarConnectionState::Connected; }

    // ── Discovery ───────────────────────────────────────────────
    /// Start scanning the network for Novastar devices via broadcast.
    void startDiscovery();

    /// Stop scanning.
    void stopDiscovery();

    /// Discovered devices so far.
    [[nodiscard]] QList<NovastarDeviceInfo> discoveredDevices() const { return m_discoveredDevices; }

    // ── Brightness control ──────────────────────────────────────
    /// Set master brightness (0-255).
    void setMasterBrightness(int brightness);

    /// Set per-channel brightness (0-255 each).
    void setChannelBrightness(int red, int green, int blue);

    /// Set per-output-port brightness (0-255, portIndex 0-based).
    void setOutputBrightness(int portIndex, int brightness);

    // ── Input source ────────────────────────────────────────────
    /// Select the active video input.
    void setInputSource(NovastarInputSource source);

    // ── Presets ─────────────────────────────────────────────────
    /// Recall a user preset (index 0-15).
    void recallPreset(int presetIndex);

    /// Store current settings to a preset slot (index 0-15).
    void storePreset(int presetIndex);

    // ── Test patterns ───────────────────────────────────────────
    /// Enable/disable a test pattern.
    void setTestPattern(NovastarTestPattern pattern);

    // ── Freeze / Black ──────────────────────────────────────────
    /// Freeze the current frame on the LED wall.
    void setFreeze(bool freeze);

    /// Force all outputs to black.
    void setBlackout(bool blackout);

    // ── Status ──────────────────────────────────────────────────
    /// Request a status update from the controller.
    void requestStatus();

    /// Get the last-known device status.
    [[nodiscard]] const NovastarDeviceStatus& lastStatus() const { return m_status; }

    /// Set polling interval for automatic status updates (0 = disabled).
    void setStatusPollingInterval(int intervalMs);

signals:
    void connectionStateChanged(display::NovastarConnectionState state);
    void deviceDiscovered(const display::NovastarDeviceInfo& device);
    void statusUpdated(const display::NovastarDeviceStatus& status);
    void brightnessChanged(int masterBrightness);
    void presetChanged(int presetIndex);
    void errorOccurred(const QString& errorMessage);

private slots:
    void onSocketConnected();
    void onSocketDisconnected();
    void onSocketError(QAbstractSocket::SocketError error);
    void onSocketReadyRead();
    void onPollTimer();
    void onDiscoveryTimeout();

private:
    // ── Protocol helpers ────────────────────────────────────────
    static constexpr uint8_t  FRAME_HEADER_0  = 0x55;
    static constexpr uint8_t  FRAME_HEADER_1  = 0xAA;
    static constexpr uint16_t CMD_SET_BRIGHTNESS   = 0x0100;
    static constexpr uint16_t CMD_SET_INPUT         = 0x0200;
    static constexpr uint16_t CMD_RECALL_PRESET     = 0x0300;
    static constexpr uint16_t CMD_STORE_PRESET      = 0x0301;
    static constexpr uint16_t CMD_SET_TEST_PATTERN  = 0x0400;
    static constexpr uint16_t CMD_SET_FREEZE        = 0x0500;
    static constexpr uint16_t CMD_SET_BLACKOUT      = 0x0501;
    static constexpr uint16_t CMD_GET_STATUS        = 0x0600;
    static constexpr uint16_t CMD_SET_CHANNEL_BRIGHT= 0x0101;
    static constexpr uint16_t CMD_SET_PORT_BRIGHT   = 0x0102;
    static constexpr uint16_t CMD_DISCOVERY_QUERY   = 0x0700;

    QByteArray buildCommand(uint16_t cmd, const QByteArray& payload = {});
    void sendCommand(uint16_t cmd, const QByteArray& payload = {});
    void processResponse(const QByteArray& frame);
    void parseStatusResponse(const QByteArray& payload);
    void parseDiscoveryResponse(const QByteArray& data, const QHostAddress& sender);

    void setConnectionState(NovastarConnectionState state);

    static uint8_t calculateChecksum(const QByteArray& data);

    // ── State ───────────────────────────────────────────────────
    QTcpSocket*             m_socket   = nullptr;
    QUdpSocket*             m_discoverySocket = nullptr;
    QTimer*                 m_pollTimer = nullptr;
    QTimer*                 m_discoveryTimer = nullptr;
    QByteArray              m_receiveBuffer;

    NovastarConnectionState m_connectionState = NovastarConnectionState::Disconnected;
    NovastarDeviceStatus    m_status;
    QList<NovastarDeviceInfo> m_discoveredDevices;
};

} // namespace display
