#include "application.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMessageBox>
#include <QStandardPaths>
#include <QStringList>

#include "core/config_manager.h"
#include "core/logger.h"
#include "core/performance_monitor.h"
#include "core/project_manager.h"
#include "core/error_recovery_manager.h"
#include "core/windows_system_guard.h"
#include "display/display_manager.h"
#include "display/output_window_manager.h"
#include "display/output_router.h"
#include "gpu/gpu_manager.h"
#include "ui/main_window.h"
#include "video/video_engine.h"
#include "video/input_manager.h"
#include "video/pro_video_io_manager.h"
#include "compositing/mix_bus.h"
#include "audio/audio_mixer.h"
#include "ai/ai_processor.h"
#include "recording/recording_engine.h"
#include "recording/stream_output.h"
#include "core/dependency_manager.h"
#include "video/ndi_manager.h"
#include "video/ndi_output.h"
#include "core/midi_manager.h"
#include "core/midi_mapping.h"
#include "core/midi_led_feedback.h"
#include "core/hid_controller_manager.h"
#include "core/macro_engine.h"
#include "core/adaptive_quality_controller.h"
#include "core/thermal_monitor.h"
#include "core/application_watchdog.h"
#include "core/memory_budget_manager.h"
#include "core/cpu_optimizer.h"
#include "core/gpu_optimizer.h"
#include "core/hardware_config_manager.h"
#include "display/multi_view_renderer.h"
#include "compositing/hdr_pipeline.h"

#ifdef HAVE_WEBSOCKETS
#include "remote/remote_control_server.h"
#endif

