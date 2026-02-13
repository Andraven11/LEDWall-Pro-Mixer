// ═══════════════════════════════════════════════════════════════════════════════
//  DeckLinkInputSource — Blackmagic DeckLink capture implementation
// ═══════════════════════════════════════════════════════════════════════════════
#include "video/decklink_input_source.h"
#include "core/logger.h"

#ifdef HAVE_DECKLINK
#include "DeckLinkAPI.h"
#include <objbase.h>
#endif

#include <QMutexLocker>

namespace video {

// ─── Construction / Destruction ──────────────────────────────────────────────

DeckLinkInputSource::DeckLinkInputSource(int deviceIndex, bool use10Bit,
                                           QObject* parent)
    : InputSource(InputSourceType::DeckLink, parent)
    , m_deviceIndex(deviceIndex)
    , m_use10Bit(use10Bit) {
    setName(QStringLiteral("DeckLink Input %1").arg(deviceIndex));
}

DeckLinkInputSource::~DeckLinkInputSource() {
    close();
}

// ─── InputSource lifecycle ───────────────────────────────────────────────────

bool DeckLinkInputSource::open() {
#ifdef HAVE_DECKLINK
    if (state() != InputSourceState::Created && state() != InputSourceState::Closed) {
        return false;
    }
    setState(InputSourceState::Opening);

    // Enumerate DeckLink devices and pick the one at m_deviceIndex
    IDeckLinkIterator* iterator = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_CDeckLinkIterator, nullptr,
                                  CLSCTX_ALL, IID_PPV_ARGS(&iterator));
    if (FAILED(hr) || !iterator) {
        reportError(QStringLiteral("DeckLink driver not installed (CoCreateInstance failed)"));
        return false;
    }

    IDeckLink* deckLink = nullptr;
    int idx = 0;
    while (iterator->Next(&deckLink) == S_OK) {
        if (idx == m_deviceIndex) {
            break;
        }
        deckLink->Release();
        deckLink = nullptr;
        ++idx;
    }
    iterator->Release();

    if (!deckLink) {
        reportError(QStringLiteral("DeckLink device index %1 not found").arg(m_deviceIndex));
        return false;
    }

    m_deckLink = deckLink;

    // Get input interface
    hr = m_deckLink->QueryInterface(IID_IDeckLinkInput,
                                     reinterpret_cast<void**>(&m_deckLinkInput));
    if (FAILED(hr) || !m_deckLinkInput) {
        reportError(QStringLiteral("DeckLink device %1 does not support capture").arg(m_deviceIndex));
        releaseResources();
        return false;
    }

    // Set ourselves as the callback
    hr = m_deckLinkInput->SetCallback(this);
    if (FAILED(hr)) {
        reportError(QStringLiteral("Failed to set DeckLink input callback"));
        releaseResources();
        return false;
    }

    // Configure default video mode: 1080p60 UYVY (or V210 for 10-bit)
    BMDPixelFormat pixFmt = m_use10Bit ? bmdFormat10BitYUV : bmdFormat8BitYUV;
    hr = m_deckLinkInput->EnableVideoInput(bmdModeHD1080p5994, pixFmt,
                                            bmdVideoInputEnableFormatDetection);
    if (FAILED(hr)) {
        reportError(QStringLiteral("Failed to enable DeckLink video input (mode/format unsupported)"));
        releaseResources();
        return false;
    }

    m_width.store(1920, std::memory_order_relaxed);
    m_height.store(1080, std::memory_order_relaxed);
    m_fps.store(59.94, std::memory_order_relaxed);

    setState(InputSourceState::Ready);
    core::Logger::info(QStringLiteral("DeckLink input opened: device %1, %2-bit")
        .arg(m_deviceIndex).arg(m_use10Bit ? 10 : 8));
    return true;
#else
    reportError(QStringLiteral("DeckLink support not compiled (HAVE_DECKLINK=OFF)"));
    return false;
#endif
}

void DeckLinkInputSource::close() {
    if (state() == InputSourceState::Streaming || state() == InputSourceState::Paused) {
        stop();
    }

    releaseResources();

    // Drain frame queue
    {
        QMutexLocker lock(&m_queueMutex);
        m_frameQueue.clear();
        m_queueCond.wakeAll();
    }

    setState(InputSourceState::Closed);
}

