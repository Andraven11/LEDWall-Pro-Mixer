#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  OutputTarget — independent rendering destination with its own
//  resolution, crop/transform, and off-screen FBO pipeline.
//
//  Each OutputTarget represents a single output feed that can be:
//    • A fullscreen window on a physical monitor
//    • A sub-region of a LED wall (via LEDWallMapper)
//    • A virtual output (Spout / NDI / virtual webcam)
//    • A recording or streaming sink
//
//  OutputTargets are managed by OutputRouter, which routes composited
//  frames from the MixBus to each active target.
//
//  Thread safety:
//    • Configuration setters are safe from the UI thread.
//    • render() is called from the render thread (one call at a time).
//    • All atomic where needed, QMutex for compound state.
// ═══════════════════════════════════════════════════════════════════════════════

#include <QObject>
#include <QString>
#include <QRectF>
#include <QSize>
#include <QMutex>
#include <QJsonObject>

#include <atomic>
#include <cstdint>

namespace display {

/// Source feed for an OutputTarget — where its content comes from.
enum class OutputFeed : int {
    Program  = 0,   ///< Main program output (default)
    Preview  = 1,   ///< Preview bus (local only — never on air)
    Clean    = 2,   ///< Clean feed (program without overlays/DSK)
    Aux1     = 3,   ///< Auxiliary bus 1
    Aux2     = 4,   ///< Auxiliary bus 2
    Custom   = 5    ///< Custom scene assignment
};

/// Target rendering mode.
enum class TargetMode : int {
    Fill     = 0,   ///< Scale to fill entire output (may crop)
    Fit      = 1,   ///< Scale to fit within output (letterbox/pillarbox)
    Stretch  = 2,   ///< Stretch to fill (ignores aspect ratio)
    Crop     = 3,   ///< Use crop rectangle from source
    OneToOne = 4    ///< 1:1 pixel mapping (center, no scale)
};

/// Crop region in normalized coordinates [0..1].
struct CropRect {
    float x = 0.0f;      ///< Left edge (0 = left, 1 = right)
    float y = 0.0f;      ///< Top edge (0 = top, 1 = bottom)
    float width = 1.0f;  ///< Width fraction
    float height = 1.0f; ///< Height fraction

    [[nodiscard]] bool isFullFrame() const noexcept {
        return x <= 0.001f && y <= 0.001f &&
               width >= 0.999f && height >= 0.999f;
    }

    [[nodiscard]] QJsonObject toJson() const {
        QJsonObject j;
        j[QStringLiteral("x")] = static_cast<double>(x);
        j[QStringLiteral("y")] = static_cast<double>(y);
        j[QStringLiteral("w")] = static_cast<double>(width);
        j[QStringLiteral("h")] = static_cast<double>(height);
        return j;
    }

    static CropRect fromJson(const QJsonObject& j) {
        CropRect c;
        c.x      = static_cast<float>(j[QStringLiteral("x")].toDouble(0.0));
        c.y      = static_cast<float>(j[QStringLiteral("y")].toDouble(0.0));
        c.width  = static_cast<float>(j[QStringLiteral("w")].toDouble(1.0));
        c.height = static_cast<float>(j[QStringLiteral("h")].toDouble(1.0));
        return c;
    }
};

/// Color calibration adjustments for an output.
struct OutputColorCalibration {
    float brightness = 0.0f;   ///< -1..+1 (0 = neutral)
    float contrast   = 1.0f;   ///< 0..2   (1 = neutral)
    float gamma      = 1.0f;   ///< 0.1..3 (1 = neutral)
    float redGain    = 1.0f;   ///< Per-channel gain
    float greenGain  = 1.0f;
    float blueGain   = 1.0f;

    [[nodiscard]] bool isNeutral() const noexcept {
        return brightness == 0.0f && contrast == 1.0f && gamma == 1.0f &&
               redGain == 1.0f && greenGain == 1.0f && blueGain == 1.0f;
    }

    [[nodiscard]] QJsonObject toJson() const {
        QJsonObject j;
        j[QStringLiteral("brightness")] = static_cast<double>(brightness);
        j[QStringLiteral("contrast")]   = static_cast<double>(contrast);
        j[QStringLiteral("gamma")]      = static_cast<double>(gamma);
        j[QStringLiteral("redGain")]    = static_cast<double>(redGain);
        j[QStringLiteral("greenGain")]  = static_cast<double>(greenGain);
        j[QStringLiteral("blueGain")]   = static_cast<double>(blueGain);
        return j;
    }

