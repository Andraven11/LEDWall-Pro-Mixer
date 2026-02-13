#include "display/output_target.h"
#include "core/logger.h"

#include <QMutexLocker>
#include <QJsonArray>

#include <algorithm>

namespace display {

// ═══════════════════════════════════════════════════════════════════════════════
//  Construction / destruction
// ═══════════════════════════════════════════════════════════════════════════════

OutputTarget::OutputTarget(const QString& id, QObject* parent)
    : QObject(parent)
    , m_id(id) {
}

OutputTarget::~OutputTarget() = default;

// ═══════════════════════════════════════════════════════════════════════════════
//  Identity
// ═══════════════════════════════════════════════════════════════════════════════

QString OutputTarget::name() const {
    QMutexLocker lock(&m_mutex);
    return m_name;
}

void OutputTarget::setName(const QString& name) {
    {
        QMutexLocker lock(&m_mutex);
        if (m_name == name) return;
        m_name = name;
    }
    emit configurationChanged();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Resolution / framerate
// ═══════════════════════════════════════════════════════════════════════════════

void OutputTarget::setResolution(int w, int h) {
    w = std::max(1, w);
    h = std::max(1, h);
    m_width.store(w, std::memory_order_relaxed);
    m_height.store(h, std::memory_order_relaxed);

    core::Logger::info(QStringLiteral("OutputTarget '%1': resolution set to %2×%3")
                           .arg(m_id).arg(w).arg(h));
    emit resolutionChanged(w, h);
    emit configurationChanged();
}

void OutputTarget::setFrameRate(int fps) {
    m_frameRate.store(std::max(1, fps), std::memory_order_relaxed);
    emit configurationChanged();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Source feed
// ═══════════════════════════════════════════════════════════════════════════════

void OutputTarget::setFeed(OutputFeed feed) {
    m_feed.store(static_cast<int>(feed), std::memory_order_relaxed);

    core::Logger::info(QStringLiteral("OutputTarget '%1': feed changed to %2")
                           .arg(m_id).arg(static_cast<int>(feed)));
    emit feedChanged(feed);
    emit configurationChanged();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Crop / transform
// ═══════════════════════════════════════════════════════════════════════════════

CropRect OutputTarget::crop() const {
    QMutexLocker lock(&m_mutex);
    return m_crop;
}

void OutputTarget::setCrop(const CropRect& crop) {
    {
        QMutexLocker lock(&m_mutex);
        m_crop = crop;
    }
    emit configurationChanged();
}

void OutputTarget::setMode(TargetMode mode) {
    m_mode.store(static_cast<int>(mode), std::memory_order_relaxed);
    emit configurationChanged();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Color calibration
// ═══════════════════════════════════════════════════════════════════════════════

OutputColorCalibration OutputTarget::colorCalibration() const {
    QMutexLocker lock(&m_mutex);
    return m_calibration;
}

void OutputTarget::setColorCalibration(const OutputColorCalibration& cal) {
    {
        QMutexLocker lock(&m_mutex);
        m_calibration = cal;
    }
    emit configurationChanged();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Enable / active
// ═══════════════════════════════════════════════════════════════════════════════

void OutputTarget::setEnabled(bool enabled) {
    const bool prev = m_enabled.exchange(enabled, std::memory_order_relaxed);
    if (prev != enabled) {
        core::Logger::info(QStringLiteral("OutputTarget '%1': %2")
                               .arg(m_id, enabled ? QStringLiteral("enabled") : QStringLiteral("disabled")));
        emit enabledChanged(enabled);
        emit configurationChanged();
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Device association
// ═══════════════════════════════════════════════════════════════════════════════

QString OutputTarget::outputDeviceId() const {
    QMutexLocker lock(&m_mutex);
    return m_outputDeviceId;
}

void OutputTarget::setOutputDeviceId(const QString& deviceId) {
    {
        QMutexLocker lock(&m_mutex);
        m_outputDeviceId = deviceId;
    }
    emit configurationChanged();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Serialization
// ═══════════════════════════════════════════════════════════════════════════════

QJsonObject OutputTarget::toJson() const {
    QMutexLocker lock(&m_mutex);

    QJsonObject json;
    json[QStringLiteral("id")]       = m_id;
    json[QStringLiteral("name")]     = m_name;
    json[QStringLiteral("deviceId")] = m_outputDeviceId;
    json[QStringLiteral("width")]    = m_width.load(std::memory_order_relaxed);
    json[QStringLiteral("height")]   = m_height.load(std::memory_order_relaxed);
    json[QStringLiteral("fps")]      = m_frameRate.load(std::memory_order_relaxed);
    json[QStringLiteral("feed")]     = m_feed.load(std::memory_order_relaxed);
    json[QStringLiteral("mode")]     = m_mode.load(std::memory_order_relaxed);
    json[QStringLiteral("enabled")]  = m_enabled.load(std::memory_order_relaxed);
    json[QStringLiteral("crop")]     = m_crop.toJson();
    json[QStringLiteral("color")]    = m_calibration.toJson();

    return json;
}

OutputTarget* OutputTarget::fromJson(const QJsonObject& json, QObject* parent) {
    const QString id = json[QStringLiteral("id")].toString();
    if (id.isEmpty()) return nullptr;

    auto* target = new OutputTarget(id, parent);
    target->m_name           = json[QStringLiteral("name")].toString();
    target->m_outputDeviceId = json[QStringLiteral("deviceId")].toString();
    target->m_width.store(json[QStringLiteral("width")].toInt(1920), std::memory_order_relaxed);
    target->m_height.store(json[QStringLiteral("height")].toInt(1080), std::memory_order_relaxed);
    target->m_frameRate.store(json[QStringLiteral("fps")].toInt(60), std::memory_order_relaxed);
    target->m_feed.store(json[QStringLiteral("feed")].toInt(0), std::memory_order_relaxed);
    target->m_mode.store(json[QStringLiteral("mode")].toInt(0), std::memory_order_relaxed);
    target->m_enabled.store(json[QStringLiteral("enabled")].toBool(true), std::memory_order_relaxed);
    target->m_crop = CropRect::fromJson(json[QStringLiteral("crop")].toObject());
    target->m_calibration = OutputColorCalibration::fromJson(json[QStringLiteral("color")].toObject());

    return target;
}

} // namespace display
