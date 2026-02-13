// ═══════════════════════════════════════════════════════════════════════════════
//  AJAInputSource — AJA NTV2 SDK capture implementation
//
//  NOTE: This is a scaffold. The real implementation requires linking against
//  ajantv2.lib and including NTV2 headers (<ajantv2/includes/ntv2card.h>, etc.).
//  The capture loop uses AutoCirculate for DMA ring-buffer capture.
//  When HAVE_AJA is not defined, all methods return failure gracefully.
// ═══════════════════════════════════════════════════════════════════════════════
#include "video/aja_input_source.h"
#include "core/logger.h"

#ifdef HAVE_AJA
// AJA NTV2 SDK headers would go here:
// #include <ajantv2/includes/ntv2card.h>
// #include <ajantv2/includes/ntv2devicescanner.h>
// #include <ajantv2/includes/ntv2utils.h>
#endif

#include <QMutexLocker>

namespace video {

// ─── Construction / Destruction ──────────────────────────────────────────────

AJAInputSource::AJAInputSource(int deviceIndex, bool use10Bit, QObject* parent)
    : InputSource(InputSourceType::AJA, parent)
    , m_deviceIndex(deviceIndex)
    , m_use10Bit(use10Bit) {
    setName(QStringLiteral("AJA Input %1").arg(deviceIndex));
}

AJAInputSource::~AJAInputSource() {
    close();
}

// ─── Lifecycle ──────────────────────────────────────────────────────────────

bool AJAInputSource::open() {
#ifdef HAVE_AJA
    if (state() != InputSourceState::Created && state() != InputSourceState::Closed) {
        return false;
    }
    setState(InputSourceState::Opening);

    // --- AJA NTV2 device open ---
    // CNTV2Card* card = new CNTV2Card();
    // if (!CNTV2DeviceScanner::GetDeviceAtIndex(m_deviceIndex, *card)) {
    //     reportError("AJA device not found");
    //     delete card;
    //     return false;
    // }
    // card->SetEveryFrameServices(NTV2_OEM_TASKS);
    // m_ajaDevice = card;
    //
    // Determine format from input signal:
    // NTV2VideoFormat videoFormat = card->GetInputVideoFormat(NTV2_INPUTSOURCE_SDI1);
    // m_width  = GetDisplayWidth(videoFormat);
    // m_height = GetDisplayHeight(videoFormat);
    // m_fps    = GetFramesPerSecond(GetNTV2FrameRateFromVideoFormat(videoFormat));

    // Stub: report not-yet-implemented
    reportError(QStringLiteral("AJA NTV2 capture requires AJA SDK headers (not yet linked)"));
    return false;
#else
    reportError(QStringLiteral("AJA support not compiled (HAVE_AJA=OFF)"));
    return false;
#endif
}

void AJAInputSource::close() {
    if (state() == InputSourceState::Streaming || state() == InputSourceState::Paused) {
        stop();
    }

#ifdef HAVE_AJA
    // if (m_ajaDevice) {
    //     auto* card = static_cast<CNTV2Card*>(m_ajaDevice);
    //     card->AutoCirculateStop(NTV2_CHANNEL1);
    //     delete card;
    //     m_ajaDevice = nullptr;
    // }
#endif

    // Drain frame queue
    {
        QMutexLocker lock(&m_queueMutex);
        m_frameQueue.clear();
        m_queueCond.wakeAll();
    }

    setState(InputSourceState::Closed);
}

bool AJAInputSource::start() {
#ifdef HAVE_AJA
    if (state() != InputSourceState::Ready && state() != InputSourceState::Stopped) {
        return false;
    }

    // --- Start AutoCirculate ---
    // auto* card = static_cast<CNTV2Card*>(m_ajaDevice);
    // card->AutoCirculateInitForInput(NTV2_CHANNEL1, ...);
    // card->AutoCirculateStart(NTV2_CHANNEL1);

    // Launch capture thread
    m_captureRunning.store(true);
    m_captureThread = std::make_unique<QThread>();
    QThread* thread = m_captureThread.get();

    // Move work into thread via lambda
    // NOTE: do NOT connect finished→deleteLater — unique_ptr owns the thread.
    QObject::connect(thread, &QThread::started, [this]() {
        captureLoop();
    });
    m_captureThread->start();

    setState(InputSourceState::Streaming);
    core::Logger::info(QStringLiteral("AJA input streaming started (device %1)").arg(m_deviceIndex));
    return true;
#else
    return false;
#endif
}

void AJAInputSource::stop() {
    if (state() != InputSourceState::Streaming && state() != InputSourceState::Paused) {
        return;
    }

    m_captureRunning.store(false);
    if (m_captureThread && m_captureThread->isRunning()) {
        m_captureThread->quit();
        m_captureThread->wait(2000);
    }
    m_captureThread.reset();

    // Wake any blocking nextFrame()
    {
        QMutexLocker lock(&m_queueMutex);
        m_queueCond.wakeAll();
    }

    setState(InputSourceState::Stopped);
    core::Logger::info(QStringLiteral("AJA input stopped (device %1)").arg(m_deviceIndex));
}

// ─── Frame delivery ─────────────────────────────────────────────────────────

VideoFrame AJAInputSource::nextFrame() {
    QMutexLocker lock(&m_queueMutex);

    if (m_frameQueue.empty()) {
        m_queueCond.wait(&m_queueMutex, 100);
    }

    if (m_frameQueue.empty()) {
        return {};
    }

    m_currentFrame = std::move(m_frameQueue.front());
    m_frameQueue.pop_front();
    recordFrameDelivered();
    return m_currentFrame.frame();
}

int AJAInputSource::width() const {
    return m_width.load(std::memory_order_relaxed);
}

int AJAInputSource::height() const {
    return m_height.load(std::memory_order_relaxed);
}

double AJAInputSource::fps() const {
    return m_fps.load(std::memory_order_relaxed);
}

QString AJAInputSource::codecName() const {
    return m_use10Bit ? QStringLiteral("AJA V210") : QStringLiteral("AJA UYVY");
}

// ─── Capture thread ─────────────────────────────────────────────────────────

void AJAInputSource::captureLoop() {
#ifdef HAVE_AJA
    // auto* card = static_cast<CNTV2Card*>(m_ajaDevice);
    //
    // while (m_captureRunning.load()) {
    //     AUTOCIRCULATE_STATUS status;
    //     card->AutoCirculateGetStatus(NTV2_CHANNEL1, status);
    //
    //     if (status.HasAvailableInputFrame()) {
    //         AUTOCIRCULATE_TRANSFER xfer;
    //         // ... configure transfer buffer ...
    //         card->AutoCirculateTransfer(NTV2_CHANNEL1, xfer);
    //
    //         VideoFrame tmpFrame;
    //         tmpFrame.width    = m_width.load();
    //         tmpFrame.height   = m_height.load();
    //         tmpFrame.data[0]  = reinterpret_cast<uint8_t*>(xfer.GetVideoBuffer());
    //         tmpFrame.linesize[0] = tmpFrame.width * 2; // UYVY: 2 bytes/pixel
    //         tmpFrame.format   = m_use10Bit ? PixelFormat::V210 : PixelFormat::UYVY422;
    //         tmpFrame.keyFrame = true;
    //
    //         OwnedVideoFrame owned(tmpFrame);
    //         {
    //             QMutexLocker lock(&m_queueMutex);
    //             while (m_frameQueue.size() >= kMaxQueuedFrames) {
    //                 m_frameQueue.dequeue();
    //                 recordFrameDropped();
    //             }
    //             m_frameQueue.enqueue(std::move(owned));
    //             m_queueCond.wakeOne();
    //         }
    //
    //         if (!m_firstFrameDelivered) {
    //             m_firstFrameDelivered = true;
    //             emit firstFrameReady();
    //         }
    //     } else {
    //         QThread::msleep(1); // Yield briefly
    //     }
    // }

    core::Logger::info("AJA capture loop started (stub — NTV2 SDK not linked)");
    while (m_captureRunning.load()) {
        QThread::msleep(100);
    }
#else
    // AJA capture not compiled — nothing to do
#endif
}

} // namespace video
