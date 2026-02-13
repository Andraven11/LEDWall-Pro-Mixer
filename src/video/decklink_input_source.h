#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  DeckLinkInputSource — Blackmagic DeckLink capture via COM callback
//
//  Implements InputSource for live video capture from DeckLink PCIe cards.
//  Uses the callback model: IDeckLinkInputCallback::VideoInputFrameArrived()
//  is called on DeckLink's internal thread — we deep-copy to OwnedVideoFrame
//  and enqueue for the InputManager decode thread to pick up.
//
//  Pixel format: UYVY (8-bit) or V210 (10-bit), configurable.
//  Format auto-detection: enabled via bmdVideoInputEnableFormatDetection.
//
//  Requires: HAVE_DECKLINK compile flag, DeckLink driver + hardware.
// ═══════════════════════════════════════════════════════════════════════════════

#include "video/input_source.h"
#include "video/video_frame.h"

#include <QMutex>
#include <QWaitCondition>

#include <deque>

#include <atomic>
#include <memory>

#ifdef HAVE_DECKLINK
// Forward-declare COM interfaces (full definitions in DeckLinkAPI.h)
class IDeckLink;
class IDeckLinkInput;
class IDeckLinkInputCallback;
class IDeckLinkVideoInputFrame;
class IDeckLinkAudioInputPacket;
class IDeckLinkDisplayMode;
#endif

namespace video {

class DeckLinkInputSource : public InputSource
#ifdef HAVE_DECKLINK
    , public IDeckLinkInputCallback   // COM callback (ref-counted by DeckLink)
#endif
{
    Q_OBJECT

public:
    /// @param deviceIndex  Zero-based DeckLink device index
    /// @param use10Bit     true → V210 (10-bit), false → UYVY (8-bit, default)
    explicit DeckLinkInputSource(int deviceIndex = 0, bool use10Bit = false,
                                  QObject* parent = nullptr);
    ~DeckLinkInputSource() override;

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

#ifdef HAVE_DECKLINK
    // ── IDeckLinkInputCallback (COM) ─────────────────────────────
    HRESULT STDMETHODCALLTYPE VideoInputFormatChanged(
        uint32_t notificationEvents,
        IDeckLinkDisplayMode* newDisplayMode,
        uint32_t detectedSignalFlags) override;

    HRESULT STDMETHODCALLTYPE VideoInputFrameArrived(
        IDeckLinkVideoInputFrame* videoFrame,
        IDeckLinkAudioInputPacket* audioPacket) override;

    // ── IUnknown (prevent DeckLink from controlling our QObject lifetime)
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** ppv) override;
    ULONG   STDMETHODCALLTYPE AddRef() override;
    ULONG   STDMETHODCALLTYPE Release() override;
#endif

signals:
    void formatChanged(int newWidth, int newHeight, double newFps);

private:
    void releaseResources();

    int  m_deviceIndex = 0;
    bool m_use10Bit    = false;

    // Frame queue (DeckLink callback → nextFrame consumer)
    static constexpr int kMaxQueuedFrames = 3;
    std::deque<OwnedVideoFrame> m_frameQueue;
    mutable QMutex         m_queueMutex;
    QWaitCondition         m_queueCond;

    // Keeps the last dequeued frame alive so nextFrame()'s returned
    // VideoFrame data pointers remain valid until the next call.
    OwnedVideoFrame m_currentFrame;

    // Stream info (updated on format detection)
    std::atomic<int>    m_width{0};
    std::atomic<int>    m_height{0};
    std::atomic<double> m_fps{0.0};

#ifdef HAVE_DECKLINK
    IDeckLink*      m_deckLink      = nullptr;
    IDeckLinkInput* m_deckLinkInput = nullptr;
    std::atomic<ULONG> m_refCount{1};
#endif
};

} // namespace video
