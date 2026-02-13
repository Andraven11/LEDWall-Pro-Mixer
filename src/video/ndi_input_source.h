#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  NDIInputSource — NDI network video/audio receive
//
//  Implements InputSource for receiving live video from an NDI source
//  on the local network. Uses NDIlib_recv_create_v3 + NDIlib_recv_capture_v2
//  on a dedicated capture thread.
//
//  Pixel format: UYVY or BGRA depending on what the sender prefers
//  (we request UYVY_BGRA — the SDK picks the best match).
//
//  Audio: interleaved float32 → future integration with AudioMixer.
//
//  Requires: HAVE_NDI compile flag, NDI Runtime DLL on the system.
// ═══════════════════════════════════════════════════════════════════════════════

#include "video/input_source.h"
#include "video/video_frame.h"

#include <QMutex>
#include <QWaitCondition>
#include <QThread>

#include <deque>
#include <atomic>
#include <memory>

#ifdef HAVE_NDI
#include "ndi_sdk_types.h"
#endif

namespace video {

class NDIManager;  // forward

class NDIInputSource : public InputSource {
    Q_OBJECT

public:
    /// @param ndiManager  Must outlive this source (not owned)
    /// @param sourceName  NDI source name (e.g. "MACHINE (Source)")
    /// @param sourceUrl   NDI URL (optional — name is sufficient)
    explicit NDIInputSource(NDIManager* ndiManager,
                            const QString& sourceName,
                            const QString& sourceUrl = {},
                            QObject* parent = nullptr);
    ~NDIInputSource() override;

    // ── InputSource interface ────────────────────────────────────
    bool open() override;
    void close() override;
    bool start() override;
    void stop() override;

    [[nodiscard]] VideoFrame nextFrame() override;
    [[nodiscard]] int  width()  const override;
    [[nodiscard]] int  height() const override;
    [[nodiscard]] double fps()  const override;
    [[nodiscard]] bool isLive() const override { return true; }
    [[nodiscard]] QString codecName() const override;

    // ── NDI-specific ─────────────────────────────────────────────
    [[nodiscard]] QString ndiSourceName() const { return m_sourceName; }
    [[nodiscard]] QString ndiSourceUrl()  const { return m_sourceUrl;  }

    /// Set PGM/PVW tally for this source's sender
    void setTally(bool onProgram, bool onPreview);

signals:
    void formatChanged(int newWidth, int newHeight, double newFps);
    void audioFrameReceived(const float* data, int channels, int samples, int sampleRate);

    /// Emitted when the NDI source is no longer sending frames
    void connectionLost(const QString& sourceName);

    /// Emitted when the connection is re-established after a loss
    void connectionRestored(const QString& sourceName);

private:
    void captureLoop();
    void releaseResources();

    /// Attempt to reconnect receiver after connection loss
    bool attemptReconnect();

    NDIManager* m_ndiManager = nullptr;   // not owned
    QString     m_sourceName;
    QString     m_sourceUrl;

    // Frame queue (capture thread → nextFrame consumer)
    static constexpr int kMaxQueuedFrames = 3;
    std::deque<OwnedVideoFrame> m_frameQueue;
    mutable QMutex         m_queueMutex;
    QWaitCondition         m_queueCond;

    // Keeps the last dequeued frame alive so nextFrame()'s returned
    // VideoFrame data pointers remain valid until the next call.
    OwnedVideoFrame m_currentFrame;

    // Stream info (updated on first received frame)
    std::atomic<int>    m_width{0};
    std::atomic<int>    m_height{0};
    std::atomic<double> m_fps{0.0};

    // Capture thread
    std::unique_ptr<QThread> m_captureThread;
    std::atomic<bool>        m_capturing{false};

    // Connection timeout / reconnect
    static constexpr int kTimeoutThresholdMs    = 5000;  ///< No frames for 5s = lost
    static constexpr int kReconnectDelayMs      = 2000;  ///< Wait before reconnect attempt
    static constexpr int kMaxReconnectAttempts   = 10;    ///< Max consecutive retries
    std::atomic<bool>        m_connectionLost{false};

#ifdef HAVE_NDI
    NDIlib_recv_instance_t m_receiver = nullptr;
#endif
};

} // namespace video
