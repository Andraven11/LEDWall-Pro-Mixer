#pragma once

#include <QObject>
#include <QJsonObject>
#include <QString>
#include <QList>
#include <memory>

class QWebSocketServer;
class QWebSocket;
class QTcpServer;

namespace compositing {
class MixBus;
}

namespace audio {
class AudioMixer;
}

namespace recording {
class RecordingEngine;
class StreamOutput;
}

namespace video {
class InputManager;
}

namespace remote {

/**
 * @brief Remote control server providing WebSocket + REST API for external clients.
 *
 * Enables external control panels, mobile companion apps, and Bitfocus Companion
 * to interact with LEDWall Pro Mixer over the network.
 *
 * Protocol:
 *   - **WebSocket** (default port 9800): JSON-RPC 2.0 style messages for real-time control
 *   - **HTTP/REST** (default port 9801): Stateless JSON API for queries and simple commands
 *
 * Thread safety:
 *   - All I/O runs on the Qt event loop thread (main thread signals/slots)
 *   - Subsystem pointers are set once at init, never changed during operation
 */
class RemoteControlServer : public QObject {
    Q_OBJECT

public:
    explicit RemoteControlServer(QObject* parent = nullptr);
    ~RemoteControlServer() override;

    // ── Configuration ────────────────────────────────────────────

    void setMixBus(compositing::MixBus* bus) { m_mixBus = bus; }
    void setAudioMixer(audio::AudioMixer* mixer) { m_audioMixer = mixer; }
    void setRecordingEngine(recording::RecordingEngine* rec) { m_recording = rec; }
    void setStreamOutput(recording::StreamOutput* stream) { m_stream = stream; }
    void setInputManager(video::InputManager* inputs) { m_inputs = inputs; }

    /// Start listening. Returns true if both servers started successfully.
    bool initialize(int wsPort = 9800, int httpPort = 9801);

    /// Stop all servers and disconnect clients.
    void shutdown();

    [[nodiscard]] bool isRunning() const { return m_running; }
    [[nodiscard]] int connectedClients() const;

    // ── Serialization ────────────────────────────────────────────

    [[nodiscard]] QJsonObject toJson() const;
    void fromJson(const QJsonObject& obj);

signals:
    void clientConnected(const QString& address);
    void clientDisconnected(const QString& address);
    void commandReceived(const QString& method, const QJsonObject& params);

private slots:
    // WebSocket
    void onNewWsConnection();
    void onWsTextMessage(const QString& message);
    void onWsDisconnected();

    // HTTP
    void onNewHttpConnection();

private:
    QJsonObject handleCommand(const QString& method, const QJsonObject& params);

    // Command handlers — return result JSON
    QJsonObject cmdGetStatus();
    QJsonObject cmdCut();
    QJsonObject cmdAutoTransition(const QJsonObject& params);
    QJsonObject cmdSetProgramScene(const QJsonObject& params);
    QJsonObject cmdSetPreviewScene(const QJsonObject& params);
    QJsonObject cmdGetScenes();
    QJsonObject cmdSetMasterVolume(const QJsonObject& params);
    QJsonObject cmdSetMasterMuted(const QJsonObject& params);
    QJsonObject cmdSetChannelVolume(const QJsonObject& params);
    QJsonObject cmdSetChannelMuted(const QJsonObject& params);
    QJsonObject cmdGetAudioState();
    QJsonObject cmdStartRecording();
    QJsonObject cmdStopRecording();
    QJsonObject cmdStartStreaming();
    QJsonObject cmdStopStreaming();

    // HTTP helpers
    void handleHttpRequest(QTcpSocket* socket);
    QByteArray buildHttpResponse(int statusCode, const QByteArray& body,
                                 const QByteArray& contentType = "application/json");

    // WebSocket broadcast
    void broadcastEvent(const QString& event, const QJsonObject& data = {});

    // Subsystem pointers (non-owning — set once before initialize())
    compositing::MixBus*         m_mixBus    = nullptr;
    audio::AudioMixer*           m_audioMixer = nullptr;
    recording::RecordingEngine*  m_recording  = nullptr;
    recording::StreamOutput*     m_stream     = nullptr;
    video::InputManager*         m_inputs     = nullptr;

    // Servers
    std::unique_ptr<QWebSocketServer> m_wsServer;
    std::unique_ptr<QTcpServer>       m_httpServer;
    QList<QWebSocket*>                m_wsClients;

    bool m_running = false;
    int  m_wsPort  = 9800;
    int  m_httpPort = 9801;
};

} // namespace remote
