#include "video/input_manager.h"
#include "video/input_source.h"
#include "video/file_input_source.h"
#include "video/capture_device_source.h"
#include "video/image_input_source.h"
#include "video/audio_input_source.h"
#include "video/color_input_source.h"
#include "video/test_pattern_source.h"
#include "video/codec_manager.h"
#include "video/capture_device_manager.h"
#include "video/hw_accel_manager.h"
#include "video/video_decoder.h"
#include "video/ndi_manager.h"
#include "video/ndi_input_source.h"
#include "gpu/gpu_manager.h"
#include "core/logger.h"

#include <QFileInfo>
#include <QTimer>

namespace video {

// ─────────────────────────────────────────────────────────────────────────────
// Construction / Destruction
// ─────────────────────────────────────────────────────────────────────────────

InputManager::InputManager(QObject* parent)
    : QObject(parent) {}

InputManager::~InputManager() {
    shutdown();
}

// ─────────────────────────────────────────────────────────────────────────────
// Initialize / Shutdown
// ─────────────────────────────────────────────────────────────────────────────

bool InputManager::initialize() {
    if (m_initialized) return true;

    // Initialize codec manager
    m_codecManager = std::make_unique<CodecManager>(this);
    m_codecManager->initialize();

    connect(m_codecManager.get(), &CodecManager::codecsUpdated,
            this, [this]() { emit codecsUpdated(); });

    // Initialize capture device manager
    m_captureDeviceMgr = std::make_unique<CaptureDeviceManager>(this);
    m_captureDeviceMgr->initialize();

    connect(m_captureDeviceMgr.get(), &CaptureDeviceManager::devicesChanged,
            this, &InputManager::onCaptureDevicesChanged);

    m_initialized = true;

    core::Logger::info(QStringLiteral("InputManager: initialized — %1 codecs, %2 capture devices")
        .arg(m_codecManager->decoderCount())
        .arg(m_captureDeviceMgr->connectedCount()));

    return true;
}

bool InputManager::initialize(gpu::GPUManager* gpuManager) {
    // First, run the base initialization
    if (!initialize()) return false;

    m_gpuManager = gpuManager;

    if (!gpuManager) {
        core::Logger::warn("InputManager: no GPUManager provided — HW acceleration disabled");
        return true;
    }

    // Create and initialize HWAccelManager with GPU performance hints
    m_hwAccelMgr = std::make_unique<HWAccelManager>(this);

    const auto& hints = gpuManager->performanceHints();
    if (m_hwAccelMgr->initialize(hints)) {
        auto decoders = m_hwAccelMgr->availableDecoders();
        int hwCount = 0;
        for (const auto& d : decoders) {
            if (d.isAvailable) ++hwCount;
        }
        core::Logger::info(QStringLiteral("InputManager: HW acceleration initialized — %1 HW decoders, vendor=%2")
            .arg(hwCount)
            .arg(gpu::GPUManager::vendorName(gpuManager->primaryVendor())));
    } else {
        core::Logger::warn("InputManager: HW acceleration init failed — falling back to software decode");
        m_hwAccelMgr.reset();
    }

    return true;
}

void InputManager::shutdown() {
    if (!m_initialized) return;

    core::Logger::info("InputManager: shutting down");

    // Close all sources
    {
        QMutexLocker lock(&m_mutex);
        for (auto it = m_sources.begin(); it != m_sources.end(); ++it) {
            it.value()->stop();
            it.value()->close();
        }
        m_sources.clear();
    }

    // Shutdown sub-managers
    if (m_captureDeviceMgr) {
        m_captureDeviceMgr->shutdown();
        m_captureDeviceMgr.reset();
    }

    if (m_hwAccelMgr) {
        m_hwAccelMgr->shutdown();
        m_hwAccelMgr.reset();
    }

    m_gpuManager = nullptr;
    m_codecManager.reset();
    m_initialized = false;

    core::Logger::info("InputManager: shutdown complete");
}

// ─────────────────────────────────────────────────────────────────────────────
// Source management
// ─────────────────────────────────────────────────────────────────────────────

QString InputManager::addFileSource(const QString& filePath, const QString& displayName) {
    if (!m_initialized) {
        core::Logger::error("InputManager: cannot add source — not initialized");
        return {};
    }
    if (isAtSourceLimit()) return {};

    QFileInfo fi(filePath);
    if (!fi.exists() || !fi.isFile()) {
        core::Logger::error(QStringLiteral("InputManager: file not found — '%1'").arg(filePath));
        return {};
    }

    auto source = std::make_unique<FileInputSource>(nullptr);
    source->setFilePath(filePath);
    source->setName(displayName.isEmpty() ? fi.fileName() : displayName);

    // Wire HW acceleration to the file's decoder
    if (m_hwAccelMgr && source->decoder()) {
        source->decoder()->setHWAccelManager(m_hwAccelMgr.get());
    }

    if (!source->open()) {
        core::Logger::error(QStringLiteral("InputManager: failed to open '%1'").arg(filePath));
        return {};
    }

    QString id = generateSourceId();
    source->setId(id);

    // Connect signals
    connect(source.get(), &InputSource::stateChanged,
            this, &InputManager::onSourceStateChanged);
    connect(source.get(), &InputSource::errorOccurred,
            this, &InputManager::onSourceError);
    connect(source.get(), &InputSource::firstFrameReady,
            this, &InputManager::onSourceFirstFrame);

    QString name = source->name();

    {
        QMutexLocker lock(&m_mutex);
        m_sources[id] = std::move(source);
    }

    core::Logger::info(QStringLiteral("InputManager: added file source '%1' [%2]").arg(name, id));
    emit sourceAdded(id, name);
    return id;
}

QString InputManager::addCaptureSource(const QString& deviceName, const QString& displayName,
                                        int width, int height, double fps) {
    if (!m_initialized) {
        core::Logger::error("InputManager: cannot add source — not initialized");
        return {};
    }
    if (isAtSourceLimit()) return {};

    auto source = std::make_unique<CaptureDeviceSource>(nullptr);
    source->setDeviceName(deviceName);
    source->setName(displayName.isEmpty() ? deviceName : displayName);

    if (width > 0 && height > 0) {
        source->setRequestedFormat(width, height, fps);
    }

    if (!source->open()) {
        core::Logger::error(QStringLiteral("InputManager: failed to open capture '%1'").arg(deviceName));
        return {};
    }

    QString id = generateSourceId();
    source->setId(id);

    // Connect signals
    connect(source.get(), &InputSource::stateChanged,
            this, &InputManager::onSourceStateChanged);
    connect(source.get(), &InputSource::errorOccurred,
            this, &InputManager::onSourceError);
    connect(source.get(), &InputSource::firstFrameReady,
            this, &InputManager::onSourceFirstFrame);

    QString name = source->name();

    {
        QMutexLocker lock(&m_mutex);
        m_sources[id] = std::move(source);
    }

    core::Logger::info(QStringLiteral("InputManager: added capture source '%1' [%2]").arg(name, id));
    emit sourceAdded(id, name);
    return id;
}

// ── Image source ─────────────────────────────────────────────────────────────

QString InputManager::addImageSource(const QString& filePath, const QString& displayName) {
    if (!m_initialized) {
        core::Logger::error("InputManager: cannot add source — not initialized");
        return {};
    }
    if (isAtSourceLimit()) return {};

    QFileInfo fi(filePath);
    if (!fi.exists() || !fi.isFile()) {
        core::Logger::error(QStringLiteral("InputManager: image not found — '%1'").arg(filePath));
        return {};
    }

    auto source = std::make_unique<ImageInputSource>(nullptr);
    source->setFilePath(filePath);
    source->setName(displayName.isEmpty() ? fi.fileName() : displayName);

    if (!source->open()) {
        core::Logger::error(QStringLiteral("InputManager: failed to open image '%1'").arg(filePath));
        return {};
    }

    QString id = generateSourceId();
    source->setId(id);

    connect(source.get(), &InputSource::stateChanged,
            this, &InputManager::onSourceStateChanged);
    connect(source.get(), &InputSource::errorOccurred,
            this, &InputManager::onSourceError);
    connect(source.get(), &InputSource::firstFrameReady,
            this, &InputManager::onSourceFirstFrame);

    QString name = source->name();

    {
        QMutexLocker lock(&m_mutex);
        m_sources[id] = std::move(source);
    }

    core::Logger::info(QStringLiteral("InputManager: added image source '%1' [%2]").arg(name, id));
    emit sourceAdded(id, name);
    return id;
}

// ── Audio source ─────────────────────────────────────────────────────────────

QString InputManager::addAudioSource(const QString& filePath, const QString& displayName) {
    if (!m_initialized) {
        core::Logger::error("InputManager: cannot add source — not initialized");
        return {};
    }
    if (isAtSourceLimit()) return {};

    QFileInfo fi(filePath);
    if (!fi.exists() || !fi.isFile()) {
        core::Logger::error(QStringLiteral("InputManager: audio file not found — '%1'").arg(filePath));
        return {};
    }

    auto source = std::make_unique<AudioInputSource>(nullptr);
    source->setFilePath(filePath);
    source->setName(displayName.isEmpty() ? fi.fileName() : displayName);

    if (!source->open()) {
        core::Logger::error(QStringLiteral("InputManager: failed to open audio '%1'").arg(filePath));
        return {};
    }

    QString id = generateSourceId();
    source->setId(id);

    connect(source.get(), &InputSource::stateChanged,
            this, &InputManager::onSourceStateChanged);
    connect(source.get(), &InputSource::errorOccurred,
            this, &InputManager::onSourceError);
    connect(source.get(), &InputSource::firstFrameReady,
            this, &InputManager::onSourceFirstFrame);

    QString name = source->name();

    {
        QMutexLocker lock(&m_mutex);
        m_sources[id] = std::move(source);
    }

    core::Logger::info(QStringLiteral("InputManager: added audio source '%1' [%2]").arg(name, id));
    emit sourceAdded(id, name);
    return id;
}

// ── Color source ─────────────────────────────────────────────────────────────

QString InputManager::addColorSource(const QColor& color, const QString& displayName,
                                      int width, int height) {
    if (!m_initialized) {
        core::Logger::error("InputManager: cannot add source — not initialized");
        return {};
    }
    if (isAtSourceLimit()) return {};

    auto source = std::make_unique<ColorInputSource>(nullptr);
    source->setColor(color);
    source->setResolution(width, height);
    source->setName(displayName.isEmpty()
        ? QStringLiteral("Color %1").arg(color.name())
        : displayName);

    if (!source->open()) {
        core::Logger::error("InputManager: failed to create color source");
        return {};
    }

    QString id = generateSourceId();
    source->setId(id);

    connect(source.get(), &InputSource::stateChanged,
            this, &InputManager::onSourceStateChanged);
    connect(source.get(), &InputSource::errorOccurred,
            this, &InputManager::onSourceError);
    connect(source.get(), &InputSource::firstFrameReady,
            this, &InputManager::onSourceFirstFrame);

    QString name = source->name();

    {
        QMutexLocker lock(&m_mutex);
        m_sources[id] = std::move(source);
    }

    core::Logger::info(QStringLiteral("InputManager: added color source '%1' [%2]").arg(name, id));
    emit sourceAdded(id, name);
    return id;
}

// ── Test pattern source ──────────────────────────────────────────────────────

QString InputManager::addTestPatternSource(int pattern, const QString& displayName,
                                            int width, int height) {
    if (!m_initialized) {
        core::Logger::error("InputManager: cannot add source — not initialized");
        return {};
    }
    if (isAtSourceLimit()) return {};

    auto source = std::make_unique<TestPatternSource>(nullptr);
    source->setPattern(static_cast<TestPatternSource::Pattern>(pattern));
    source->setResolution(width, height);
    source->setName(displayName.isEmpty()
        ? QStringLiteral("TestPattern: %1").arg(TestPatternSource::patternName(source->pattern()))
        : displayName);

    if (!source->open()) {
        core::Logger::error("InputManager: failed to create test pattern source");
        return {};
    }

    QString id = generateSourceId();
    source->setId(id);

    connect(source.get(), &InputSource::stateChanged,
            this, &InputManager::onSourceStateChanged);
    connect(source.get(), &InputSource::errorOccurred,
            this, &InputManager::onSourceError);
    connect(source.get(), &InputSource::firstFrameReady,
            this, &InputManager::onSourceFirstFrame);

    QString name = source->name();

    {
        QMutexLocker lock(&m_mutex);
        m_sources[id] = std::move(source);
    }

    core::Logger::info(QStringLiteral("InputManager: added test pattern '%1' [%2]").arg(name, id));
    emit sourceAdded(id, name);
    return id;
}

void InputManager::removeSource(const QString& id) {
    QMutexLocker lock(&m_mutex);

    auto it = m_sources.find(id);
    if (it == m_sources.end()) return;

    // Stop and close before removal
    it.value()->stop();
    it.value()->close();

    m_sources.erase(it);
    lock.unlock();

    core::Logger::info(QStringLiteral("InputManager: removed source [%1]").arg(id));
    emit sourceRemoved(id);
}

InputSource* InputManager::source(const QString& id) const {
    QMutexLocker lock(&m_mutex);
    auto it = m_sources.find(id);
    return (it != m_sources.end()) ? it.value().get() : nullptr;
}

QStringList InputManager::sourceIds() const {
    QMutexLocker lock(&m_mutex);
    return m_sources.keys();
}

int InputManager::sourceCount() const {
    QMutexLocker lock(&m_mutex);
    return m_sources.size();
}

// ─────────────────────────────────────────────────────────────────────────────
// Codec operations
// ─────────────────────────────────────────────────────────────────────────────

void InputManager::rescanCodecs() {
    if (m_codecManager) {
        m_codecManager->rescanCodecs();
    }
}

QVector<CaptureDeviceInfo> InputManager::availableCaptureDevices() const {
    if (!m_captureDeviceMgr) return {};
    return m_captureDeviceMgr->connectedDevices();
}

// ─────────────────────────────────────────────────────────────────────────────
// Signal handlers
// ─────────────────────────────────────────────────────────────────────────────

void InputManager::onSourceStateChanged() {
    auto* src = qobject_cast<InputSource*>(sender());
    if (!src) return;

    const auto state = src->state();
    core::Logger::info(QStringLiteral("Source %1 state → %2")
        .arg(src->id(), InputSource::stateToString(state)));

    // If a source enters Error state, attempt auto-restart after a short delay
    if (state == InputSourceState::Error) {
        const QString srcId = src->id();
        QTimer::singleShot(2000, this, [this, srcId]() {
            auto* s = source(srcId);
            if (s && s->state() == InputSourceState::Error) {
                core::Logger::info(QStringLiteral("Auto-restarting source %1 after error").arg(srcId));
                s->stop();
                s->start();
            }
        });
    }
}

void InputManager::onSourceError(const QString& message) {
    auto* src = qobject_cast<InputSource*>(sender());
    if (!src) return;

    emit sourceError(src->id(), message);
}

void InputManager::onSourceFirstFrame() {
    auto* src = qobject_cast<InputSource*>(sender());
    if (!src) return;

    emit sourceReady(src->id());
}

void InputManager::onCaptureDevicesChanged() {
    emit captureDevicesChanged();
}

// ─────────────────────────────────────────────────────────────────────────────
// Helpers
// ─────────────────────────────────────────────────────────────────────────────

QString InputManager::generateSourceId() {
    return QStringLiteral("input_%1").arg(m_nextId++);
}

void InputManager::setMaxSources(int max) {
    QMutexLocker lock(&m_mutex);
    m_maxSources = qBound(1, max, 128);
    core::Logger::info(QStringLiteral("InputManager: max sources set to %1").arg(m_maxSources));
}

bool InputManager::isAtSourceLimit() const {
    QMutexLocker lock(&m_mutex);
    if (m_sources.size() >= m_maxSources) {
        core::Logger::error(QStringLiteral(
            "InputManager: source limit reached (%1/%2) — cannot add more")
            .arg(m_sources.size())
            .arg(m_maxSources));
        return true;
    }
    return false;
}

// ─────────────────────────────────────────────────────────────────────────────
// NDI source management
// ─────────────────────────────────────────────────────────────────────────────

void InputManager::setNDIManager(NDIManager* ndiManager) {
    m_ndiManager = ndiManager;
}

QString InputManager::addNDISource(const QString& sourceName, const QString& sourceUrl,
                                    const QString& displayName) {
    if (!m_initialized) {
        core::Logger::error("InputManager: cannot add NDI source — not initialized");
        return {};
    }
    if (isAtSourceLimit()) return {};

    if (!m_ndiManager) {
        core::Logger::error("InputManager: NDIManager not set — cannot add NDI source");
        return {};
    }

    if (!m_ndiManager->isNDIAvailable()) {
        core::Logger::error("InputManager: NDI Runtime not available");
        return {};
    }

    auto source = std::make_unique<NDIInputSource>(m_ndiManager, sourceName, sourceUrl, nullptr);
    source->setName(displayName.isEmpty() ? sourceName : displayName);

    if (!source->open()) {
        core::Logger::error(QStringLiteral("InputManager: failed to open NDI source '%1'").arg(sourceName));
        return {};
    }

    QString id = generateSourceId();
    source->setId(id);

    connect(source.get(), &InputSource::stateChanged,
            this, &InputManager::onSourceStateChanged);
    connect(source.get(), &InputSource::errorOccurred,
            this, &InputManager::onSourceError);
    connect(source.get(), &InputSource::firstFrameReady,
            this, &InputManager::onSourceFirstFrame);

    QString name = source->name();

    {
        QMutexLocker lock(&m_mutex);
        m_sources[id] = std::move(source);
    }

    core::Logger::info(QStringLiteral("InputManager: added NDI source '%1' [%2]").arg(name, id));
    emit sourceAdded(id, name);
    return id;
}

} // namespace video
