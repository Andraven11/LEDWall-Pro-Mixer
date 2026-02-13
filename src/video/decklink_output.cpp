// ═══════════════════════════════════════════════════════════════════════════════
//  DeckLinkOutputTarget — Blackmagic DeckLink playout implementation
// ═══════════════════════════════════════════════════════════════════════════════
#include "video/decklink_output.h"
#include "core/logger.h"

#ifdef HAVE_DECKLINK
#include "DeckLinkAPI.h"
#include <objbase.h>
#endif

#include <QMutexLocker>
#include <cstring>

namespace display {

// ─── Construction / Destruction ──────────────────────────────────────────────

DeckLinkOutputTarget::DeckLinkOutputTarget(int deviceIndex, QObject* parent)
    : OutputTarget(QStringLiteral("decklink_out_%1").arg(deviceIndex), parent)
    , m_deviceIndex(deviceIndex) {
    setName(QStringLiteral("DeckLink Output %1").arg(deviceIndex));
}

DeckLinkOutputTarget::~DeckLinkOutputTarget() {
    closeOutput();
}

// ─── Open / Close ────────────────────────────────────────────────────────────

bool DeckLinkOutputTarget::openOutput() {
#ifdef HAVE_DECKLINK
    if (m_outputActive.load()) {
        return true;
    }

    // Enumerate and find the device
    IDeckLinkIterator* iterator = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_CDeckLinkIterator, nullptr,
                                  CLSCTX_ALL, IID_PPV_ARGS(&iterator));
    if (FAILED(hr) || !iterator) {
        const QString msg = QStringLiteral("DeckLink driver not installed");
        emit outputError(msg);
        core::Logger::warn(QStringLiteral("DeckLinkOutput: %1").arg(msg));
        return false;
    }

    IDeckLink* deckLink = nullptr;
    int idx = 0;
    while (iterator->Next(&deckLink) == S_OK) {
        if (idx == m_deviceIndex) break;
        deckLink->Release();
        deckLink = nullptr;
        ++idx;
    }
    iterator->Release();

    if (!deckLink) {
        const QString msg = QStringLiteral("DeckLink device %1 not found").arg(m_deviceIndex);
        emit outputError(msg);
        core::Logger::warn(QStringLiteral("DeckLinkOutput: %1").arg(msg));
        return false;
    }
    m_deckLink = deckLink;

    // Get output interface
    hr = m_deckLink->QueryInterface(IID_IDeckLinkOutput,
                                     reinterpret_cast<void**>(&m_deckLinkOutput));
    if (FAILED(hr) || !m_deckLinkOutput) {
        const QString msg = QStringLiteral("DeckLink device %1 does not support output").arg(m_deviceIndex);
        emit outputError(msg);
        core::Logger::warn(QStringLiteral("DeckLinkOutput: %1").arg(msg));
        releaseResources();
        return false;
    }

    // Enable video output — default to 1080p59.94 BGRA
    const int w = width();
    const int h = height();
    hr = m_deckLinkOutput->EnableVideoOutput(bmdModeHD1080p5994, bmdVideoOutputFlagDefault);
    if (FAILED(hr)) {
        const QString msg = QStringLiteral("Failed to enable DeckLink video output");
        emit outputError(msg);
        core::Logger::warn(QStringLiteral("DeckLinkOutput: %1").arg(msg));
        releaseResources();
        return false;
    }

    // Pre-allocate a reusable output frame (BGRA, matches compositor output)
    const int rowBytes = w * 4; // BGRA = 4 bytes/pixel
    hr = m_deckLinkOutput->CreateVideoFrame(w, h, rowBytes, bmdFormat8BitBGRA,
                                             bmdFrameFlagDefault, &m_outputFrame);
    if (FAILED(hr) || !m_outputFrame) {
        const QString msg = QStringLiteral("Failed to create DeckLink output frame buffer");
        emit outputError(msg);
        core::Logger::warn(QStringLiteral("DeckLinkOutput: %1").arg(msg));
        releaseResources();
        return false;
    }

