#include "ui/main_window.h"
#include "ui/theme.h"
#include "ui/preferences_dialog.h"
#include "ui/preview_program_widget.h"
#include "ui/input_strip_widget.h"
#include "ui/audio_mixer_widget.h"
#include "ui/video_viewport.h"
#include "ui/sidebar_widget.h"
#include "ui/performance_bar_widget.h"
#include "ui/pages/input_manager_page.h"
#include "ui/pages/output_manager_page.h"
#include "ui/pages/preset_page.h"
#include "ui/pages/audio_manager_page.h"
#include "ui/pages/virtual_console_page.h"
#include "ui/pages/led_wall_page.h"
#include "ui/pages/recording_page.h"
#include "ui/pages/effects_page.h"
#include "ui/pages/ai_page.h"
#include "ui/pages/gpu_monitor_page.h"
#include "ui/pages/dependency_page.h"
#include "ui/pages/ndi_settings_widget.h"
#include "ui/pages/midi_settings_widget.h"
#include "ui/pages/controller_settings_widget.h"
#include "ui/pages/multi_view_page.h"
#include "ui/pages/macro_page.h"
#include "recording/recording_engine.h"
#include "recording/stream_output.h"
#include "compositing/compositor.h"

#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QColor>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QKeySequence>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QSet>
#include <QSettings>
#include <QSlider>
#include <QSplitter>
#include <QStackedWidget>
#include <QStatusBar>
#include <QToolBar>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>

#include "ai/ai_processor.h"
#include "core/logger.h"
#include "core/performance_monitor.h"
#include "core/project_manager.h"
#include "core/error_recovery_manager.h"
#include "display/display_manager.h"
#include "display/output_window_manager.h"
#include "display/output_router.h"
#include "display/multi_view_renderer.h"
#include "core/macro_engine.h"
#include "gpu/gpu_manager.h"
#include "video/video_engine.h"
#include "video/video_decoder.h"
#include "video/input_manager.h"
#include "video/input_source.h"
#include "compositing/mix_bus.h"
#include "compositing/scene.h"
#include "compositing/transition.h"
#include "ui/scene_manager_widget.h"
#include "ui/tbar_widget.h"
#include "ui/gizmo_overlay_widget.h"
#include "compositing/transform_gizmo.h"
#include "compositing/pip_presets.h"
#include "core/undo_manager.h"
#include "core/translation_manager.h"
#include "animation/keyframe_animation.h"
#include "ui/keyframe_timeline_widget.h"
#include "core/media_pool.h"
#include "ui/media_pool_widget.h"
#include "compositing/stinger_player.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace ui {

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent) {
    setWindowTitle(QStringLiteral("LEDWall Pro Mixer"));
    resize(1600, 950);
    setMinimumSize(1024, 700);
}

MainWindow::~MainWindow() = default;

