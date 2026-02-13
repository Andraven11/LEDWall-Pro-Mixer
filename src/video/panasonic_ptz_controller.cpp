// ═══════════════════════════════════════════════════════════════════════════════
//  PanasonicPTZController — HTTP CGI implementation
//
//  Panasonic AW-series PTZ cameras use HTTP GET requests to a CGI endpoint:
//    http://<ip>/cgi-bin/aw_ptz?cmd=<CMD>&res=1
//    http://<ip>/cgi-bin/aw_cam?cmd=<CMD>&res=1
//
//  Pan/Tilt commands: #PTS<PP><TT> where PP=pan speed, TT=tilt speed (hex 01-99)
//  Zoom commands:     #Z<SS> or #AXZ<HHHH> (speed or absolute hex position)
//  Focus commands:    #F<SS> or #AXF<HHHH>
//  Preset commands:   #R<NN> (recall) / #M<NN> (store)
//  Power commands:    #O1 (on) / #O0 (off)
//  Tally commands:    #DA1 (red on) / #DA0 (off)
//
//  Responses echo the command with status. Polling uses #GPC (pan/tilt),
//  #GZ (zoom), #GF (focus), #GI (iris) for continuous status updates.
// ═══════════════════════════════════════════════════════════════════════════════

#include "video/panasonic_ptz_controller.h"
#include "core/logger.h"

#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>
#include <QUrlQuery>
#include <QMutexLocker>
#include <QUdpSocket>

