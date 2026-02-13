#pragma once

#include <QObject>
#include <QTimer>
#include <QString>
#include <QStringList>
#include <memory>

namespace core {
class ConfigManager;
class TranslationManager;
class PerformanceMonitor;
class ProjectManager;
class ErrorRecoveryManager;
class WindowsSystemGuard;
class DependencyManager;
class MIDIManager;
class MIDIMapping;
class MIDILedFeedback;
class HIDControllerManager;
class MacroEngine;
class AdaptiveQualityController;
class ThermalMonitor;
class ApplicationWatchdog;
class MemoryBudgetManager;
class CPUOptimizer;
class GPUOptimizer;
class HardwareConfigManager;
}

namespace gpu {
class GPUManager;
}

namespace video {
class VideoEngine;
class InputManager;
class ProVideoIOManager;
class NDIManager;
class NDISender;
}

namespace display {
class DisplayManager;
class OutputWindowManager;
class OutputRouter;
class MultiViewRenderer;
}

namespace ai {
class AIProcessor;
}

namespace compositing {
class MixBus;
class HDRPipeline;
}

namespace audio {
class AudioMixer;
}

namespace recording {
class RecordingEngine;
class StreamOutput;
}

#ifdef HAVE_WEBSOCKETS
namespace remote {
class RemoteControlServer;
}
#endif

namespace ui {
class MainWindow;
}

namespace LEDWallProMixer {

class Application : public QObject {
    Q_OBJECT

public:
    explicit Application(const QString& configPath, QObject* parent = nullptr);
    ~Application() override;

    bool initialize();
    void show();
    void shutdown();

    void setTranslationManager(core::TranslationManager* mgr) { m_translationManager = mgr; }

signals:
    void emergencyStopRequested();

private slots:
    void updateSnapshot();
    void reloadConfiguration();

private:
    bool loadConfiguration();
    bool initializeManagers();
    void connectSignals();
    bool ensureConfigurationFile();
    bool copyDefaultConfiguration(const QString& destinationPath) const;
    QString defaultConfigTemplatePath() const;

    core::TranslationManager* m_translationManager = nullptr;
    QString m_configPath;
    std::unique_ptr<core::ConfigManager> m_configManager;
    std::shared_ptr<gpu::GPUManager> m_gpuManager;
    std::shared_ptr<video::VideoEngine> m_videoEngine;
    std::shared_ptr<video::InputManager> m_inputManager;
    std::unique_ptr<video::ProVideoIOManager> m_proVideoIO;
    std::unique_ptr<video::NDIManager> m_ndiManager;
    std::unique_ptr<video::NDISender> m_ndiOutput;
    std::shared_ptr<display::DisplayManager> m_displayManager;
    std::unique_ptr<display::OutputWindowManager> m_outputWindowMgr;
    std::unique_ptr<display::OutputRouter> m_outputRouter;
    std::unique_ptr<display::MultiViewRenderer> m_multiViewRenderer;
    std::unique_ptr<compositing::MixBus> m_mixBus;
    std::unique_ptr<compositing::HDRPipeline> m_hdrPipeline;
    std::unique_ptr<audio::AudioMixer> m_audioMixer;
    std::shared_ptr<ai::AIProcessor> m_aiProcessor;
    std::unique_ptr<recording::RecordingEngine> m_recordingEngine;
    std::unique_ptr<recording::StreamOutput> m_streamOutput;
    std::unique_ptr<core::PerformanceMonitor> m_perfMonitor;
    std::unique_ptr<core::ProjectManager> m_projectManager;
    std::unique_ptr<core::ErrorRecoveryManager> m_errorRecovery;
    std::unique_ptr<core::WindowsSystemGuard> m_systemGuard;
    std::unique_ptr<core::DependencyManager> m_dependencyManager;
    std::unique_ptr<core::MIDIManager> m_midiManager;
    std::unique_ptr<core::MIDIMapping> m_midiMapping;
    std::unique_ptr<core::MIDILedFeedback> m_midiLedFeedback;
    std::unique_ptr<core::HIDControllerManager> m_hidControllerManager;
    std::unique_ptr<core::MacroEngine> m_macroEngine;
    std::unique_ptr<core::AdaptiveQualityController> m_adaptiveQuality;
    std::unique_ptr<core::ThermalMonitor> m_thermalMonitor;
    std::unique_ptr<core::ApplicationWatchdog> m_watchdog;
    std::unique_ptr<core::MemoryBudgetManager> m_memoryBudget;
    std::unique_ptr<core::CPUOptimizer> m_cpuOptimizer;
    std::unique_ptr<core::GPUOptimizer> m_gpuOptimizer;
    std::unique_ptr<core::HardwareConfigManager> m_hardwareConfig;
#ifdef HAVE_WEBSOCKETS
    std::unique_ptr<remote::RemoteControlServer> m_remoteControl;
#endif
    std::unique_ptr<ui::MainWindow> m_mainWindow;

    QTimer m_snapshotTimer;
    bool m_initialized{false};
    QStringList m_initWarnings;  ///< Non-critical init failures to show user
};

} // namespace LEDWallProMixer