#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QMutex>

namespace video {

/// Information about a single available codec
struct CodecInfo {
    QString name;             ///< Short name (e.g. "h264", "hevc", "av1")
    QString longName;         ///< Full name (e.g. "H.264 / AVC / MPEG-4 AVC / MPEG-4 part 10")
    bool    isDecoder = true; ///< true = decoder, false = encoder
    bool    isVideo   = true; ///< true = video, false = audio
    bool    hwAccel   = false;///< HW-accelerated codec
    QString hwType;           ///< HW accel type if applicable (e.g. "dxva2", "cuda", "qsv")
};

/// Summary of codec capabilities
struct CodecReport {
    int totalVideoDecoders   = 0;
    int totalAudioDecoders   = 0;
    int hwAcceleratedDecoders = 0;
    int totalVideoEncoders   = 0;
    QString ffmpegVersion;
    QVector<CodecInfo> codecs;
};

/**
 * @brief Manages FFmpeg codec enumeration, HW accel probing, and update mechanism.
 *
 * Provides:
 * - Complete list of available decoders/encoders
 * - HW acceleration detection (DXVA2, CUDA, QSV, D3D11VA, Vulkan)
 * - Runtime re-scan ("Update Codecs" button in UI)
 * - Best decoder selection for a given codec (HW preferred, SW fallback)
 *
 * Thread-safe: all public methods lock m_mutex.
 */
class CodecManager : public QObject {
    Q_OBJECT

public:
    explicit CodecManager(QObject* parent = nullptr);
    ~CodecManager() override;

    /// Initial scan — call once at startup
    bool initialize();

    /// Re-scan all codecs (for "Update Codecs" button)
    void rescanCodecs();

    /// Get the full codec report (thread-safe copy)
    [[nodiscard]] CodecReport report() const;

    /// Get only video decoders
    [[nodiscard]] QVector<CodecInfo> videoDecoders() const;

    /// Get only HW-accelerated decoders
    [[nodiscard]] QVector<CodecInfo> hwAccelDecoders() const;

    /// Is a specific codec available for decoding?
    [[nodiscard]] bool isCodecAvailable(const QString& codecName) const;

    /// Get FFmpeg version string
    [[nodiscard]] QString ffmpegVersion() const;

    /// Get the hardware acceleration types available on this system
    [[nodiscard]] QStringList availableHWAccelTypes() const;

    /// Number of decoders available
    [[nodiscard]] int decoderCount() const;

signals:
    /// Emitted after codecs have been (re-)scanned
    void codecsUpdated(const CodecReport& report);

private:
    void enumerateCodecs();
    void enumerateHWAccel();

    mutable QMutex m_mutex;
    CodecReport m_report;
    QStringList m_hwAccelTypes;
    bool m_initialized = false;
};

} // namespace video
