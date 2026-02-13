#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  DeckLinkOutputTarget — Blackmagic DeckLink playout output
//
//  Implements OutputTarget for sending composited program frames to a
//  DeckLink PCIe card's SDI/HDMI output. Uses synchronous frame display
//  (DisplayVideoFrameSync) for simplicity; scheduled playback can be
//  enabled for genlock-accurate output.
//
//  The output accepts BGRA32 frames from the compositing pipeline and
//  hands them directly to the DeckLink output (the card handles
//  conversion to SDI signal internally).
//
//  Requires: HAVE_DECKLINK compile flag, DeckLink driver + hardware.
// ═══════════════════════════════════════════════════════════════════════════════

#include "display/output_target.h"

#include <atomic>
#include <memory>
#include <QMutex>

#ifdef HAVE_DECKLINK
class IDeckLink;
class IDeckLinkOutput;
class IDeckLinkVideoFrame;
#endif

namespace display {

class DeckLinkOutputTarget : public OutputTarget {
    Q_OBJECT

public:
    /// @param deviceIndex  Zero-based DeckLink device index
    explicit DeckLinkOutputTarget(int deviceIndex = 0, QObject* parent = nullptr);
    ~DeckLinkOutputTarget() override;

    /// Open the DeckLink output and configure the video mode.
    bool openOutput();

    /// Close the DeckLink output and release resources.
    void closeOutput();

    /// Send a composited frame to the DeckLink output.
    /// @param frameData  Pointer to BGRA32 pixel data
    /// @param w          Frame width
    /// @param h          Frame height
    /// @param stride     Bytes per row
    /// @return true if the frame was displayed successfully
    bool deliverFrame(const uint8_t* frameData, int w, int h, int stride);

    /// Whether the output is actively connected and displaying.
    [[nodiscard]] bool isOutputActive() const noexcept { return m_outputActive.load(); }

    /// Human-readable device name.
    [[nodiscard]] QString deviceName() const;

signals:
    void outputStarted();
    void outputStopped();
    void outputError(const QString& message);

private:
    void releaseResources();

    int m_deviceIndex = 0;
    std::atomic<bool> m_outputActive{false};

#ifdef HAVE_DECKLINK
    IDeckLink*          m_deckLink       = nullptr;
    IDeckLinkOutput*    m_deckLinkOutput = nullptr;
    IDeckLinkVideoFrame* m_outputFrame   = nullptr;  ///< Reusable output frame buffer
    QMutex m_outputMutex;  ///< Serializes deliverFrame calls
#endif
};

} // namespace display
