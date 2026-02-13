#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  AJAInputSource — AJA NTV2 SDK capture input source
//
//  Implements InputSource for live video capture from AJA Corvid / Kona
//  PCIe cards via the NTV2 SDK AutoCirculate API.
//
//  Key design:
//  - Uses AutoCirculate for zero-copy ring-buffer capture with low latency.
//  - A dedicated capture thread pulls frames from the DMA ring buffer and
//    enqueues deep-copied OwnedVideoFrames for the InputManager decode loop.
//  - Supports UYVY 8-bit and V210 10-bit pixel formats.
//
//  Requires: HAVE_AJA compile flag, AJA NTV2 SDK + hardware.
// ═══════════════════════════════════════════════════════════════════════════════

#include "video/input_source.h"
#include "video/video_frame.h"

#include <QMutex>
#include <QWaitCondition>

#include <deque>
#include <QThread>

#include <atomic>
#include <memory>

namespace video {

class AJAInputSource : public InputSource {
    Q_OBJECT

public:
    /// @param deviceIndex  Zero-based AJA device index
    /// @param use10Bit     true → V210 (10-bit), false → UYVY (8-bit, default)
    explicit AJAInputSource(int deviceIndex = 0, bool use10Bit = false,
                             QObject* parent = nullptr);
    ~AJAInputSource() override;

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

signals:
    void formatChanged(int newWidth, int newHeight, double newFps);

private:
    /// Capture thread function — pulls frames from AJA DMA ring
    void captureLoop();

    int  m_deviceIndex = 0;
    bool m_use10Bit    = false;

    // Capture thread
    std::unique_ptr<QThread> m_captureThread;
    std::atomic<bool> m_captureRunning{false};

    // Frame queue (capture thread → nextFrame consumer)
    static constexpr int kMaxQueuedFrames = 3;
    std::deque<OwnedVideoFrame> m_frameQueue;
    mutable QMutex         m_queueMutex;
    QWaitCondition         m_queueCond;

    // Keeps the last dequeued frame alive so nextFrame()'s returned
    // VideoFrame data pointers remain valid until the next call.
    OwnedVideoFrame m_currentFrame;

    // Stream info
    std::atomic<int>    m_width{0};
    std::atomic<int>    m_height{0};
    std::atomic<double> m_fps{0.0};

    // AJA NTV2 handles (opaque — real types from ajantv2 headers)
    // When HAVE_AJA is defined, these become CNTV2Card* etc.
    void* m_ajaDevice = nullptr;   ///< CNTV2Card* (opaque)
};

} // namespace video
