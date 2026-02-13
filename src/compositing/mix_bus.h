#pragma once

#include <QObject>
#include <QString>
#include <QTimer>
#include <QMutex>
#include <QJsonObject>

#include <memory>
#include <vector>
#include <atomic>

namespace video { class InputSource; class InputManager; }
namespace display { class OutputWindowManager; }

namespace compositing {

class Scene;
class Layer;
class Compositor;
class TransitionEngine;
struct CompositeFrame;
struct TransitionConfig;
enum class TransitionType;

/**
 * @brief Central orchestrator for scenes, compositing, and transitions.
 *
 * The MixBus is the "brain" of the compositing pipeline:
 * - Manages a collection of Scenes (like vMix's Input list)
 * - Maintains the Preview/Program assignment (which Scene is on each bus)
 * - Drives the Compositor each render tick to produce the Program output
 * - Manages transitions between Preview ↔ Program via TransitionEngine
 * - Delivers the composited frame to OutputWindowManager
 *
 * Architecture:
 *
 *   [Scene A]──┐                    ┌──[FullscreenOutput 1]
 *   [Scene B]──┤ ─→ MixBus ─→ Compositor ─→ OutputWindowManager ─→ [FullscreenOutput 2]
 *   [Scene C]──┘      │                                     └──[FullscreenOutput N]
 *                      │
 *               TransitionEngine
 *                 (PVW ↔ PGM)
 *
 * Tick loop (driven by QTimer):
 *   1. Composite the Program scene → programFrame
 *   2. If transition active: composite Preview scene → previewFrame
 *      → blend(programFrame, previewFrame, progress) → output
 *   3. Deliver output to OutputWindowManager
 *   4. If transition completes: swap PVW ↔ PGM
 */
class MixBus : public QObject {
    Q_OBJECT

public:
    explicit MixBus(QObject* parent = nullptr);
    ~MixBus() override;

    /// Initialize the mix bus with required dependencies.
    /// @param inputManager   for source lookup when deserializing scenes
    /// @param outputManager  for delivering composited frames to outputs
    bool initialize(video::InputManager* inputManager,
                    display::OutputWindowManager* outputManager);

    void shutdown();

    [[nodiscard]] bool isInitialized() const noexcept { return m_initialized; }

    // ── Scene management ─────────────────────────────────────────

    /// Create a new empty scene. Returns the scene pointer (owned by MixBus).
    Scene* createScene(const QString& name = {});

    /// Remove a scene by ID. Cannot remove the last scene.
    bool removeScene(const QString& sceneId);

    /// Get scene by ID.
    [[nodiscard]] Scene* scene(const QString& sceneId) const;

    /// Get scene by index.
    [[nodiscard]] Scene* sceneAt(int index) const;

    /// Get all scenes.
    [[nodiscard]] std::vector<Scene*> scenes() const;

    /// Number of scenes.
    [[nodiscard]] int sceneCount() const;

    // ── Preview / Program ────────────────────────────────────────

    /// Set which scene is on Program (on-air).
    void setProgramScene(const QString& sceneId);
    [[nodiscard]] Scene* programScene() const;
    [[nodiscard]] QString programSceneId() const;

    /// Set which scene is on Preview (next).
    void setPreviewScene(const QString& sceneId);
    [[nodiscard]] Scene* previewScene() const;
    [[nodiscard]] QString previewSceneId() const;

    // ── Layer shortcuts (operate on the current Program scene) ───

    /// Add a layer from an InputSource to the current Program scene.
    Layer* addLayerToProgram(const QString& sourceId, video::InputSource* source);

    /// Add a layer from an InputSource to the current Preview scene.
    Layer* addLayerToPreview(const QString& sourceId, video::InputSource* source);

    // ── Upstream / Downstream Keyers ─────────────────────────────
    // Keyer layers persist across scene changes:
    //   USK — overlaid on Program BEFORE transition blending
    //   DSK — overlaid on final output AFTER transition blending

    /// Add an Upstream Keyer layer. Returns the layer pointer (owned by MixBus).
    Layer* addUSKLayer(const QString& sourceId, video::InputSource* source);