bool MainWindow::initialize() {
    setAcceptDrops(true);  // Enable drag & drop from OS

    // Create compositing helpers before UI so widgets can reference them
    m_transformGizmo = std::make_unique<compositing::TransformGizmo>(this);
    m_pipLibrary     = std::make_unique<compositing::PiPPresetLibrary>();

    // Undo / Redo system
    m_undoManager = std::make_unique<core::UndoManager>(this);

    // Animation engine
    m_animationEngine = std::make_unique<animation::AnimationEngine>(this);

    // Media pool (centralized media library)
    m_mediaPool = std::make_unique<core::MediaPool>(this);

    // Stinger player (video overlay for stinger transitions)
    m_stingerPlayer = std::make_unique<compositing::StingerPlayer>(this);

    applyTheme();
    createActions();
    createMenus();
    createToolBars();
    createCentralLayout();
    createStatusBar();

    // Now that all widgets exist, establish the signal/slot connections
    // that setInputManager() / setMixBus() could not make (they ran
    // before initialize(), so every widget pointer was still nullptr).
    connectDeferredSignals();

    // Restore last layout if available
    restoreLayout(QStringLiteral("__last__"));

    return true;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Deferred signal/slot connections
//
//  setInputManager() and setMixBus() are called from Application *before*
//  initialize(), so m_inputStrip, m_inputManagerPage, m_effectsPage,
//  m_sceneManager, m_tbar, m_gizmoOverlay, and m_undoManager are all
//  nullptr at that point.  The null-guarded blocks in those setters
//  silently skip, leaving the UI disconnected from the engines.
//
//  This method is called at the end of initialize() — after
//  createCentralLayout() has built every widget — to establish the
//  connections that were missed.
// ═══════════════════════════════════════════════════════════════════════════════

void MainWindow::connectDeferredSignals() {
    // ── InputManager → InputStrip (add/remove source) ────────────
    if (m_inputManager && m_inputStrip) {
        connect(m_inputManager.get(), &video::InputManager::sourceAdded,
                this, [this](const QString& id, const QString& name) {
                    if (!m_inputStrip || !m_inputManager) return;
                    auto* src = m_inputManager->source(id);
                    if (!src) return;

                    InputInfo info;
                    info.id = id;
                    info.name = name;
                    info.number = m_nextInputNumber++;

                    switch (src->type()) {
                        case video::InputSourceType::VideoFile:     info.type = InputInfo::VideoFile; break;
                        case video::InputSourceType::CaptureDevice: info.type = InputInfo::CaptureDevice; break;
                        case video::InputSourceType::Image:         info.type = InputInfo::Image; break;
                        case video::InputSourceType::AudioFile:     info.type = InputInfo::AudioFile; break;
                        case video::InputSourceType::PDF:           info.type = InputInfo::PDF; break;
                        case video::InputSourceType::TestPattern:   info.type = InputInfo::TestPattern; break;
                        case video::InputSourceType::Color:         info.type = InputInfo::Color; break;
                        case video::InputSourceType::NDI:           info.type = InputInfo::NDI; break;
                    }

                    m_inputStrip->addInput(info);
                });

        connect(m_inputManager.get(), &video::InputManager::sourceRemoved,
                this, [this](const QString& id) {
                    if (m_inputStrip) m_inputStrip->removeInput(id);
                });
    }

    // ── InputManager → InputManagerPage (page & action wiring) ───
    if (m_inputManager && m_inputManagerPage) {
        m_inputManagerPage->setInputManager(m_inputManager.get());

        connect(m_inputManagerPage, &InputManagerPage::addCaptureRequested,
                this, [this](const QString& deviceName) {
                    if (!m_inputManager) return;
                    QString id = m_inputManager->addCaptureSource(deviceName);
                    if (id.isEmpty()) {
                        core::Logger::warn(
                            QStringLiteral("Failed to add capture source: '%1'").arg(deviceName));
                    }
                });
        connect(m_inputManagerPage, &InputManagerPage::removeInputRequested,
                this, [this](const QString& id) {
                    if (m_inputManager) m_inputManager->removeSource(id);
                });

        connect(m_inputManagerPage, &InputManagerPage::addColorRequested,
                this, [this](const QColor& color) {
                    if (!m_inputManager) return;
                    QString id = m_inputManager->addColorSource(color);
                    if (id.isEmpty()) {
                        core::Logger::warn(QStringLiteral("Failed to add color source"));
                    }
                });

        connect(m_inputManagerPage, &InputManagerPage::addTestPatternRequested,
                this, [this](int patternIndex) {
                    if (!m_inputManager) return;
                    QString id = m_inputManager->addTestPatternSource(patternIndex);
                    if (id.isEmpty()) {
                        core::Logger::warn(QStringLiteral("Failed to add test pattern source"));
                    }
                });
    }

    // ── MixBus → UI widgets (undo, effects, scenes, transition) ─
    if (m_mixBus) {
        if (m_undoManager)
            m_undoManager->setMixBus(m_mixBus);
        if (m_effectsPage)
            m_effectsPage->setMixBus(m_mixBus);
        if (m_sceneManager)
            m_sceneManager->setMixBus(m_mixBus);
        if (m_tbar && m_mixBus->transitionEngine())
            m_tbar->setTransitionEngine(m_mixBus->transitionEngine());
        if (m_gizmoOverlay)
            m_gizmoOverlay->setMixBus(m_mixBus);
    }
}

void MainWindow::shutdown() {
    // Save current layout for next launch
    saveLayout(QStringLiteral("__last__"));

    // Stop any playback on preview/program viewports
    if (m_previewProgram) {
        if (auto* mon = m_previewProgram->previewMonitor()) {
            if (auto* vp = mon->viewport())
                vp->stopPlayback();
        }
        if (auto* mon = m_previewProgram->programMonitor()) {
            if (auto* vp = mon->viewport())
                vp->stopPlayback();
        }
    }
}

void MainWindow::applyTheme() {
    qApp->setStyleSheet(Theme::globalStylesheet());
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Engine setters
// ═══════════════════════════════════════════════════════════════════════════════

void MainWindow::setVideoEngine(std::shared_ptr<video::VideoEngine> engine) {
    m_videoEngine = std::move(engine);
}

void MainWindow::setDisplayManager(std::shared_ptr<display::DisplayManager> manager) {
    m_displayManager = std::move(manager);
    // Outputs are pushed in refreshOutputsFromManager(), called after
    // initialize() ensures the monitors exist.
}

void MainWindow::setGPUManager(std::shared_ptr<gpu::GPUManager> manager) {
    m_gpuManager = std::move(manager);
}

void MainWindow::setAIProcessor(std::shared_ptr<ai::AIProcessor> processor) {
    m_aiProcessor = std::move(processor);

    if (m_aiPage && m_aiProcessor) {
        m_aiPage->setAIProcessor(m_aiProcessor);
    }
}

void MainWindow::setOutputWindowManager(display::OutputWindowManager* manager) {
    m_outputWindowMgr = manager;

    // Wire up to the OutputManagerPage
    if (m_outputManagerPage && manager) {
        m_outputManagerPage->setOutputWindowManager(manager);
    }

    // Wire up MonitorWidgets for duplicate detection
    if (m_previewProgram && manager) {
        m_previewProgram->previewMonitor()->setOutputWindowManager(manager);
        m_previewProgram->programMonitor()->setOutputWindowManager(manager);
    }
}

void MainWindow::setOutputRouter(display::OutputRouter* router) {
    m_outputRouter = router;

    // Wire up to the LEDWallPage
    if (m_ledWallPage && router) {
        m_ledWallPage->setOutputRouter(router);
    }
}

void MainWindow::setInputManager(std::shared_ptr<video::InputManager> manager) {
    m_inputManager = std::move(manager);

    // Wire up to the InputManagerPage
    if (m_inputManagerPage && m_inputManager) {
        m_inputManagerPage->setInputManager(m_inputManager.get());

        // Connect InputManagerPage signals to MainWindow handlers
        connect(m_inputManagerPage, &InputManagerPage::addFileRequested,
                this, &MainWindow::onAddInput);
        connect(m_inputManagerPage, &InputManagerPage::addCaptureRequested,
                this, [this](const QString& deviceName) {
                    if (!m_inputManager) return;
                    QString id = m_inputManager->addCaptureSource(deviceName);
                    if (id.isEmpty()) {
                        core::Logger::warn(
                            QStringLiteral("Failed to add capture source: '%1'").arg(deviceName));
                    }
                });
        connect(m_inputManagerPage, &InputManagerPage::removeInputRequested,
                this, [this](const QString& id) {
                    if (m_inputManager) m_inputManager->removeSource(id);
                });

        // Color source
        connect(m_inputManagerPage, &InputManagerPage::addColorRequested,
                this, [this](const QColor& color) {
                    if (!m_inputManager) return;
                    QString id = m_inputManager->addColorSource(color);
                    if (id.isEmpty()) {
                        core::Logger::warn(QStringLiteral("Failed to add color source"));
                    }
                });

        // Test pattern source
        connect(m_inputManagerPage, &InputManagerPage::addTestPatternRequested,
                this, [this](int patternIndex) {
                    if (!m_inputManager) return;
                    QString id = m_inputManager->addTestPatternSource(patternIndex);
                    if (id.isEmpty()) {
                        core::Logger::warn(QStringLiteral("Failed to add test pattern source"));
                    }
                });
    }

    // Update input strip when sources change
    if (m_inputManager && m_inputStrip) {
        connect(m_inputManager.get(), &video::InputManager::sourceAdded,
                this, [this](const QString& id, const QString& name) {
                    if (!m_inputStrip || !m_inputManager) return;
                    auto* src = m_inputManager->source(id);
                    if (!src) return;

                    InputInfo info;
                    info.id = id;
                    info.name = name;
                    info.number = m_nextInputNumber++;

                    // Map InputSourceType to InputInfo::Type
                    switch (src->type()) {
                        case video::InputSourceType::VideoFile:     info.type = InputInfo::VideoFile; break;
                        case video::InputSourceType::CaptureDevice: info.type = InputInfo::CaptureDevice; break;
                        case video::InputSourceType::Image:         info.type = InputInfo::Image; break;
                        case video::InputSourceType::AudioFile:     info.type = InputInfo::AudioFile; break;
                        case video::InputSourceType::PDF:           info.type = InputInfo::PDF; break;
                        case video::InputSourceType::TestPattern:   info.type = InputInfo::TestPattern; break;
                        case video::InputSourceType::Color:         info.type = InputInfo::Color; break;
                        case video::InputSourceType::NDI:           info.type = InputInfo::NDI; break;
                    }

                    m_inputStrip->addInput(info);
                });

        connect(m_inputManager.get(), &video::InputManager::sourceRemoved,
                this, [this](const QString& id) {
                    if (m_inputStrip) m_inputStrip->removeInput(id);
                });
    }
}

void MainWindow::setMixBus(compositing::MixBus* mixBus) {
    m_mixBus = mixBus;
    if (m_undoManager && mixBus) {
        m_undoManager->setMixBus(mixBus);
    }
    if (m_effectsPage && mixBus) {
        m_effectsPage->setMixBus(mixBus);
    }
    if (m_sceneManager && mixBus) {
        m_sceneManager->setMixBus(mixBus);
    }
    if (m_tbar && mixBus) {
        m_tbar->setTransitionEngine(mixBus->transitionEngine());
    }
    if (m_gizmoOverlay && mixBus) {
        m_gizmoOverlay->setMixBus(mixBus);
    }
}

void MainWindow::setAudioEngine(audio::AudioMixer* mixer) {
    m_audioEngine = mixer;
}

void MainWindow::setRecordingEngine(recording::RecordingEngine* engine) {
    m_recordingEngine = engine;
    if (m_recordingPage && engine) {
        m_recordingPage->setRecordingEngine(engine);
    }
}

void MainWindow::setStreamOutput(recording::StreamOutput* stream) {
    m_streamOutput = stream;
    if (m_recordingPage && stream) {
        m_recordingPage->setStreamOutput(stream);
    }
}

void MainWindow::setPerformanceMonitor(core::PerformanceMonitor* monitor) {
    if (m_gpuMonitorPage && monitor) {
        m_gpuMonitorPage->setPerformanceMonitor(monitor);
    }
}

void MainWindow::setProjectManager(core::ProjectManager* manager) {
    m_projectManager = manager;
    if (manager) {
        connect(manager, &core::ProjectManager::recentFilesChanged,
                this, &MainWindow::rebuildRecentFilesMenu);
        connect(manager, &core::ProjectManager::modifiedChanged,
                this, [this](bool modified) {
                    QString title = QStringLiteral("LEDWall Pro Mixer");
                    if (m_projectManager) {
                        title += QStringLiteral(" — %1").arg(m_projectManager->projectName());
                    }
                    if (modified) title += QStringLiteral(" *");
                    setWindowTitle(title);
                });
        rebuildRecentFilesMenu();
    }
}

void MainWindow::setErrorRecoveryManager(core::ErrorRecoveryManager* manager) {
    m_errorRecovery = manager;
}

void MainWindow::setDependencyManager(core::DependencyManager* manager) {
    if (m_dependencyPage && manager) {
        m_dependencyPage->setDependencyManager(manager);
    }
}

void MainWindow::setNDIManager(video::NDIManager* ndiManager, video::NDISender* ndiOutput) {
    if (m_ndiSettingsWidget) {
        m_ndiSettingsWidget->setNDIManager(ndiManager);
        m_ndiSettingsWidget->setNDIOutput(ndiOutput);

        // Wire "Add NDI Source" from the settings widget to InputManager
        if (m_inputManager) {
            connect(m_ndiSettingsWidget, &NDISettingsWidget::addNDISourceRequested,
                    this, [this](const QString& name, const QString& url) {
                        if (m_inputManager) {
                            m_inputManager->addNDISource(name, url);
                        }
                    });
        }
    }
}

void MainWindow::setMIDIManager(core::MIDIManager* mgr, core::MIDIMapping* mapping,
                                core::MIDILedFeedback* feedback) {
    if (m_midiSettingsWidget) {
        m_midiSettingsWidget->setMIDIManager(mgr);
        m_midiSettingsWidget->setMIDIMapping(mapping);
        m_midiSettingsWidget->setMIDILedFeedback(feedback);
    }
}

void MainWindow::setHIDControllerManager(core::HIDControllerManager* mgr) {
    if (m_controllerSettingsWidget) {
        m_controllerSettingsWidget->setHIDControllerManager(mgr);
    }
}

void MainWindow::setMultiViewRenderer(display::MultiViewRenderer* renderer) {
    if (m_multiViewPage) {
        m_multiViewPage->setMultiViewRenderer(renderer);
    }
}

void MainWindow::setMacroEngine(core::MacroEngine* engine) {
    if (m_macroPage) {
        m_macroPage->setMacroEngine(engine);
    }
}

void MainWindow::setTranslationManager(core::TranslationManager* mgr) {
    m_translationManager = mgr;
    if (mgr) {
        connect(mgr, &core::TranslationManager::languageChanged,
                this, [this](core::Language) { retranslateUi(); });
    }
}

void MainWindow::showPreferences() {
    PreferencesDialog dlg(m_translationManager, this);
    dlg.exec();
}

void MainWindow::retranslateUi() {
    // Rebuild menus and toolbars from scratch (simplest correct approach
    // since they use tr() which now returns the new language strings).
    menuBar()->clear();
    createMenus();

    // Remove existing toolbars and recreate
    const auto toolBars = findChildren<QToolBar*>();
    for (auto* tb : toolBars) {
        removeToolBar(tb);
        tb->deleteLater();
    }
    createToolBars();

    // Sidebar page labels — clear old buttons then rebuild
    if (m_sidebar) {
        const int prevPage = m_sidebar->currentPage();
        m_sidebar->clearPages();
        buildSidebarPages();
        m_sidebar->setCurrentPage(prevPage);
    }

    // Status bar labels
    if (m_gpuStatusLabel)       m_gpuStatusLabel->setText(tr("GPU: —"));
    if (m_displayStatusLabel)   m_displayStatusLabel->setText(tr("Displays: 0"));
    if (m_fpsLabel)             m_fpsLabel->setText(tr("FPS: —"));
    if (m_sourceCountLabel)     m_sourceCountLabel->setText(tr("Inputs: 0"));

    // Preview/Program monitor labels
    if (m_previewProgram) {
        m_previewProgram->previewMonitor()->setDisplayName(tr("Preview"));
        m_previewProgram->programMonitor()->setDisplayName(tr("Program"));
    }

    // Re-apply status bar from last snapshot
    refreshStatusLabels(m_lastSnapshot);
    updatePlaybackControls();

    core::Logger::info(QStringLiteral("UI retranslated to %1")
        .arg(m_translationManager ? m_translationManager->currentLanguageCode()
                                  : QStringLiteral("?")));
}

void MainWindow::presentPerformanceSnapshot(const PerformanceSnapshot& snapshot) {
    m_lastSnapshot = snapshot;
    refreshStatusLabels(snapshot);
}

void MainWindow::handleEmergencyStop() {
    if (m_previewProgram) {
        if (auto* vp = m_previewProgram->previewMonitor()->viewport())
            vp->stopPlayback();
        if (auto* vp = m_previewProgram->programMonitor()->viewport())
            vp->stopPlayback();
    }
    m_isPlaying = false;
    updatePlaybackControls();

    QMessageBox::critical(this,
        tr("Emergency Stop"),
        tr("The system has requested an emergency stop."));
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Menu / toolbar actions
// ═══════════════════════════════════════════════════════════════════════════════

void MainWindow::openProject() {
    if (!m_projectManager) {
        QMessageBox::information(this, tr("Open Project"),
            tr("Project loading is not yet available."));
        return;
    }

    // Prompt to save unsaved changes
    if (m_projectManager->isModified()) {
        auto btn = QMessageBox::question(this, tr("Unsaved Changes"),
            tr("The current project has unsaved changes.\nSave before opening?"),
            QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
            QMessageBox::Save);
        if (btn == QMessageBox::Cancel) return;
        if (btn == QMessageBox::Save) saveProject();
    }

    QString path = QFileDialog::getOpenFileName(
        this, tr("Open Project"), QString(),
        tr("LEDWall Projects (*.lpm);;All files (*)"));
    if (!path.isEmpty()) {
        m_projectManager->openProject(path);
    }
}

void MainWindow::saveProject() {
    if (m_projectManager) {
        if (m_projectManager->currentProjectPath().isEmpty()) {
            saveProjectAs();
        } else {
            m_projectManager->saveProject();
        }
    } else {
        QMessageBox::information(this, tr("Save Project"),
            tr("Project saving is not yet available."));
    }
}

void MainWindow::saveProjectAs() {
    if (!m_projectManager) return;
    QString path = QFileDialog::getSaveFileName(
        this, tr("Save Project As..."), QString(),
        tr("LEDWall Projects (*.lpm);;All files (*)"));
    if (!path.isEmpty()) {
        if (!path.endsWith(".lpm", Qt::CaseInsensitive))
            path += ".lpm";
        m_projectManager->saveProjectAs(path);
    }
}

void MainWindow::showAboutDialog() {
    QMessageBox::about(this,
        tr("LEDWall Pro Mixer"),
        tr("LEDWall Pro Mixer v3.0.0\n\n"
           "Professional video mixing software\n"
           "for LED walls and custom outputs.\n\n"
           "Qt 6.6 + OpenGL 3.3 + FFmpeg 8.0"));
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Input management
// ═══════════════════════════════════════════════════════════════════════════════

void MainWindow::onAddInput() {
    const QString filter = tr(
        "All media (*.mp4 *.avi *.mkv *.mov *.wmv *.flv *.webm *.ts *.m2ts "
        "*.mxf *.mpg *.mpeg *.vob *.dv *.3gp *.asf *.rm *.rmvb *.f4v *.m4v *.ogv "
        "*.divx *.y4m *.hevc *.h264 *.h265 "
        "*.jpg *.jpeg *.png *.bmp *.gif *.tiff *.tif *.webp *.tga *.ico *.svg "
        "*.svgz *.pbm *.pgm *.ppm *.xbm *.xpm *.exr *.hdr "
        "*.mp3 *.wav *.aac *.flac *.ogg *.opus *.wma *.aiff *.aif *.m4a "
        "*.alac *.ape *.ac3 *.dts *.wv *.mka *.oga *.pcm "
        "*.pdf);;"
        "Video (*.mp4 *.avi *.mkv *.mov *.wmv *.flv *.webm *.ts *.m2ts "
        "*.mxf *.mpg *.mpeg *.vob *.dv *.3gp *.asf *.rm *.rmvb *.f4v "
        "*.m4v *.ogv *.divx *.y4m *.hevc *.h264 *.h265);;"
        "Images (*.jpg *.jpeg *.png *.bmp *.gif *.tiff *.tif *.webp *.tga "
        "*.ico *.svg *.svgz *.pbm *.pgm *.ppm *.xbm *.xpm *.exr *.hdr);;"
        "Audio (*.mp3 *.wav *.aac *.flac *.ogg *.opus *.wma *.aiff *.aif "
        "*.m4a *.alac *.ape *.ac3 *.dts *.wv *.mka *.oga *.pcm);;"
        "PDF (*.pdf);;"
        "All files (*)");

    const QStringList files = QFileDialog::getOpenFileNames(
        this, tr("Add Input"), QString(), filter);

    // Image extensions set
    static const QSet<QString> imageExts = {
        "jpg", "jpeg", "png", "bmp", "gif", "tiff", "tif", "webp", "tga",
        "ico", "svg", "svgz", "pbm", "pgm", "ppm", "xbm", "xpm", "exr", "hdr"
    };

    // Audio extensions set
    static const QSet<QString> audioExts = {
        "mp3", "wav", "aac", "flac", "ogg", "opus", "wma", "aiff", "aif",
        "m4a", "alac", "ape", "ac3", "dts", "wv", "mka", "oga", "pcm"
    };

    for (const QString& filePath : files) {
        QFileInfo fi(filePath);
        QString ext = fi.suffix().toLower();

        // Determine input type from extension and route to correct add method
        QString sourceId;
        InputInfo::Type stripType = InputInfo::VideoFile;

        if (imageExts.contains(ext)) {
            stripType = InputInfo::Image;
            if (m_inputManager) {
                sourceId = m_inputManager->addImageSource(filePath);
            }
        } else if (audioExts.contains(ext)) {
            stripType = InputInfo::AudioFile;
            if (m_inputManager) {
                sourceId = m_inputManager->addAudioSource(filePath);
            }
        } else if (ext == "pdf") {
            // PDF: try as image (placeholder for now — future: render pages)
            stripType = InputInfo::PDF;
            if (m_inputManager) {
                sourceId = m_inputManager->addFileSource(filePath);
            }
        } else {
            // Video file (default)
            stripType = InputInfo::VideoFile;
            if (m_inputManager) {
                sourceId = m_inputManager->addFileSource(filePath);
            } else if (m_videoEngine) {
                sourceId = m_videoEngine->addFileSource(filePath);
                if (!sourceId.isEmpty() && m_inputStrip) {
                    InputInfo info;
                    info.id = sourceId;
                    info.name = fi.fileName();
                    info.filePath = filePath;
                    info.type = stripType;
                    info.number = m_nextInputNumber++;
                    m_inputStrip->addInput(info);
                }
            }
        }

        if (sourceId.isEmpty()) {
            core::Logger::warn(QStringLiteral("Failed to add input: %1").arg(fi.fileName()));
            statusBar()->showMessage(
                tr("Failed to open: %1").arg(fi.fileName()), 5000);
            continue;
        }

        // Add audio channel for this input (not for images/PDFs)
        if (m_audioMixer && stripType != InputInfo::Image && stripType != InputInfo::PDF) {
            m_audioMixer->addInputChannel(
                QStringLiteral("%1").arg(m_nextInputNumber - 1));
        }

        core::Logger::info(QStringLiteral("Added input: %1 (%2)")
            .arg(fi.fileName(), filePath));
    }

    updatePlaybackControls();
}

void MainWindow::onInputSelected(const QString& inputId) {
    // Single click → send to preview
    sendToPreview(inputId);
}

void MainWindow::onInputActivated(const QString& inputId) {
    // Double click → send to program
    sendToProgram(inputId);
}

void MainWindow::sendToPreview(const QString& inputId) {
    if (!m_videoEngine || !m_previewProgram) return;

    auto* decoder = m_videoEngine->decoder(inputId);
    if (!decoder) return;

    auto* viewport = m_previewProgram->previewMonitor()->viewport();
    if (!viewport) return;

    // Stop current preview playback
    viewport->stopPlayback();

    // Assign decoder
    viewport->setDecoder(decoder);

    m_previewInputId = inputId;

    // Update input strip indicators
    if (m_inputStrip) {
        m_inputStrip->setPreviewInput(inputId);
    }

    // Update monitor label
    auto* src = m_videoEngine->source(inputId);
    if (src) {
        m_previewProgram->previewMonitor()->setInputLabel(src->name);
    }

    // Show first frame
    if (decoder->isOpen()) {
        viewport->seekTo(0.0);

        auto si = decoder->streamInfo();
        m_previewProgram->previewMonitor()->setResolution(
            si.width, si.height, si.fps);
    }

    // Connect signals for preview viewport
    connect(viewport, &VideoViewport::fpsUpdated, this, &MainWindow::onFpsUpdated,
            Qt::UniqueConnection);

    core::Logger::info(QStringLiteral("Preview: %1").arg(inputId));
}

void MainWindow::sendToProgram(const QString& inputId) {
    if (!m_videoEngine || !m_previewProgram) return;

    auto* decoder = m_videoEngine->decoder(inputId);
    if (!decoder) return;

    auto* viewport = m_previewProgram->programMonitor()->viewport();
    if (!viewport) return;

    viewport->stopPlayback();
    viewport->setDecoder(decoder);

    m_programInputId = inputId;

    if (m_inputStrip) {
        m_inputStrip->setProgramInput(inputId);
    }

    auto* src = m_videoEngine->source(inputId);
    if (src) {
        m_previewProgram->programMonitor()->setInputLabel(src->name);
    }

    if (decoder->isOpen()) {
        viewport->seekTo(0.0);
        viewport->startPlayback();

        auto si = decoder->streamInfo();
        m_previewProgram->programMonitor()->setResolution(
            si.width, si.height, si.fps);
    }

    core::Logger::info(QStringLiteral("Program: %1").arg(inputId));
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Transitions
// ═══════════════════════════════════════════════════════════════════════════════

void MainWindow::onCut() {
    if (m_mixBus) {
        m_mixBus->cut();
        core::Logger::info("CUT transition executed via MixBus");
        return;
    }

    // Fallback: manual swap if MixBus not available
    if (m_previewInputId.isEmpty()) return;
    QString oldProgram = m_programInputId;
    sendToProgram(m_previewInputId);
    if (!oldProgram.isEmpty()) {
        sendToPreview(oldProgram);
    }
    core::Logger::info("CUT transition executed (fallback)");
}

void MainWindow::onAuto() {
    if (m_mixBus) {
        m_mixBus->autoTransition();
        core::Logger::info("AUTO transition executed via MixBus");
        return;
    }
    // Fallback
    onCut();
}

void MainWindow::onTransitionTypeSelected(int type) {
    if (!m_mixBus || !m_mixBus->transitionEngine()) return;
    m_mixBus->transitionEngine()->setTransitionType(
        static_cast<compositing::TransitionType>(type));
    core::Logger::info(QStringLiteral("Transition type → %1")
                           .arg(compositing::transitionTypeName(
                               static_cast<compositing::TransitionType>(type))));
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Playback controls
// ═══════════════════════════════════════════════════════════════════════════════

void MainWindow::onPlayPause() {
    if (!m_previewProgram) return;

    auto* viewport = m_previewProgram->previewMonitor()->viewport();
    if (!viewport) return;

    if (m_isPlaying) {
        viewport->stopPlayback();
        m_isPlaying = false;
    } else {
        viewport->startPlayback();
        m_isPlaying = true;
    }
    updatePlaybackControls();
}

void MainWindow::onStop() {
    if (!m_previewProgram) return;

    auto* viewport = m_previewProgram->previewMonitor()->viewport();
    if (!viewport) return;

    viewport->stopPlayback();
    viewport->seekTo(0.0);
    m_isPlaying = false;
    updatePlaybackControls();
}

void MainWindow::onPlaybackPositionChanged(double seconds) {
    Q_UNUSED(seconds);
}

void MainWindow::onPlaybackFinished() {
    m_isPlaying = false;
    updatePlaybackControls();
}

void MainWindow::onFpsUpdated(double fps) {
    if (m_fpsLabel) {
        m_fpsLabel->setText(QStringLiteral("FPS: %1").arg(fps, 0, 'f', 1));
    }
    if (m_perfBar) {
        m_perfBar->setFps(fps);
    }
}

void MainWindow::updatePlaybackControls() {
    bool hasPreview = !m_previewInputId.isEmpty();

    if (m_playPauseAction) {
        m_playPauseAction->setEnabled(hasPreview);
        m_playPauseAction->setText(m_isPlaying ? tr("⏸ Pause") : tr("▶ Play"));
    }
    if (m_stopAction) m_stopAction->setEnabled(hasPreview);

    if (m_sourceCountLabel && m_inputStrip) {
        m_sourceCountLabel->setText(
            tr("Inputs: %1").arg(m_inputStrip->inputCount()));
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  UI construction
// ═══════════════════════════════════════════════════════════════════════════════

void MainWindow::createActions() {
    // Actions are created inline in createMenus/createToolBars
}

void MainWindow::createMenus() {
    // ── File menu ────────────────────────────────────────────────
    auto* fileMenu = menuBar()->addMenu(tr("&File"));

    auto* addInputAction = fileMenu->addAction(tr("Add Input..."));
    addInputAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_I));
    addInputAction->setToolTip(tr("Add a video/audio/image file or source"));
    connect(addInputAction, &QAction::triggered, this, &MainWindow::onAddInput);

    fileMenu->addSeparator();

    auto* newAction = fileMenu->addAction(tr("&New Project"));
    newAction->setShortcut(QKeySequence::New);
    newAction->setToolTip(tr("Create a new empty project"));
    connect(newAction, &QAction::triggered, this, [this]() {
        if (!m_projectManager) return;
        if (m_projectManager->isModified()) {
            auto btn = QMessageBox::question(this, tr("Unsaved Changes"),
                tr("The current project has unsaved changes.\nSave before creating a new project?"),
                QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
                QMessageBox::Save);
            if (btn == QMessageBox::Cancel) return;
            if (btn == QMessageBox::Save) saveProject();
        }
        m_projectManager->newProject();
    });

    auto* openAction = fileMenu->addAction(tr("&Open Project..."));
    openAction->setShortcut(QKeySequence::Open);
    openAction->setToolTip(tr("Open an existing .lpm project"));
    connect(openAction, &QAction::triggered, this, &MainWindow::openProject);

    // Recent files submenu
    m_recentFilesMenu = fileMenu->addMenu(tr("Re&cent Projects"));
    m_recentFilesMenu->setToolTipsVisible(true);
    rebuildRecentFilesMenu();

    fileMenu->addSeparator();

    auto* saveAction = fileMenu->addAction(tr("&Save Project"));
    saveAction->setShortcut(QKeySequence::Save);
    saveAction->setToolTip(tr("Save the current project"));
    connect(saveAction, &QAction::triggered, this, &MainWindow::saveProject);

    auto* saveAsAction = fileMenu->addAction(tr("Save &As..."));
    saveAsAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S));
    saveAsAction->setToolTip(tr("Save the project with a new name"));
    connect(saveAsAction, &QAction::triggered, this, &MainWindow::saveProjectAs);

    fileMenu->addSeparator();

    auto* quitAction = fileMenu->addAction(tr("&Quit"));
    quitAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Q));
    quitAction->setToolTip(tr("Close the application (Ctrl+Q)"));
    connect(quitAction, &QAction::triggered, qApp, &QApplication::quit);

    // ── Edit menu ────────────────────────────────────────────────
    auto* editMenu = menuBar()->addMenu(tr("&Edit"));

    // Undo / Redo (driven by UndoManager's QUndoStack)
    m_undoAction = m_undoManager->stack()->createUndoAction(this, tr("&Undo"));
    m_undoAction->setShortcut(QKeySequence::Undo);
    m_undoAction->setToolTip(tr("Undo the last operation (Ctrl+Z)"));
    editMenu->addAction(m_undoAction);

    m_redoAction = m_undoManager->stack()->createRedoAction(this, tr("&Redo"));
    m_redoAction->setShortcut(QKeySequence::Redo);
    m_redoAction->setToolTip(tr("Redo the undone operation (Ctrl+Y)"));
    editMenu->addAction(m_redoAction);

    editMenu->addSeparator();

    auto* prefsAction = editMenu->addAction(tr("Preferences..."));
    prefsAction->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Comma));
    prefsAction->setToolTip(tr("Open application preferences (language, options)"));
    connect(prefsAction, &QAction::triggered, this, &MainWindow::showPreferences);

    // ── View menu ────────────────────────────────────────────────
    auto* viewMenu = menuBar()->addMenu(tr("&View"));

    auto* fullPrevAction = viewMenu->addAction(tr("Fullscreen Preview"));
    fullPrevAction->setShortcut(QKeySequence(Qt::Key_F11));
    fullPrevAction->setToolTip(tr("Toggle fullscreen preview"));
    fullPrevAction->setEnabled(false);

    auto* fullProgAction = viewMenu->addAction(tr("Fullscreen Program"));
    fullProgAction->setShortcut(QKeySequence(Qt::Key_F12));
    fullProgAction->setToolTip(tr("Toggle fullscreen program"));
    fullProgAction->setEnabled(false);

    viewMenu->addSeparator();

    // Layout save/restore
    auto* saveLayoutAction = viewMenu->addAction(tr("Save Layout..."));
    saveLayoutAction->setToolTip(tr("Save the current window layout"));
    connect(saveLayoutAction, &QAction::triggered, this, [this]() {
        bool ok = false;
        QString name = QInputDialog::getText(this, tr("Save Layout"),
                                              tr("Layout name:"), QLineEdit::Normal,
                                              QStringLiteral("Layout 1"), &ok);
        if (ok && !name.trimmed().isEmpty()) {
            saveLayout(name.trimmed());
            core::Logger::info(QStringLiteral("Layout saved: '%1'").arg(name.trimmed()));
        }
    });

    auto* restoreLayoutMenu = viewMenu->addMenu(tr("Restore Layout"));
    connect(restoreLayoutMenu, &QMenu::aboutToShow, this, [this, restoreLayoutMenu]() {
        restoreLayoutMenu->clear();
        const auto names = savedLayoutNames();
        if (names.isEmpty()) {
            restoreLayoutMenu->addAction(tr("(no saved layouts)"))->setEnabled(false);
        } else {
            for (const auto& name : names) {
                if (name == QStringLiteral("__last__")) continue;  // Skip auto-save
                auto* action = restoreLayoutMenu->addAction(name);
                connect(action, &QAction::triggered, this, [this, name]() {
                    restoreLayout(name);
                    core::Logger::info(QStringLiteral("Layout restored: '%1'").arg(name));
                });
            }
        }
    });

    // ── Help menu ────────────────────────────────────────────────
    auto* helpMenu = menuBar()->addMenu(tr("&Help"));
    helpMenu->addAction(tr("About..."), this, &MainWindow::showAboutDialog);
}

