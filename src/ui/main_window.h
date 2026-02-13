#pragma once

#include <QMainWindow>
#include <QPointer>
#include <QString>
#include <memory>

class QLabel;
class QAction;
class QSplitter;
class QStackedWidget;

namespace video {
class VideoEngine;
class InputManager;
class NDIManager;
class NDISender;
}

namespace display {
struct OutputDevice;
class DisplayManager;
class OutputWindowManager;
class OutputRouter;
class MultiViewRenderer;
}

namespace gpu {
class GPUManager;
}

namespace ai {
class AIProcessor;
}

namespace core {
class PerformanceMonitor;
class ProjectManager;
class ErrorRecoveryManager;
class UndoManager;
class MediaPool;
class DependencyManager;
class MIDIManager;
class MIDIMapping;
class MIDILedFeedback;
class HIDControllerManager;
class MacroEngine;
class TranslationManager;
}

namespace animation {
class AnimationEngine;
}

namespace compositing {
class MixBus;
class TransitionEngine;
class TransformGizmo;
class PiPPresetLibrary;
class StingerPlayer;
enum class TransitionType;
}

namespace audio {
class AudioMixer;
}

namespace recording {
class RecordingEngine;
class StreamOutput;
}

namespace effects {
class EffectChain;
}

namespace ui {

class PreviewProgramWidget;
class InputStripWidget;
class AudioMixerWidget;
class SceneManagerWidget;
class TBarWidget;
class GizmoOverlayWidget;
class VideoViewport;
class SidebarWidget;
class PerformanceBarWidget;
class InputManagerPage;
class OutputManagerPage;
class PresetPage;
class AudioManagerPage;
class VirtualConsolePage;
class LEDWallPage;
class RecordingPage;
class EffectsPage;
class AIPage;
class GPUMonitorPage;
class KeyframeTimelineWidget;
class MediaPoolWidget;
class DependencyPage;
class NDISettingsWidget;
class MIDISettingsWidget;
class ControllerSettingsWidget;
class MultiViewPage;
class MacroPage;

/**
 * @brief Main application window with vMix-inspired layout.
 *
 * Layout:
 * ┌────┬───────────────────────────────────────────────────┐
 * │    │  [Performance bar: CPU | GPU | RAM | VRAM | FPS]  │
 * │ S  ├──────────┬───────────┬────────────┬──────────────┤
 * │ I  │ PREVIEW  │TRANSITION │  PROGRAM   │    AUDIO     │
 * │ D  │ [1-8]    │ controls  │  [1-8]     │    MIXER     │
 * │ E  ├──────────┴───────────┴────────────┤              │
 * │ B  │  INPUT STRIP (scroll thumbnails)  │              │
 * │ A  ├───────────────────────────────────┴──────────────┤
 * │ R  │  Status bar                                      │
 * └────┴──────────────────────────────────────────────────┘
 *
 * Sidebar pages: Mixer | Ingressi | Uscite | Preset | Audio | Console
 * All 4 areas (Preview, Program, InputStrip, AudioMixer) are
 * independently resizable via splitters.
 */
class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    struct PerformanceSnapshot {
        int activeCompositors = 0;
        int displayCount = 0;
        int loadedAIModels = 0;
        QString primaryGPUName;
    };

    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    bool initialize();
    void shutdown();

