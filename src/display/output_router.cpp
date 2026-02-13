#include "display/output_router.h"
#include "display/output_window_manager.h"
#include "display/led_wall_mapper.h"
#include "core/logger.h"

#include <QMutexLocker>
#include <QReadLocker>
#include <QWriteLocker>
#include <QJsonDocument>
#include <QJsonArray>
#include <QFile>
#include <QImage>

#include <algorithm>

namespace display {

// ═══════════════════════════════════════════════════════════════════════════════
//  Construction / destruction
// ═══════════════════════════════════════════════════════════════════════════════

OutputRouter::OutputRouter(QObject* parent)
    : QObject(parent)
    , m_ledWallMapper(std::make_unique<LEDWallMapper>(this)) {
}

OutputRouter::~OutputRouter() {
    shutdown();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Lifecycle
// ═══════════════════════════════════════════════════════════════════════════════

bool OutputRouter::initialize(OutputWindowManager* windowMgr) {
    if (m_initialized) return true;

    m_windowMgr = windowMgr;

    // Create default virtual outputs (Spout + NDI + VirtualWebcam)
    addVirtualOutput(std::make_unique<SpoutOutput>(QStringLiteral("LEDWallProMixer Spout")));
    addVirtualOutput(std::make_unique<NDIOutput>(QStringLiteral("LEDWallProMixer NDI")));
    addVirtualOutput(std::make_unique<VirtualWebcamOutput>(QStringLiteral("LEDWallProMixer Camera")));

    m_initialized = true;

    core::Logger::info(QStringLiteral("OutputRouter: initialized (%1 targets, %2 virtual outputs)")
                           .arg(m_targets.size()).arg(m_virtualOutputs.size()));
    return true;
}

void OutputRouter::shutdown() {
    if (!m_initialized) return;

    core::Logger::info(QStringLiteral("OutputRouter: shutting down"));

    // Stop all virtual outputs
    stopVirtualOutputs();

    {
        QWriteLocker lock(&m_mutex);
        m_virtualOutputs.clear();
        m_targets.clear();
    }

    m_windowMgr = nullptr;
    m_initialized = false;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Output targets
// ═══════════════════════════════════════════════════════════════════════════════

QString OutputRouter::addTarget(std::unique_ptr<OutputTarget> target) {
    if (!target) return {};

    const QString id = target->id();

    {
        QWriteLocker lock(&m_mutex);

        // Check for duplicate ID
        for (const auto& t : m_targets) {
            if (t->id() == id) {
                core::Logger::warn(QStringLiteral("OutputRouter: duplicate target ID '%1'").arg(id));
                return {};
            }
        }

        m_targets.push_back(std::move(target));
    }

    core::Logger::info(QStringLiteral("OutputRouter: added target '%1'").arg(id));
    emit targetAdded(id);
    emit configurationChanged();
    return id;
}

bool OutputRouter::removeTarget(const QString& targetId) {
    {
        QWriteLocker lock(&m_mutex);
        auto it = std::find_if(m_targets.begin(), m_targets.end(),
                               [&](const auto& t) { return t->id() == targetId; });
        if (it == m_targets.end()) return false;
        m_targets.erase(it);
    }

    core::Logger::info(QStringLiteral("OutputRouter: removed target '%1'").arg(targetId));
    emit targetRemoved(targetId);
    emit configurationChanged();
    return true;
}

OutputTarget* OutputRouter::target(const QString& targetId) const {
    QReadLocker lock(&m_mutex);
    for (const auto& t : m_targets) {
        if (t->id() == targetId) return t.get();
    }
    return nullptr;
}

ScopedTargetAccessor OutputRouter::scopedTarget(const QString& targetId) {
    m_mutex.lockForRead();
    for (const auto& t : m_targets) {
        if (t->id() == targetId) {
            // Return accessor that adopts the already-locked read lock
            return ScopedTargetAccessor(m_mutex, t.get());
        }
    }
    m_mutex.unlock();
    return ScopedTargetAccessor();
}

bool OutputRouter::withTarget(const QString& targetId,
                               const std::function<void(OutputTarget&)>& fn) {
    QReadLocker lock(&m_mutex);
    for (const auto& t : m_targets) {
        if (t->id() == targetId) {
            fn(*t);
            return true;
        }
    }
    return false;
}

std::vector<OutputTarget*> OutputRouter::targets() const {
    QReadLocker lock(&m_mutex);
    std::vector<OutputTarget*> result;
    result.reserve(m_targets.size());
    for (const auto& t : m_targets) {
        result.push_back(t.get());
    }
    return result;
}

int OutputRouter::targetCount() const {
    QReadLocker lock(&m_mutex);
    return static_cast<int>(m_targets.size());
}

// ═══════════════════════════════════════════════════════════════════════════════
//  LED wall
// ═══════════════════════════════════════════════════════════════════════════════

void OutputRouter::setLEDWallEnabled(bool enabled) {
    const bool prev = m_ledWallEnabled.exchange(enabled, std::memory_order_relaxed);
    if (prev != enabled) {
        core::Logger::info(QStringLiteral("OutputRouter: LED wall %1")
                               .arg(enabled ? QStringLiteral("enabled") : QStringLiteral("disabled")));
        emit configurationChanged();
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Virtual outputs
// ═══════════════════════════════════════════════════════════════════════════════

void OutputRouter::addVirtualOutput(std::unique_ptr<VirtualOutput> output) {
    if (!output) return;

    QWriteLocker lock(&m_mutex);
    core::Logger::info(QStringLiteral("OutputRouter: added virtual output '%1' (type=%2)")
                           .arg(output->name()).arg(static_cast<int>(output->type())));
    m_virtualOutputs.push_back(std::move(output));
}

bool OutputRouter::removeVirtualOutput(const QString& name) {
    QWriteLocker lock(&m_mutex);
    auto it = std::find_if(m_virtualOutputs.begin(), m_virtualOutputs.end(),
                           [&](const auto& v) { return v->name() == name; });
    if (it == m_virtualOutputs.end()) return false;

    (*it)->stop();
    m_virtualOutputs.erase(it);
    core::Logger::info(QStringLiteral("OutputRouter: removed virtual output '%1'").arg(name));
    return true;
}

std::vector<VirtualOutput*> OutputRouter::virtualOutputs() const {
    QReadLocker lock(&m_mutex);
    std::vector<VirtualOutput*> result;
    result.reserve(m_virtualOutputs.size());
    for (const auto& v : m_virtualOutputs) {
        result.push_back(v.get());
    }
    return result;
}

void OutputRouter::startVirtualOutputs() {
    QReadLocker lock(&m_mutex);
    for (auto& v : m_virtualOutputs) {
        if (!v->isActive()) {
            v->start();
        }
    }
    core::Logger::info(QStringLiteral("OutputRouter: started %1 virtual outputs")
                           .arg(m_virtualOutputs.size()));
}

void OutputRouter::stopVirtualOutputs() {
    QReadLocker lock(&m_mutex);
    for (auto& v : m_virtualOutputs) {
        if (v->isActive()) {
            v->stop();
        }
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Frame delivery
// ═══════════════════════════════════════════════════════════════════════════════

void OutputRouter::deliverProgramFrame(const unsigned char* data, int width,
                                        int height, int stride) {
    if (!data || width <= 0 || height <= 0) return;

    // ── Deliver to virtual outputs ───────────────────────────────
    {
        QReadLocker lock(&m_mutex);
        for (auto& v : m_virtualOutputs) {
            if (v->isActive()) {
                v->sendFrame(data, width, height, stride);
            }
        }
    }

    // ── Deliver to OutputWindowManager (physical monitors) ───────
    // The OutputWindowManager already handles fullscreen windows.
    // When the video pipeline delivers composited textures, this is
    // where we would upload them.  For now, the existing render loop
    // in FullscreenOutputWindow handles test patterns.

    // ── LED wall mapping ─────────────────────────────────────────
    // When LED wall mode is active, the source frame is cropped per
    // panel and sent to the associated GPU output or LED controller.
    if (m_ledWallEnabled.load(std::memory_order_relaxed) && m_ledWallMapper) {
        const auto panels = m_ledWallMapper->panels();
        const int wallW = m_ledWallMapper->wallWidth();
        const int wallH = m_ledWallMapper->wallHeight();

        for (const auto& panel : panels) {
            // Compute the source crop rectangle from the panel's position
            const QRectF normRect = panel.normalizedRect(wallW, wallH);
            const int srcX = static_cast<int>(normRect.x() * width);
            const int srcY = static_cast<int>(normRect.y() * height);
            const int srcW = static_cast<int>(normRect.width() * width);
            const int srcH = static_cast<int>(normRect.height() * height);

            if (srcW <= 0 || srcH <= 0) continue;

            // Clamp to source bounds
            const int clampX = std::clamp(srcX, 0, width - 1);
            const int clampY = std::clamp(srcY, 0, height - 1);
            const int clampW = std::min(srcW, width - clampX);
            const int clampH = std::min(srcH, height - clampY);

            // Apply bezel compensation: shrink content rect
            const QRect contentRect = panel.contentRect();
            Q_UNUSED(contentRect); // Used when rendering to per-panel FBO

            // Apply per-panel color calibration
            // (For full implementation, this would be a GPU shader pass;
            //  for now we prepare the crop region for the output pipeline)

            // If this panel has an assigned output index, deliver the cropped
            // region to that output (via OutputWindowManager per-slot)
            if (panel.outputIndex >= 0 && m_windowMgr) {
                // Crop the source region into a QImage for delivery
                QImage panelFrame(data + clampY * stride + clampX * 4,
                                  clampW, clampH, stride,
                                  QImage::Format_RGBA8888);
                QImage scaled = panelFrame.scaled(panel.nativeWidth, panel.nativeHeight,
                                                  Qt::IgnoreAspectRatio,
                                                  Qt::SmoothTransformation);
                m_windowMgr->deliverFrame(
                    display::OutputWindowManager::FeedRole::Program, scaled);
            }
        }
    }

    // ── Deliver to targets ───────────────────────────────────────
    // Future: per-target FBO rendering with crop/transform
}

void OutputRouter::deliverPreviewFrame(const unsigned char* data, int width,
                                        int height, int stride) {
    Q_UNUSED(data)
    Q_UNUSED(width)
    Q_UNUSED(height)
    Q_UNUSED(stride)

    // Preview frames are ONLY displayed in the UI viewport.
    // They are NEVER routed to any output target.
    // This method exists for symmetry and explicit documentation
    // of the architecture rule.
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Serialization
// ═══════════════════════════════════════════════════════════════════════════════

QJsonObject OutputRouter::toJson() const {
    QReadLocker lock(&m_mutex);

    QJsonObject json;
    json[QStringLiteral("version")] = 1;
    json[QStringLiteral("ledWallEnabled")] = m_ledWallEnabled.load(std::memory_order_relaxed);

    // Targets
    QJsonArray targetsArray;
    for (const auto& t : m_targets) {
        targetsArray.append(t->toJson());
    }
    json[QStringLiteral("targets")] = targetsArray;

    // LED wall
    json[QStringLiteral("ledWall")] = m_ledWallMapper->toJson();

    // Virtual outputs
    QJsonArray virtualArray;
    for (const auto& v : m_virtualOutputs) {
        virtualArray.append(v->toJson());
    }
    json[QStringLiteral("virtualOutputs")] = virtualArray;

    return json;
}

bool OutputRouter::fromJson(const QJsonObject& json) {
    QWriteLocker lock(&m_mutex);

    m_ledWallEnabled.store(json[QStringLiteral("ledWallEnabled")].toBool(false),
                           std::memory_order_relaxed);

    // Targets
    m_targets.clear();
    const QJsonArray targetsArray = json[QStringLiteral("targets")].toArray();
    for (const QJsonValue& val : targetsArray) {
        auto* target = OutputTarget::fromJson(val.toObject(), this);
        if (target) {
            m_targets.push_back(std::unique_ptr<OutputTarget>(target));
        }
    }

    // LED wall
    if (json.contains(QStringLiteral("ledWall"))) {
        m_ledWallMapper->fromJson(json[QStringLiteral("ledWall")].toObject());
    }

    core::Logger::info(QStringLiteral("OutputRouter: loaded config (%1 targets, LED wall %2)")
                           .arg(m_targets.size())
                           .arg(m_ledWallEnabled.load(std::memory_order_relaxed)
                                    ? QStringLiteral("ON") : QStringLiteral("OFF")));
    emit configurationChanged();
    return true;
}

bool OutputRouter::saveConfig(const QString& filePath) const {
    QJsonDocument doc(toJson());
    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        core::Logger::error(QStringLiteral("OutputRouter: failed to save config %1").arg(filePath));
        return false;
    }
    file.write(doc.toJson(QJsonDocument::Indented));
    file.close();

    core::Logger::info(QStringLiteral("OutputRouter: config saved to %1").arg(filePath));
    return true;
}

bool OutputRouter::loadConfig(const QString& filePath) {
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        core::Logger::warn(QStringLiteral("OutputRouter: config file not found %1").arg(filePath));
        return false;
    }

    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &err);
    file.close();

    if (err.error != QJsonParseError::NoError) {
        core::Logger::error(QStringLiteral("OutputRouter: JSON parse error: %1").arg(err.errorString()));
        return false;
    }

    return fromJson(doc.object());
}

} // namespace display