void MainWindow::createToolBars() {
    auto* toolbar = addToolBar(tr("Main"));
    toolbar->setMovable(false);
    toolbar->setIconSize(QSize(18, 18));
    toolbar->setToolButtonStyle(Qt::ToolButtonTextOnly);

    // ── Input management ─────────────────────────────────────────
    auto* addInput = toolbar->addAction(tr("+ Input"));
    addInput->setToolTip(tr("Add media source (Ctrl+I)"));
    connect(addInput, &QAction::triggered, this, &MainWindow::onAddInput);

    toolbar->addSeparator();

    // ── Playback controls ────────────────────────────────────────
    m_playPauseAction = toolbar->addAction(tr("▶ Play"));
    m_playPauseAction->setEnabled(false);
    m_playPauseAction->setShortcut(QKeySequence(Qt::Key_Space));
    m_playPauseAction->setToolTip(tr("Start/pause playback (Space)"));
    connect(m_playPauseAction, &QAction::triggered, this, &MainWindow::onPlayPause);

    m_stopAction = toolbar->addAction(tr("⏹ Stop"));
    m_stopAction->setEnabled(false);
    m_stopAction->setShortcut(QKeySequence(Qt::Key_Escape));
    m_stopAction->setToolTip(tr("Stop playback and return to the beginning (Esc)"));
    connect(m_stopAction, &QAction::triggered, this, &MainWindow::onStop);

    toolbar->addSeparator();

    // ── Quick transition shortcuts ───────────────────────────────
    auto* cutAction = toolbar->addAction(tr("CUT"));
    cutAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_C));
    cutAction->setToolTip(tr("Instant cut Preview → Program (Ctrl+Shift+C)"));
    connect(cutAction, &QAction::triggered, this, &MainWindow::onCut);

    auto* autoAction = toolbar->addAction(tr("AUTO"));
    autoAction->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_A));
    autoAction->setToolTip(tr("Auto transition Preview → Program (Ctrl+Shift+A)"));
    connect(autoAction, &QAction::triggered, this, &MainWindow::onAuto);
}