    /// Add a Downstream Keyer layer. Returns the layer pointer (owned by MixBus).
    Layer* addDSKLayer(const QString& sourceId, video::InputSource* source);

    /// Remove a USK layer by ID. Returns true if found and removed.
    bool removeUSKLayer(const QString& layerId);

    /// Remove a DSK layer by ID. Returns true if found and removed.
    bool removeDSKLayer(const QString& layerId);

    /// Get all USK layers (bottom-to-top z-order).
    [[nodiscard]] std::vector<Layer*> uskLayers() const;

    /// Get all DSK layers (bottom-to-top z-order).
    [[nodiscard]] std::vector<Layer*> dskLayers() const;

    // ── Transitions ──────────────────────────────────────────────

    /// Access the transition engine (for config, T-bar, etc.)
    [[nodiscard]] TransitionEngine* transitionEngine() const { return m_transitionEngine.get(); }

    /// Trigger an auto-transition from Preview to Program.
    void autoTransition();

    /// Trigger with custom config.
    void autoTransition(const TransitionConfig& config);

    /// Instant cut (swap Preview ↔ Program immediately).
    void cut();

    /// Whether a transition is currently active.
    [[nodiscard]] bool isTransitionActive() const;

    // ── Compositor access ────────────────────────────────────────

    [[nodiscard]] Compositor* compositor() const { return m_compositor.get(); }

    /// Set the output resolution for compositing.
    void setOutputSize(int width, int height);

    // ── Render control ───────────────────────────────────────────

    /// Start the render loop at the given refresh rate (Hz).
    void startRenderLoop(int fps = 60);

    /// Stop the render loop.
    void stopRenderLoop();

    /// Whether the render loop is running.
    [[nodiscard]] bool isRenderLoopRunning() const;

    /// Force a single render tick (useful for thumbnails/preview).
    void renderOnce();

    // ── Serialization ────────────────────────────────────────────

    /// Save all scenes and PVW/PGM state to JSON.
    [[nodiscard]] QJsonObject toJson() const;

    /// Restore from JSON. Requires InputManager for source lookup.
    bool fromJson(const QJsonObject& json);

signals:
    /// Emitted when the program output frame is ready.
    void programFrameReady(uint32_t textureId, int width, int height);

    /// Emitted when a preview frame is ready (for preview monitor).
    void previewFrameReady(uint32_t textureId, int width, int height);

    /// Emitted when scenes list changes (add/remove).
    void scenesChanged();

    /// Emitted when PVW/PGM assignment changes.
    void programChanged(const QString& sceneId);
    void previewChanged(const QString& sceneId);

    /// Emitted when PVW ↔ PGM swap occurs (after transition completes).
    void programPreviewSwapped();

    /// Emitted per render tick with metrics.
    void renderMetrics(double composeTimeMs, int64_t totalFrames);

    /// Emitted when USK/DSK layer list changes.
    void uskLayersChanged();
    void dskLayersChanged();

private slots:
    void onRenderTick();
    void onTransitionCompleted();

private:
    void swapPreviewProgram();
    Scene* findScene(const QString& id) const;
    QString generateSceneName() const;

    // Dependencies (not owned)
    video::InputManager*                      m_inputManager = nullptr;
    display::OutputWindowManager*             m_outputManager = nullptr;

    // Owned subsystems
    std::unique_ptr<Compositor>               m_compositor;
    std::unique_ptr<TransitionEngine>         m_transitionEngine;

    // Scenes
    std::vector<std::unique_ptr<Scene>>       m_scenes;
    QString                                   m_programSceneId;
    QString                                   m_previewSceneId;

    // Upstream / Downstream Keyer layers (persist across scene changes)
    std::vector<std::unique_ptr<Layer>>       m_uskLayers;
    std::vector<std::unique_ptr<Layer>>       m_dskLayers;

    // Render loop
    std::unique_ptr<QTimer>                   m_renderTimer;

    // State
    bool                                      m_initialized = false;
    mutable QMutex                            m_mutex;

    static inline std::atomic<int>             s_nextSceneNum{1};
};

} // namespace compositing