namespace video {

// ─── Construction / Destruction ──────────────────────────────────────────────

PanasonicPTZController::PanasonicPTZController(QObject* parent)
    : QObject(parent)
{
    m_statusPollTimer.setInterval(500);  // Poll status every 500 ms
    connect(&m_statusPollTimer, &QTimer::timeout, this, &PanasonicPTZController::requestAllStatus);

    m_discoveryTimer.setInterval(5000);  // Discovery every 5 s
}

PanasonicPTZController::~PanasonicPTZController()
{
    shutdown();
}

// ─── Lifecycle ──────────────────────────────────────────────────────────────

bool PanasonicPTZController::initialize()
{
    if (m_initialized) return true;

    m_networkManager = new QNetworkAccessManager(this);
    m_initialized = true;
    core::Logger::info("PanasonicPTZController: initialized");
    return true;
}

void PanasonicPTZController::shutdown()
{
    if (!m_initialized) return;

    m_statusPollTimer.stop();
    m_discoveryTimer.stop();

    QMutexLocker lock(&m_mutex);
    m_cameras.clear();

    m_initialized = false;
    core::Logger::info("PanasonicPTZController: shutdown");
}

// ─── Camera Management ──────────────────────────────────────────────────────

bool PanasonicPTZController::addCamera(const QString& ipAddress, const QString& name)
{
    QMutexLocker lock(&m_mutex);

    // Check for duplicates
    for (const auto& cam : m_cameras) {
        if (cam.ipAddress == ipAddress) {
            core::Logger::warn(QStringLiteral("PanasonicPTZ: camera '%1' already registered").arg(ipAddress));
            return false;
        }
    }

    PanasonicCameraInfo info;
    info.ipAddress = ipAddress;
    info.name      = name.isEmpty() ? QStringLiteral("PTZ Camera %1").arg(m_cameras.size() + 1) : name;

    const QString cameraName = info.name;
    m_cameras.push_back(std::move(info));
    lock.unlock();

    core::Logger::info(QStringLiteral("PanasonicPTZ: added camera '%1' at %2").arg(cameraName, ipAddress));

    // Request initial status to detect model and state
    requestStatus(ipAddress);

    if (!m_statusPollTimer.isActive()) {
        m_statusPollTimer.start();
    }

    return true;
}

bool PanasonicPTZController::removeCamera(const QString& ipAddress)
{
    QMutexLocker lock(&m_mutex);
    auto it = std::find_if(m_cameras.begin(), m_cameras.end(),
        [&](const auto& c) { return c.ipAddress == ipAddress; });
    if (it == m_cameras.end()) return false;

    m_cameras.erase(it);

    if (m_cameras.empty()) {
        m_statusPollTimer.stop();
    }

    core::Logger::info(QStringLiteral("PanasonicPTZ: removed camera at %1").arg(ipAddress));
    return true;
}

PanasonicCameraInfo PanasonicPTZController::cameraInfo(const QString& ipAddress) const
{
    QMutexLocker lock(&m_mutex);
    for (const auto& cam : m_cameras) {
        if (cam.ipAddress == ipAddress) return cam;
    }
    return {};
}

std::vector<PanasonicCameraInfo> PanasonicPTZController::allCameras() const
{
    QMutexLocker lock(&m_mutex);
    return m_cameras;
}

int PanasonicPTZController::cameraCount() const
{
    QMutexLocker lock(&m_mutex);
    return static_cast<int>(m_cameras.size());
}

// ─── Auto-discovery ─────────────────────────────────────────────────────────

void PanasonicPTZController::startDiscovery()
{
    core::Logger::info("PanasonicPTZ: starting network discovery for Panasonic PTZ cameras");

    // Panasonic cameras respond to UDP broadcast on port 52380
    // Send: "\x00\x00\x00\x00\x00\x00\x00\x00" (8 zero bytes)
    // Response contains camera IP and model info

    auto* socket = new QUdpSocket(this);
    socket->bind(QHostAddress::AnyIPv4, 0, QAbstractSocket::ShareAddress);

    connect(socket, &QUdpSocket::readyRead, this, [this, socket]() {
        while (socket->hasPendingDatagrams()) {
            QByteArray datagram;
            datagram.resize(static_cast<int>(socket->pendingDatagramSize()));
            QHostAddress sender;
            quint16 senderPort;
            socket->readDatagram(datagram.data(), datagram.size(), &sender, &senderPort);

            const QString ip = sender.toString();

            // Check if we already have this camera
            QMutexLocker lock(&m_mutex);
            bool exists = false;
            for (const auto& cam : m_cameras) {
                if (cam.ipAddress == ip) { exists = true; break; }
            }
            lock.unlock();

            if (!exists) {
                // Parse response for model info
                QString model = QStringLiteral("AW-Unknown");
                if (datagram.size() > 16) {
                    // Panasonic discovery response contains model string
                    model = QString::fromLatin1(datagram.mid(8, 32)).trimmed();
                }

                core::Logger::info(QStringLiteral("PanasonicPTZ: discovered camera '%1' at %2").arg(model, ip));
                emit cameraDiscovered(ip, model);
            }
        }
    });

    // Send discovery broadcast
    QByteArray discoveryPacket(8, '\0');
    socket->writeDatagram(discoveryPacket, QHostAddress::Broadcast, 52380);

    // Also try multicast (Panasonic uses 239.192.0.1)
    socket->writeDatagram(discoveryPacket, QHostAddress(QStringLiteral("239.192.0.1")), 52380);

    // Clean up socket after timeout
    QTimer::singleShot(10000, socket, &QObject::deleteLater);
}

void PanasonicPTZController::stopDiscovery()
{
    m_discoveryTimer.stop();
    core::Logger::info("PanasonicPTZ: discovery stopped");
}

// ─── Pan/Tilt ───────────────────────────────────────────────────────────────

void PanasonicPTZController::panTiltSpeed(const QString& ip, int panSpeed, int tiltSpeed)
{
    // #PTS<PP><TT> — PP and TT are hex 01-99, center=50
    const int pHex = speedToHex(panSpeed);
    const int tHex = speedToHex(tiltSpeed);
    sendPTZCommand(ip, QStringLiteral("#PTS%1%2")
        .arg(pHex, 2, 16, QChar('0'))
        .arg(tHex, 2, 16, QChar('0')));
}

void PanasonicPTZController::panTiltStop(const QString& ip)
{
    sendPTZCommand(ip, QStringLiteral("#PTS5050"));
}

void PanasonicPTZController::panTiltAbsolute(const QString& ip, int pan, int tilt)
{
    // #APC<PPPP><TTTT> — absolute position in hex
    pan  = std::clamp(pan, 0x0001, 0xFFFF);
    tilt = std::clamp(tilt, 0x0001, 0xFFFF);
    sendPTZCommand(ip, QStringLiteral("#APC%1%2")
        .arg(pan, 4, 16, QChar('0'))
        .arg(tilt, 4, 16, QChar('0')));
}

void PanasonicPTZController::panTiltHome(const QString& ip)
{
    sendPTZCommand(ip, QStringLiteral("#APC80008000"));
}

// ─── Zoom ───────────────────────────────────────────────────────────────────

void PanasonicPTZController::zoomSpeed(const QString& ip, int speed)
{
    // #Z<SS> — SS hex 01-99, center=50
    sendPTZCommand(ip, QStringLiteral("#Z%1")
        .arg(speedToHex(speed), 2, 16, QChar('0')));
}

void PanasonicPTZController::zoomStop(const QString& ip)
{
    sendPTZCommand(ip, QStringLiteral("#Z50"));
}

void PanasonicPTZController::zoomAbsolute(const QString& ip, int position)
{
    // #AXZ<HHH> — zoom position in hex (555–FFF)
    position = std::clamp(position, 0x555, 0xFFF);
    sendPTZCommand(ip, QStringLiteral("#AXZ%1")
        .arg(position, 3, 16, QChar('0')));
}

// ─── Focus ──────────────────────────────────────────────────────────────────

void PanasonicPTZController::setAutoFocus(const QString& ip, bool autoFocus)
{
    sendCAMCommand(ip, autoFocus ? QStringLiteral("#D11") : QStringLiteral("#D10"));
}

void PanasonicPTZController::focusSpeed(const QString& ip, int speed)
{
    // #F<SS> — focus speed hex
    sendPTZCommand(ip, QStringLiteral("#F%1")
        .arg(speedToHex(speed), 2, 16, QChar('0')));
}

void PanasonicPTZController::focusStop(const QString& ip)
{
    sendPTZCommand(ip, QStringLiteral("#F50"));
}

void PanasonicPTZController::focusOnePush(const QString& ip)
{
    sendCAMCommand(ip, QStringLiteral("#OSE:69:1"));
}

// ─── Iris ───────────────────────────────────────────────────────────────────

void PanasonicPTZController::setAutoIris(const QString& ip, bool autoIris)
{
    sendCAMCommand(ip, autoIris ? QStringLiteral("#D31") : QStringLiteral("#D30"));
}

void PanasonicPTZController::irisAbsolute(const QString& ip, int position)
{
    position = std::clamp(position, 0x555, 0xFFF);
    sendPTZCommand(ip, QStringLiteral("#AXI%1")
        .arg(position, 3, 16, QChar('0')));
}

// ─── White Balance ──────────────────────────────────────────────────────────

void PanasonicPTZController::setWhiteBalanceMode(const QString& ip, PTZWhiteBalanceMode mode)
{
    switch (mode) {
    case PTZWhiteBalanceMode::ATW:
        sendCAMCommand(ip, QStringLiteral("#OAW:1")); break;
    case PTZWhiteBalanceMode::AWB_A:
        sendCAMCommand(ip, QStringLiteral("#OAW:0")); break;
    case PTZWhiteBalanceMode::AWB_B:
        sendCAMCommand(ip, QStringLiteral("#OAW:2")); break;
    case PTZWhiteBalanceMode::Manual:
        sendCAMCommand(ip, QStringLiteral("#OAW:3")); break;
    case PTZWhiteBalanceMode::Preset_3200K:
        sendCAMCommand(ip, QStringLiteral("#OAW:4")); break;
    case PTZWhiteBalanceMode::Preset_5600K:
        sendCAMCommand(ip, QStringLiteral("#OAW:5")); break;
    }
}

void PanasonicPTZController::triggerAWB(const QString& ip)
{
    sendCAMCommand(ip, QStringLiteral("#OWS"));
}

// ─── Presets ────────────────────────────────────────────────────────────────

void PanasonicPTZController::recallPreset(const QString& ip, int presetNumber)
{
    presetNumber = std::clamp(presetNumber, 0, 99);
    sendPTZCommand(ip, QStringLiteral("#R%1")
        .arg(presetNumber, 2, 10, QChar('0')));
}

void PanasonicPTZController::storePreset(const QString& ip, int presetNumber)
{
    presetNumber = std::clamp(presetNumber, 0, 99);
    sendPTZCommand(ip, QStringLiteral("#M%1")
        .arg(presetNumber, 2, 10, QChar('0')));
}

void PanasonicPTZController::setPresetSpeed(const QString& ip, int speed)
{
    speed = std::clamp(speed, 1, 30);
    sendPTZCommand(ip, QStringLiteral("#UPVS%1")
        .arg(speed, 2, 10, QChar('0')));
}

// ─── Tally ──────────────────────────────────────────────────────────────────

void PanasonicPTZController::setTally(const QString& ip, PTZTallyState state)
{
    switch (state) {
    case PTZTallyState::Off:
        sendCAMCommand(ip, QStringLiteral("#DA0")); break;
    case PTZTallyState::Red:
        sendCAMCommand(ip, QStringLiteral("#DA1")); break;
    case PTZTallyState::Green:
        sendCAMCommand(ip, QStringLiteral("#DA2")); break;
    }
}

// ─── Power ──────────────────────────────────────────────────────────────────

void PanasonicPTZController::setPower(const QString& ip, bool on)
{
    sendPTZCommand(ip, on ? QStringLiteral("#O1") : QStringLiteral("#O0"));
}

// ─── Status ─────────────────────────────────────────────────────────────────

void PanasonicPTZController::requestStatus(const QString& ip)
{
    // Query multiple status values:
    // #GPC → pan/tilt position (response: gpc<PPPP><TTTT>)
    // #GZ  → zoom position (response: gz<HHH>)
    // #GF  → focus position (response: gf<HHH>)
    // #GI  → iris position (response: gi<HHH>)
    // #O   → power state (response: p1 or p0)

    sendPTZCommand(ip, QStringLiteral("#GPC"));
    sendPTZCommand(ip, QStringLiteral("#GZ"));
    sendPTZCommand(ip, QStringLiteral("#GF"));
    sendPTZCommand(ip, QStringLiteral("#GI"));
    sendPTZCommand(ip, QStringLiteral("#O"));

    // Query model info (only needed once)
    sendCommand(ip, QStringLiteral("/cgi-bin/aw_cam"),
                QStringLiteral("cmd=QID&res=1"));
}

void PanasonicPTZController::requestAllStatus()
{
    QMutexLocker lock(&m_mutex);
    QStringList ips;
    for (const auto& cam : m_cameras) {
        ips.append(cam.ipAddress);
    }
    lock.unlock();

    for (const auto& ip : ips) {
        // Lightweight polling — just pan/tilt and zoom
        sendPTZCommand(ip, QStringLiteral("#GPC"));
        sendPTZCommand(ip, QStringLiteral("#GZ"));
    }
}

// ─── CGI Helpers ────────────────────────────────────────────────────────────

void PanasonicPTZController::sendCommand(const QString& ip, const QString& cgiPath, const QString& params)
{
    if (!m_networkManager) return;

    QUrl url;
    url.setScheme(QStringLiteral("http"));
    url.setHost(ip);
    url.setPath(cgiPath);
    if (!params.isEmpty()) {
        url.setQuery(params);
    }

    QNetworkRequest request(url);
    request.setTransferTimeout(2000); // 2 second timeout

    QNetworkReply* reply = m_networkManager->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, ip, params, reply]() {
        if (reply->error() == QNetworkReply::NoError) {
            handleResponse(ip, params, reply->readAll());

            // Mark camera as reachable
            QMutexLocker lock(&m_mutex);
            for (auto& cam : m_cameras) {
                if (cam.ipAddress == ip && !cam.isReachable) {
                    cam.isReachable = true;
                    lock.unlock();
                    emit cameraReachabilityChanged(ip, true);
                    break;
                }
            }
        } else {
            // Mark camera as unreachable
            QMutexLocker lock(&m_mutex);
            for (auto& cam : m_cameras) {
                if (cam.ipAddress == ip && cam.isReachable) {
                    cam.isReachable = false;
                    lock.unlock();
                    emit cameraReachabilityChanged(ip, false);
                    break;
                }
            }

            emit commandError(ip, params, reply->errorString());
        }
        reply->deleteLater();
    });
}

