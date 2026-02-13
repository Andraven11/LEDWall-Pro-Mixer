#include "compositing/mix_bus.h"
#include "compositing/scene.h"
#include "compositing/layer.h"
#include "compositing/compositor.h"
#include "compositing/transition.h"
#include "video/input_source.h"
#include "video/input_manager.h"
#include "display/output_window_manager.h"
#include "core/logger.h"

#include <QJsonArray>

namespace compositing {

// ── Construction / Destruction ───────────────────────────────────

MixBus::MixBus(QObject* parent)
    : QObject(parent)
    , m_compositor(std::make_unique<Compositor>())
    , m_transitionEngine(std::make_unique<TransitionEngine>(this))
    , m_renderTimer(std::make_unique<QTimer>(this))
{
    // Wire transition completion → swap PVW/PGM
    connect(m_transitionEngine.get(), &TransitionEngine::completed,
            this, &MixBus::onTransitionCompleted);
}

MixBus::~MixBus() {
    shutdown();
}

// ── Initialize / Shutdown ────────────────────────────────────────

bool MixBus::initialize(video::InputManager* inputManager,
                        display::OutputWindowManager* outputManager) {
    if (m_initialized) return true;

    m_inputManager = inputManager;
    m_outputManager = outputManager;

    // Initialize compositor (off-screen OpenGL context)
    if (!m_compositor->initialize()) {
        core::Logger::error("MixBus: failed to initialize compositor");
        return false;
    }

    // Create a default scene if none exist
    if (m_scenes.empty()) {
        auto* defaultScene = createScene(QStringLiteral("Scene 1"));
        m_programSceneId = defaultScene->id();
    }

    // Setup render timer
    m_renderTimer->setTimerType(Qt::PreciseTimer);
    connect(m_renderTimer.get(), &QTimer::timeout, this, &MixBus::onRenderTick);

    m_initialized = true;
    core::Logger::info("MixBus: initialized");
    return true;
}

void MixBus::shutdown() {
    if (!m_initialized) return;

    stopRenderLoop();
    m_compositor->shutdown();
    m_scenes.clear();
    m_programSceneId.clear();
    m_previewSceneId.clear();
    m_initialized = false;

    core::Logger::info("MixBus: shutdown");
}

// ── Scene management ─────────────────────────────────────────────

Scene* MixBus::createScene(const QString& name) {
    QMutexLocker lock(&m_mutex);

    const QString sceneName = name.isEmpty() ? generateSceneName() : name;
    auto scene = std::make_unique<Scene>(sceneName, this);
    Scene* raw = scene.get();

    m_scenes.push_back(std::move(scene));

    // First scene becomes Program by default
    if (m_scenes.size() == 1) {
        m_programSceneId = raw->id();
    }
    // Second scene becomes Preview by default
    if (m_scenes.size() == 2 && m_previewSceneId.isEmpty()) {
        m_previewSceneId = raw->id();
    }

    lock.unlock();

    core::Logger::info(QStringLiteral("MixBus: created scene '%1' (id=%2)")
        .arg(sceneName, raw->id()));
    emit scenesChanged();

    return raw;
}

bool MixBus::removeScene(const QString& sceneId) {
    QMutexLocker lock(&m_mutex);

    // Cannot remove the last scene
    if (m_scenes.size() <= 1) {
        core::Logger::warn("MixBus: cannot remove last scene");
        return false;
    }

    auto it = std::find_if(m_scenes.begin(), m_scenes.end(),
        [&](const auto& s) { return s->id() == sceneId; });
    if (it == m_scenes.end()) return false;

    // If removing the program scene, assign program to the first remaining scene
    if (sceneId == m_programSceneId) {
        for (const auto& s : m_scenes) {
            if (s->id() != sceneId) {
                m_programSceneId = s->id();
                break;
            }
        }
    }
    // Same for preview
    if (sceneId == m_previewSceneId) {
        m_previewSceneId.clear();
    }

    m_scenes.erase(it);

    lock.unlock();

    core::Logger::info(QStringLiteral("MixBus: removed scene '%1'").arg(sceneId));
    emit scenesChanged();
    return true;
}

Scene* MixBus::scene(const QString& sceneId) const {
    QMutexLocker lock(&m_mutex);
    return findScene(sceneId);
}

Scene* MixBus::sceneAt(int index) const {
    QMutexLocker lock(&m_mutex);
    if (index < 0 || index >= static_cast<int>(m_scenes.size())) return nullptr;
    return m_scenes[index].get();
}

std::vector<Scene*> MixBus::scenes() const {
    QMutexLocker lock(&m_mutex);
    std::vector<Scene*> result;
    result.reserve(m_scenes.size());
    for (const auto& s : m_scenes) result.push_back(s.get());
    return result;
}

int MixBus::sceneCount() const {
    QMutexLocker lock(&m_mutex);
    return static_cast<int>(m_scenes.size());
}

// ── Preview / Program ────────────────────────────────────────────

void MixBus::setProgramScene(const QString& sceneId) {
    QMutexLocker lock(&m_mutex);
    if (!findScene(sceneId)) return;
    if (m_programSceneId == sceneId) return;
    m_programSceneId = sceneId;
    lock.unlock();

    core::Logger::info(QStringLiteral("MixBus: program → %1").arg(sceneId));
    emit programChanged(sceneId);
}

Scene* MixBus::programScene() const {
    QMutexLocker lock(&m_mutex);
    return findScene(m_programSceneId);
}

QString MixBus::programSceneId() const {
    QMutexLocker lock(&m_mutex);
    return m_programSceneId;
}

void MixBus::setPreviewScene(const QString& sceneId) {
    QMutexLocker lock(&m_mutex);
    if (!findScene(sceneId)) return;
    if (m_previewSceneId == sceneId) return;
    m_previewSceneId = sceneId;
    lock.unlock();

    core::Logger::info(QStringLiteral("MixBus: preview → %1").arg(sceneId));
    emit previewChanged(sceneId);
}

Scene* MixBus::previewScene() const {
    QMutexLocker lock(&m_mutex);
    return findScene(m_previewSceneId);
}

QString MixBus::previewSceneId() const {
    QMutexLocker lock(&m_mutex);
    return m_previewSceneId;
}

// ── Layer shortcuts ──────────────────────────────────────────────

Layer* MixBus::addLayerToProgram(const QString& sourceId, video::InputSource* source) {
    Scene* pgm = programScene();
    if (!pgm) return nullptr;
    return pgm->addLayer(sourceId, source);
}

Layer* MixBus::addLayerToPreview(const QString& sourceId, video::InputSource* source) {
    Scene* pvw = previewScene();
    if (!pvw) return nullptr;
    return pvw->addLayer(sourceId, source);
}

// ── Transitions ──────────────────────────────────────────────────

void MixBus::autoTransition() {
    QMutexLocker lock(&m_mutex);
    if (!m_previewSceneId.isEmpty() && m_previewSceneId != m_programSceneId) {
        lock.unlock();
        m_transitionEngine->startAutoTransition();
    } else {
        core::Logger::warn("MixBus: no preview scene set for transition");
    }
}

void MixBus::autoTransition(const TransitionConfig& config) {
    QMutexLocker lock(&m_mutex);
    if (!m_previewSceneId.isEmpty() && m_previewSceneId != m_programSceneId) {
        lock.unlock();
        m_transitionEngine->startAutoTransition(config);
    }
}

void MixBus::cut() {
    QMutexLocker lock(&m_mutex);
    if (!m_previewSceneId.isEmpty() && m_previewSceneId != m_programSceneId) {
        lock.unlock();
        // Instant swap: no transition engine needed
        swapPreviewProgram();
    }
}

bool MixBus::isTransitionActive() const {
    return m_transitionEngine->isActive();
}

// ── Compositor ───────────────────────────────────────────────────

void MixBus::setOutputSize(int width, int height) {
    m_compositor->setOutputSize(width, height);
}

// ── Render control ───────────────────────────────────────────────

void MixBus::startRenderLoop(int fps) {
    if (fps <= 0) fps = 60;
    const int intervalMs = std::max(1, 1000 / fps);
    m_renderTimer->start(intervalMs);
    core::Logger::info(QStringLiteral("MixBus: render loop started at %1 Hz (%2 ms)")
        .arg(fps).arg(intervalMs));
}

void MixBus::stopRenderLoop() {
    m_renderTimer->stop();
    core::Logger::info("MixBus: render loop stopped");
}

bool MixBus::isRenderLoopRunning() const {
    return m_renderTimer->isActive();
}

void MixBus::renderOnce() {
    onRenderTick();
}

// ── Upstream / Downstream Keyer layers ───────────────────────────

Layer* MixBus::addUSKLayer(const QString& sourceId, video::InputSource* source) {
    QMutexLocker lock(&m_mutex);
    auto layer = std::make_unique<Layer>(sourceId, source, nullptr);
    Layer* ptr = layer.get();
    m_uskLayers.push_back(std::move(layer));
    lock.unlock();
    core::Logger::info(QStringLiteral("MixBus: added USK layer '%1'").arg(ptr->id()));
    emit uskLayersChanged();
    return ptr;
}

Layer* MixBus::addDSKLayer(const QString& sourceId, video::InputSource* source) {
    QMutexLocker lock(&m_mutex);
    auto layer = std::make_unique<Layer>(sourceId, source, nullptr);
    Layer* ptr = layer.get();
    m_dskLayers.push_back(std::move(layer));
    lock.unlock();
    core::Logger::info(QStringLiteral("MixBus: added DSK layer '%1'").arg(ptr->id()));
    emit dskLayersChanged();
    return ptr;
}

bool MixBus::removeUSKLayer(const QString& layerId) {
    QMutexLocker lock(&m_mutex);
    auto it = std::find_if(m_uskLayers.begin(), m_uskLayers.end(),
                           [&](const auto& l) { return l->id() == layerId; });
    if (it == m_uskLayers.end()) return false;
    m_uskLayers.erase(it);
    lock.unlock();
    emit uskLayersChanged();
    return true;
}

bool MixBus::removeDSKLayer(const QString& layerId) {
    QMutexLocker lock(&m_mutex);
    auto it = std::find_if(m_dskLayers.begin(), m_dskLayers.end(),
                           [&](const auto& l) { return l->id() == layerId; });
    if (it == m_dskLayers.end()) return false;
    m_dskLayers.erase(it);
    lock.unlock();
    emit dskLayersChanged();
    return true;
}

std::vector<Layer*> MixBus::uskLayers() const {
    QMutexLocker lock(&m_mutex);
    std::vector<Layer*> result;
    result.reserve(m_uskLayers.size());
    for (const auto& l : m_uskLayers) result.push_back(l.get());
    return result;
}

std::vector<Layer*> MixBus::dskLayers() const {
    QMutexLocker lock(&m_mutex);
    std::vector<Layer*> result;
    result.reserve(m_dskLayers.size());
    for (const auto& l : m_dskLayers) result.push_back(l.get());
    return result;
}

// ── Render tick ──────────────────────────────────────────────────

void MixBus::onRenderTick() {
    if (!m_initialized) return;

    // Grab scene pointers + keyer snapshots under one lock to avoid TOCTOU race
    Scene* pgm = nullptr;
    Scene* pvw = nullptr;
    std::vector<Layer*> usk, dsk;
    {
        QMutexLocker lock(&m_mutex);
        pgm = findScene(m_programSceneId);
        pvw = findScene(m_previewSceneId);
        for (const auto& l : m_uskLayers) usk.push_back(l.get());
        for (const auto& l : m_dskLayers) dsk.push_back(l.get());
    }
    if (!pgm) return;

    // Single GL context activation for the entire render tick —
    // avoids 2-3 expensive makeCurrent/doneCurrent round-trips per frame.
    m_compositor->beginFrame();

    // 1. Composite the Program scene
    CompositeFrame programFrame = m_compositor->compose(pgm);

    // 1b. Apply Upstream Keyer layers (persistent overlays BEFORE transition)
    if (!usk.empty()) {
        m_compositor->composeLayers(programFrame, usk);
    }

    if (m_transitionEngine->isActive()) {
        // 2. During transition: also composite Preview scene and blend
        if (pvw) {
            // Composite preview scene into FBO B (separate from program's FBO A)
            CompositeFrame previewFrame = m_compositor->composeToAlternate(pvw);

            // Apply USK to preview too (USK is always visible)
            if (!usk.empty()) {
                m_compositor->composeLayers(previewFrame, usk);
            }

            float progress = m_transitionEngine->tick();

            // Blend program → preview using the active transition type
            TransitionType ttype = m_transitionEngine->activeType();
            CompositeFrame blended = m_compositor->blend(programFrame, previewFrame, progress, ttype);

            // 2b. Apply Downstream Keyer layers AFTER blend (persist across transitions)
            if (!dsk.empty()) {
                m_compositor->composeLayers(blended, dsk);
            }

            emit programFrameReady(blended.textureId, blended.width, blended.height);
        } else {
            m_transitionEngine->tick();

            // DSK on program when no preview available
            if (!dsk.empty()) {
                m_compositor->composeLayers(programFrame, dsk);
            }
            emit programFrameReady(programFrame.textureId, programFrame.width, programFrame.height);
        }
    } else {
        // Normal: apply DSK on top of Program, then deliver
        if (!dsk.empty()) {
            m_compositor->composeLayers(programFrame, dsk);
        }
        emit programFrameReady(programFrame.textureId, programFrame.width, programFrame.height);
    }

    // 3. Emit preview frame (always composite preview if set, for preview monitor)
    if (pvw && pvw != pgm && !m_transitionEngine->isActive()) {
        CompositeFrame previewFrame = m_compositor->composeToAlternate(pvw);
        emit previewFrameReady(previewFrame.textureId, previewFrame.width, previewFrame.height);
    }

    m_compositor->endFrame();

    emit renderMetrics(m_compositor->lastComposeTimeMs(), m_compositor->totalFramesComposited());
}

void MixBus::onTransitionCompleted() {
    swapPreviewProgram();
}

// ── Private ──────────────────────────────────────────────────────

void MixBus::swapPreviewProgram() {
    QMutexLocker lock(&m_mutex);

    // Swap Preview ↔ Program
    const QString oldPgm = m_programSceneId;
    const QString oldPvw = m_previewSceneId;

    m_programSceneId = oldPvw;
    m_previewSceneId = oldPgm;

    // Capture new values before unlocking (avoid race condition)
    const QString newPgm = m_programSceneId;
    const QString newPvw = m_previewSceneId;

    lock.unlock();

    core::Logger::info(QStringLiteral("MixBus: swapped PVW ↔ PGM (program=%1, preview=%2)")
        .arg(newPgm, newPvw));

    emit programChanged(newPgm);
    emit previewChanged(newPvw);
    emit programPreviewSwapped();
}

Scene* MixBus::findScene(const QString& id) const {
    for (const auto& s : m_scenes) {
        if (s->id() == id) return s.get();
    }
    return nullptr;
}

QString MixBus::generateSceneName() const {
    return QStringLiteral("Scene %1").arg(s_nextSceneNum++);
}

// ── Serialization ────────────────────────────────────────────────

QJsonObject MixBus::toJson() const {
    QMutexLocker lock(&m_mutex);

    QJsonObject json;
    json[QStringLiteral("version")] = 1;
    json[QStringLiteral("programSceneId")] = m_programSceneId;
    json[QStringLiteral("previewSceneId")] = m_previewSceneId;

    QJsonArray scenesArr;
    for (const auto& scene : m_scenes) {
        scenesArr.append(scene->toJson());
    }
    json[QStringLiteral("scenes")] = scenesArr;

    // Transition config
    QJsonObject transJson;
    const auto cfg = m_transitionEngine->defaultConfig();
    transJson[QStringLiteral("type")] = static_cast<int>(cfg.type);
    transJson[QStringLiteral("durationMs")] = cfg.durationMs;
    transJson[QStringLiteral("easing")] = static_cast<int>(cfg.easing);
    json[QStringLiteral("transition")] = transJson;

    return json;
}

bool MixBus::fromJson(const QJsonObject& json) {
    if (!json.contains(QStringLiteral("scenes"))) return false;

    QMutexLocker lock(&m_mutex);

    m_scenes.clear();

    // Source lookup function
    auto sourceLookup = [this](const QString& sourceId) -> video::InputSource* {
        if (m_inputManager) return m_inputManager->source(sourceId);
        return nullptr;
    };

    const auto scenesArr = json[QStringLiteral("scenes")].toArray();
    for (const auto& val : scenesArr) {
        auto scene = std::make_unique<Scene>(QStringLiteral(""), this);
        if (scene->fromJson(val.toObject(), sourceLookup)) {
            m_scenes.push_back(std::move(scene));
        }
    }

    if (json.contains(QStringLiteral("programSceneId")))
        m_programSceneId = json[QStringLiteral("programSceneId")].toString();
    if (json.contains(QStringLiteral("previewSceneId")))
        m_previewSceneId = json[QStringLiteral("previewSceneId")].toString();

    // Transition config
    if (json.contains(QStringLiteral("transition"))) {
        const auto tj = json[QStringLiteral("transition")].toObject();
        TransitionConfig cfg;
        cfg.type = static_cast<TransitionType>(tj[QStringLiteral("type")].toInt(1));
        cfg.durationMs = tj[QStringLiteral("durationMs")].toInt(1000);
        cfg.easing = static_cast<EasingCurve>(tj[QStringLiteral("easing")].toInt(4));
        m_transitionEngine->setDefaultConfig(cfg);
    }

    // Ensure we have at least one scene
    if (m_scenes.empty()) {
        auto scene = std::make_unique<Scene>(QStringLiteral("Scene 1"), this);
        m_programSceneId = scene->id();
        m_scenes.push_back(std::move(scene));
    }

    lock.unlock();
    emit scenesChanged();
    return true;
}

} // namespace compositing
