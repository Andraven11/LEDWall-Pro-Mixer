#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  PanasonicPTZController — IP control for Panasonic PTZ cameras
//
//  Implements the Panasonic CGI/HTTP control protocol for AW-series PTZ
//  cameras (AW-HE40, AW-HE130, AW-UE70, AW-UE100, AW-UE150).
//
//  Protocol: HTTP CGI commands over TCP/IP (port 80 or 443)
//  Documentation: Panasonic Professional Camera Site — "HD Integrated Camera
//  Interface Specifications" document
//
//  Thread safety: all public methods are safe from the UI thread.
//  Network requests run asynchronously via QNetworkAccessManager.
//
//  Supported features:
//    • Pan/Tilt control (speed + absolute positioning)
//    • Zoom control (speed + absolute)
//    • Focus control (auto/manual + speed)
//    • Iris control (auto/manual + absolute)
//    • White balance (ATW, AWB-A, AWB-B, manual)
//    • Preset memory (store/recall up to 100 presets)
//    • Tally control (red/green/off)
//    • Power on/off
//    • Auto-discovery via multicast (Panasonic Auto IP protocol)
//    • Status polling
// ═══════════════════════════════════════════════════════════════════════════════

#include <QObject>
#include <QString>
#include <QHostAddress>
#include <QNetworkAccessManager>
#include <QTimer>
#include <QMutex>

#include <memory>
#include <vector>

namespace video {

// ─── PTZ Camera Model Identification ─────────────────────────────────────────

enum class PanasonicModel : int {
    Unknown       = 0,
    AW_HE40       = 1,   ///< Entry-level Full HD PTZ
    AW_HE42       = 2,   ///< Full HD PTZ with HDMI/3G-SDI/IP
    AW_HE70       = 3,   ///< Budget HD PTZ
    AW_HE130      = 4,   ///< Premium Full HD PTZ
    AW_UE70       = 5,   ///< 4K PTZ (popular model)
    AW_UE80       = 6,   ///< 4K PTZ with wide-angle
    AW_UE100      = 7,   ///< 4K 60p PTZ with NDI|HX
    AW_UE150      = 8,   ///< Flagship 4K 60p PTZ (large sensor)
    AW_UE160      = 9,   ///< Latest flagship 4K
    AW_HR140      = 10,  ///< Studio PTZ (outdoor)
    AW_HN40       = 11,  ///< Compact Full HD PTZ
    AW_HN130      = 12,  ///< Compact premium PTZ
    AW_RP60       = 13,  ///< PTZ controller hardware
    AW_RP150      = 14,  ///< Premium PTZ controller
};

// ─── Camera Status ──────────────────────────────────────────────────────────

enum class PTZTallyState : int {
    Off   = 0,
    Red   = 1,
    Green = 2
};

enum class PTZAutoFocusMode : int {
    Manual = 0,
    Auto   = 1
};

enum class PTZWhiteBalanceMode : int {
    ATW   = 0,    ///< Auto Tracking White balance
    AWB_A = 1,    ///< Auto White Balance Memory A
    AWB_B = 2,    ///< Auto White Balance Memory B
    Manual= 3,    ///< Manual (3200K/5600K/VAR)
    Preset_3200K = 4,
    Preset_5600K = 5,
};

// ─── Camera Info ────────────────────────────────────────────────────────────

struct PanasonicCameraInfo {
    QString         ipAddress;
    QString         name;           ///< User-defined camera name
    QString         modelString;    ///< e.g. "AW-UE150"
    PanasonicModel  model = PanasonicModel::Unknown;
    QString         firmwareVersion;
    QString         serialNumber;
    bool            isPoweredOn = false;
    bool            isReachable = false;

    // Current state
    int  panPosition   = 0x8000;  ///< 0x0001–0xFFFF, center = 0x8000
    int  tiltPosition  = 0x8000;  ///< 0x0001–0xFFFF, center = 0x8000
    int  zoomPosition  = 0x555;   ///< 0x555–0xFFF (wide–tele)
    int  focusPosition = 0x555;   ///< 0x555–0xFFF (near–far)
    int  irisPosition  = 0x555;   ///< 0x555–0xFFF (closed–open)

    PTZTallyState       tally     = PTZTallyState::Off;
    PTZAutoFocusMode    autoFocus = PTZAutoFocusMode::Auto;
    PTZWhiteBalanceMode whiteBalance = PTZWhiteBalanceMode::ATW;
};

// ═══════════════════════════════════════════════════════════════════════════════
//  PanasonicPTZController
// ═══════════════════════════════════════════════════════════════════════════════

class PanasonicPTZController : public QObject {
    Q_OBJECT

public:
    explicit PanasonicPTZController(QObject* parent = nullptr);
    ~PanasonicPTZController() override;

    // ── Initialization ───────────────────────────────────────────

    bool initialize();
    void shutdown();
    [[nodiscard]] bool isInitialized() const noexcept { return m_initialized; }

    // ── Camera management ────────────────────────────────────────