    m_outputActive.store(true);
    core::Logger::info(QStringLiteral("DeckLink output opened: device %1, %2x%3")
        .arg(m_deviceIndex).arg(w).arg(h));
    emit outputStarted();
    return true;
#else
    const QString msg = QStringLiteral("DeckLink support not compiled (HAVE_DECKLINK=OFF)");
    emit outputError(msg);
    core::Logger::warn(QStringLiteral("DeckLinkOutput: %1").arg(msg));
    return false;
#endif
}

void DeckLinkOutputTarget::closeOutput() {
    if (!m_outputActive.load()) {
        return;
    }

    m_outputActive.store(false);
    releaseResources();

    core::Logger::info(QStringLiteral("DeckLink output closed (device %1)").arg(m_deviceIndex));
    emit outputStopped();
}

// ─── Frame delivery ─────────────────────────────────────────────────────────

bool DeckLinkOutputTarget::deliverFrame(const uint8_t* frameData, int w, int h, int stride) {
#ifdef HAVE_DECKLINK
    if (!m_outputActive.load() || !m_deckLinkOutput || !m_outputFrame || !frameData) {
        return false;
    }

    QMutexLocker lock(&m_outputMutex);

    // Copy compositor's BGRA data into the DeckLink frame buffer
    void* destBuffer = nullptr;
    HRESULT hr = m_outputFrame->GetBytes(&destBuffer);
    if (FAILED(hr) || !destBuffer) {
        return false;
    }

    const int outW = static_cast<int>(m_outputFrame->GetWidth());
    const int outH = static_cast<int>(m_outputFrame->GetHeight());
    const int outStride = static_cast<int>(m_outputFrame->GetRowBytes());

    // Row-by-row copy (handles stride mismatch between compositor and DeckLink)
    const int copyW = std::min(w, outW);
    const int copyH = std::min(h, outH);
    const int copyRowBytes = copyW * 4; // BGRA

    auto* dst = static_cast<uint8_t*>(destBuffer);
    for (int row = 0; row < copyH; ++row) {
        std::memcpy(dst + row * outStride,
                     frameData + row * stride,
                     static_cast<size_t>(copyRowBytes));
    }

    // Display synchronously (simplest model — blocks until next frame slot)
    hr = m_deckLinkOutput->DisplayVideoFrameSync(m_outputFrame);
    return SUCCEEDED(hr);
#else
    Q_UNUSED(frameData);
    Q_UNUSED(w);
    Q_UNUSED(h);
    Q_UNUSED(stride);
    return false;
#endif
}

// ─── Device name ─────────────────────────────────────────────────────────────

QString DeckLinkOutputTarget::deviceName() const {
#ifdef HAVE_DECKLINK
    if (m_deckLink) {
        const wchar_t* name = nullptr;
        if (m_deckLink->GetDisplayName(&name) == S_OK && name) {
            QString result = QString::fromWCharArray(name);
            // DeckLink SDK allocates the string; caller must free it
            SysFreeString(const_cast<BSTR>(reinterpret_cast<const OLECHAR*>(name)));
            return result;
        }
    }
#endif
    return QStringLiteral("DeckLink Output %1").arg(m_deviceIndex);
}

// ─── Private helpers ─────────────────────────────────────────────────────────

void DeckLinkOutputTarget::releaseResources() {
#ifdef HAVE_DECKLINK
    if (m_outputFrame) {
        m_outputFrame->Release();
        m_outputFrame = nullptr;
    }
    if (m_deckLinkOutput) {
        m_deckLinkOutput->DisableVideoOutput();
        m_deckLinkOutput->Release();
        m_deckLinkOutput = nullptr;
    }
    if (m_deckLink) {
        m_deckLink->Release();
        m_deckLink = nullptr;
    }
#endif
}

} // namespace display