    void setVideoEngine(std::shared_ptr<video::VideoEngine> engine);
    void setDisplayManager(std::shared_ptr<display::DisplayManager> manager);
    void setGPUManager(std::shared_ptr<gpu::GPUManager> manager);
    void setAIProcessor(std::shared_ptr<ai::AIProcessor> processor);
    void setOutputWindowManager(display::OutputWindowManager* manager);
    void setOutputRouter(display::OutputRouter* router);
    void setInputManager(std::shared_ptr<video::InputManager> manager);
    void setMixBus(compositing::MixBus* mixBus);
    void setAudioEngine(audio::AudioMixer* mixer);
    void setRecordingEngine(recording::RecordingEngine* engine);
    void setStreamOutput(recording::StreamOutput* stream);
    void setPerformanceMonitor(core::PerformanceMonitor* monitor);
    void setProjectManager(core::ProjectManager* manager);
    void setErrorRecoveryManager(core::ErrorRecoveryManager* manager);
    void setDependencyManager(core::DependencyManager* manager);
    void setNDIManager(video::NDIManager* ndiManager, video::NDISender* ndiOutput);
    void setMIDIManager(core::MIDIManager* mgr, core::MIDIMapping* mapping,
                        core::MIDILedFeedback* feedback);
    void setHIDControllerManager(core::HIDControllerManager* mgr);
    void setMultiViewRenderer(display::MultiViewRenderer* renderer);
    void setMacroEngine(core::MacroEngine* engine);
    void setTranslationManager(core::TranslationManager* mgr);

    void presentPerformanceSnapshot(const PerformanceSnapshot& snapshot);

public slots:
    void handleEmergencyStop();

signals:
    void configurationChanged();

private slots:
    // Menu / toolbar actions
    void openProject();
    void saveProject();
    void saveProjectAs();
    void showAboutDialog();
    void showPreferences();

    // Input management
    void onAddInput();
    void onInputSelected(const QString& inputId);
    void onInputActivated(const QString& inputId);

    // Transitions
    void onCut();
    void onAuto();
    void onTransitionTypeSelected(int type);

    // Playback
    void onPlayPause();
    void onStop();
    void onPlaybackPositionChanged(double seconds);
    void onPlaybackFinished();
    void onFpsUpdated(double fps);

    // Sidebar navigation
    void onSidebarPageChanged(int index);

    // Display management
    void onOutputsChanged();

protected:
    /// Intercept WM_QUERYENDSESSION to block forced Windows restarts/shutdowns.
    bool nativeEvent(const QByteArray& eventType, void* message, qintptr* result) override;

    /// Accept file drops from the OS.
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

    /// Track PGM monitor resize to reposition gizmo overlay.
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void createActions();
    void createMenus();
    void createToolBars();
    void createCentralLayout();
    void createStatusBar();
    void applyTheme();

    /// Wire signal/slot connections that depend on UI widgets created by
    /// createCentralLayout().  Called at the end of initialize() to fix
    /// the ordering gap: setInputManager() / setMixBus() are invoked
    /// before initialize(), so their widget-dependent code silently skips.
    void connectDeferredSignals();

    /// Re-translates every widget label, tooltip, and menu item when the
    /// active language changes at runtime.
    void retranslateUi();

    QWidget* buildMixerPage();
    QWidget* buildTransitionPanel(QWidget* parent);
    void     buildSidebarPages();

    void refreshStatusLabels(const PerformanceSnapshot& snapshot);
    void updatePlaybackControls();
    void refreshOutputsFromManager();
    void sendToPreview(const QString& inputId);
    void sendToProgram(const QString& inputId);
    void rebuildRecentFilesMenu();

    // ── Layout persistence ────────────────────────────────────────
    void saveLayout(const QString& name);
    void restoreLayout(const QString& name);
    void deleteLayout(const QString& name);
    QStringList savedLayoutNames() const;

    // ── Engine references ────────────────────────────────────────
    std::shared_ptr<video::VideoEngine> m_videoEngine;
    std::shared_ptr<video::InputManager> m_inputManager;
    std::shared_ptr<display::DisplayManager> m_displayManager;
    std::shared_ptr<gpu::GPUManager> m_gpuManager;
    std::shared_ptr<ai::AIProcessor> m_aiProcessor;
    display::OutputWindowManager* m_outputWindowMgr = nullptr;
    display::OutputRouter* m_outputRouter = nullptr;
    compositing::MixBus* m_mixBus = nullptr;
    audio::AudioMixer* m_audioEngine = nullptr;
    recording::RecordingEngine* m_recordingEngine = nullptr;
    recording::StreamOutput* m_streamOutput = nullptr;