void MainWindow::createCentralLayout() {
    auto* central = new QWidget(this);
    auto* rootLayout = new QHBoxLayout(central);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    // ═══════════════════════════════════════════════════════════════
    //  Sidebar (left)
    // ═══════════════════════════════════════════════════════════════
    m_sidebar = new SidebarWidget(central);
    buildSidebarPages();
    rootLayout->addWidget(m_sidebar);

    connect(m_sidebar, &SidebarWidget::pageChanged,
            this, &MainWindow::onSidebarPageChanged);

    // ═══════════════════════════════════════════════════════════════
    //  Page stack (right of sidebar)
    // ═══════════════════════════════════════════════════════════════
    m_pageStack = new QStackedWidget(central);
    m_pageStack->setStyleSheet(
        QStringLiteral("QStackedWidget { background-color: %1; }").arg(Theme::BgDark));

    // Page 0: Mixer (main view)
    m_pageStack->addWidget(buildMixerPage());

    // Page 1-5: Management pages
    m_inputManagerPage = new InputManagerPage(m_pageStack);
    connect(m_inputManagerPage, &InputManagerPage::addFileRequested,
            this, &MainWindow::onAddInput);
    m_pageStack->addWidget(m_inputManagerPage);

    m_outputManagerPage = new OutputManagerPage(m_pageStack);
    m_pageStack->addWidget(m_outputManagerPage);

    m_presetPage = new PresetPage(m_pageStack);
    m_pageStack->addWidget(m_presetPage);

    m_audioManagerPage = new AudioManagerPage(m_pageStack);
    m_pageStack->addWidget(m_audioManagerPage);

    m_consolePage = new VirtualConsolePage(m_pageStack);
    m_pageStack->addWidget(m_consolePage);

    m_ledWallPage = new LEDWallPage(m_pageStack);
    m_pageStack->addWidget(m_ledWallPage);

    m_recordingPage = new RecordingPage(m_pageStack);
    m_pageStack->addWidget(m_recordingPage);

    m_effectsPage = new EffectsPage(m_pageStack);
    m_pageStack->addWidget(m_effectsPage);

    m_aiPage = new AIPage(m_pageStack);
    m_pageStack->addWidget(m_aiPage);

    // Wire deferred AI processor (setAIProcessor is called before initialize)
    if (m_aiPage && m_aiProcessor) {
        m_aiPage->setAIProcessor(m_aiProcessor);
    }

    // Page 10: GPU & Performance Monitor
    m_gpuMonitorPage = new GPUMonitorPage(m_pageStack);
    m_pageStack->addWidget(m_gpuMonitorPage);

    // Wire deferred GPU manager
    if (m_gpuMonitorPage && m_gpuManager) {
        m_gpuMonitorPage->setGPUManager(m_gpuManager);
    }

    // Page 11: Media Pool
    m_mediaPoolWidget = new MediaPoolWidget(m_pageStack);
    m_mediaPoolWidget->setMediaPool(m_mediaPool.get());
    if (m_inputManager)
        m_mediaPoolWidget->setInputManager(m_inputManager.get());
    if (m_mixBus)
        m_mediaPoolWidget->setMixBus(m_mixBus);
    m_pageStack->addWidget(m_mediaPoolWidget);

    // Page 12: System Dependencies
    m_dependencyPage = new DependencyPage(m_pageStack);
    m_pageStack->addWidget(m_dependencyPage);

    // Page 13: NDI Settings
    m_ndiSettingsWidget = new NDISettingsWidget(m_pageStack);
    m_pageStack->addWidget(m_ndiSettingsWidget);
    if (m_inputManager)
        m_ndiSettingsWidget->setInputManager(m_inputManager.get());

    // Page 14: MIDI Controllers
    m_midiSettingsWidget = new MIDISettingsWidget(m_pageStack);
    m_pageStack->addWidget(m_midiSettingsWidget);

    // Page 15: HID Controllers (Stream Deck, X-Keys, ShuttlePRO)
    m_controllerSettingsWidget = new ControllerSettingsWidget(m_pageStack);
    m_pageStack->addWidget(m_controllerSettingsWidget);

    // Page 16: Multi-View Output
    m_multiViewPage = new MultiViewPage(m_pageStack);
    if (m_outputWindowMgr)
        m_multiViewPage->setOutputWindowManager(m_outputWindowMgr);
    if (m_inputManager)
        m_multiViewPage->setInputManager(m_inputManager.get());
    if (m_mixBus)
        m_multiViewPage->setMixBus(m_mixBus);
    m_pageStack->addWidget(m_multiViewPage);

    // Page 17: Macro System
    m_macroPage = new MacroPage(m_pageStack);
    m_pageStack->addWidget(m_macroPage);

    // Wire stinger selection from Media Pool → StingerPlayer + TransitionEngine
    connect(m_mediaPoolWidget, &MediaPoolWidget::useAsStingerRequested,
            this, [this](const QString& filePath) {
                if (m_stingerPlayer) {
                    m_stingerPlayer->setFilePath(filePath);
                    m_stingerPlayer->load();
                }
                if (m_mixBus && m_mixBus->transitionEngine()) {
                    auto cfg = m_mixBus->transitionEngine()->defaultConfig();
                    cfg.stingerFilePath = filePath;
                    m_mixBus->transitionEngine()->setDefaultConfig(cfg);
                    core::Logger::info(QStringLiteral("Stinger file set: %1").arg(filePath));
                }
            });

    // Wire add-to-preview/program signals
    // Helper sets for routing files to the correct InputManager method
    static const QSet<QString> kImageExts = {
        "png","jpg","jpeg","bmp","gif","tiff","tif","webp","tga"
    };
    static const QSet<QString> kAudioExts = {
        "mp3","wav","aac","flac","ogg","opus","wma","aiff","m4a"
    };

    connect(m_mediaPoolWidget, &MediaPoolWidget::addToPreviewRequested,
            this, [this](const QString& filePath) {
                if (!m_inputManager) return;
                const QString ext = QFileInfo(filePath).suffix().toLower();
                QString sourceId;
                if (kImageExts.contains(ext))
                    sourceId = m_inputManager->addImageSource(filePath);
                else if (kAudioExts.contains(ext))
                    sourceId = m_inputManager->addAudioSource(filePath);
                else
                    sourceId = m_inputManager->addFileSource(filePath);
                if (!sourceId.isEmpty()) sendToPreview(sourceId);
            });

    connect(m_mediaPoolWidget, &MediaPoolWidget::addToProgramRequested,
            this, [this](const QString& filePath) {
                if (!m_inputManager) return;
                const QString ext = QFileInfo(filePath).suffix().toLower();
                QString sourceId;
                if (kImageExts.contains(ext))
                    sourceId = m_inputManager->addImageSource(filePath);
                else if (kAudioExts.contains(ext))
                    sourceId = m_inputManager->addAudioSource(filePath);
                else
                    sourceId = m_inputManager->addFileSource(filePath);
                if (!sourceId.isEmpty()) sendToProgram(sourceId);
            });

    rootLayout->addWidget(m_pageStack, 1);

    setCentralWidget(central);

    // Initialize monitor labels
    if (m_previewProgram) {
        m_previewProgram->previewMonitor()->setDisplayName(tr("Preview"));
        m_previewProgram->previewMonitor()->setResolutionText(tr("No input"));
        m_previewProgram->programMonitor()->setDisplayName(tr("Program"));
        m_previewProgram->programMonitor()->setResolutionText(tr("No input"));
    }

    // Now that monitors exist, push the output list from DisplayManager
    refreshOutputsFromManager();
}

