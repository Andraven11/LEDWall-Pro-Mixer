#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  LightwareMatrixController — LW3 protocol implementation for Lightware
//  matrix switchers (MX2, MMX, UMX series) over TCP/IP.
//
//  The LW3 (Lightware version 3) protocol is a text-based command/response
//  protocol operating on TCP port 6107.  Commands use a tree-structured
//  object model:  {<path>.<property>}  or  CALL <path>:<method>
//
//  Supported device families:
//    • MX2-8x8-HDMI20       (8×8 HDMI 2.0, 4K60 4:4:4)
//    • MX2-16x16-HDMI20     (16×16 HDMI 2.0)
//    • MX2-8x8-DH-8DPi     (8×8 mixed DisplayPort + HDMI)
//    • MMX6x2-HT            (6×2 HDMI + HDBaseT)
//    • MMX4x2-HT400         (4×2 HDMI + HDBaseT)
//    • UMX-TPS-TX140        (HDBaseT transmitter)
//    • UMX-TPS-RX140        (HDBaseT receiver)
//
//  Features:
//    • Crosspoint routing (input → output, with takes / presets)
//    • Input/output signal status queries (resolution, HDR, HDCP)
//    • EDID management (copy, upload, factory)
//    • Mute/unmute individual outputs
//    • Audio embedding / de-embedding control
//    • Device info, firmware version, temperature
//    • Preset save/load (up to 32 presets)
//    • Lock/unlock front-panel buttons
//
//  Copyright © 2025 LEDWall Pro Mixer — All rights reserved.
// ═══════════════════════════════════════════════════════════════════════════════

#include <QObject>
#include <QString>
#include <QStringList>
#include <QHostAddress>
#include <QTcpSocket>
#include <QTimer>
#include <QVector>

#include <cstdint>

namespace display {

// ─── Enums ───────────────────────────────────────────────────────────────────

/// Lightware device family
enum class LightwareDeviceFamily {
    Unknown,
    MX2,          ///< MX2 series matrix switchers
    MMX,          ///< MMX series compact matrices
    UMX_TPS,      ///< UMX-TPS extenders (Tx/Rx)
    Other
};

/// Connection state
enum class LightwareConnectionState {
    Disconnected,
    Connecting,
    Connected,
    Error
};

// ─── Signal Info ─────────────────────────────────────────────────────────────

/// Information about an input or output port signal.
struct LightwareSignalInfo {
    int     portIndex      = -1;
    bool    signalPresent  = false;
    int     width          = 0;
    int     height         = 0;
    double  refreshRate    = 0.0;
    bool    interlaced     = false;
    QString colorSpace;         ///< e.g. "RGB", "YCbCr 4:2:0"
    int     bitDepth       = 8;
    bool    hdr            = false;
    bool    hdcpActive     = false;
    int     hdcpVersion    = 0;  ///< 0=none, 14=HDCP1.4, 22=HDCP2.2
    QString formatString;       ///< Human-readable, e.g. "3840x2160@60 RGB 10bit HDR"
};

/// Routing crosspoint state — which input feeds which output.
struct LightwareCrosspoint {
    int outputIndex = -1;
    int inputIndex  = -1;   ///< -1 = muted / no source
    bool audioBreakaway = false;  ///< Audio follows different input
    int audioInputIndex = -1;     ///< Audio source (if breakaway)
};

/// Device identification info.
struct LightwareDeviceInfo {
    QString model;
    QString serialNumber;
    QString firmwareVersion;
    QString macAddress;
    double  temperature_C = 0.0;
    int     inputCount    = 0;
    int     outputCount   = 0;
    LightwareDeviceFamily family = LightwareDeviceFamily::Unknown;
};

// ═══════════════════════════════════════════════════════════════════════════════
//  LightwareMatrixController
// ═══════════════════════════════════════════════════════════════════════════════

class LightwareMatrixController : public QObject {
    Q_OBJECT

public:
    explicit LightwareMatrixController(QObject* parent = nullptr);
    ~LightwareMatrixController() override;

    // ── Connection ──────────────────────────────────────────────
    void connectToDevice(const QHostAddress& address, uint16_t port = 6107);
    void disconnectFromDevice();
    [[nodiscard]] LightwareConnectionState connectionState() const { return m_connectionState; }
    [[nodiscard]] bool isConnected() const { return m_connectionState == LightwareConnectionState::Connected; }

