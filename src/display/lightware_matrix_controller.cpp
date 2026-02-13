// ═══════════════════════════════════════════════════════════════════════════════
//  LightwareMatrixController — LW3 protocol implementation
// ═══════════════════════════════════════════════════════════════════════════════

#include "display/lightware_matrix_controller.h"

#include <QRegularExpression>
#include <QSignalBlocker>

#include "core/logger.h"

namespace display {

// ═══════════════════════════════════════════════════════════════════════════════
//  Construction / Destruction
// ═══════════════════════════════════════════════════════════════════════════════

LightwareMatrixController::LightwareMatrixController(QObject* parent)
    : QObject(parent)
    , m_socket(new QTcpSocket(this))
    , m_pollTimer(new QTimer(this))
{
    connect(m_socket, &QTcpSocket::connected,
            this, &LightwareMatrixController::onSocketConnected);
    connect(m_socket, &QTcpSocket::disconnected,
            this, &LightwareMatrixController::onSocketDisconnected);
    connect(m_socket, &QTcpSocket::errorOccurred,
            this, &LightwareMatrixController::onSocketError);
    connect(m_socket, &QTcpSocket::readyRead,
            this, &LightwareMatrixController::onSocketReadyRead);

    m_pollTimer->setTimerType(Qt::CoarseTimer);
    connect(m_pollTimer, &QTimer::timeout,
            this, &LightwareMatrixController::onPollTimer);
}

LightwareMatrixController::~LightwareMatrixController()
{
    QSignalBlocker blocker(this);
    disconnectFromDevice();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Connection
// ═══════════════════════════════════════════════════════════════════════════════

void LightwareMatrixController::connectToDevice(const QHostAddress& address, uint16_t port)
{
    if (m_connectionState == LightwareConnectionState::Connected ||
        m_connectionState == LightwareConnectionState::Connecting) {
        disconnectFromDevice();
    }

    setConnectionState(LightwareConnectionState::Connecting);
    m_receiveBuffer.clear();

    core::Logger::info(QStringLiteral("LightwareLW3: Connecting to %1:%2").arg(address.toString()).arg(port));
    m_socket->connectToHost(address, port);
}

void LightwareMatrixController::disconnectFromDevice()
{
    m_pollTimer->stop();
    if (m_socket->state() != QAbstractSocket::UnconnectedState) {
        m_socket->disconnectFromHost();
        if (m_socket->state() != QAbstractSocket::UnconnectedState) {
            m_socket->abort();
        }
    }
    m_receiveBuffer.clear();
    setConnectionState(LightwareConnectionState::Disconnected);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Device Info
// ═══════════════════════════════════════════════════════════════════════════════

void LightwareMatrixController::requestDeviceInfo()
{
    // LW3 property queries
    sendLW3Command(QStringLiteral("{/MEDIA/DEVICE/ProductName}"));
    sendLW3Command(QStringLiteral("{/MEDIA/DEVICE/SerialNumber}"));
    sendLW3Command(QStringLiteral("{/MEDIA/DEVICE/FirmwareVersion}"));
    sendLW3Command(QStringLiteral("{/MEDIA/DEVICE/MACAddress}"));
    sendLW3Command(QStringLiteral("{/MEDIA/DEVICE/Temperature}"));
    sendLW3Command(QStringLiteral("{/MEDIA/DEVICE/InputPortCount}"));
    sendLW3Command(QStringLiteral("{/MEDIA/DEVICE/OutputPortCount}"));
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Routing
// ═══════════════════════════════════════════════════════════════════════════════

void LightwareMatrixController::setRoute(int outputIndex, int inputIndex)
{
    // LW3 routing command: CALL /MEDIA/XP/VIDEO:switch(I<n>,O<m>)
    QString cmd = QStringLiteral("CALL /MEDIA/XP/VIDEO:switch(I%1,O%2)")
                      .arg(inputIndex)
                      .arg(outputIndex);
    sendLW3Command(cmd);

    // Also route audio to follow video by default
    QString audioCmd = QStringLiteral("CALL /MEDIA/XP/AUDIO:switch(I%1,O%2)")
                           .arg(inputIndex)
                           .arg(outputIndex);
    sendLW3Command(audioCmd);

    // Update local cache
    if (outputIndex >= 1 && outputIndex <= m_crosspoints.size()) {
        auto& cp = m_crosspoints[outputIndex - 1];
        cp.inputIndex = inputIndex;
        if (!cp.audioBreakaway) {
            cp.audioInputIndex = inputIndex;
        }
        emit routingChanged(m_crosspoints);
    }
}

void LightwareMatrixController::setRouteAll(int inputIndex)
{
    // LW3 supports routing to all outputs in one command
    QString cmd = QStringLiteral("CALL /MEDIA/XP/VIDEO:switchAll(I%1)")
                      .arg(inputIndex);
    sendLW3Command(cmd);

    QString audioCmd = QStringLiteral("CALL /MEDIA/XP/AUDIO:switchAll(I%1)")
                           .arg(inputIndex);
    sendLW3Command(audioCmd);

    for (auto& cp : m_crosspoints) {
        cp.inputIndex = inputIndex;
        if (!cp.audioBreakaway) {
            cp.audioInputIndex = inputIndex;
        }
    }
    emit routingChanged(m_crosspoints);
}

void LightwareMatrixController::requestRoutingTable()
{
    // Query the current crosspoint map
    sendLW3Command(QStringLiteral("{/MEDIA/XP/VIDEO.DestinationConnectionList}"));
    sendLW3Command(QStringLiteral("{/MEDIA/XP/AUDIO.DestinationConnectionList}"));
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Audio Breakaway
// ═══════════════════════════════════════════════════════════════════════════════

void LightwareMatrixController::setAudioBreakaway(int outputIndex, int audioInputIndex)
{
    QString cmd = QStringLiteral("CALL /MEDIA/XP/AUDIO:switch(I%1,O%2)")
                      .arg(audioInputIndex)
                      .arg(outputIndex);
    sendLW3Command(cmd);

    if (outputIndex >= 1 && outputIndex <= m_crosspoints.size()) {
        m_crosspoints[outputIndex - 1].audioBreakaway  = true;
        m_crosspoints[outputIndex - 1].audioInputIndex = audioInputIndex;
    }
}

void LightwareMatrixController::resetAudioFollowVideo()
{
    for (int i = 0; i < m_crosspoints.size(); ++i) {
        auto& cp = m_crosspoints[i];
        if (cp.audioBreakaway) {
            cp.audioBreakaway  = false;
            cp.audioInputIndex = cp.inputIndex;
            QString cmd = QStringLiteral("CALL /MEDIA/XP/AUDIO:switch(I%1,O%2)")
                              .arg(cp.inputIndex)
                              .arg(i + 1);
            sendLW3Command(cmd);
        }
    }
    emit routingChanged(m_crosspoints);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Mute
// ═══════════════════════════════════════════════════════════════════════════════

void LightwareMatrixController::setOutputMute(int outputIndex, bool muted)
{
    // LW3: set output mute property
    QString val = muted ? QStringLiteral("true") : QStringLiteral("false");
    sendLW3Command(QStringLiteral("{/MEDIA/VIDEO/O%1.Mute=%2}").arg(outputIndex).arg(val));
    sendLW3Command(QStringLiteral("{/MEDIA/AUDIO/O%1.Mute=%2}").arg(outputIndex).arg(val));
    emit outputMuteChanged(outputIndex, muted);
}

void LightwareMatrixController::setVideoMute(int outputIndex, bool muted)
{
    QString val = muted ? QStringLiteral("true") : QStringLiteral("false");
    sendLW3Command(QStringLiteral("{/MEDIA/VIDEO/O%1.Mute=%2}").arg(outputIndex).arg(val));
}

void LightwareMatrixController::setAudioMute(int outputIndex, bool muted)
{
    QString val = muted ? QStringLiteral("true") : QStringLiteral("false");
    sendLW3Command(QStringLiteral("{/MEDIA/AUDIO/O%1.Mute=%2}").arg(outputIndex).arg(val));
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Signal Status
// ═══════════════════════════════════════════════════════════════════════════════

void LightwareMatrixController::requestInputSignalStatus()
{
    for (int i = 1; i <= m_deviceInfo.inputCount; ++i) {
        sendLW3Command(QStringLiteral("{/MEDIA/VIDEO/I%1.SignalPresent}").arg(i));
        sendLW3Command(QStringLiteral("{/MEDIA/VIDEO/I%1.Resolution}").arg(i));
        sendLW3Command(QStringLiteral("{/MEDIA/VIDEO/I%1.ColorSpace}").arg(i));
        sendLW3Command(QStringLiteral("{/MEDIA/VIDEO/I%1.BitDepth}").arg(i));
        sendLW3Command(QStringLiteral("{/MEDIA/VIDEO/I%1.HDRFormat}").arg(i));
        sendLW3Command(QStringLiteral("{/MEDIA/VIDEO/I%1.HDCPStatus}").arg(i));
    }
}

void LightwareMatrixController::requestOutputSignalStatus()
{
    for (int i = 1; i <= m_deviceInfo.outputCount; ++i) {
        sendLW3Command(QStringLiteral("{/MEDIA/VIDEO/O%1.SignalPresent}").arg(i));
        sendLW3Command(QStringLiteral("{/MEDIA/VIDEO/O%1.Resolution}").arg(i));
        sendLW3Command(QStringLiteral("{/MEDIA/VIDEO/O%1.HDCPStatus}").arg(i));
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  EDID Management
// ═══════════════════════════════════════════════════════════════════════════════

void LightwareMatrixController::copyEDID(int fromOutput, int toInput)
{
    QString cmd = QStringLiteral("CALL /MEDIA/EDID:copy(O%1,I%2)")
                      .arg(fromOutput)
                      .arg(toInput);
    sendLW3Command(cmd);
}

void LightwareMatrixController::setFactoryEDID(int inputIndex, const QString& edidPreset)
{
    QString cmd = QStringLiteral("CALL /MEDIA/EDID:setFactory(I%1,%2)")
                      .arg(inputIndex)
                      .arg(edidPreset);
    sendLW3Command(cmd);
}

QStringList LightwareMatrixController::factoryEDIDPresets()
{
    return {
        QStringLiteral("1080p60"),
        QStringLiteral("1080p50"),
        QStringLiteral("1080i60"),
        QStringLiteral("1080i50"),
        QStringLiteral("720p60"),
        QStringLiteral("720p50"),
        QStringLiteral("2160p60_420"),
        QStringLiteral("2160p60_444"),
        QStringLiteral("2160p30"),
        QStringLiteral("2160p25"),
        QStringLiteral("2160p24"),
        QStringLiteral("DCI_2K_24"),
        QStringLiteral("DCI_4K_24"),
        QStringLiteral("PCMode_1920x1200_60"),
        QStringLiteral("PCMode_2560x1440_60"),
        QStringLiteral("PCMode_3840x2160_30"),
    };
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Presets
// ═══════════════════════════════════════════════════════════════════════════════

void LightwareMatrixController::savePreset(int presetIndex)
{
    presetIndex = qBound(1, presetIndex, 32);
    QString cmd = QStringLiteral("CALL /MEDIA/XP:savePreset(%1)").arg(presetIndex);
    sendLW3Command(cmd);
}

void LightwareMatrixController::loadPreset(int presetIndex)
{
    presetIndex = qBound(1, presetIndex, 32);
    QString cmd = QStringLiteral("CALL /MEDIA/XP:loadPreset(%1)").arg(presetIndex);
    sendLW3Command(cmd);
    emit presetLoaded(presetIndex);

    // Refresh routing after preset load
    QTimer::singleShot(250, this, &LightwareMatrixController::requestRoutingTable);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Front Panel Lock
// ═══════════════════════════════════════════════════════════════════════════════

void LightwareMatrixController::setFrontPanelLock(bool locked)
{
    QString val = locked ? QStringLiteral("true") : QStringLiteral("false");
    sendLW3Command(QStringLiteral("{/MEDIA/DEVICE.FrontPanelLock=%1}").arg(val));
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Status Polling
// ═══════════════════════════════════════════════════════════════════════════════

void LightwareMatrixController::setStatusPollingInterval(int intervalMs)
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

void LightwareMatrixController::onPollTimer()
{
    if (!isConnected()) return;

    // Poll temperature and signal status
    sendLW3Command(QStringLiteral("{/MEDIA/DEVICE/Temperature}"));
    requestInputSignalStatus();
    requestOutputSignalStatus();
    requestRoutingTable();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Socket Callbacks
// ═══════════════════════════════════════════════════════════════════════════════

void LightwareMatrixController::onSocketConnected()
{
    core::Logger::info("LightwareLW3: Connected");
    setConnectionState(LightwareConnectionState::Connected);

    // Request device info to learn input/output counts
    requestDeviceInfo();

    if (m_pollTimer->interval() > 0) {
        m_pollTimer->start();
    }
}

void LightwareMatrixController::onSocketDisconnected()
{
    core::Logger::info("LightwareLW3: Disconnected");
    m_pollTimer->stop();
    setConnectionState(LightwareConnectionState::Disconnected);
}

void LightwareMatrixController::onSocketError(QAbstractSocket::SocketError error)
{
    Q_UNUSED(error)
    QString errMsg = m_socket->errorString();
    core::Logger::warn(QStringLiteral("LightwareLW3: Socket error: %1").arg(errMsg));
    m_pollTimer->stop();
    setConnectionState(LightwareConnectionState::Error);
    emit errorOccurred(errMsg);
}

void LightwareMatrixController::onSocketReadyRead()
{
    m_receiveBuffer.append(m_socket->readAll());

    // LW3 is line-oriented: each response ends with \r\n
    while (true) {
        int lineEnd = m_receiveBuffer.indexOf("\r\n");
        if (lineEnd < 0) break;

        QString line = QString::fromUtf8(m_receiveBuffer.left(lineEnd)).trimmed();
        m_receiveBuffer.remove(0, lineEnd + 2);

        if (!line.isEmpty()) {
            processLine(line);
        }
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  LW3 Protocol Implementation
// ═══════════════════════════════════════════════════════════════════════════════

void LightwareMatrixController::sendLW3Command(const QString& command)
{
    if (!isConnected()) {
        core::Logger::warn("LightwareLW3: Cannot send command — not connected");
        return;
    }

    QByteArray data = command.toUtf8() + "\r\n";
    m_socket->write(data);
}

void LightwareMatrixController::processLine(const QString& line)
{
    // LW3 responses can be:
    //   {/path.property=value}           — property value
    //   /path.property=value             — property notification
    //   CALL /path:method() OK           — method success
    //   ERROR ...                        — error response

    if (line.startsWith(QLatin1String("ERROR"))) {
        QString errMsg = line.mid(6).trimmed();
        core::Logger::warn(QStringLiteral("LightwareLW3: Device error: %1").arg(errMsg));
        emit errorOccurred(errMsg);
        return;
    }

    // Parse property response: {/path.property=value} or /path.property=value
    static QRegularExpression propRx(QStringLiteral(R"(\{?(/[^=]+)=([^}]*)\}?)"));
    auto match = propRx.match(line);
    if (match.hasMatch()) {
        QString path  = match.captured(1).trimmed();
        QString value = match.captured(2).trimmed();
        parsePropertyResponse(path, value);
        return;
    }

    // Parse method response: CALL /path:method() OK
    if (line.startsWith(QLatin1String("CALL")) && line.contains(QLatin1String("OK"))) {
        core::Logger::info(QStringLiteral("LightwareLW3: Command OK: %1").arg(line));
        return;
    }

    // Parse routing list: DestinationConnectionList response
    // Format: "I1 I3 I2 I4 I1 I2 I3 I4" (space-separated, one per output)
    if (line.contains(QLatin1String("DestinationConnectionList"))) {
        static QRegularExpression listRx(QStringLiteral(R"(DestinationConnectionList=(.+))"));
        auto listMatch = listRx.match(line);
        if (listMatch.hasMatch()) {
            QStringList sources = listMatch.captured(1).trimmed().split(QLatin1Char(' '),
                                                                         Qt::SkipEmptyParts);
            // Resize crosspoint table if needed
            int outCount = qMax(m_deviceInfo.outputCount, static_cast<int>(sources.size()));
            m_crosspoints.resize(outCount);

            for (int i = 0; i < sources.size(); ++i) {
                QString src = sources[i].trimmed();
                m_crosspoints[i].outputIndex = i + 1;
                if (src.startsWith(QLatin1Char('I'))) {
                    bool ok = false;
                    int idx = QStringView(src).mid(1).toInt(&ok);
                    m_crosspoints[i].inputIndex = ok ? idx : -1;
                } else {
                    m_crosspoints[i].inputIndex = -1;  // muted
                }
            }
            emit routingChanged(m_crosspoints);
        }
    }
}

void LightwareMatrixController::parsePropertyResponse(const QString& path, const QString& value)
{
    // ── Device info properties ──
    if (path.contains(QLatin1String("/MEDIA/DEVICE"))) {
        QString prop = path.section(QLatin1Char('.'), -1);
        parseDeviceInfoProperty(prop, value);
        return;
    }

    // ── Video/Audio signal properties ──
    // Path format: /MEDIA/VIDEO/I<n>.Property or /MEDIA/VIDEO/O<n>.Property
    static QRegularExpression portRx(QStringLiteral(R"(/MEDIA/(?:VIDEO|AUDIO)/([IO])(\d+)\.(.+))"));
    auto portMatch = portRx.match(path);
    if (portMatch.hasMatch()) {
        QString ioType = portMatch.captured(1);
        int portIdx    = portMatch.captured(2).toInt();
        QString prop   = portMatch.captured(3);
        bool isInput   = (ioType == QLatin1String("I"));

        parseSignalProperty(prop, value, isInput);

        // Get or create signal info
        auto& signalList = isInput ? m_inputSignals : m_outputSignals;
        if (portIdx > signalList.size()) {
            signalList.resize(portIdx);
        }
        auto& info = signalList[portIdx - 1];
        info.portIndex = portIdx;

        if (prop == QLatin1String("SignalPresent")) {
            info.signalPresent = (value == QLatin1String("true") || value == QLatin1String("1"));
        } else if (prop == QLatin1String("Resolution")) {
            // Parse "3840x2160@60" or "1920x1080@59.94i"
            static QRegularExpression resRx(QStringLiteral(
                R"((\d+)x(\d+)@([\d.]+)(i?))"));
            auto resMatch = resRx.match(value);
            if (resMatch.hasMatch()) {
                info.width       = resMatch.captured(1).toInt();
                info.height      = resMatch.captured(2).toInt();
                info.refreshRate = resMatch.captured(3).toDouble();
                info.interlaced  = !resMatch.captured(4).isEmpty();
            }
        } else if (prop == QLatin1String("ColorSpace")) {
            info.colorSpace = value;
        } else if (prop == QLatin1String("BitDepth")) {
            info.bitDepth = value.toInt();
        } else if (prop == QLatin1String("HDRFormat")) {
            info.hdr = (value != QLatin1String("None") && value != QLatin1String("SDR"));
        } else if (prop == QLatin1String("HDCPStatus")) {
            info.hdcpActive = (value != QLatin1String("None") && value != QLatin1String("Off"));
            if (value.contains(QLatin1String("2.2")))      info.hdcpVersion = 22;
            else if (value.contains(QLatin1String("1.4"))) info.hdcpVersion = 14;
            else                                            info.hdcpVersion = 0;
        }

        // Build format string
        info.formatString = QStringLiteral("%1x%2@%3%4 %5 %6bit%7")
            .arg(info.width)
            .arg(info.height)
            .arg(info.refreshRate, 0, 'f', 2)
            .arg(info.interlaced ? QStringLiteral("i") : QStringLiteral("p"))
            .arg(info.colorSpace)
            .arg(info.bitDepth)
            .arg(info.hdr ? QStringLiteral(" HDR") : QString());

        if (isInput)
            emit inputSignalStatusChanged(portIdx, info);
        else
            emit outputSignalStatusChanged(portIdx, info);
    }
}

void LightwareMatrixController::parseDeviceInfoProperty(const QString& prop, const QString& value)
{
    if (prop == QLatin1String("ProductName")) {
        m_deviceInfo.model = value;
        m_deviceInfo.family = detectFamily(value);
    } else if (prop == QLatin1String("SerialNumber")) {
        m_deviceInfo.serialNumber = value;
    } else if (prop == QLatin1String("FirmwareVersion")) {
        m_deviceInfo.firmwareVersion = value;
    } else if (prop == QLatin1String("MACAddress")) {
        m_deviceInfo.macAddress = value;
    } else if (prop == QLatin1String("Temperature")) {
        m_deviceInfo.temperature_C = value.toDouble();
    } else if (prop == QLatin1String("InputPortCount")) {
        m_deviceInfo.inputCount = value.toInt();
        m_inputSignals.resize(m_deviceInfo.inputCount);
        m_crosspoints.resize(qMax(static_cast<int>(m_crosspoints.size()), m_deviceInfo.outputCount));
    } else if (prop == QLatin1String("OutputPortCount")) {
        m_deviceInfo.outputCount = value.toInt();
        m_outputSignals.resize(m_deviceInfo.outputCount);
        m_crosspoints.resize(m_deviceInfo.outputCount);
        for (int i = 0; i < m_crosspoints.size(); ++i) {
            m_crosspoints[i].outputIndex = i + 1;
        }
        emit deviceInfoReceived(m_deviceInfo);

        // Now that we know port counts, request routing and signal status
        requestRoutingTable();
        requestInputSignalStatus();
        requestOutputSignalStatus();
    }
}

void LightwareMatrixController::parseSignalProperty(const QString& /*path*/,
                                                      const QString& /*value*/,
                                                      bool /*isInput*/)
{
    // Intentionally empty — signal properties are handled inline in
    // parsePropertyResponse() where per-port context is available.
}

LightwareSignalInfo LightwareMatrixController::parseSignalString(const QString& signalStr)
{
    LightwareSignalInfo info;
    static QRegularExpression resRx(QStringLiteral(R"((\d+)x(\d+)@([\d.]+)(i?))"));
    auto match = resRx.match(signalStr);
    if (match.hasMatch()) {
        info.signalPresent = true;
        info.width         = match.captured(1).toInt();
        info.height        = match.captured(2).toInt();
        info.refreshRate   = match.captured(3).toDouble();
        info.interlaced    = !match.captured(4).isEmpty();
    }
    return info;
}

LightwareDeviceFamily LightwareMatrixController::detectFamily(const QString& model)
{
    if (model.startsWith(QLatin1String("MX2"), Qt::CaseInsensitive))
        return LightwareDeviceFamily::MX2;
    if (model.startsWith(QLatin1String("MMX"), Qt::CaseInsensitive))
        return LightwareDeviceFamily::MMX;
    if (model.startsWith(QLatin1String("UMX"), Qt::CaseInsensitive))
        return LightwareDeviceFamily::UMX_TPS;
    return LightwareDeviceFamily::Other;
}

void LightwareMatrixController::setConnectionState(LightwareConnectionState state)
{
    if (m_connectionState != state) {
        m_connectionState = state;
        emit connectionStateChanged(state);
    }
}

} // namespace display