void MainWindow::buildSidebarPages() {
    // Icons are Unicode emoji — will be replaced with proper icons later
    m_sidebar->addPage(QStringLiteral("🎬"), tr("Mixer"));
    m_sidebar->addPage(QStringLiteral("📥"), tr("Inputs"));
    m_sidebar->addPage(QStringLiteral("📤"), tr("Outputs"));
    m_sidebar->addPage(QStringLiteral("💾"), tr("Preset"));
    m_sidebar->addPage(QStringLiteral("🔊"), tr("Audio"));
    m_sidebar->addPage(QStringLiteral("🖥"), tr("Console"));
    m_sidebar->addPage(QStringLiteral("📺"), tr("LED Wall"));
    m_sidebar->addPage(QStringLiteral("🔴"), tr("Recording"));
    m_sidebar->addPage(QStringLiteral("✨"), tr("Effects"));
    m_sidebar->addPage(QStringLiteral("🤖"), tr("AI"));
    m_sidebar->addPage(QStringLiteral("📊"), tr("Performance"));
    m_sidebar->addPage(QStringLiteral("📁"), tr("Media"));
    m_sidebar->addPage(QStringLiteral("🔧"), tr("System"));
    m_sidebar->addPage(QStringLiteral("📡"), tr("NDI"));
    m_sidebar->addPage(QStringLiteral("🎹"), tr("MIDI"));
    m_sidebar->addPage(QStringLiteral("🎮"), tr("Controllers"));
    m_sidebar->addPage(QStringLiteral("👁"), tr("Multi-View"));
    m_sidebar->addPage(QStringLiteral("⚡"), tr("Macro"));
}