    // ── Sidebar + pages ──────────────────────────────────────────
    QPointer<SidebarWidget>    m_sidebar;
    QPointer<QStackedWidget>   m_pageStack;

    // ── Mixer page widgets ───────────────────────────────────────
    QPointer<PerformanceBarWidget> m_perfBar;
    QPointer<PreviewProgramWidget> m_previewProgram;
    QPointer<InputStripWidget>     m_inputStrip;
    QPointer<AudioMixerWidget>     m_audioMixer;
    QPointer<SceneManagerWidget>   m_sceneManager;
    QPointer<TBarWidget>           m_tbar;
    QPointer<GizmoOverlayWidget>   m_gizmoOverlay;

    // ── Compositing helpers ───────────────────────────────────────
    std::unique_ptr<compositing::TransformGizmo>    m_transformGizmo;
    std::unique_ptr<compositing::PiPPresetLibrary>  m_pipLibrary;

    // ── Undo / Redo ──────────────────────────────────────────────
    std::unique_ptr<core::UndoManager>              m_undoManager;

    // ── Animation ────────────────────────────────────────────────
    std::unique_ptr<animation::AnimationEngine>     m_animationEngine;
    QPointer<KeyframeTimelineWidget>                m_keyframeTimeline;

    // ── Media Pool & Stinger ─────────────────────────────────────
    std::unique_ptr<core::MediaPool>                m_mediaPool;
    std::unique_ptr<compositing::StingerPlayer>     m_stingerPlayer;
    QPointer<MediaPoolWidget>                       m_mediaPoolWidget;

    // ── Sub-page pointers ────────────────────────────────────────
    QPointer<InputManagerPage>     m_inputManagerPage;
    QPointer<OutputManagerPage>    m_outputManagerPage;
    QPointer<PresetPage>           m_presetPage;
    QPointer<AudioManagerPage>     m_audioManagerPage;
    QPointer<VirtualConsolePage>   m_consolePage;
    QPointer<LEDWallPage>          m_ledWallPage;
    QPointer<RecordingPage>        m_recordingPage;
    QPointer<EffectsPage>          m_effectsPage;
    QPointer<AIPage>               m_aiPage;
    QPointer<GPUMonitorPage>       m_gpuMonitorPage;
    QPointer<DependencyPage>       m_dependencyPage;
    QPointer<NDISettingsWidget>     m_ndiSettingsWidget;
    QPointer<MIDISettingsWidget>     m_midiSettingsWidget;
    QPointer<ControllerSettingsWidget> m_controllerSettingsWidget;
    QPointer<MultiViewPage>             m_multiViewPage;
    QPointer<MacroPage>                  m_macroPage;

    // ── Status bar labels ────────────────────────────────────────
    QPointer<QLabel> m_gpuStatusLabel;
    QPointer<QLabel> m_displayStatusLabel;
    QPointer<QLabel> m_fpsLabel;
    QPointer<QLabel> m_sourceCountLabel;

    // ── Toolbar actions ──────────────────────────────────────────
    QPointer<QAction> m_playPauseAction;
    QPointer<QAction> m_stopAction;
    QPointer<QAction> m_undoAction;
    QPointer<QAction> m_redoAction;

    // ── State ────────────────────────────────────────────────────
    PerformanceSnapshot m_lastSnapshot;
    QString m_previewInputId;
    QString m_programInputId;
    bool m_isPlaying = false;
    int m_nextInputNumber = 1;

    // ── Manager references ───────────────────────────────────────
    core::ProjectManager* m_projectManager = nullptr;
    core::ErrorRecoveryManager* m_errorRecovery = nullptr;

    // ── Recent files menu ────────────────────────────────────────
    QPointer<QMenu> m_recentFilesMenu;

    // ── Translation ──────────────────────────────────────────────
    core::TranslationManager* m_translationManager = nullptr;
};

} // namespace ui