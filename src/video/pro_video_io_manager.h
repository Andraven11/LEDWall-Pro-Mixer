#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  ProVideoIOManager — runtime hub for professional video I/O hardware
//
//  Manages Blackmagic DeckLink and AJA NTV2 device detection, enumeration,
//  and lifecycle. Acts as a factory for DeckLinkInputSource / AJAInputSource
//  (capture) and DeckLinkOutputTarget (playout).
//
//  Both SDKs are optional — guarded by HAVE_DECKLINK / HAVE_AJA compile flags.
//  If no hardware is detected at runtime the manager logs info and succeeds
//  (non-fatal).
//
//  Thread safety: all public methods are safe to call from the UI thread.
//  Device enumeration runs on a worker thread; results arrive via signals.
// ═══════════════════════════════════════════════════════════════════════════════

#include <QObject>
#include <QString>
#include <QStringList>
#include <QMutex>

#include <memory>
#include <vector>

namespace video {

class InputSource;

/// Describes a single professional I/O device discovered at runtime.
struct ProVideoDevice {
    QString id;                ///< Unique ID (e.g. "decklink:0", "aja:0")
    QString displayName;       ///< Human-readable name ("DeckLink 8K Pro")
    QString modelName;         ///< Model name from SDK
    QString driverType;        ///< "decklink" or "aja"
    int     deviceIndex = 0;   ///< Zero-based index within its driver scope
    bool    supportsCapture  = true;
    bool    supportsPlayback = true;
    int     maxWidth  = 1920;
    int     maxHeight = 1080;
    double  maxFps    = 60.0;
    QStringList supportedModes; ///< e.g. "1080p60", "2160p30", etc.
};

// ═══════════════════════════════════════════════════════════════════════════════
//  ProVideoIOManager
// ═══════════════════════════════════════════════════════════════════════════════

class ProVideoIOManager : public QObject {
    Q_OBJECT

public:
    explicit ProVideoIOManager(QObject* parent = nullptr);
    ~ProVideoIOManager() override;

    /// Initialize COM (DeckLink) and probe for devices. Always returns true
    /// even when no hardware is found (non-fatal).
    bool initialize();

    /// Release all devices and COM resources.
    void shutdown();

    // ── Device enumeration ───────────────────────────────────────
    [[nodiscard]] int deviceCount() const;
    [[nodiscard]] QList<ProVideoDevice> devices() const;
    [[nodiscard]] ProVideoDevice device(const QString& deviceId) const;

    /// Re-scan for devices (can be called anytime, e.g. hot-plug).
    void rescanDevices();

    // ── DeckLink helpers ─────────────────────────────────────────
    [[nodiscard]] bool hasDeckLinkSupport() const noexcept;
    [[nodiscard]] int  deckLinkDeviceCount() const;

    /// Create a DeckLink capture source (UYVY / v210).
    /// Returns nullptr if deviceId is invalid or HAVE_DECKLINK is off.
    std::unique_ptr<InputSource> createDeckLinkInput(const QString& deviceId);

    // ── AJA helpers ──────────────────────────────────────────────
    [[nodiscard]] bool hasAJASupport() const noexcept;
    [[nodiscard]] int  ajaDeviceCount() const;

    /// Create an AJA capture source.
    std::unique_ptr<InputSource> createAJAInput(const QString& deviceId);

    // ── Status ───────────────────────────────────────────────────
    [[nodiscard]] bool isInitialized() const noexcept { return m_initialized; }
    [[nodiscard]] QString statusSummary() const;

signals:
    void devicesChanged();
    void deviceError(const QString& deviceId, const QString& message);

private:
    void enumerateDeckLinkDevices();
    void enumerateAJADevices();

    mutable QMutex m_mutex;
    std::vector<ProVideoDevice> m_devices;
    bool m_initialized = false;
    bool m_comInitialized = false;
};

} // namespace video