QWidget* MainWindow::buildMixerPage() {
    auto* page = new QWidget();
    auto* pageLayout = new QVBoxLayout(page);
    pageLayout->setContentsMargins(0, 0, 0, 0);
    pageLayout->setSpacing(0);

    // ── Performance bar (top) ────────────────────────────────────
    m_perfBar = new PerformanceBarWidget(page);
    pageLayout->addWidget(m_perfBar);

    // ═══════════════════════════════════════════════════════════════
    //  Independent resizable areas layout:
    //
    //  ┌─────────────┬───────┬─────────────┬────────────┐
    //  │   Preview   │ Trans │   Program   │   Audio    │
    //  │   (resize)  │       │   (resize)  │  (resize)  │
    //  ├─────────────┴───────┴─────────────┤            │
    //  │         Input Strip               │            │
    //  └───────────────────────────────────┴────────────┘
    //
    //  - hMainSplitter: separates content from audio
    //  - hTopSplitter: separates Preview | Transition | Program
    //  - vLeftSplitter: separates monitors from input strip
    // ═══════════════════════════════════════════════════════════════

    // ── Main horizontal splitter: content | audio mixer ───────────
    auto* hMainSplitter = new QSplitter(Qt::Horizontal, page);
    hMainSplitter->setChildrenCollapsible(false);

    // Left column: monitors above, input strip below
    auto* vLeftSplitter = new QSplitter(Qt::Vertical, hMainSplitter);
    vLeftSplitter->setChildrenCollapsible(false);

    // ── Top row: Preview | Transition | Program (independent resize) ──
    auto* hTopSplitter = new QSplitter(Qt::Horizontal, vLeftSplitter);
    hTopSplitter->setChildrenCollapsible(false);

    // Create monitor container (monitors created inside, then reparented)
    m_previewProgram = new PreviewProgramWidget(page);

    // Preview monitor (independently resizable)
    auto* previewMonitor = m_previewProgram->previewMonitor();
    previewMonitor->setParent(hTopSplitter);
    hTopSplitter->addWidget(previewMonitor);

    // Transition panel (fixed width, between preview and program)
    auto* transPanel = buildTransitionPanel(hTopSplitter);
    hTopSplitter->addWidget(transPanel);

    // Program monitor (independently resizable)
    auto* programMonitor = m_previewProgram->programMonitor();
    programMonitor->setParent(hTopSplitter);
    hTopSplitter->addWidget(programMonitor);

    // ── Gizmo overlay on Program monitor (for layer manipulation) ──
    m_gizmoOverlay = new GizmoOverlayWidget(programMonitor);
    m_gizmoOverlay->setGizmo(m_transformGizmo.get());
    m_gizmoOverlay->setPiPPresetLibrary(m_pipLibrary.get());
    // Overlay fills entire PGM monitor — positioned via resizeEvent
    if (auto* vp = programMonitor->viewport()) {
        m_gizmoOverlay->setGeometry(vp->geometry());
        connect(vp, &QWidget::destroyed, m_gizmoOverlay, &QWidget::hide);
    }
    m_gizmoOverlay->raise();
    m_gizmoOverlay->show();

    // Resize overlay when PGM monitor resizes
    programMonitor->installEventFilter(this);

    // Preview=1 (expand), Transition=0 (fixed), Program=1 (expand)
    hTopSplitter->setStretchFactor(0, 1);
    hTopSplitter->setStretchFactor(1, 0);
    hTopSplitter->setStretchFactor(2, 1);
    hTopSplitter->setSizes({400, Theme::TransitionBarWidth, 400});

    vLeftSplitter->addWidget(hTopSplitter);

    // Connect preview viewport signals
    if (auto* pvp = previewMonitor->viewport()) {
        connect(pvp, &VideoViewport::positionChanged,
                this, &MainWindow::onPlaybackPositionChanged);
        connect(pvp, &VideoViewport::playbackFinished,
                this, &MainWindow::onPlaybackFinished);
        connect(pvp, &VideoViewport::fpsUpdated,
                this, &MainWindow::onFpsUpdated);
    }

    // ── Bidirectional slot sync: PVW and PGM share the same 8 slots ──
    // When any slot config changes on one side, mirror it to the other.
    connect(previewMonitor, &MonitorWidget::slotConfigUpdated,
            programMonitor, &MonitorWidget::updateSlotFromPeer);
    connect(programMonitor, &MonitorWidget::slotConfigUpdated,
            previewMonitor, &MonitorWidget::updateSlotFromPeer);

    // ── Propagate Apply to the central DisplayManager model ──────
    auto propagateConfig = [this](const QString& outId, int w, int h, int hz, const QString& name) {
        if (!m_displayManager || outId.isEmpty()) return;
        m_displayManager->applyResolution(outId, w, h, hz);
        if (!name.isEmpty())
            m_displayManager->renameOutput(outId, name);
    };
    connect(previewMonitor, &MonitorWidget::configApplied, this, propagateConfig);
    connect(programMonitor, &MonitorWidget::configApplied, this, propagateConfig);

    // Input strip + Scene manager (horizontal split below monitors)
    auto* hBottomSplitter = new QSplitter(Qt::Horizontal, vLeftSplitter);
    hBottomSplitter->setChildrenCollapsible(false);

    m_inputStrip = new InputStripWidget(hBottomSplitter);
    m_inputStrip->setMinimumHeight(100);
    hBottomSplitter->addWidget(m_inputStrip);

    m_sceneManager = new SceneManagerWidget(hBottomSplitter);
    m_sceneManager->setMinimumWidth(140);
    m_sceneManager->setMaximumWidth(250);
    hBottomSplitter->addWidget(m_sceneManager);

    // 75% input strip, 25% scene manager
    hBottomSplitter->setStretchFactor(0, 3);
    hBottomSplitter->setStretchFactor(1, 1);

    vLeftSplitter->addWidget(hBottomSplitter);

    // 50% monitors, 50% bottom area
    vLeftSplitter->setStretchFactor(0, 1);
    vLeftSplitter->setStretchFactor(1, 1);

    hMainSplitter->addWidget(vLeftSplitter);

    // ── Audio Mixer (right column, full height) ──────────────────
    m_audioMixer = new AudioMixerWidget(hMainSplitter);
    m_audioMixer->setMinimumWidth(80);
    hMainSplitter->addWidget(m_audioMixer);

    // 75% content, 25% audio mixer
    hMainSplitter->setStretchFactor(0, 3);
    hMainSplitter->setStretchFactor(1, 1);

    // Connect input strip signals
    connect(m_inputStrip, &InputStripWidget::inputSelected,
            this, &MainWindow::onInputSelected);
    connect(m_inputStrip, &InputStripWidget::inputActivated,
            this, &MainWindow::onInputActivated);
    connect(m_inputStrip, &InputStripWidget::addInputRequested,
            this, &MainWindow::onAddInput);

    pageLayout->addWidget(hMainSplitter, 1);

    // ── Keyframe timeline widget (below main content) ────────────
    m_keyframeTimeline = new KeyframeTimelineWidget(page);
    m_keyframeTimeline->setAnimationEngine(m_animationEngine.get());
    m_keyframeTimeline->setFixedHeight(160);
    pageLayout->addWidget(m_keyframeTimeline);

    // ── Wire TransformGizmo commit → UndoManager ─────────────────
    connect(m_transformGizmo.get(), &compositing::TransformGizmo::transformCommitted,
            this, [this](const QString& layerId) {
        Q_UNUSED(layerId);
        if (!m_undoManager || !m_transformGizmo->layer() || !m_mixBus) return;
        auto* layer = m_transformGizmo->layer();
        auto* scene = m_mixBus->programScene();
        if (!scene) return;
        auto* cmd = new core::LayerTransformCommand(
            m_mixBus,
            scene->id(),
            layer->id(),
            layer->name(),
            m_transformGizmo->dragStartTransform(),
            layer->transform());
        m_undoManager->push(cmd);
    });

    // ── Wire layer selection → keyframe timeline ─────────────────
    connect(m_gizmoOverlay, &GizmoOverlayWidget::layerSelected,
            this, [this](const QString& layerId) {
        if (!m_keyframeTimeline || !m_mixBus) return;
        auto* scene = m_mixBus->programScene();
        if (!scene) return;
        auto* layer = scene->layerById(layerId);
        m_keyframeTimeline->setLayer(layer);
    });

    // ── Wire keyframe playback controls → animation engine ───────
    connect(m_keyframeTimeline, &KeyframeTimelineWidget::playbackRequested,
            m_animationEngine.get(), &animation::AnimationEngine::play);
    connect(m_keyframeTimeline, &KeyframeTimelineWidget::pauseRequested,
            m_animationEngine.get(), &animation::AnimationEngine::pause);
    connect(m_keyframeTimeline, &KeyframeTimelineWidget::stopRequested,
            m_animationEngine.get(), &animation::AnimationEngine::stop);
    connect(m_keyframeTimeline, &KeyframeTimelineWidget::seekRequested,
            m_animationEngine.get(), &animation::AnimationEngine::seekTo);

    return page;
}