void PanasonicPTZController::sendPTZCommand(const QString& ip, const QString& cmd)
{
    sendCommand(ip, QStringLiteral("/cgi-bin/aw_ptz"),
                QStringLiteral("cmd=%1&res=1").arg(cmd));
}

void PanasonicPTZController::sendCAMCommand(const QString& ip, const QString& cmd)
{
    sendCommand(ip, QStringLiteral("/cgi-bin/aw_cam"),
                QStringLiteral("cmd=%1&res=1").arg(cmd));
}

void PanasonicPTZController::handleResponse(const QString& ip, const QString& command, const QByteArray& data)
{
    Q_UNUSED(command);
    parsePTZStatus(ip, data);
}

void PanasonicPTZController::parsePTZStatus(const QString& ip, const QByteArray& data)
{
    const QString response = QString::fromLatin1(data).trimmed();

    QMutexLocker lock(&m_mutex);
    PanasonicCameraInfo* cam = nullptr;
    for (auto& c : m_cameras) {
        if (c.ipAddress == ip) { cam = &c; break; }
    }
    if (!cam) return;

    // Parse pan/tilt position: aPC<PPPP><TTTT>
    if (response.startsWith(QLatin1String("aPC"), Qt::CaseInsensitive) && response.length() >= 11) {
        bool okP = false, okT = false;
        cam->panPosition  = response.mid(3, 4).toInt(&okP, 16);
        cam->tiltPosition = response.mid(7, 4).toInt(&okT, 16);
        if (okP && okT) {
            lock.unlock();
            emit cameraStatusUpdated(ip);
            return;
        }
    }

    // Parse zoom position: gz<HHH>
    if (response.startsWith(QLatin1String("gz"), Qt::CaseInsensitive) && response.length() >= 5) {
        bool ok = false;
        int val = response.mid(2, 3).toInt(&ok, 16);
        if (ok) {
            cam->zoomPosition = val;
            lock.unlock();
            emit cameraStatusUpdated(ip);
            return;
        }
    }

    // Parse focus position: gf<HHH>
    if (response.startsWith(QLatin1String("gf"), Qt::CaseInsensitive) && response.length() >= 5) {
        bool ok = false;
        int val = response.mid(2, 3).toInt(&ok, 16);
        if (ok) {
            cam->focusPosition = val;
            lock.unlock();
            emit cameraStatusUpdated(ip);
            return;
        }
    }

    // Parse iris position: gi<HHH>
    if (response.startsWith(QLatin1String("gi"), Qt::CaseInsensitive) && response.length() >= 5) {
        bool ok = false;
        int val = response.mid(2, 3).toInt(&ok, 16);
        if (ok) {
            cam->irisPosition = val;
            lock.unlock();
            emit cameraStatusUpdated(ip);
            return;
        }
    }

    // Parse power state: p1 or p0 (exactly 2 chars)
    if ((response == QLatin1String("p1") || response == QLatin1String("p0"))) {
        cam->isPoweredOn = (response.at(1) == QLatin1Char('1'));
        lock.unlock();
        emit cameraStatusUpdated(ip);
        return;
    }

    // Parse model ID: OID:<model>
    if (response.startsWith(QLatin1String("OID:"), Qt::CaseInsensitive)) {
        cam->modelString = response.mid(4).trimmed();
        cam->model = detectModel(cam->modelString);
        lock.unlock();
        emit cameraStatusUpdated(ip);
        return;
    }
}