namespace LEDWallProMixer {

namespace {
QString resolveConfigPath(const QString& userPath) {
    if (!userPath.isEmpty()) {
        return userPath;
    }

    const QString basePath = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    if (basePath.isEmpty()) {
        return QString();
    }

    QDir dir(basePath);
    if (!dir.exists()) {
        dir.mkpath(basePath);
    }

    return dir.filePath("config.json");
}
} // namespace

Application::Application(const QString& configPath, QObject* parent)
    : QObject(parent)
    , m_configPath(resolveConfigPath(configPath))
    , m_configManager(std::make_unique<core::ConfigManager>()) {
    m_snapshotTimer.setInterval(1'000);
    m_snapshotTimer.setTimerType(Qt::CoarseTimer);
    connect(&m_snapshotTimer, &QTimer::timeout, this, &Application::updateSnapshot);
}

Application::~Application() {
    shutdown();
}

bool Application::initialize() {
    if (m_initialized) {
        core::Logger::warn("Application already initialized");
        return true;
    }

    core::Logger::info("Initializing application subsystems");

    if (!loadConfiguration()) {
        core::Logger::warn("Continuing with default configuration");
    }

    if (!initializeManagers()) {
        core::Logger::error("Critical subsystem initialization failed");
        return false;
    }

    // Show non-critical initialization warnings to the user
    if (!m_initWarnings.isEmpty()) {
        core::Logger::warn(QStringLiteral("Subsystem warnings during startup:\n  - %1")
            .arg(m_initWarnings.join("\n  - ")));
    }

    m_mainWindow = std::make_unique<ui::MainWindow>();
    m_mainWindow->setVideoEngine(m_videoEngine);
    m_mainWindow->setDisplayManager(m_displayManager);
    m_mainWindow->setGPUManager(m_gpuManager);
    m_mainWindow->setAIProcessor(m_aiProcessor);
    m_mainWindow->setInputManager(m_inputManager);
    m_mainWindow->setMixBus(m_mixBus.get());
    m_mainWindow->setAudioEngine(m_audioMixer.get());
    m_mainWindow->setTranslationManager(m_translationManager);

    // Pass the output window manager (must be after MainWindow::initialize
    // creates the sidebar pages, so we do it right after initialize below)

    if (!m_mainWindow->initialize()) {
        core::Logger::error("Failed to initialize main window");
        m_mainWindow.reset();
        return false;
    }

    // Now the UI pages exist — wire up the output window manager
    m_mainWindow->setOutputWindowManager(m_outputWindowMgr.get());

    // Wire up the output router (LED wall, virtual outputs)
    m_mainWindow->setOutputRouter(m_outputRouter.get());

    // Wire up recording engine and stream output
    m_mainWindow->setRecordingEngine(m_recordingEngine.get());
    m_mainWindow->setStreamOutput(m_streamOutput.get());

    // Wire up performance monitor (after initialize creates the page)
    m_mainWindow->setPerformanceMonitor(m_perfMonitor.get());

    // Wire up project manager and error recovery
    m_mainWindow->setProjectManager(m_projectManager.get());
    m_mainWindow->setErrorRecoveryManager(m_errorRecovery.get());

    // Wire up dependency manager
    m_mainWindow->setDependencyManager(m_dependencyManager.get());

    // Wire up NDI manager + NDI output
    if (m_ndiManager && m_ndiManager->isNDIAvailable()) {
        // Create NDI output sender (program feed visible on network)
        m_ndiOutput = std::make_unique<video::NDISender>(
            m_ndiManager.get(),
            QStringLiteral("LEDWall Pro Mixer - Program"));
    }
    m_mainWindow->setNDIManager(m_ndiManager.get(),
                                m_ndiOutput ? m_ndiOutput.get() : nullptr);

    // Wire up MIDI manager, mapping, and LED feedback
    m_mainWindow->setMIDIManager(m_midiManager.get(),
                                 m_midiMapping.get(),
                                 m_midiLedFeedback.get());

    // Wire up HID controller manager
    m_mainWindow->setHIDControllerManager(m_hidControllerManager.get());

    // Wire up MultiView renderer
    if (m_multiViewRenderer) {
        m_multiViewRenderer->setMixBus(m_mixBus.get());
        m_mainWindow->setMultiViewRenderer(m_multiViewRenderer.get());
    }

    // Wire up Macro Engine
    if (m_macroEngine) {
        m_macroEngine->setMixBus(m_mixBus.get());
        m_macroEngine->setAudioMixer(m_audioMixer.get());
        m_macroEngine->setRecordingEngine(m_recordingEngine.get());
        m_macroEngine->setStreamOutput(m_streamOutput.get());
        m_macroEngine->setOutputWindowManager(m_outputWindowMgr.get());
        m_macroEngine->setMultiViewRenderer(m_multiViewRenderer.get());
        m_macroEngine->setInputManager(m_inputManager.get());
        m_mainWindow->setMacroEngine(m_macroEngine.get());
    }

    connectSignals();
    m_snapshotTimer.start();

    m_initialized = true;

    core::Logger::info("Application subsystems ready");
    return true;
}

void Application::show() {
    if (m_mainWindow) {
        m_mainWindow->show();

        // Engage Windows system guard — PGM protection & update/restart blocking
        if (!m_systemGuard) {
            m_systemGuard = std::make_unique<core::WindowsSystemGuard>();
            m_systemGuard->engage(m_mainWindow->winId());
            core::Logger::info(m_systemGuard->statusSummary());
        }

        // Show non-critical initialization warnings after the window is visible
        if (!m_initWarnings.isEmpty()) {
            QMessageBox::warning(m_mainWindow.get(),
                QStringLiteral("LEDWall Pro Mixer — Startup Warnings"),
                QStringLiteral("Some subsystems could not be initialized:\n\n• %1\n\n"
                               "The application will continue, but some features may be unavailable.")
                    .arg(m_initWarnings.join(QStringLiteral("\n• "))));
        }
    }
}

void Application::shutdown() {
    if (!m_initialized) {
        return;
    }

    core::Logger::info("Shutting down application");

    // Disengage system guard first — restore Windows services
    if (m_systemGuard) {
        m_systemGuard->disengage();
        m_systemGuard.reset();
    }

    m_snapshotTimer.stop();

    if (m_mainWindow) {
        m_mainWindow->shutdown();
        m_mainWindow.reset();
    }

    // Shutdown performance monitor
    if (m_perfMonitor) {
        m_perfMonitor->shutdown();
        m_perfMonitor.reset();
    }

    // Shutdown adaptive quality controller (before thermal monitor)
    if (m_adaptiveQuality) {
        m_adaptiveQuality->shutdown();
        m_adaptiveQuality.reset();
    }

    // Shutdown application watchdog
    if (m_watchdog) {
        m_watchdog->stopMonitoring();
        m_watchdog.reset();
    }

    // Shutdown thermal monitor
    if (m_thermalMonitor) {
        m_thermalMonitor->shutdown();
        m_thermalMonitor.reset();
    }

    // Shutdown memory budget manager
    m_memoryBudget.reset();

    // Shutdown project manager (auto-save flush)
    if (m_projectManager) {
        m_projectManager->shutdown();
        m_projectManager.reset();
    }

    // Shutdown error recovery
    if (m_errorRecovery) {
        m_errorRecovery->shutdown();
        m_errorRecovery.reset();
    }

    // Shutdown dependency manager
    if (m_dependencyManager) {
        m_dependencyManager->shutdown();
        m_dependencyManager.reset();
    }

    // Shutdown recording / streaming before other subsystems
    if (m_streamOutput) {
        m_streamOutput->stopStream();
        m_streamOutput.reset();
    }
    if (m_recordingEngine) {
        m_recordingEngine->shutdown();
        m_recordingEngine.reset();
    }

#ifdef HAVE_WEBSOCKETS
    if (m_remoteControl) {
        m_remoteControl->shutdown();
        m_remoteControl.reset();
    }
#endif

    // Shutdown HDR pipeline
    m_hdrPipeline.reset();

    if (m_aiProcessor) {
        m_aiProcessor->shutdown();
        m_aiProcessor.reset();
    }

    // Shutdown MacroEngine before its dependencies (holds raw pointers to managers)
    if (m_macroEngine) {
        m_macroEngine->stopMacro();
        m_macroEngine.reset();
    }

    if (m_displayManager) {
        // Shutdown OutputRouter before closing output windows
        if (m_outputRouter) {
            m_outputRouter->shutdown();
            m_outputRouter.reset();
        }

        // Close all fullscreen windows before shutting down display manager
        if (m_outputWindowMgr) {
            m_outputWindowMgr->closeAll();
            m_outputWindowMgr.reset();
        }

        // Shutdown MixBus before display manager (compositor holds GL context)
        if (m_mixBus) {
            m_mixBus->shutdown();
            m_mixBus.reset();
        }

        // Shutdown AudioMixer
        if (m_audioMixer) {
            m_audioMixer->shutdown();
            m_audioMixer.reset();
        }

        m_displayManager->shutdown();
        m_displayManager.reset();
    }

    if (m_videoEngine) {
        m_videoEngine->shutdown();
        m_videoEngine.reset();
    }

    if (m_inputManager) {
        m_inputManager->shutdown();
        m_inputManager.reset();
    }

    if (m_proVideoIO) {
        m_proVideoIO->shutdown();
        m_proVideoIO.reset();
    }

    // Shutdown NDI output first, then manager
    if (m_ndiOutput) {
        m_ndiOutput->closeOutput();
        m_ndiOutput.reset();
    }
    if (m_ndiManager) {
        m_ndiManager->shutdown();
        m_ndiManager.reset();
    }

    // Shutdown MIDI subsystem
    if (m_midiLedFeedback) {
        m_midiLedFeedback->stop();
        m_midiLedFeedback.reset();
    }
    if (m_midiMapping) {
        m_midiMapping.reset();
    }
    if (m_midiManager) {
        m_midiManager->shutdown();
        m_midiManager.reset();
    }

    if (m_hidControllerManager) {
        m_hidControllerManager->shutdown();
        m_hidControllerManager.reset();
    }

    if (m_multiViewRenderer) {
        m_multiViewRenderer->shutdown();
        m_multiViewRenderer.reset();
    }

    if (m_gpuManager) {
        m_gpuManager->shutdown();
        m_gpuManager.reset();
    }

    m_initialized = false;
    core::Logger::info("Shutdown complete");
}

bool Application::loadConfiguration() {
    if (!m_configManager) {
        return false;
    }

    if (m_configPath.isEmpty()) {
        core::Logger::warn("No configuration path provided");
        return false;
    }

    ensureConfigurationFile();

    if (!m_configManager->loadFromFile(m_configPath)) {
        core::Logger::warn(QStringLiteral("Unable to load configuration from %1").arg(m_configPath));
        return false;
    }

    // Validate configuration and log warnings/errors
    m_configManager->validateAndLog();

    core::Logger::info(QStringLiteral("Configuration loaded from %1").arg(m_configPath));
    return true;
}

bool Application::initializeManagers() {
    m_initWarnings.clear();

    // MemoryBudgetManager — RAM-aware buffer & pool sizing (must be early)
    m_memoryBudget = std::make_unique<core::MemoryBudgetManager>();
    if (m_memoryBudget->initialize()) {
        core::Logger::info(m_memoryBudget->summary());
    } else {
        core::Logger::warn("Memory budget manager initialization failed — using conservative defaults");
    }

    // CPUOptimizer — CPUID-based CPU detection & thread scheduling
    m_cpuOptimizer = std::make_unique<core::CPUOptimizer>();
    if (m_cpuOptimizer->initialize()) {
        core::Logger::info("CPU optimization profile ready");
    } else {
        core::Logger::warn("CPU optimizer initialization failed — using default thread settings");
    }

    m_gpuManager = std::make_shared<gpu::GPUManager>();
    if (!m_gpuManager->initialize()) {
        core::Logger::warn("GPU manager initialization failed; continuing with fallback");
    }

    // GPUOptimizer — GPU series classification & performance hints
    m_gpuOptimizer = std::make_unique<core::GPUOptimizer>();
    if (m_gpuManager && m_gpuManager->isInitialized()) {
        const auto primary = m_gpuManager->primaryAdapter();
        if (!m_gpuOptimizer->initialize(primary)) {
            core::Logger::warn("GPU optimizer initialization failed — using default GPU settings");
        }
    }

    // HardwareConfigManager — unified CPU+GPU+RAM profile
    m_hardwareConfig = std::make_unique<core::HardwareConfigManager>();
    if (m_cpuOptimizer && m_gpuOptimizer && m_gpuManager && m_memoryBudget) {
        if (!m_hardwareConfig->initialize(m_cpuOptimizer.get(), m_gpuOptimizer.get(),
                                          m_gpuManager.get(), m_memoryBudget.get())) {
            core::Logger::warn("Hardware config manager initialization failed — using defaults");
        }
    }

    m_videoEngine = std::make_shared<video::VideoEngine>();
    if (!m_videoEngine->initialize()) {
        m_initWarnings << QStringLiteral("Video engine initialization failed — video playback may not work");
        core::Logger::warn("Video engine initialization failed");
    }

    // InputManager — manages all input sources, codecs, capture devices
    // Pass GPUManager for HW-accelerated decode (NVDEC/AMF/QSV/D3D11VA)
    m_inputManager = std::make_shared<video::InputManager>();
    if (m_memoryBudget && m_memoryBudget->isInitialized()) {
        m_inputManager->setMaxSources(m_memoryBudget->budget().maxInputSources);
    }
    if (!m_inputManager->initialize(m_gpuManager.get())) {
        m_initWarnings << QStringLiteral("Input manager initialization failed — some video sources may not work");
        core::Logger::warn("Input manager initialization failed");
    }

    // ProVideoIOManager — Blackmagic DeckLink + AJA professional I/O detection
    m_proVideoIO = std::make_unique<video::ProVideoIOManager>();
    if (!m_proVideoIO->initialize()) {
        core::Logger::info("ProVideo I/O initialization skipped — professional capture hardware unavailable");
    } else {
        core::Logger::info(m_proVideoIO->statusSummary());
    }

    // NDIManager — NDI network video I/O (dynamic DLL loading, non-fatal)
    m_ndiManager = std::make_unique<video::NDIManager>();
    if (!m_ndiManager->initialize()) {
        core::Logger::info("NDI initialization skipped");
    } else {
        core::Logger::info(m_ndiManager->statusSummary());
    }

    // Wire NDIManager into InputManager for addNDISource()
    if (m_inputManager && m_ndiManager) {
        m_inputManager->setNDIManager(m_ndiManager.get());
    }

    m_displayManager = std::make_shared<display::DisplayManager>();
    if (!m_displayManager->initialize()) {
        m_initWarnings << QStringLiteral("Display manager initialization failed — output monitors may not be detected");
        core::Logger::warn("Display manager initialization failed");
    }

    // OutputWindowManager — manages fullscreen output windows
    m_outputWindowMgr = std::make_unique<display::OutputWindowManager>(m_displayManager.get());

    // Apply GPU performance hints to output windows (swap interval, render Hz)
    if (m_gpuManager && m_gpuManager->isInitialized()) {
        m_outputWindowMgr->applyPerformanceHints(m_gpuManager->performanceHints());
    }

    // OutputRouter — routes composited frames to LED walls, Spout, NDI, etc.
    m_outputRouter = std::make_unique<display::OutputRouter>();
    if (!m_outputRouter->initialize(m_outputWindowMgr.get())) {
        m_initWarnings << QStringLiteral("Output router initialization failed — virtual outputs may not work");
        core::Logger::warn("Output router initialization failed");
    }

    // MultiViewRenderer — multi-view grid output (PVW + PGM + sources on one monitor)
    m_multiViewRenderer = std::make_unique<display::MultiViewRenderer>();
    m_multiViewRenderer->setInputManager(m_inputManager.get());
    core::Logger::info("MultiView renderer created (GL init deferred until first render)");

    // MixBus — compositing pipeline: Scenes → Compositor → Transitions → Program output
    // CRITICAL: If this fails, the entire compositing pipeline is down (no video output).
    m_mixBus = std::make_unique<compositing::MixBus>();
    if (!m_mixBus->initialize(m_inputManager.get(), m_outputWindowMgr.get())) {
        core::Logger::error("MixBus initialization failed — compositing pipeline unavailable");
        return false;  // Fatal — no point continuing without the compositing pipeline
    }

    // AudioMixer — audio engine: per-channel mixing, VU metering, WASAPI output
    m_audioMixer = std::make_unique<audio::AudioMixer>();
    if (!m_audioMixer->initialize()) {
        m_initWarnings << QStringLiteral("Audio mixer initialization failed — audio playback/monitoring will not work");
        core::Logger::warn("Audio mixer initialization failed");
    }

    m_aiProcessor = std::make_shared<ai::AIProcessor>();
    m_aiProcessor->setGPUManager(m_gpuManager);
    if (!m_aiProcessor->initialize()) {
        core::Logger::info("AI processor initialization skipped — AI features unavailable");
    }

    // RecordingEngine — records program output to file (MP4/MKV/MOV)
    m_recordingEngine = std::make_unique<recording::RecordingEngine>();
    if (!m_recordingEngine->initialize()) {
        core::Logger::info("Recording engine initialization failed — recording may not work");
    }

    // StreamOutput — live streaming to RTMP/SRT
    m_streamOutput = std::make_unique<recording::StreamOutput>();

    // HDRPipeline — 10-bit / HDR rendering path (GL_RGBA16F FBOs, PQ/HLG transfer)
    m_hdrPipeline = std::make_unique<compositing::HDRPipeline>();
    core::Logger::info("HDR pipeline created (disabled by default, enable via config)");

#ifdef HAVE_WEBSOCKETS
    // RemoteControlServer — WebSocket + REST API for external control
    m_remoteControl = std::make_unique<remote::RemoteControlServer>();
    m_remoteControl->setMixBus(m_mixBus.get());
    m_remoteControl->setAudioMixer(m_audioMixer.get());
    m_remoteControl->setRecordingEngine(m_recordingEngine.get());
    m_remoteControl->setStreamOutput(m_streamOutput.get());
    m_remoteControl->setInputManager(m_inputManager.get());
    if (m_remoteControl->initialize()) {
        core::Logger::info("Remote Control API started (WS:9800, HTTP:9801)");
    } else {
        m_initWarnings << QStringLiteral("Remote control API initialization failed");
        core::Logger::warn("Remote control server initialization failed");
    }
#endif

    // PerformanceMonitor — system + application metrics
    m_perfMonitor = std::make_unique<core::PerformanceMonitor>();
    m_perfMonitor->setGPUManager(m_gpuManager);
    if (m_perfMonitor->initialize()) {
        m_perfMonitor->startMonitoring(1000);
    } else {
        core::Logger::info("Performance monitor initialization failed — metrics unavailable");
    }

    // ThermalMonitor — GPU temperature monitoring for hardware protection
    m_thermalMonitor = std::make_unique<core::ThermalMonitor>();
    m_thermalMonitor->setGPUManager(m_gpuManager);
    if (m_thermalMonitor->initialize()) {
        m_thermalMonitor->startMonitoring(2000); // Poll every 2 seconds
        core::Logger::info(m_thermalMonitor->statusSummary());
    } else {
        core::Logger::info("Thermal monitor initialization skipped — GPU temp monitoring unavailable");
    }

    // AdaptiveQualityController — runtime quality adaptation for hyper-stability
    m_adaptiveQuality = std::make_unique<core::AdaptiveQualityController>();
    m_adaptiveQuality->setPerformanceMonitor(m_perfMonitor.get());
    if (m_adaptiveQuality->initialize()) {
        core::Logger::info(m_adaptiveQuality->statusSummary());
    } else {
        core::Logger::info("Adaptive quality controller initialization failed");
    }

    // Wire thermal monitor → adaptive quality controller
    if (m_thermalMonitor && m_thermalMonitor->isAvailable() && m_adaptiveQuality) {
        connect(m_thermalMonitor.get(), &core::ThermalMonitor::temperatureUpdated,
                m_adaptiveQuality.get(), &core::AdaptiveQualityController::updateGPUTemperature);
    }

    // ApplicationWatchdog — freeze detection (monitors MixBus heartbeat)
    m_watchdog = std::make_unique<core::ApplicationWatchdog>();
    m_watchdog->setTimeoutThresholdMs(5000);
    m_watchdog->startMonitoring(1000);
    core::Logger::info("Application watchdog started");

    // ErrorRecoveryManager — subsystem health, auto-recovery
    m_errorRecovery = std::make_unique<core::ErrorRecoveryManager>();
    m_errorRecovery->setGPUManager(m_gpuManager);
    m_errorRecovery->setVideoEngine(m_videoEngine);
    if (!m_errorRecovery->initialize()) {
        core::Logger::info("Error recovery manager initialization failed");
    }

    // ProjectManager — project serialization, auto-save, recent files
    m_projectManager = std::make_unique<core::ProjectManager>();
    m_projectManager->setInputManager(m_inputManager);
    m_projectManager->setMixBus(m_mixBus.get());
    m_projectManager->setAudioMixer(m_audioMixer.get());
    if (!m_projectManager->initialize()) {
        core::Logger::info("Project manager initialization failed — save/load may not work");
    }

    // DependencyManager — detect, download, install external dependencies
    m_dependencyManager = std::make_unique<core::DependencyManager>();
    if (!m_dependencyManager->initialize()) {
        core::Logger::info("Dependency manager initialization failed");
    }

    // MIDIManager — MIDI controller input/output (WinMM)
    m_midiManager = std::make_unique<core::MIDIManager>();
    if (!m_midiManager->initialize()) {
        core::Logger::info("MIDI manager initialization skipped — no MIDI devices");
    }

    // MIDIMapping — maps MIDI events to application actions
    m_midiMapping = std::make_unique<core::MIDIMapping>();
    m_midiMapping->setMIDIManager(m_midiManager.get());

    // MIDILedFeedback — drives controller LEDs from app state
    m_midiLedFeedback = std::make_unique<core::MIDILedFeedback>();
    m_midiLedFeedback->setMIDIManager(m_midiManager.get());
    m_midiLedFeedback->setMIDIMapping(m_midiMapping.get());

    // HIDControllerManager — USB HID controllers (Stream Deck, X-Keys, ShuttlePRO)
    m_hidControllerManager = std::make_unique<core::HIDControllerManager>();
    if (!m_hidControllerManager->initialize()) {
        core::Logger::info("HID controller manager initialization skipped — no HID devices");
    }

    // MacroEngine — scriptable action dispatch + macro automation
    m_macroEngine = std::make_unique<core::MacroEngine>();
    core::Logger::info("MacroEngine created");

    // Log summary of initialization status
    const int warningCount = m_initWarnings.size();
    if (warningCount > 0) {
        core::Logger::warn(QStringLiteral("Subsystem initialization completed with %1 warning(s)")
            .arg(warningCount));
    } else {
        core::Logger::info("All subsystems initialized successfully");
    }

    return true;  // Always continue — non-critical failures are collected as warnings
}

void Application::connectSignals() {
    if (!m_mainWindow) {
        return;
    }

    connect(this, &Application::emergencyStopRequested, m_mainWindow.get(), &ui::MainWindow::handleEmergencyStop);
    connect(m_mainWindow.get(), &ui::MainWindow::configurationChanged, this, &Application::reloadConfiguration);

    // ── Thermal emergency stop ────────────────────────────────────
    // If GPU temperature exceeds shutdown threshold, trigger emergency stop
    if (m_thermalMonitor && m_thermalMonitor->isAvailable()) {
        connect(m_thermalMonitor.get(), &core::ThermalMonitor::thermalShutdown,
                this, [this](double temp) {
            core::Logger::error(QStringLiteral("THERMAL EMERGENCY: GPU at %1°C — requesting emergency stop")
                .arg(temp, 0, 'f', 1));
            emit emergencyStopRequested();
        });
    }

    // ── Adaptive quality → logging ────────────────────────────────
    if (m_adaptiveQuality) {
        connect(m_adaptiveQuality.get(), &core::AdaptiveQualityController::performanceCritical,
                this, [](const QString& reason) {
            core::Logger::warn(QStringLiteral("Adaptive quality: %1").arg(reason));
        });
    }

    // ── Frame Delivery Pipeline (Phase 17) ────────────────────────
    // Connect MixBus program output → OutputWindowManager → FullscreenOutputWindows
    // This is the CRITICAL path: compositor FBO texture → fullscreen display.
    if (m_mixBus && m_outputWindowMgr) {
        connect(m_mixBus.get(), &compositing::MixBus::programFrameReady,
                m_outputWindowMgr.get(), &display::OutputWindowManager::deliverProgramTexture,
                Qt::DirectConnection);
        core::Logger::info("Frame delivery pipeline connected: MixBus → OutputWindowManager");
    }

    // Connect MixBus program output → OutputRouter (for virtual outputs: Spout, NDI, etc.)
    // OutputRouter needs CPU readback, so we connect to a readback path.
    // (Future: OutputRouter can also receive GPU textures for zero-copy virtual output)

    // ── Application Watchdog — MixBus heartbeat ──────────────────
    // Feed render ticks into the watchdog; on freeze, request emergency stop.
    if (m_mixBus && m_watchdog) {
        connect(m_mixBus.get(), &compositing::MixBus::programFrameReady,
                m_watchdog.get(), &core::ApplicationWatchdog::notifyHeartbeat,
                Qt::DirectConnection);
        connect(m_watchdog.get(), &core::ApplicationWatchdog::freezeDetected,
                this, [this](qint64 elapsedMs) {
            core::Logger::error(QStringLiteral("WATCHDOG: Pipeline frozen for %1 ms — requesting emergency stop")
                .arg(elapsedMs));
            emit emergencyStopRequested();
        });
        connect(m_watchdog.get(), &core::ApplicationWatchdog::freezeRecovered,
                this, [](qint64 durationMs) {
            core::Logger::info(QStringLiteral("WATCHDOG: Pipeline recovered after %1 ms freeze").arg(durationMs));
        });
    }
}

void Application::updateSnapshot() {
    if (!m_mainWindow || !m_videoEngine) {
        return;
    }

    ui::MainWindow::PerformanceSnapshot snapshot;
    snapshot.activeCompositors = m_inputManager ? m_inputManager->sourceCount() : m_videoEngine->sourceCount();
    snapshot.primaryGPUName = m_gpuManager ? m_gpuManager->primaryAdapterName() : QStringLiteral("Unknown GPU");
    snapshot.displayCount = m_displayManager ? m_displayManager->displayCount() : 0;
    snapshot.loadedAIModels = m_aiProcessor ? m_aiProcessor->modelCount() : 0;

    m_mainWindow->presentPerformanceSnapshot(snapshot);
}

void Application::reloadConfiguration() {
    core::Logger::info("Reloading configuration");
    loadConfiguration();
}

bool Application::ensureConfigurationFile() {
    if (m_configPath.isEmpty()) {
        return false;
    }

    QFileInfo targetInfo(m_configPath);
    QDir targetDir = targetInfo.dir();
    if (!targetDir.exists()) {
        if (!targetDir.mkpath(".")) {
            core::Logger::warn(QStringLiteral("Unable to create configuration directory: %1").arg(targetDir.absolutePath()));
            return false;
        }
    }

    if (targetInfo.exists()) {
        return true;
    }

    if (!copyDefaultConfiguration(targetInfo.absoluteFilePath())) {
        core::Logger::warn("Default configuration template unavailable; continuing without persisted configuration");
        return false;
    }

    core::Logger::info(QStringLiteral("Default configuration created at %1").arg(targetInfo.absoluteFilePath()));
    return true;
}

bool Application::copyDefaultConfiguration(const QString& destinationPath) const {
    const QString templatePath = defaultConfigTemplatePath();
    if (templatePath.isEmpty()) {
        return false;
    }

    QFile source(templatePath);
    if (!source.open(QIODevice::ReadOnly)) {
        core::Logger::warn(QStringLiteral("Unable to open default configuration template: %1").arg(templatePath));
        return false;
    }

    QFile destination(destinationPath);
    if (!destination.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        core::Logger::warn(QStringLiteral("Unable to create configuration file: %1").arg(destinationPath));
        return false;
    }

    const QByteArray data = source.readAll();
    destination.write(data);
    destination.close();
    return true;
}

QString Application::defaultConfigTemplatePath() const {
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        appDir + "/config/default.json",
        appDir + "/../config/default.json",
        appDir + "/../../config/default.json"
    };

    for (const QString& candidate : candidates) {
        QFileInfo info(candidate);
        if (info.exists() && info.isFile()) {
            return QDir::cleanPath(info.absoluteFilePath());
        }
    }

    return {};
}

} // namespace LEDWallProMixer