QWidget* MainWindow::buildTransitionPanel(QWidget* parent) {
    auto* transPanel = new QWidget(parent);
    transPanel->setFixedWidth(Theme::TransitionBarWidth);
    transPanel->setStyleSheet(
        QStringLiteral("background-color: %1;").arg(Theme::BgPanel));

    auto* transLayout = new QVBoxLayout(transPanel);
    transLayout->setContentsMargins(8, 8, 8, 8);
    transLayout->setSpacing(6);

    auto* transTitle = new QLabel(QStringLiteral("TRANSITION"), transPanel);
    transTitle->setObjectName(QStringLiteral("sectionTitle"));
    transTitle->setAlignment(Qt::AlignCenter);
    transTitle->setStyleSheet(QStringLiteral("font-size: 10px; color: %1; font-weight: bold;").arg(Theme::TextSecondary));
    transLayout->addWidget(transTitle);

    // CUT button
    auto* cutBtn = new QPushButton(QStringLiteral("CUT"), transPanel);
    cutBtn->setObjectName(QStringLiteral("cutButton"));
    cutBtn->setToolTip(tr("Instant cut (Ctrl+Shift+C)"));
    connect(cutBtn, &QPushButton::clicked, this, &MainWindow::onCut);
    transLayout->addWidget(cutBtn);

    transLayout->addSpacing(4);

    // AUTO button
    auto* autoBtn = new QPushButton(QStringLiteral("AUTO"), transPanel);
    autoBtn->setObjectName(QStringLiteral("autoButton"));
    autoBtn->setToolTip(tr("Auto transition"));
    connect(autoBtn, &QPushButton::clicked, this, &MainWindow::onAuto);
    transLayout->addWidget(autoBtn);

    transLayout->addSpacing(8);

    // ── Transition type selectors (wired to TransitionEngine) ────
    auto createTransBtn = [&](const QString& text, compositing::TransitionType type) -> QPushButton* {
        auto* btn = new QPushButton(text, transPanel);
        btn->setObjectName(QStringLiteral("transitionButton"));
        btn->setCheckable(true);
        btn->setToolTip(compositing::transitionTypeName(type));
        connect(btn, &QPushButton::clicked, this, [this, type]() {
            onTransitionTypeSelected(static_cast<int>(type));
        });
        return btn;
    };

    auto* mixBtn     = createTransBtn(QStringLiteral("Mix"),     compositing::TransitionType::Dissolve);
    auto* wipeBtn    = createTransBtn(QStringLiteral("Wipe"),    compositing::TransitionType::WipeLeft);
    auto* slideBtn   = createTransBtn(QStringLiteral("Slide"),   compositing::TransitionType::SlideLeft);
    auto* pushBtn    = createTransBtn(QStringLiteral("Push"),    compositing::TransitionType::PushLeft);
    auto* zoomBtn    = createTransBtn(QStringLiteral("Zoom"),    compositing::TransitionType::ZoomIn);
    auto* stingerBtn = createTransBtn(QStringLiteral("Stinger"), compositing::TransitionType::Stinger);

    mixBtn->setChecked(true);  // Default = Dissolve
    transLayout->addWidget(mixBtn);
    transLayout->addWidget(wipeBtn);
    transLayout->addWidget(slideBtn);
    transLayout->addWidget(pushBtn);
    transLayout->addWidget(zoomBtn);
    transLayout->addWidget(stingerBtn);

    // Make buttons mutually exclusive
    auto* btnGroup = new QButtonGroup(transPanel);
    btnGroup->setExclusive(true);
    btnGroup->addButton(mixBtn, static_cast<int>(compositing::TransitionType::Dissolve));
    btnGroup->addButton(wipeBtn, static_cast<int>(compositing::TransitionType::WipeLeft));
    btnGroup->addButton(slideBtn, static_cast<int>(compositing::TransitionType::SlideLeft));
    btnGroup->addButton(pushBtn, static_cast<int>(compositing::TransitionType::PushLeft));
    btnGroup->addButton(zoomBtn, static_cast<int>(compositing::TransitionType::ZoomIn));
    btnGroup->addButton(stingerBtn, static_cast<int>(compositing::TransitionType::Stinger));

    transLayout->addSpacing(8);

    // ── Speed control ────────────────────────────────────────────
    auto* speedLabel = new QLabel(QStringLiteral("Speed"), transPanel);
    speedLabel->setAlignment(Qt::AlignCenter);
    speedLabel->setStyleSheet(QStringLiteral("font-size: 10px; color: %1;").arg(Theme::TextMuted));
    transLayout->addWidget(speedLabel);

    auto* speedSlider = new QSlider(Qt::Horizontal, transPanel);
    speedSlider->setRange(100, 3000);
    speedSlider->setValue(1000);
    speedSlider->setToolTip(tr("Transition duration (ms)"));
    transLayout->addWidget(speedSlider);

    auto* speedValue = new QLabel(QStringLiteral("1.0s"), transPanel);
    speedValue->setAlignment(Qt::AlignCenter);
    speedValue->setStyleSheet(QStringLiteral("font-size: 10px; color: %1;").arg(Theme::TextMuted));
    transLayout->addWidget(speedValue);

    connect(speedSlider, &QSlider::valueChanged, transPanel, [this, speedValue](int val) {
        speedValue->setText(QStringLiteral("%1s").arg(val / 1000.0, 0, 'f', 1));
        if (m_mixBus && m_mixBus->transitionEngine()) {
            m_mixBus->transitionEngine()->setDurationMs(val);
        }
    });

    transLayout->addSpacing(4);

    // ── T-Bar (manual transition slider) ─────────────────────────
    m_tbar = new TBarWidget(transPanel);
    m_tbar->setFixedHeight(160);
    transLayout->addWidget(m_tbar);

    // T-Bar already resets itself on completion/cancel internally.
    // Connect signal for any additional reactions (e.g., UI refresh).
    connect(m_tbar, &TBarWidget::transitionCompleted, this, [this]() {
        core::Logger::debug("T-Bar transition completed — UI notified");
    });

    transLayout->addStretch();

    // FTB button (Fade to Black) — toggle: visual-only until Compositor supports master opacity
    auto* ftbBtn = new QPushButton(QStringLiteral("FTB"), transPanel);
    ftbBtn->setObjectName(QStringLiteral("ftbButton"));
    ftbBtn->setCheckable(true);
    ftbBtn->setToolTip(tr("Fade to Black"));
    ftbBtn->setStyleSheet(
        QStringLiteral("QPushButton { background-color: #1a1a1a; color: %1; border: 1px solid %1; } "
                        "QPushButton:hover { background-color: #3a1a1a; color: white; }"
                        "QPushButton:checked { background-color: %1; color: white; }"
                        "QPushButton:checked:hover { background-color: #ff3333; color: white; }")
            .arg(Theme::AccentRed));
    connect(ftbBtn, &QPushButton::toggled, this, [this](bool active) {
        core::Logger::info(QStringLiteral("FTB %1").arg(active ? "ON" : "OFF"));
        if (m_mixBus && m_mixBus->compositor()) {
            m_mixBus->compositor()->setMasterOpacity(active ? 0.0f : 1.0f);
        }
    });
    transLayout->addWidget(ftbBtn);

    return transPanel;
}