    // ── Device Info ─────────────────────────────────────────────
    void requestDeviceInfo();
    [[nodiscard]] const LightwareDeviceInfo& deviceInfo() const { return m_deviceInfo; }

    // ── Routing ─────────────────────────────────────────────────
    /// Route an input to an output (1-based indices as on device front panel).
    void setRoute(int outputIndex, int inputIndex);

    /// Route an input to all outputs.
    void setRouteAll(int inputIndex);

    /// Get the current routing table.
    void requestRoutingTable();

    /// Get cached routing state.
    [[nodiscard]] const QVector<LightwareCrosspoint>& routingTable() const { return m_crosspoints; }

    // ── Audio Breakaway ─────────────────────────────────────────
    /// Set audio to follow video (default) or break away to a different input.
    void setAudioBreakaway(int outputIndex, int audioInputIndex);

    /// Reset audio to follow video for all outputs.
    void resetAudioFollowVideo();

    // ── Mute / Unmute ───────────────────────────────────────────
    /// Mute an output (video + audio).
    void setOutputMute(int outputIndex, bool muted);

    /// Mute video only on an output.
    void setVideoMute(int outputIndex, bool muted);

    /// Mute audio only on an output.
    void setAudioMute(int outputIndex, bool muted);

    // ── Signal Status ───────────────────────────────────────────
    /// Request signal info for all inputs.
    void requestInputSignalStatus();

    /// Request signal info for all outputs.
    void requestOutputSignalStatus();

    /// Get cached input signal info.
    [[nodiscard]] const QVector<LightwareSignalInfo>& inputSignals() const { return m_inputSignals; }

    /// Get cached output signal info.
    [[nodiscard]] const QVector<LightwareSignalInfo>& outputSignals() const { return m_outputSignals; }

    // ── EDID Management ─────────────────────────────────────────
    /// Copy EDID from an output to an input (for pass-through).
    void copyEDID(int fromOutput, int toInput);

    /// Set factory default EDID on an input.
    void setFactoryEDID(int inputIndex, const QString& edidPreset);

    /// Available factory EDID presets.
    [[nodiscard]] static QStringList factoryEDIDPresets();

    // ── Presets ─────────────────────────────────────────────────
    /// Save current routing to a preset (1-32).
    void savePreset(int presetIndex);

    /// Load a routing preset (1-32).
    void loadPreset(int presetIndex);

    // ── Front Panel Lock ────────────────────────────────────────
    /// Lock/unlock the front panel buttons.
    void setFrontPanelLock(bool locked);

    // ── Status Polling ──────────────────────────────────────────
    void setStatusPollingInterval(int intervalMs);

signals:
    void connectionStateChanged(display::LightwareConnectionState state);
    void deviceInfoReceived(const display::LightwareDeviceInfo& info);
    void routingChanged(const QVector<display::LightwareCrosspoint>& crosspoints);
    void inputSignalStatusChanged(int portIndex, const display::LightwareSignalInfo& info);
    void outputSignalStatusChanged(int portIndex, const display::LightwareSignalInfo& info);
    void outputMuteChanged(int outputIndex, bool muted);
    void presetLoaded(int presetIndex);
    void errorOccurred(const QString& errorMessage);

private slots:
    void onSocketConnected();
    void onSocketDisconnected();
    void onSocketError(QAbstractSocket::SocketError error);
    void onSocketReadyRead();
    void onPollTimer();

private:
    // ── LW3 Protocol ────────────────────────────────────────────
    void sendLW3Command(const QString& command);
    void processLine(const QString& line);
    void parsePropertyResponse(const QString& path, const QString& value);
    void parseDeviceInfoProperty(const QString& prop, const QString& value);
    void parseSignalProperty(const QString& path, const QString& value, bool isInput);
    LightwareSignalInfo parseSignalString(const QString& signalStr);
    static LightwareDeviceFamily detectFamily(const QString& model);

    void setConnectionState(LightwareConnectionState state);

    // ── State ───────────────────────────────────────────────────
    QTcpSocket*   m_socket     = nullptr;
    QTimer*       m_pollTimer  = nullptr;
    QByteArray    m_receiveBuffer;

    LightwareConnectionState m_connectionState = LightwareConnectionState::Disconnected;
    LightwareDeviceInfo      m_deviceInfo;

    QVector<LightwareCrosspoint> m_crosspoints;
    QVector<LightwareSignalInfo> m_inputSignals;
    QVector<LightwareSignalInfo> m_outputSignals;
};

} // namespace display
