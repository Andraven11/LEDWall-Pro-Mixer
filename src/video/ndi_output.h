#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  NDISender — send program output as an NDI source on the network
//
//  Makes the composited program feed visible to any NDI receiver on the
//  local network (e.g. "LEDWall Pro Mixer - Program"). Receives BGRA32
//  frames from the MixBus and delivers them via NDIlib_send_send_video_v2.
//
//  Audio can also be sent via sendAudio() for a complete NDI output.
//
//  Requires: HAVE_NDI compile flag, NDI Runtime DLL on the system.
// ═══════════════════════════════════════════════════════════════════════════════

#include "display/output_target.h"

#include <atomic>
#include <memory>
#include <QMutex>
#include <QString>

#ifdef HAVE_NDI
#include "ndi_sdk_types.h"
#endif

namespace video {

class NDIManager;

class NDISender : public display::OutputTarget {
    Q_OBJECT

public:
    /// @param ndiManager  Must outlive this output (not owned)
    /// @param sendName    Name visible on the network (e.g. "LEDWall Pro Mixer - Program")
    explicit NDISender(NDIManager* ndiManager,
                      const QString& sendName = QStringLiteral("LEDWall Pro Mixer - Program"),
                      QObject* parent = nullptr);
    ~NDISender() override;

    /// Create the NDI sender. Returns false if NDI is unavailable.
    bool openOutput();

    /// Destroy the NDI sender and stop transmitting.
    void closeOutput();

    /// Send a composited BGRA32 frame.
    /// @param frameData  Pointer to BGRA32 pixel data
    /// @param w          Frame width
    /// @param h          Frame height
    /// @param stride     Bytes per row (typically w * 4)
    /// @param fpsN       Numerator of frame rate (e.g. 60000)
    /// @param fpsD       Denominator of frame rate (e.g. 1001)
    /// @return true if the frame was sent successfully
    bool deliverFrame(const uint8_t* frameData, int w, int h, int stride,
                      int fpsN = 60000, int fpsD = 1001);

    /// Send interleaved float32 audio.
    bool sendAudio(const float* data, int channels, int samples, int sampleRate);

    /// Whether the NDI sender is active.
    [[nodiscard]] bool isOutputActive() const noexcept { return m_outputActive.load(); }

    /// Human-readable name of this NDI output.
    [[nodiscard]] QString sendName() const { return m_sendName; }

signals:
    void outputStarted();
    void outputStopped();
    void outputError(const QString& message);

private:
    void releaseResources();

    NDIManager* m_ndiManager = nullptr;   // not owned
    QString m_sendName;
    std::atomic<bool> m_outputActive{false};

#ifdef HAVE_NDI
    NDIlib_send_instance_t m_sender = nullptr;
    QMutex m_sendMutex;   ///< Serializes deliverFrame / sendAudio
#endif
};

} // namespace video