void MainWindow::onSidebarPageChanged(int index) {
    if (m_pageStack) {
        m_pageStack->setCurrentIndex(index);
    }
}

void MainWindow::onOutputsChanged() {
    if (!m_displayManager || !m_previewProgram) return;
    const auto devs = m_displayManager->connectedOutputs();
    m_previewProgram->previewMonitor()->setAvailableOutputs(devs);
    m_previewProgram->programMonitor()->setAvailableOutputs(devs);

    // Also refresh the output manager page table
    if (m_outputManagerPage)
        m_outputManagerPage->refreshTable();
}

void MainWindow::refreshOutputsFromManager() {
    if (!m_displayManager || !m_previewProgram)
        return;

    // Push current output list to both monitor dropdowns
    const auto outputs = m_displayManager->connectedOutputs();
    m_previewProgram->previewMonitor()->setAvailableOutputs(outputs);
    m_previewProgram->programMonitor()->setAvailableOutputs(outputs);

    // Push DisplayManager to OutputManagerPage
    if (m_outputManagerPage) {
        m_outputManagerPage->setDisplayManager(m_displayManager.get());
    }

    // Hot-plug: whenever the display set changes, refresh both monitors
    // Use a real member slot so Qt::UniqueConnection works correctly.
    connect(m_displayManager.get(), &display::DisplayManager::outputsChanged,
            this, &MainWindow::onOutputsChanged, Qt::UniqueConnection);

    core::Logger::info(QStringLiteral("Output list pushed to monitors — %1 outputs available")
                           .arg(outputs.size()));
}

void MainWindow::createStatusBar() {
    auto* sb = statusBar();
    sb->setSizeGripEnabled(false);

    m_gpuStatusLabel = new QLabel(tr("GPU: —"), this);
    m_displayStatusLabel = new QLabel(tr("Displays: 0"), this);
    m_fpsLabel = new QLabel(tr("FPS: —"), this);
    m_sourceCountLabel = new QLabel(tr("Inputs: 0"), this);

    sb->addPermanentWidget(m_gpuStatusLabel);
    sb->addPermanentWidget(m_displayStatusLabel);
    sb->addPermanentWidget(m_sourceCountLabel);
    sb->addPermanentWidget(m_fpsLabel);
}

void MainWindow::refreshStatusLabels(const PerformanceSnapshot& snapshot) {
    if (m_gpuStatusLabel) {
        auto name = snapshot.primaryGPUName.isEmpty() ? tr("Unknown") : snapshot.primaryGPUName;
        m_gpuStatusLabel->setText(tr("GPU: %1").arg(name));
    }
    if (m_displayStatusLabel) {
        m_displayStatusLabel->setText(tr("Displays: %1").arg(snapshot.displayCount));
    }
    if (m_sourceCountLabel && m_inputStrip) {
        m_sourceCountLabel->setText(tr("Inputs: %1").arg(m_inputStrip->inputCount()));
    }
    if (m_perfBar && !snapshot.primaryGPUName.isEmpty()) {
        m_perfBar->setGpuName(snapshot.primaryGPUName);
    }
}

void MainWindow::rebuildRecentFilesMenu() {
    if (!m_recentFilesMenu) return;
    m_recentFilesMenu->clear();

    if (!m_projectManager) {
        m_recentFilesMenu->addAction(tr("(none)"))->setEnabled(false);
        return;
    }

    const QStringList recent = m_projectManager->recentFiles();
    if (recent.isEmpty()) {
        m_recentFilesMenu->addAction(tr("(none)"))->setEnabled(false);
        return;
    }

    for (const QString& path : recent) {
        QFileInfo fi(path);
        auto* action = m_recentFilesMenu->addAction(fi.fileName());
        action->setToolTip(path);
        connect(action, &QAction::triggered, this, [this, path]() {
            if (m_projectManager) m_projectManager->openProject(path);
        });
    }

    m_recentFilesMenu->addSeparator();
    auto* clearAction = m_recentFilesMenu->addAction(tr("Clear list"));
    connect(clearAction, &QAction::triggered, this, [this]() {
        if (m_projectManager) m_projectManager->clearRecentFiles();
    });
}

// ---------------------------------------------------------------------------
// Drag & Drop — accept files from the OS and route to InputManager
// ---------------------------------------------------------------------------

void MainWindow::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    }
}

void MainWindow::dropEvent(QDropEvent* event) {
    if (!m_inputManager) return;

    const QList<QUrl> urls = event->mimeData()->urls();
    if (urls.isEmpty()) return;

    // File extension routing (same logic as InputManagerPage)
    static const QSet<QString> videoExts = {
        "mp4", "mov", "mkv", "avi", "ts", "webm", "flv", "wmv", "m4v", "mpg", "mpeg", "mxf"
    };
    static const QSet<QString> imageExts = {
        "png", "jpg", "jpeg", "bmp", "gif", "tiff", "tif", "webp", "tga", "ico", "svg", "exr", "hdr"
    };
    static const QSet<QString> audioExts = {
        "mp3", "wav", "aac", "flac", "ogg", "opus", "wma", "aiff", "m4a", "ac3", "dts"
    };

    int added = 0;
    for (const QUrl& url : urls) {
        if (!url.isLocalFile()) continue;
        const QString path = url.toLocalFile();
        const QString ext = QFileInfo(path).suffix().toLower();

        // Also register in MediaPool for browsing
        if (m_mediaPool)
            m_mediaPool->addMedia(path);

        if (videoExts.contains(ext)) {
            m_inputManager->addFileSource(path);
            ++added;
        } else if (imageExts.contains(ext)) {
            m_inputManager->addImageSource(path);
            ++added;
        } else if (audioExts.contains(ext)) {
            m_inputManager->addAudioSource(path);
            ++added;
        } else {
            // Try as video file (FFmpeg can handle many formats)
            m_inputManager->addFileSource(path);
            ++added;
        }
    }

    if (added > 0) {
        core::Logger::info(QStringLiteral("Drag & drop: added %1 source(s)").arg(added));
    }

    event->acceptProposedAction();
}

// ---------------------------------------------------------------------------
// Native event filter — block forced shutdown / restart (live broadcast guard)
// ---------------------------------------------------------------------------
bool MainWindow::nativeEvent(const QByteArray& eventType, void* message, qintptr* result)
{
#ifdef _WIN32
    if (eventType == "windows_generic_MSG") {
        MSG* msg = static_cast<MSG*>(message);
        if (msg->message == WM_QUERYENDSESSION) {
            // Deny system shutdown/restart — live broadcast protection
            *result = 0; // FALSE = deny
            core::Logger::warn("Blocked system shutdown/restart request (WM_QUERYENDSESSION)");
            return true;
        }
        if (msg->message == WM_ENDSESSION) {
            if (msg->wParam) {
                // System is forcing shutdown despite our block — emergency
                core::Logger::error("System forcing shutdown — emergency state");
            }
            *result = 0;
            return true;
        }
    }
#else
    Q_UNUSED(eventType)
    Q_UNUSED(message)
    Q_UNUSED(result)
#endif
    return QMainWindow::nativeEvent(eventType, message, result);
}

// ---------------------------------------------------------------------------
// Event filter — keep gizmo overlay aligned with PGM viewport
// ---------------------------------------------------------------------------
bool MainWindow::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() == QEvent::Resize && m_gizmoOverlay && m_previewProgram) {
        auto* pgm = m_previewProgram->programMonitor();
        if (watched == pgm && pgm->viewport()) {
            // Defer geometry update to after layout settles
            QMetaObject::invokeMethod(this, [this, pgm]() {
                if (m_gizmoOverlay && pgm->viewport()) {
                    m_gizmoOverlay->setGeometry(pgm->viewport()->geometry());
                    m_gizmoOverlay->raise();
                }
            }, Qt::QueuedConnection);
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

// ---------------------------------------------------------------------------
// Layout persistence via QSettings
// ---------------------------------------------------------------------------
static const QString kLayoutGroup = QStringLiteral("WindowLayouts");

void MainWindow::saveLayout(const QString& name) {
    QSettings settings(QStringLiteral("LEDWallProMixer"), QStringLiteral("LEDWallProMixer"));
    settings.beginGroup(kLayoutGroup);
    settings.beginGroup(name);
    settings.setValue("geometry",   saveGeometry());
    settings.setValue("windowState", saveState());
    settings.endGroup();
    settings.endGroup();
}

void MainWindow::restoreLayout(const QString& name) {
    QSettings settings(QStringLiteral("LEDWallProMixer"), QStringLiteral("LEDWallProMixer"));
    settings.beginGroup(kLayoutGroup);
    settings.beginGroup(name);
    const QByteArray geo   = settings.value("geometry").toByteArray();
    const QByteArray state = settings.value("windowState").toByteArray();
    settings.endGroup();
    settings.endGroup();

    if (!geo.isEmpty())   restoreGeometry(geo);
    if (!state.isEmpty()) restoreState(state);
}

void MainWindow::deleteLayout(const QString& name) {
    QSettings settings(QStringLiteral("LEDWallProMixer"), QStringLiteral("LEDWallProMixer"));
    settings.beginGroup(kLayoutGroup);
    settings.remove(name);
    settings.endGroup();
}

QStringList MainWindow::savedLayoutNames() const {
    QSettings settings(QStringLiteral("LEDWallProMixer"), QStringLiteral("LEDWallProMixer"));
    settings.beginGroup(kLayoutGroup);
    const QStringList names = settings.childGroups();
    settings.endGroup();
    return names;
}

} // namespace ui