bool DeckLinkInputSource::start() {
#ifdef HAVE_DECKLINK
    if (state() != InputSourceState::Ready && state() != InputSourceState::Stopped) {
        return false;
    }

    if (!m_deckLinkInput) {
        reportError(QStringLiteral("DeckLink input not initialized"));
        return false;
    }

    HRESULT hr = m_deckLinkInput->StartStreams();
    if (FAILED(hr)) {
        reportError(QStringLiteral("Failed to start DeckLink streams"));
        return false;
    }

    setState(InputSourceState::Streaming);
    core::Logger::info(QStringLiteral("DeckLink input streaming started (device %1)").arg(m_deviceIndex));
    return true;
#else
    return false;
#endif
}

void DeckLinkInputSource::stop() {
#ifdef HAVE_DECKLINK
    if (state() != InputSourceState::Streaming && state() != InputSourceState::Paused) {
        return;
    }

    if (m_deckLinkInput) {
        m_deckLinkInput->StopStreams();
        m_deckLinkInput->FlushStreams();
    }

    // Wake any blocking nextFrame() call
    {
        QMutexLocker lock(&m_queueMutex);
        m_queueCond.wakeAll();
    }

    setState(InputSourceState::Stopped);
    core::Logger::info(QStringLiteral("DeckLink input stopped (device %1)").arg(m_deviceIndex));
#endif
}

// ─── Frame delivery ─────────────────────────────────────────────────────────

VideoFrame DeckLinkInputSource::nextFrame() {
    QMutexLocker lock(&m_queueMutex);

    // Wait up to 100 ms for a frame (avoids busy spinning)
    if (m_frameQueue.empty()) {
        m_queueCond.wait(&m_queueMutex, 100);
    }

    if (m_frameQueue.empty()) {
        return {};  // No frame available — timeout or stopped
    }

    m_currentFrame = std::move(m_frameQueue.front());
    m_frameQueue.pop_front();
    recordFrameDelivered();
    return m_currentFrame.frame();
}

int DeckLinkInputSource::width() const {
    return m_width.load(std::memory_order_relaxed);
}

int DeckLinkInputSource::height() const {
    return m_height.load(std::memory_order_relaxed);
}

double DeckLinkInputSource::fps() const {
    return m_fps.load(std::memory_order_relaxed);
}

QString DeckLinkInputSource::codecName() const {
    return m_use10Bit ? QStringLiteral("DeckLink V210") : QStringLiteral("DeckLink UYVY");
}

// ─── DeckLink COM callback ──────────────────────────────────────────────────

#ifdef HAVE_DECKLINK

HRESULT STDMETHODCALLTYPE DeckLinkInputSource::VideoInputFormatChanged(
    uint32_t /*notificationEvents*/,
    IDeckLinkDisplayMode* newDisplayMode,
    uint32_t /*detectedSignalFlags*/) {

    if (!newDisplayMode) {
        return S_OK;
    }

    const int newW = static_cast<int>(newDisplayMode->GetWidth());
    const int newH = static_cast<int>(newDisplayMode->GetHeight());

    int64_t frameDuration = 0, timeScale = 0;
    newDisplayMode->GetFrameRate(&frameDuration, &timeScale);
    const double newFps = (frameDuration > 0) ? static_cast<double>(timeScale) / static_cast<double>(frameDuration) : 0.0;

    m_width.store(newW, std::memory_order_relaxed);
    m_height.store(newH, std::memory_order_relaxed);
    m_fps.store(newFps, std::memory_order_relaxed);

    // Re-enable with new format (auto-detection keeps current pixel format)
    BMDPixelFormat pixFmt = m_use10Bit ? bmdFormat10BitYUV : bmdFormat8BitYUV;
    if (m_deckLinkInput) {
        m_deckLinkInput->StopStreams();
        m_deckLinkInput->EnableVideoInput(newDisplayMode->GetDisplayMode(), pixFmt,
                                           bmdVideoInputEnableFormatDetection);
        m_deckLinkInput->StartStreams();
    }

    core::Logger::info(QStringLiteral("DeckLink format changed: %1x%2 @ %3 fps")
        .arg(newW).arg(newH).arg(newFps, 0, 'f', 2));

    emit formatChanged(newW, newH, newFps);
    return S_OK;
}