    /// Add a camera by IP address (or hostname).
    bool addCamera(const QString& ipAddress, const QString& name = {});

    /// Remove a camera.
    bool removeCamera(const QString& ipAddress);

    /// Get info for a specific camera.
    [[nodiscard]] PanasonicCameraInfo cameraInfo(const QString& ipAddress) const;

    /// Get all cameras.
    [[nodiscard]] std::vector<PanasonicCameraInfo> allCameras() const;

    /// Number of cameras.
    [[nodiscard]] int cameraCount() const;

    // ── Auto-discovery ───────────────────────────────────────────

    /// Start multicast discovery for Panasonic PTZ cameras on the LAN.
    void startDiscovery();

    /// Stop discovery.
    void stopDiscovery();

    // ── Pan/Tilt ─────────────────────────────────────────────────

    /// Relative pan/tilt speed: pan [-100, +100], tilt [-100, +100].
    /// 0 = stop. Commands are CGI: /cgi-bin/aw_ptz?cmd=%23PTS<PPTT>&res=1
    void panTiltSpeed(const QString& ip, int panSpeed, int tiltSpeed);

    /// Stop pan/tilt movement.
    void panTiltStop(const QString& ip);

    /// Move to absolute position (0x0001–0xFFFF for both axes).
    void panTiltAbsolute(const QString& ip, int pan, int tilt);

    /// Move to home position.
    void panTiltHome(const QString& ip);

    // ── Zoom ─────────────────────────────────────────────────────

    /// Relative zoom speed: [-100 (wide), +100 (tele)]. 0 = stop.
    void zoomSpeed(const QString& ip, int speed);

    /// Stop zoom.
    void zoomStop(const QString& ip);

    /// Absolute zoom position (0x555–0xFFF).
    void zoomAbsolute(const QString& ip, int position);

    // ── Focus ────────────────────────────────────────────────────

    /// Set auto/manual focus.
    void setAutoFocus(const QString& ip, bool autoFocus);

    /// Relative focus speed: [-100 (near), +100 (far)]. 0 = stop.
    void focusSpeed(const QString& ip, int speed);

    /// Stop focus movement.
    void focusStop(const QString& ip);

    /// One-shot auto-focus trigger.
    void focusOnePush(const QString& ip);

    // ── Iris ─────────────────────────────────────────────────────

    /// Set auto/manual iris.
    void setAutoIris(const QString& ip, bool autoIris);

    /// Absolute iris position (0x555–0xFFF).
    void irisAbsolute(const QString& ip, int position);

    // ── White Balance ────────────────────────────────────────────

    void setWhiteBalanceMode(const QString& ip, PTZWhiteBalanceMode mode);

    /// Trigger AWB (one-shot white balance adjustment).
    void triggerAWB(const QString& ip);

    // ── Presets ──────────────────────────────────────────────────

    /// Recall a preset (0–99).
    void recallPreset(const QString& ip, int presetNumber);

    /// Store current position as a preset (0–99).
    void storePreset(const QString& ip, int presetNumber);

    /// Recall preset speed (1–30, where 30 is fastest).
    void setPresetSpeed(const QString& ip, int speed);

    // ── Tally ────────────────────────────────────────────────────

    void setTally(const QString& ip, PTZTallyState state);

    // ── Power ────────────────────────────────────────────────────

    void setPower(const QString& ip, bool on);

    // ── Status ───────────────────────────────────────────────────

    /// Request full status update for a camera.
    void requestStatus(const QString& ip);

    /// Request status for all cameras.
    void requestAllStatus();

signals:
    /// Camera was discovered via multicast.
    void cameraDiscovered(const QString& ipAddress, const QString& model);

    /// Camera status updated.
    void cameraStatusUpdated(const QString& ipAddress);

    /// Camera became reachable/unreachable.
    void cameraReachabilityChanged(const QString& ipAddress, bool reachable);

    /// A command failed.
    void commandError(const QString& ipAddress, const QString& command, const QString& error);

private:
    // ── CGI command helpers ──────────────────────────────────────
    void sendCommand(const QString& ip, const QString& cgiPath, const QString& params);
    void sendPTZCommand(const QString& ip, const QString& cmd);
    void sendCAMCommand(const QString& ip, const QString& cmd);
    void handleResponse(const QString& ip, const QString& command, const QByteArray& data);
    void parsePTZStatus(const QString& ip, const QByteArray& data);

    // ── Model detection ──────────────────────────────────────────
    static PanasonicModel detectModel(const QString& modelString);

    // ── Conversion helpers ───────────────────────────────────────
    /// Map [-100, +100] speed to Panasonic hex speed (01–99, center 50).
    static int speedToHex(int speed);

    QNetworkAccessManager*  m_networkManager = nullptr;
    QTimer                  m_statusPollTimer;
    QTimer                  m_discoveryTimer;

    std::vector<PanasonicCameraInfo> m_cameras;
    mutable QMutex          m_mutex;
    bool                    m_initialized = false;
};

} // namespace video