    static OutputColorCalibration fromJson(const QJsonObject& j) {
        OutputColorCalibration c;
        c.brightness = static_cast<float>(j[QStringLiteral("brightness")].toDouble(0.0));
        c.contrast   = static_cast<float>(j[QStringLiteral("contrast")].toDouble(1.0));
        c.gamma      = static_cast<float>(j[QStringLiteral("gamma")].toDouble(1.0));
        c.redGain    = static_cast<float>(j[QStringLiteral("redGain")].toDouble(1.0));
        c.greenGain  = static_cast<float>(j[QStringLiteral("greenGain")].toDouble(1.0));
        c.blueGain   = static_cast<float>(j[QStringLiteral("blueGain")].toDouble(1.0));
        return c;
    }
};

// ═══════════════════════════════════════════════════════════════════════════════
//  OutputTarget
// ═══════════════════════════════════════════════════════════════════════════════

class OutputTarget : public QObject {
    Q_OBJECT

public:
    explicit OutputTarget(const QString& id, QObject* parent = nullptr);
    ~OutputTarget() override;

    // ── Identity ─────────────────────────────────────────────────

    [[nodiscard]] QString id() const { return m_id; }
    [[nodiscard]] QString name() const;
    void setName(const QString& name);

    // ── Resolution / framerate ───────────────────────────────────

    [[nodiscard]] int width() const noexcept { return m_width.load(std::memory_order_relaxed); }
    [[nodiscard]] int height() const noexcept { return m_height.load(std::memory_order_relaxed); }
    [[nodiscard]] QSize resolution() const { return {width(), height()}; }
    void setResolution(int w, int h);

    [[nodiscard]] int frameRate() const noexcept { return m_frameRate.load(std::memory_order_relaxed); }
    void setFrameRate(int fps);

    // ── Source feed ──────────────────────────────────────────────

    [[nodiscard]] OutputFeed feed() const noexcept {
        return static_cast<OutputFeed>(m_feed.load(std::memory_order_relaxed));
    }
    void setFeed(OutputFeed feed);

    // ── Crop / transform ─────────────────────────────────────────

    [[nodiscard]] CropRect crop() const;
    void setCrop(const CropRect& crop);

    [[nodiscard]] TargetMode mode() const noexcept {
        return static_cast<TargetMode>(m_mode.load(std::memory_order_relaxed));
    }
    void setMode(TargetMode mode);

    // ── Color calibration ────────────────────────────────────────

    [[nodiscard]] OutputColorCalibration colorCalibration() const;
    void setColorCalibration(const OutputColorCalibration& cal);

    // ── Enable / active ──────────────────────────────────────────

    [[nodiscard]] bool isEnabled() const noexcept { return m_enabled.load(std::memory_order_relaxed); }
    void setEnabled(bool enabled);

    // ── Associated output device ID ──────────────────────────────

    [[nodiscard]] QString outputDeviceId() const;
    void setOutputDeviceId(const QString& deviceId);

    // ── Serialization ────────────────────────────────────────────

    [[nodiscard]] QJsonObject toJson() const;
    static OutputTarget* fromJson(const QJsonObject& json, QObject* parent = nullptr);

signals:
    void resolutionChanged(int w, int h);
    void feedChanged(OutputFeed feed);
    void enabledChanged(bool enabled);
    void configurationChanged();

private:
    QString m_id;

    mutable QMutex m_mutex;     // protects compound state (name, crop, calibration, deviceId)

    QString m_name;
    QString m_outputDeviceId;

    std::atomic<int> m_width{1920};
    std::atomic<int> m_height{1080};
    std::atomic<int> m_frameRate{60};
    std::atomic<int> m_feed{static_cast<int>(OutputFeed::Program)};
    std::atomic<int> m_mode{static_cast<int>(TargetMode::Fill)};
    std::atomic<bool> m_enabled{true};

    CropRect               m_crop;
    OutputColorCalibration m_calibration;
};

} // namespace display
