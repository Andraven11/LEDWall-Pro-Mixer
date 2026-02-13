// ═══════════════════════════════════════════════════════════════════════════════
//  NovastarAPIController — implementation
// ═══════════════════════════════════════════════════════════════════════════════

#include "display/novastar_api_controller.h"

#include <QNetworkDatagram>
#include <QNetworkInterface>
#include <QSignalBlocker>

#include "core/logger.h"

namespace display {

// ═══════════════════════════════════════════════════════════════════════════════
//  Construction / Destruction
// ═══════════════════════════════════════════════════════════════════════════════

NovastarAPIController::NovastarAPIController(QObject* parent)
    : QObject(parent)
    , m_socket(new QTcpSocket(this))
    , m_pollTimer(new QTimer(this))
    , m_discoveryTimer(new QTimer(this))
{
    connect(m_socket, &QTcpSocket::connected,
            this, &NovastarAPIController::onSocketConnected);
    connect(m_socket, &QTcpSocket::disconnected,
            this, &NovastarAPIController::onSocketDisconnected);
    connect(m_socket, &QTcpSocket::errorOccurred,
            this, &NovastarAPIController::onSocketError);
    connect(m_socket, &QTcpSocket::readyRead,
            this, &NovastarAPIController::onSocketReadyRead);

    m_pollTimer->setTimerType(Qt::PreciseTimer);
    connect(m_pollTimer, &QTimer::timeout,
            this, &NovastarAPIController::onPollTimer);

    m_discoveryTimer->setSingleShot(true);
    m_discoveryTimer->setInterval(5000);
    connect(m_discoveryTimer, &QTimer::timeout,
            this, &NovastarAPIController::onDiscoveryTimeout);
}

NovastarAPIController::~NovastarAPIController()
{
    QSignalBlocker blocker(this);
    disconnectFromDevice();
    stopDiscovery();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Connection
// ═══════════════════════════════════════════════════════════════════════════════

void NovastarAPIController::connectToDevice(const QHostAddress& address, uint16_t port)
{
    if (m_connectionState == NovastarConnectionState::Connected ||
        m_connectionState == NovastarConnectionState::Connecting) {
        disconnectFromDevice();
    }

    setConnectionState(NovastarConnectionState::Connecting);
    m_receiveBuffer.clear();

    core::Logger::info(QStringLiteral("NovastarAPI: Connecting to %1:%2").arg(address.toString()).arg(port));
    m_socket->connectToHost(address, port);
}

void NovastarAPIController::disconnectFromDevice()
{
    m_pollTimer->stop();
    if (m_socket->state() != QAbstractSocket::UnconnectedState) {
        m_socket->disconnectFromHost();
        if (m_socket->state() != QAbstractSocket::UnconnectedState) {
            m_socket->abort();
        }
    }
    m_receiveBuffer.clear();
    setConnectionState(NovastarConnectionState::Disconnected);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Discovery
// ═══════════════════════════════════════════════════════════════════════════════

void NovastarAPIController::startDiscovery()
{
    core::Logger::info("NovastarAPI: Starting device discovery...");
    m_discoveredDevices.clear();

    // Clean up any previous discovery socket
    if (m_discoverySocket) {
        m_discoverySocket->close();
        m_discoverySocket->deleteLater();
    }

    // Allocate heap-based socket that persists for discovery lifetime
    m_discoverySocket = new QUdpSocket(this);
    m_discoverySocket->bind(QHostAddress::AnyIPv4, 0, QUdpSocket::ShareAddress);

    // Build discovery command
    QByteArray discoverPayload;
    discoverPayload.append(static_cast<char>(0x01)); // query type = identify
    QByteArray packet = buildCommand(CMD_DISCOVERY_QUERY, discoverPayload);

    // Broadcast on all interfaces
    const auto interfaces = QNetworkInterface::allInterfaces();
    for (const auto& iface : interfaces) {
        if (!(iface.flags() & QNetworkInterface::IsUp) ||
            !(iface.flags() & QNetworkInterface::CanBroadcast))
            continue;

        const auto entries = iface.addressEntries();
        for (const auto& entry : entries) {
            if (entry.ip().protocol() != QAbstractSocket::IPv4Protocol)
                continue;
            QHostAddress broadcast = entry.broadcast();
            if (!broadcast.isNull()) {
                m_discoverySocket->writeDatagram(packet, broadcast, 5200);
            }
        }
    }

    // Also try common Novastar multicast group
    m_discoverySocket->writeDatagram(packet, QHostAddress(QStringLiteral("239.192.10.1")), 5200);

    // Listen for responses
    connect(m_discoverySocket, &QUdpSocket::readyRead, this, [this]() {
        while (m_discoverySocket && m_discoverySocket->hasPendingDatagrams()) {
            QNetworkDatagram datagram = m_discoverySocket->receiveDatagram();
            parseDiscoveryResponse(datagram.data(), datagram.senderAddress());
        }
    });

    m_discoveryTimer->start();
}

void NovastarAPIController::stopDiscovery()
{
    m_discoveryTimer->stop();
    if (m_discoverySocket) {
        m_discoverySocket->close();
        m_discoverySocket->deleteLater();
        m_discoverySocket = nullptr;
    }
}

void NovastarAPIController::onDiscoveryTimeout()
{
    core::Logger::info(QStringLiteral("NovastarAPI: Discovery completed. Found %1 device(s)").arg(m_discoveredDevices.size()));
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Brightness Control
// ═══════════════════════════════════════════════════════════════════════════════

void NovastarAPIController::setMasterBrightness(int brightness)
{
    brightness = qBound(0, brightness, 255);
    QByteArray payload;
    payload.append(static_cast<char>(brightness & 0xFF));
    sendCommand(CMD_SET_BRIGHTNESS, payload);

    m_status.masterBrightness = brightness;
    emit brightnessChanged(brightness);
}

void NovastarAPIController::setChannelBrightness(int red, int green, int blue)
{
    red   = qBound(0, red,   255);
    green = qBound(0, green, 255);
    blue  = qBound(0, blue,  255);

    QByteArray payload;
    payload.append(static_cast<char>(red   & 0xFF));
    payload.append(static_cast<char>(green & 0xFF));
    payload.append(static_cast<char>(blue  & 0xFF));
    sendCommand(CMD_SET_CHANNEL_BRIGHT, payload);

    m_status.redBrightness   = red;
    m_status.greenBrightness = green;
    m_status.blueBrightness  = blue;
}

void NovastarAPIController::setOutputBrightness(int portIndex, int brightness)
{
    brightness = qBound(0, brightness, 255);
    QByteArray payload;
    payload.append(static_cast<char>(portIndex & 0xFF));
    payload.append(static_cast<char>(brightness & 0xFF));
    sendCommand(CMD_SET_PORT_BRIGHT, payload);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Input Source
// ═══════════════════════════════════════════════════════════════════════════════

void NovastarAPIController::setInputSource(NovastarInputSource source)
{
    QByteArray payload;
    payload.append(static_cast<char>(static_cast<uint8_t>(source)));
    sendCommand(CMD_SET_INPUT, payload);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Presets
// ═══════════════════════════════════════════════════════════════════════════════

void NovastarAPIController::recallPreset(int presetIndex)
{
    presetIndex = qBound(0, presetIndex, 15);
    QByteArray payload;
    payload.append(static_cast<char>(presetIndex & 0xFF));
    sendCommand(CMD_RECALL_PRESET, payload);

    m_status.activePreset = presetIndex;
    emit presetChanged(presetIndex);
}

void NovastarAPIController::storePreset(int presetIndex)
{
    presetIndex = qBound(0, presetIndex, 15);
    QByteArray payload;
    payload.append(static_cast<char>(presetIndex & 0xFF));
    sendCommand(CMD_STORE_PRESET, payload);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Test Pattern / Freeze / Blackout
// ═══════════════════════════════════════════════════════════════════════════════

void NovastarAPIController::setTestPattern(NovastarTestPattern pattern)
{
    QByteArray payload;
    payload.append(static_cast<char>(static_cast<uint8_t>(pattern)));
    sendCommand(CMD_SET_TEST_PATTERN, payload);
}

void NovastarAPIController::setFreeze(bool freeze)
{
    QByteArray payload;
    payload.append(static_cast<char>(freeze ? 0x01 : 0x00));
    sendCommand(CMD_SET_FREEZE, payload);
}

void NovastarAPIController::setBlackout(bool blackout)
{
    QByteArray payload;
    payload.append(static_cast<char>(blackout ? 0x01 : 0x00));
    sendCommand(CMD_SET_BLACKOUT, payload);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Status
// ═══════════════════════════════════════════════════════════════════════════════

void NovastarAPIController::requestStatus()
{
    sendCommand(CMD_GET_STATUS);
}

void NovastarAPIController::setStatusPollingInterval(int intervalMs)
{
    if (intervalMs <= 0) {
        m_pollTimer->stop();
    } else {
        m_pollTimer->setInterval(intervalMs);
        if (isConnected()) {
            m_pollTimer->start();
        }
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Socket Callbacks
// ═══════════════════════════════════════════════════════════════════════════════

void NovastarAPIController::onSocketConnected()
{
    core::Logger::info("NovastarAPI: Connected");
    setConnectionState(NovastarConnectionState::Connected);

    // Request initial status
    requestStatus();

    // Start polling if interval was configured
    if (m_pollTimer->interval() > 0) {
        m_pollTimer->start();
    }
}

void NovastarAPIController::onSocketDisconnected()
{
    core::Logger::info("NovastarAPI: Disconnected");
    m_pollTimer->stop();
    setConnectionState(NovastarConnectionState::Disconnected);
}

void NovastarAPIController::onSocketError(QAbstractSocket::SocketError error)
{
    Q_UNUSED(error)
    QString errMsg = m_socket->errorString();
    core::Logger::warn(QStringLiteral("NovastarAPI: Socket error: %1").arg(errMsg));
    m_pollTimer->stop();
    setConnectionState(NovastarConnectionState::Error);
    emit errorOccurred(errMsg);
}

void NovastarAPIController::onSocketReadyRead()
{
    m_receiveBuffer.append(m_socket->readAll());

    // Parse frames from the buffer.
    // Frame format: [0x55] [0xAA] [CMD_H] [CMD_L] [LEN_H] [LEN_L] [payload...] [CHK]
    while (m_receiveBuffer.size() >= 7) {
        // Find header
        int headerPos = -1;
        for (int i = 0; i < m_receiveBuffer.size() - 1; ++i) {
            if (static_cast<uint8_t>(m_receiveBuffer.at(i)) == FRAME_HEADER_0 &&
                static_cast<uint8_t>(m_receiveBuffer.at(i + 1)) == FRAME_HEADER_1) {
                headerPos = i;
                break;
            }
        }

        if (headerPos < 0) {
            m_receiveBuffer.clear();
            break;
        }

        // Discard bytes before header
        if (headerPos > 0) {
            m_receiveBuffer.remove(0, headerPos);
        }

        // Need at least header(2) + cmd(2) + len(2) + chk(1) = 7 bytes
        if (m_receiveBuffer.size() < 7) break;

        uint16_t payloadLen = (static_cast<uint8_t>(m_receiveBuffer.at(4)) << 8) |
                               static_cast<uint8_t>(m_receiveBuffer.at(5));

        int frameLen = 6 + payloadLen + 1; // header+cmd+len + payload + checksum
        if (m_receiveBuffer.size() < frameLen) break;

        QByteArray frame = m_receiveBuffer.left(frameLen);
        m_receiveBuffer.remove(0, frameLen);

        // Verify checksum
        uint8_t expected = calculateChecksum(frame.left(frameLen - 1));
        uint8_t actual   = static_cast<uint8_t>(frame.at(frameLen - 1));
        if (expected != actual) {
        core::Logger::warn("NovastarAPI: Checksum mismatch — discarding frame");
            continue;
        }

        processResponse(frame);
    }
}

void NovastarAPIController::onPollTimer()
{
    if (isConnected()) {
        requestStatus();
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Protocol Helpers
// ═══════════════════════════════════════════════════════════════════════════════

QByteArray NovastarAPIController::buildCommand(uint16_t cmd, const QByteArray& payload)
{
    QByteArray frame;
    frame.reserve(7 + payload.size());

    // Header
    frame.append(static_cast<char>(FRAME_HEADER_0));
    frame.append(static_cast<char>(FRAME_HEADER_1));

    // Command (big-endian)
    frame.append(static_cast<char>((cmd >> 8) & 0xFF));
    frame.append(static_cast<char>(cmd & 0xFF));

    // Payload length (big-endian)
    uint16_t len = static_cast<uint16_t>(payload.size());
    frame.append(static_cast<char>((len >> 8) & 0xFF));
    frame.append(static_cast<char>(len & 0xFF));

    // Payload
    frame.append(payload);

    // Checksum (XOR of all preceding bytes)
    frame.append(static_cast<char>(calculateChecksum(frame)));

    return frame;
}

void NovastarAPIController::sendCommand(uint16_t cmd, const QByteArray& payload)
{
    if (!isConnected()) {
        core::Logger::warn("NovastarAPI: Cannot send command — not connected");
        return;
    }
    QByteArray frame = buildCommand(cmd, payload);
    m_socket->write(frame);
}

uint8_t NovastarAPIController::calculateChecksum(const QByteArray& data)
{
    uint8_t chk = 0;
    for (char c : data) {
        chk ^= static_cast<uint8_t>(c);
    }
    return chk;
}

void NovastarAPIController::processResponse(const QByteArray& frame)
{
    if (frame.size() < 7) return;

    uint16_t cmd = (static_cast<uint8_t>(frame.at(2)) << 8) |
                    static_cast<uint8_t>(frame.at(3));
    uint16_t len = (static_cast<uint8_t>(frame.at(4)) << 8) |
                    static_cast<uint8_t>(frame.at(5));

    QByteArray payload = frame.mid(6, len);

    switch (cmd) {
        case CMD_GET_STATUS | 0x8000:  // Response flag is bit 15
            parseStatusResponse(payload);
            break;

        case CMD_SET_BRIGHTNESS | 0x8000:
            qDebug() << "[NovastarAPI] Brightness ACK";
            break;

        case CMD_RECALL_PRESET | 0x8000:
            qDebug() << "[NovastarAPI] Preset recall ACK";
            break;

        case CMD_SET_INPUT | 0x8000:
            qDebug() << "[NovastarAPI] Input source ACK";
            break;

        default:
            qDebug() << "[NovastarAPI] Received response cmd=0x"
                      << Qt::hex << cmd << " len=" << len;
            break;
    }
}

void NovastarAPIController::parseStatusResponse(const QByteArray& payload)
{
    // Minimum status payload: 32 bytes
    if (payload.size() < 32) {
    core::Logger::warn(QStringLiteral("NovastarAPI: Status payload too short: %1").arg(payload.size()));
        return;
    }

    const auto* d = reinterpret_cast<const uint8_t*>(payload.constData());

    // Parse binary status fields
    m_status.inputSignalLocked = (d[0] & 0x01) != 0;
    m_status.activeInput = static_cast<NovastarInputSource>(d[1]);

    m_status.inputWidth  = (d[2] << 8) | d[3];
    m_status.inputHeight = (d[4] << 8) | d[5];
    m_status.inputRefreshRate = static_cast<double>((d[6] << 8) | d[7]) / 100.0;

    m_status.masterBrightness = d[8];
    m_status.redBrightness    = d[9];
    m_status.greenBrightness  = d[10];
    m_status.blueBrightness   = d[11];

    m_status.activePreset = d[12];

    m_status.temperature_C = static_cast<double>((d[13] << 8) | d[14]) / 10.0;
    m_status.voltage_V     = static_cast<double>((d[15] << 8) | d[16]) / 100.0;
    m_status.fanRPM        = (d[17] << 8) | d[18];

    // Firmware version string at offset 19, null-terminated or up to 12 chars
    int fwLen = qMin(static_cast<int>(payload.size() - 19), 12);
    if (fwLen > 0) {
        m_status.firmwareVersion = QString::fromLatin1(payload.mid(19, fwLen)).trimmed();
    }

    // Model name at offset 31, up to remaining bytes
    if (payload.size() > 31) {
        int modelLen = qMin(static_cast<int>(payload.size() - 31), 16);
        m_status.model = QString::fromLatin1(payload.mid(31, modelLen)).trimmed();
    }

    emit statusUpdated(m_status);
}

void NovastarAPIController::parseDiscoveryResponse(const QByteArray& data,
                                                     const QHostAddress& sender)
{
    // Validate frame
    if (data.size() < 7) return;
    if (static_cast<uint8_t>(data.at(0)) != FRAME_HEADER_0 ||
        static_cast<uint8_t>(data.at(1)) != FRAME_HEADER_1)
        return;

    uint16_t cmd = (static_cast<uint8_t>(data.at(2)) << 8) |
                    static_cast<uint8_t>(data.at(3));
    if (cmd != (CMD_DISCOVERY_QUERY | 0x8000)) return;

    uint16_t len = (static_cast<uint8_t>(data.at(4)) << 8) |
                    static_cast<uint8_t>(data.at(5));
    QByteArray payload = data.mid(6, len);

    if (payload.size() < 16) return;

    NovastarDeviceInfo info;
    info.ipAddress = sender;
    info.port      = 5200;

    // Parse discovery response: model (16 bytes) + serial (16 bytes) + firmware (12 bytes)
    info.model   = QString::fromLatin1(payload.mid(0, 16)).trimmed();
    info.name    = info.model;

    if (payload.size() >= 32) {
        info.serialNumber = QString::fromLatin1(payload.mid(16, 16)).trimmed();
    }
    if (payload.size() >= 44) {
        info.firmwareVersion = QString::fromLatin1(payload.mid(32, 12)).trimmed();
    }

    // Check for duplicates
    for (const auto& existing : m_discoveredDevices) {
        if (existing.ipAddress == info.ipAddress &&
            existing.serialNumber == info.serialNumber) {
            return;  // already known
        }
    }

    m_discoveredDevices.append(info);
    core::Logger::info(QStringLiteral("NovastarAPI: Discovered: %1 at %2").arg(info.model, info.ipAddress.toString()));
    emit deviceDiscovered(info);
}

void NovastarAPIController::setConnectionState(NovastarConnectionState state)
{
    if (m_connectionState != state) {
        m_connectionState = state;
        emit connectionStateChanged(state);
    }
}

} // namespace display
