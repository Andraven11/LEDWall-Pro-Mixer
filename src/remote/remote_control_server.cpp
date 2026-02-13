// ═══════════════════════════════════════════════════════════════════════════════
//  RemoteControlServer — WebSocket + REST API for external control
// ═══════════════════════════════════════════════════════════════════════════════

#include "remote/remote_control_server.h"

#include "core/logger.h"
#include "compositing/mix_bus.h"
#include "audio/audio_mixer.h"
#include "recording/recording_engine.h"
#include "recording/stream_output.h"
#include "video/input_manager.h"

#include <QWebSocketServer>
#include <QWebSocket>
#include <QTcpServer>
#include <QTcpSocket>
#include <QJsonDocument>
#include <QJsonArray>
#include <QHostAddress>
#include <QUrl>
#include <QUrlQuery>

namespace remote {

// ═════════════════════════════════════════════════════════════════════════════
//  Construction / Destruction
// ═════════════════════════════════════════════════════════════════════════════

RemoteControlServer::RemoteControlServer(QObject* parent)
    : QObject(parent)
{
}

RemoteControlServer::~RemoteControlServer() {
    shutdown();
}

// ═════════════════════════════════════════════════════════════════════════════
//  Lifecycle
// ═════════════════════════════════════════════════════════════════════════════

bool RemoteControlServer::initialize(int wsPort, int httpPort) {
    if (m_running) return true;

    m_wsPort   = wsPort;
    m_httpPort = httpPort;

    // ── WebSocket server ────────────────────────────────────────
    m_wsServer = std::make_unique<QWebSocketServer>(
        QStringLiteral("LEDWallProMixer-Remote"),
        QWebSocketServer::NonSecureMode, this);

    if (!m_wsServer->listen(QHostAddress::Any, static_cast<quint16>(wsPort))) {
        core::Logger::error(QStringLiteral("RemoteControl: WebSocket failed to listen on port %1: %2")
                                .arg(wsPort).arg(m_wsServer->errorString()));
        return false;
    }
    connect(m_wsServer.get(), &QWebSocketServer::newConnection,
            this, &RemoteControlServer::onNewWsConnection);

    // ── HTTP/REST server ────────────────────────────────────────
    m_httpServer = std::make_unique<QTcpServer>(this);
    if (!m_httpServer->listen(QHostAddress::Any, static_cast<quint16>(httpPort))) {
        core::Logger::error(QStringLiteral("RemoteControl: HTTP failed to listen on port %1: %2")
                                .arg(httpPort).arg(m_httpServer->errorString()));
        m_wsServer->close();
        return false;
    }
    connect(m_httpServer.get(), &QTcpServer::newConnection,
            this, &RemoteControlServer::onNewHttpConnection);

    m_running = true;
    core::Logger::info(QStringLiteral("RemoteControl: WebSocket on port %1, HTTP on port %2")
                           .arg(wsPort).arg(httpPort));
    return true;
}

void RemoteControlServer::shutdown() {
    if (!m_running) return;

    // Disconnect all WebSocket clients
    for (auto* client : std::as_const(m_wsClients)) {
        client->close();
        client->deleteLater();
    }
    m_wsClients.clear();

    if (m_wsServer) {
        m_wsServer->close();
        m_wsServer.reset();
    }
    if (m_httpServer) {
        m_httpServer->close();
        m_httpServer.reset();
    }

    m_running = false;
    core::Logger::info("RemoteControl: shut down");
}

int RemoteControlServer::connectedClients() const {
    return m_wsClients.size();
}

// ═════════════════════════════════════════════════════════════════════════════
//  Serialization
// ═════════════════════════════════════════════════════════════════════════════

QJsonObject RemoteControlServer::toJson() const {
    return {
        {"enabled", m_running},
        {"wsPort",  m_wsPort},
        {"httpPort", m_httpPort}
    };
}

void RemoteControlServer::fromJson(const QJsonObject& obj) {
    m_wsPort   = obj.value("wsPort").toInt(9800);
    m_httpPort = obj.value("httpPort").toInt(9801);
}

// ═════════════════════════════════════════════════════════════════════════════
//  WebSocket Handlers
// ═════════════════════════════════════════════════════════════════════════════

void RemoteControlServer::onNewWsConnection() {
    while (m_wsServer->hasPendingConnections()) {
        auto* socket = m_wsServer->nextPendingConnection();
        if (!socket) continue;

        const QString addr = socket->peerAddress().toString() +
                             QStringLiteral(":") + QString::number(socket->peerPort());

        connect(socket, &QWebSocket::textMessageReceived,
                this, &RemoteControlServer::onWsTextMessage);
        connect(socket, &QWebSocket::disconnected,
                this, &RemoteControlServer::onWsDisconnected);

        m_wsClients.append(socket);
        core::Logger::info(QStringLiteral("RemoteControl: WS client connected — %1 (total: %2)")
                               .arg(addr).arg(m_wsClients.size()));
        emit clientConnected(addr);

        // Send welcome with available methods
        QJsonObject welcome;
        welcome["event"]   = QStringLiteral("connected");
        welcome["version"] = QStringLiteral("3.0.0");
        welcome["methods"] = QJsonArray({
            "getStatus", "cut", "autoTransition",
            "setProgramScene", "setPreviewScene", "getScenes",
            "setMasterVolume", "setMasterMuted",
            "setChannelVolume", "setChannelMuted", "getAudioState",
            "startRecording", "stopRecording",
            "startStreaming", "stopStreaming"
        });
        socket->sendTextMessage(QJsonDocument(welcome).toJson(QJsonDocument::Compact));
    }
}

void RemoteControlServer::onWsTextMessage(const QString& message) {
    auto* socket = qobject_cast<QWebSocket*>(sender());
    if (!socket) return;

    // Parse JSON-RPC style: { "method": "cut", "params": { ... }, "id": 123 }
    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(message.toUtf8(), &parseErr);
    if (doc.isNull()) {
        QJsonObject errResp;
        errResp["error"] = QStringLiteral("Invalid JSON: %1").arg(parseErr.errorString());
        socket->sendTextMessage(QJsonDocument(errResp).toJson(QJsonDocument::Compact));
        return;
    }

    const QJsonObject req = doc.object();
    const QString method  = req.value("method").toString();
    const QJsonObject params = req.value("params").toObject();
    const QJsonValue idVal = req.value("id");

    if (method.isEmpty()) {
        QJsonObject errResp;
        errResp["error"] = QStringLiteral("Missing 'method' field");
        if (!idVal.isUndefined()) errResp["id"] = idVal;
        socket->sendTextMessage(QJsonDocument(errResp).toJson(QJsonDocument::Compact));
        return;
    }

    emit commandReceived(method, params);

    QJsonObject result = handleCommand(method, params);
    result["method"] = method;
    if (!idVal.isUndefined()) result["id"] = idVal;

    socket->sendTextMessage(QJsonDocument(result).toJson(QJsonDocument::Compact));
}

void RemoteControlServer::onWsDisconnected() {
    auto* socket = qobject_cast<QWebSocket*>(sender());
    if (!socket) return;

    const QString addr = socket->peerAddress().toString() +
                         QStringLiteral(":") + QString::number(socket->peerPort());

    m_wsClients.removeAll(socket);
    socket->deleteLater();

    core::Logger::info(QStringLiteral("RemoteControl: WS client disconnected — %1 (remaining: %2)")
                           .arg(addr).arg(m_wsClients.size()));
    emit clientDisconnected(addr);
}

// ═════════════════════════════════════════════════════════════════════════════
//  HTTP / REST Handlers
// ═════════════════════════════════════════════════════════════════════════════

void RemoteControlServer::onNewHttpConnection() {
    while (m_httpServer->hasPendingConnections()) {
        auto* socket = m_httpServer->nextPendingConnection();
        if (!socket) continue;

        connect(socket, &QTcpSocket::readyRead, this, [this, socket]() {
            handleHttpRequest(socket);
        });
        // Auto-cleanup on disconnect
        connect(socket, &QTcpSocket::disconnected, socket, &QTcpSocket::deleteLater);
    }
}

void RemoteControlServer::handleHttpRequest(QTcpSocket* socket) {
    const QByteArray rawData = socket->readAll();
    const QString request = QString::fromUtf8(rawData);

    // Parse first line: "GET /api/status HTTP/1.1"
    const int firstNewline = request.indexOf('\n');
    const QString firstLine = (firstNewline > 0) ? request.left(firstNewline).trimmed() : request;
    const QStringList parts = firstLine.split(' ');
    if (parts.size() < 2) {
        socket->write(buildHttpResponse(400, R"({"error":"Bad request"})"));
        socket->flush();
        socket->disconnectFromHost();
        return;
    }

    const QString httpMethod = parts.at(0).toUpper();
    const QUrl url(parts.at(1));
    const QString path = url.path();

    // CORS headers for browser-based clients
    QByteArray corsHeaders =
        "Access-Control-Allow-Origin: *\r\n"
        "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n"
        "Access-Control-Allow-Headers: Content-Type\r\n";

    // Preflight
    if (httpMethod == "OPTIONS") {
        QByteArray resp = "HTTP/1.1 204 No Content\r\n" + corsHeaders + "\r\n";
        socket->write(resp);
        socket->flush();
        socket->disconnectFromHost();
        return;
    }

    // Route: /api/<method>
    QString method;
    QJsonObject params;

    if (path.startsWith("/api/")) {
        method = path.mid(5); // strip "/api/"

        // For POST, parse JSON body
        if (httpMethod == "POST") {
            const int bodyStart = request.indexOf("\r\n\r\n");
            if (bodyStart > 0) {
                const QString body = request.mid(bodyStart + 4);
                params = QJsonDocument::fromJson(body.toUtf8()).object();
            }
        } else {
            // For GET, use query parameters
            QUrlQuery query(url);
            for (const auto& item : query.queryItems()) {
                params[item.first] = item.second;
            }
        }
    } else if (path == "/" || path == "/api") {
        // API index — list available endpoints
        QJsonObject index;
        index["name"]    = QStringLiteral("LEDWall Pro Mixer Remote API");
        index["version"] = QStringLiteral("3.0.0");
        index["endpoints"] = QJsonArray({
            "/api/getStatus", "/api/cut", "/api/autoTransition",
            "/api/setProgramScene", "/api/setPreviewScene", "/api/getScenes",
            "/api/setMasterVolume", "/api/setMasterMuted",
            "/api/setChannelVolume", "/api/setChannelMuted", "/api/getAudioState",
            "/api/startRecording", "/api/stopRecording",
            "/api/startStreaming", "/api/stopStreaming"
        });
        QByteArray body = QJsonDocument(index).toJson(QJsonDocument::Compact);
        QByteArray resp = buildHttpResponse(200, body) ;
        // Insert CORS before final \r\n
        socket->write(resp);
        socket->flush();
        socket->disconnectFromHost();
        return;
    } else {
        socket->write(buildHttpResponse(404, R"({"error":"Not found"})"));
        socket->flush();
        socket->disconnectFromHost();
        return;
    }

    emit commandReceived(method, params);

    QJsonObject result = handleCommand(method, params);
    result["method"] = method;

    QByteArray body = QJsonDocument(result).toJson(QJsonDocument::Compact);
    socket->write(buildHttpResponse(200, body));
    socket->flush();
    socket->disconnectFromHost();
}

QByteArray RemoteControlServer::buildHttpResponse(int statusCode, const QByteArray& body,
                                                   const QByteArray& contentType) {
    const char* statusText = "OK";
    if (statusCode == 400) statusText = "Bad Request";
    else if (statusCode == 404) statusText = "Not Found";
    else if (statusCode == 500) statusText = "Internal Server Error";

    QByteArray resp;
    resp.append("HTTP/1.1 ");
    resp.append(QByteArray::number(statusCode));
    resp.append(' ');
    resp.append(statusText);
    resp.append("\r\n");
    resp.append("Content-Type: ");
    resp.append(contentType);
    resp.append("\r\n");
    resp.append("Content-Length: ");
    resp.append(QByteArray::number(body.size()));
    resp.append("\r\n");
    resp.append("Access-Control-Allow-Origin: *\r\n");
    resp.append("Connection: close\r\n");
    resp.append("\r\n");
    resp.append(body);
    return resp;
}

// ═════════════════════════════════════════════════════════════════════════════
//  Command Dispatch
// ═════════════════════════════════════════════════════════════════════════════

QJsonObject RemoteControlServer::handleCommand(const QString& method, const QJsonObject& params) {
    // Dispatch table
    if (method == "getStatus")          return cmdGetStatus();
    if (method == "cut")                return cmdCut();
    if (method == "autoTransition")     return cmdAutoTransition(params);
    if (method == "setProgramScene")    return cmdSetProgramScene(params);
    if (method == "setPreviewScene")    return cmdSetPreviewScene(params);
    if (method == "getScenes")          return cmdGetScenes();
    if (method == "setMasterVolume")    return cmdSetMasterVolume(params);
    if (method == "setMasterMuted")     return cmdSetMasterMuted(params);
    if (method == "setChannelVolume")   return cmdSetChannelVolume(params);
    if (method == "setChannelMuted")    return cmdSetChannelMuted(params);
    if (method == "getAudioState")      return cmdGetAudioState();
    if (method == "startRecording")     return cmdStartRecording();
    if (method == "stopRecording")      return cmdStopRecording();
    if (method == "startStreaming")     return cmdStartStreaming();
    if (method == "stopStreaming")      return cmdStopStreaming();

    return {{"error", QStringLiteral("Unknown method: %1").arg(method)}};
}

// ═════════════════════════════════════════════════════════════════════════════
//  Command Implementations
// ═════════════════════════════════════════════════════════════════════════════

QJsonObject RemoteControlServer::cmdGetStatus() {
    QJsonObject result;
    result["ok"] = true;
    result["connectedClients"] = m_wsClients.size();
    if (m_mixBus) {
        result["programScene"] = m_mixBus->programSceneId();
        result["previewScene"] = m_mixBus->previewSceneId();
    }
    if (m_recording) {
        result["recording"] = m_recording->isRecording();
    }
    if (m_stream) {
        result["streaming"] = m_stream->isStreaming();
    }
    return result;
}

QJsonObject RemoteControlServer::cmdCut() {
    if (!m_mixBus) return {{"error", "MixBus not available"}};
    m_mixBus->cut();
    broadcastEvent("sceneSwitched", {{"type", "cut"}});
    return {{"ok", true}};
}

QJsonObject RemoteControlServer::cmdAutoTransition(const QJsonObject& params) {
    if (!m_mixBus) return {{"error", "MixBus not available"}};
    Q_UNUSED(params); // Could take duration, type, etc.
    m_mixBus->autoTransition();
    broadcastEvent("sceneSwitched", {{"type", "auto"}});
    return {{"ok", true}};
}

QJsonObject RemoteControlServer::cmdSetProgramScene(const QJsonObject& params) {
    if (!m_mixBus) return {{"error", "MixBus not available"}};
    const int sceneId = params.value("sceneId").toInt(-1);
    if (sceneId < 0) return {{"error", "Missing or invalid 'sceneId'"}};
    m_mixBus->setProgramScene(sceneId);
    broadcastEvent("programChanged", {{"sceneId", sceneId}});
    return {{"ok", true}};
}

QJsonObject RemoteControlServer::cmdSetPreviewScene(const QJsonObject& params) {
    if (!m_mixBus) return {{"error", "MixBus not available"}};
    const int sceneId = params.value("sceneId").toInt(-1);
    if (sceneId < 0) return {{"error", "Missing or invalid 'sceneId'"}};
    m_mixBus->setPreviewScene(sceneId);
    broadcastEvent("previewChanged", {{"sceneId", sceneId}});
    return {{"ok", true}};
}

QJsonObject RemoteControlServer::cmdGetScenes() {
    if (!m_mixBus) return {{"error", "MixBus not available"}};
    QJsonArray scenes;
    for (const auto& scene : m_mixBus->scenes()) {
        QJsonObject s;
        s["id"]   = scene->id();
        s["name"] = scene->name();
        scenes.append(s);
    }
    return {{"ok", true}, {"scenes", scenes}};
}

QJsonObject RemoteControlServer::cmdSetMasterVolume(const QJsonObject& params) {
    if (!m_audioMixer) return {{"error", "AudioMixer not available"}};
    const double vol = params.value("volume").toDouble(-1.0);
    if (vol < 0.0 || vol > 1.0) return {{"error", "'volume' must be 0.0–1.0"}};
    m_audioMixer->setMasterVolume(static_cast<float>(vol));
    broadcastEvent("masterVolumeChanged", {{"volume", vol}});
    return {{"ok", true}};
}

QJsonObject RemoteControlServer::cmdSetMasterMuted(const QJsonObject& params) {
    if (!m_audioMixer) return {{"error", "AudioMixer not available"}};
    const bool muted = params.value("muted").toBool();
    m_audioMixer->setMasterMuted(muted);
    broadcastEvent("masterMuteChanged", {{"muted", muted}});
    return {{"ok", true}};
}

QJsonObject RemoteControlServer::cmdSetChannelVolume(const QJsonObject& params) {
    if (!m_audioMixer) return {{"error", "AudioMixer not available"}};
    const int index = params.value("channel").toInt(-1);
    const double vol = params.value("volume").toDouble(-1.0);
    if (index < 0) return {{"error", "Missing 'channel' index"}};
    if (vol < 0.0 || vol > 1.0) return {{"error", "'volume' must be 0.0–1.0"}};
    m_audioMixer->setVolume(index, static_cast<float>(vol));
    return {{"ok", true}};
}

QJsonObject RemoteControlServer::cmdSetChannelMuted(const QJsonObject& params) {
    if (!m_audioMixer) return {{"error", "AudioMixer not available"}};
    const int index = params.value("channel").toInt(-1);
    const bool muted = params.value("muted").toBool();
    if (index < 0) return {{"error", "Missing 'channel' index"}};
    m_audioMixer->setMuted(index, muted);
    return {{"ok", true}};
}

QJsonObject RemoteControlServer::cmdGetAudioState() {
    if (!m_audioMixer) return {{"error", "AudioMixer not available"}};
    QJsonObject state;
    state["masterVolume"] = static_cast<double>(m_audioMixer->masterVolume());
    state["masterMuted"]  = m_audioMixer->isMasterMuted();
    state["channelCount"] = m_audioMixer->channelCount();
    // Per-channel basic info
    QJsonArray channels;
    for (int i = 0; i < m_audioMixer->channelCount(); ++i) {
        auto* ch = m_audioMixer->channel(i);
        if (!ch) continue;
        QJsonObject c;
        c["index"]  = i;
        c["name"]   = ch->name();
        c["volume"] = static_cast<double>(ch->volume());
        c["muted"]  = ch->isMuted();
        c["solo"]   = ch->isSolo();
        c["pan"]    = static_cast<double>(ch->pan());
        channels.append(c);
    }
    state["channels"] = channels;
    return {{"ok", true}, {"audio", state}};
}

QJsonObject RemoteControlServer::cmdStartRecording() {
    if (!m_recording) return {{"error", "RecordingEngine not available"}};
    if (m_recording->isRecording()) return {{"error", "Already recording"}};
    m_recording->startRecording();
    broadcastEvent("recordingStarted");
    return {{"ok", true}};
}

QJsonObject RemoteControlServer::cmdStopRecording() {
    if (!m_recording) return {{"error", "RecordingEngine not available"}};
    if (!m_recording->isRecording()) return {{"error", "Not recording"}};
    m_recording->stopRecording();
    broadcastEvent("recordingStopped");
    return {{"ok", true}};
}

QJsonObject RemoteControlServer::cmdStartStreaming() {
    if (!m_stream) return {{"error", "StreamOutput not available"}};
    if (m_stream->isStreaming()) return {{"error", "Already streaming"}};
    m_stream->startStreaming();
    broadcastEvent("streamingStarted");
    return {{"ok", true}};
}

QJsonObject RemoteControlServer::cmdStopStreaming() {
    if (!m_stream) return {{"error", "StreamOutput not available"}};
    if (!m_stream->isStreaming()) return {{"error", "Not streaming"}};
    m_stream->stopStreaming();
    broadcastEvent("streamingStopped");
    return {{"ok", true}};
}

// ═════════════════════════════════════════════════════════════════════════════
//  Broadcast Events
// ═════════════════════════════════════════════════════════════════════════════

void RemoteControlServer::broadcastEvent(const QString& event, const QJsonObject& data) {
    QJsonObject msg;
    msg["event"] = event;
    if (!data.isEmpty()) msg["data"] = data;

    const QByteArray payload = QJsonDocument(msg).toJson(QJsonDocument::Compact);

    for (auto* client : std::as_const(m_wsClients)) {
        if (client->isValid()) {
            client->sendTextMessage(QString::fromUtf8(payload));
        }
    }
}

} // namespace remote