// ─── Model Detection ────────────────────────────────────────────────────────

PanasonicModel PanasonicPTZController::detectModel(const QString& modelString)
{
    const QString upper = modelString.toUpper();

    if (upper.contains(QLatin1String("UE160")))  return PanasonicModel::AW_UE160;
    if (upper.contains(QLatin1String("UE150")))  return PanasonicModel::AW_UE150;
    if (upper.contains(QLatin1String("UE100")))  return PanasonicModel::AW_UE100;
    if (upper.contains(QLatin1String("UE80")))   return PanasonicModel::AW_UE80;
    if (upper.contains(QLatin1String("UE70")))   return PanasonicModel::AW_UE70;
    if (upper.contains(QLatin1String("HE130")))  return PanasonicModel::AW_HE130;
    if (upper.contains(QLatin1String("HE42")))   return PanasonicModel::AW_HE42;
    if (upper.contains(QLatin1String("HE40")))   return PanasonicModel::AW_HE40;
    if (upper.contains(QLatin1String("HE70")))   return PanasonicModel::AW_HE70;
    if (upper.contains(QLatin1String("HR140")))  return PanasonicModel::AW_HR140;
    if (upper.contains(QLatin1String("HN130")))  return PanasonicModel::AW_HN130;
    if (upper.contains(QLatin1String("HN40")))   return PanasonicModel::AW_HN40;
    if (upper.contains(QLatin1String("RP150")))  return PanasonicModel::AW_RP150;
    if (upper.contains(QLatin1String("RP60")))   return PanasonicModel::AW_RP60;

    return PanasonicModel::Unknown;
}

// ─── Speed Conversion ───────────────────────────────────────────────────────

int PanasonicPTZController::speedToHex(int speed)
{
    // Map [-100, +100] to [0x01, 0x99], center=0x50
    // Full range: -100 → 0x01, 0 → 0x50, +100 → 0x99
    speed = std::clamp(speed, -100, 100);
    return static_cast<int>(0x50 + (speed * 0x4F / 100));  // 0x4F = 79
}

} // namespace video