HRESULT STDMETHODCALLTYPE DeckLinkInputSource::VideoInputFrameArrived(
    IDeckLinkVideoInputFrame* videoFrame,
    IDeckLinkAudioInputPacket* /*audioPacket*/) {

    if (!videoFrame) {
        return S_OK;
    }

    void* rawData = nullptr;
    if (videoFrame->GetBytes(&rawData) != S_OK || !rawData) {
        recordFrameDropped();
        return S_OK;
    }

    const int w    = static_cast<int>(videoFrame->GetWidth());
    const int h    = static_cast<int>(videoFrame->GetHeight());
    const int stride = static_cast<int>(videoFrame->GetRowBytes());

    // Build a temporary VideoFrame pointing to DeckLink's buffer
    VideoFrame tmpFrame;
    tmpFrame.width       = w;
    tmpFrame.height      = h;
    tmpFrame.data[0]     = static_cast<uint8_t*>(rawData);
    tmpFrame.linesize[0] = stride;
    tmpFrame.keyFrame    = true;

    BMDPixelFormat pf = videoFrame->GetPixelFormat();
    if (pf == bmdFormat8BitYUV) {
        tmpFrame.format = PixelFormat::UYVY422;
    } else if (pf == bmdFormat10BitYUV) {
        tmpFrame.format = PixelFormat::V210;
    } else if (pf == bmdFormat8BitBGRA) {
        tmpFrame.format = PixelFormat::BGRA32;
    } else {
        tmpFrame.format = PixelFormat::UYVY422; // fallback
    }

    // Timestamp
    int64_t frameTime = 0, frameDuration = 0;
    videoFrame->GetStreamTime(&frameTime, &frameDuration, 1000000); // µs
    tmpFrame.pts      = frameTime;
    tmpFrame.duration = frameDuration;
    tmpFrame.ptsSec   = static_cast<double>(frameTime) / 1000000.0;

    // Deep-copy into OwnedVideoFrame and enqueue
    OwnedVideoFrame owned(tmpFrame);

    {
        QMutexLocker lock(&m_queueMutex);

        // Drop oldest if queue is full (backpressure strategy)
        while (static_cast<int>(m_frameQueue.size()) >= kMaxQueuedFrames) {
            m_frameQueue.pop_front();
            recordFrameDropped();
        }

        m_frameQueue.push_back(std::move(owned));
        m_queueCond.wakeOne();
    }

    if (!m_firstFrameDelivered) {
        m_firstFrameDelivered = true;
        emit firstFrameReady();
    }

    return S_OK;
}

// IUnknown — prevent DeckLink from controlling QObject lifetime
HRESULT STDMETHODCALLTYPE DeckLinkInputSource::QueryInterface(REFIID iid, void** ppv) {
    if (!ppv) return E_POINTER;
    *ppv = nullptr;

    if (iid == IID_IUnknown || iid == IID_IDeckLinkInputCallback) {
        *ppv = static_cast<IDeckLinkInputCallback*>(this);
        AddRef();
        return S_OK;
    }

    return E_NOINTERFACE;
}

ULONG STDMETHODCALLTYPE DeckLinkInputSource::AddRef() {
    return m_refCount.fetch_add(1, std::memory_order_relaxed) + 1;
}

ULONG STDMETHODCALLTYPE DeckLinkInputSource::Release() {
    ULONG newCount = m_refCount.fetch_sub(1, std::memory_order_acq_rel) - 1;
    // Do NOT delete this — QObject parent ownership manages our lifetime
    return newCount;
}

#endif // HAVE_DECKLINK

// ─── Private helpers ─────────────────────────────────────────────────────────

void DeckLinkInputSource::releaseResources() {
#ifdef HAVE_DECKLINK
    if (m_deckLinkInput) {
        m_deckLinkInput->SetCallback(nullptr);
        m_deckLinkInput->DisableVideoInput();
        m_deckLinkInput->Release();
        m_deckLinkInput = nullptr;
    }

    if (m_deckLink) {
        m_deckLink->Release();
        m_deckLink = nullptr;
    }
#endif
}

} // namespace video
