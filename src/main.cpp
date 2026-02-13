#include <QApplication>
#include <QCommandLineParser>
#include <QMessageBox>
#include <QSettings>
#include <QStandardPaths>
#include <QSurfaceFormat>
#include <memory>

// ═══════════════════════════════════════════════════════════════════════════════
//  Force discrete GPU on dual-GPU laptops (NVIDIA Optimus / AMD PowerXpress)
//  These exports tell the GPU driver to prefer the high-performance adapter.
// ═══════════════════════════════════════════════════════════════════════════════
#ifdef Q_OS_WIN
#  include <windows.h>
extern "C" {
    __declspec(dllexport) DWORD NvOptimusEnablement                  = 1;
    __declspec(dllexport) int   AmdPowerXpressRequestHighPerformance = 1;
}
#endif

#if defined(__has_include)
#  if __has_include(<vulkan/vulkan.h>)
#    define LEDWALL_HAS_VULKAN_HEADERS 1
#  endif
#endif

#ifndef LEDWALL_HAS_VULKAN_HEADERS
#  define LEDWALL_HAS_VULKAN_HEADERS 0
#endif

#if QT_CONFIG(vulkan) && LEDWALL_HAS_VULKAN_HEADERS
#  include <QtGui/qvulkaninstance.h>
#  include <QVersionNumber>
#  define LEDWALL_ENABLE_VULKAN 1
#else
#  define LEDWALL_ENABLE_VULKAN 0
#endif

#include "application.h"
#include "core/logger.h"
#include "core/system_info.h"
#include "core/translation_manager.h"

void setupOpenGL() {
    // Request OpenGL 3.3 Core — the minimum version actually used by our shaders.
    // All inline GLSL uses #version 330 core; all GL API calls are 3.0–3.3.
    // We do NOT request 4.6: many Intel iGPUs (UHD 620/630, Iris) only support
    // up to 4.5, and requesting an unavailable version fails context creation.
    QSurfaceFormat format;
    format.setVersion(3, 3);
    format.setProfile(QSurfaceFormat::CoreProfile);
    format.setRenderableType(QSurfaceFormat::OpenGL);
    format.setSwapBehavior(QSurfaceFormat::TripleBuffer);
    format.setSwapInterval(0); // Disable VSync for minimal latency
    format.setSamples(0); // No multisampling for performance
    format.setRedBufferSize(8);
    format.setGreenBufferSize(8);
    format.setBlueBufferSize(8);
    format.setAlphaBufferSize(8);
    format.setDepthBufferSize(24);
    format.setStencilBufferSize(8);
    QSurfaceFormat::setDefaultFormat(format);
}

void setupVulkan() {
#if LEDWALL_ENABLE_VULKAN
    static std::unique_ptr<QVulkanInstance> vulkanInstance;
    if (vulkanInstance) {
        return;
    }

    auto instance = std::make_unique<QVulkanInstance>();
    instance->setApiVersion(QVersionNumber(1, 3));
    if (!instance->create()) {
        core::Logger::warn("Unable to create Vulkan instance; continuing without Vulkan backend");
        return;
    }

    core::Logger::info("Vulkan instance created successfully");
    vulkanInstance = std::move(instance);
#else
    core::Logger::info("Vulkan headers unavailable or Qt built without Vulkan support; skipping Vulkan initialization");
#endif
}

int main(int argc, char *argv[]) {
    // High DPI scaling is enabled by default in Qt 6 — no attributes needed.
    
    // CRITICAL: Enable OpenGL context sharing across all QOpenGLWidgets.
    // Without this, textures created in the Compositor's off-screen context
    // are invisible to FullscreenOutputWindow contexts (frame delivery fails).
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);

    // Force dedicated GPU on dual-GPU systems
    qputenv("QT_OPENGL", "desktop");
    qputenv("QSG_RHI_BACKEND", "automatic");

    // CRITICAL: Set the default surface format BEFORE constructing QApplication.
    // Qt creates the shared OpenGL context during QApplication ctor; setting the
    // format after that has no effect, causing context creation failures.
    setupOpenGL();

    QApplication app(argc, argv);
    
    // Application metadata
    app.setApplicationName("LEDWall Pro Mixer");
    app.setApplicationVersion("3.0.0");
    app.setOrganizationName("LEDWall Pro");
    
    // Command line parsing
    QCommandLineParser parser;
    parser.setApplicationDescription("Professional LED Wall Video Mixing Software");
    parser.addHelpOption();
    parser.addVersionOption();
    
    QCommandLineOption configOption({"c", "config"}, 
        "Configuration file path", "file");
    parser.addOption(configOption);
    
    QCommandLineOption debugOption("debug", "Enable debug logging");
    parser.addOption(debugOption);
    
    parser.process(app);
    
    // Initialize logging
    const QString logLevel = parser.isSet(debugOption) ? QStringLiteral("DEBUG") : QStringLiteral("INFO");
    if (logLevel.compare("DEBUG", Qt::CaseInsensitive) == 0) {
        core::Logger::setLevel(core::Logger::Level::Debug);
    } else {
        core::Logger::setLevel(core::Logger::Level::Info);
    }
    
    core::Logger::info("Starting LEDWall Pro Mixer v3.0.0");
    
    // System information
    core::SystemInfo::logSystemSummary();
    
    // Setup graphics APIs
    // Note: setupOpenGL() was already called before QApplication construction.
    setupVulkan();
    
    // ─── i18n: load translations based on system locale ─────────────────────
    core::TranslationManager translationManager;
    translationManager.initialize();  // auto-detects locale, loads .qm files

    // Restore persisted language preference (overrides system locale)
    {
        QSettings langSettings(QStringLiteral("LEDWallProMixer"), QStringLiteral("LEDWallProMixer"));
        const QString savedLang = langSettings.value("preferences/language").toString();
        if (!savedLang.isEmpty()) {
            translationManager.setLanguage(savedLang);
        }
    }

    // Create main application
    QString configPath = parser.value(configOption);
    if (configPath.isEmpty()) {
        configPath = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) 
                    + "/LEDWallProMixer/config.json";
    }
    
    LEDWallProMixer::Application mainApp(configPath);
    mainApp.setTranslationManager(&translationManager);
    
    if (!mainApp.initialize()) {
        core::Logger::error("Failed to initialize application");
        QMessageBox::critical(nullptr,
            QCoreApplication::translate("QObject", "LEDWall Pro Mixer — Startup Error"),
            QCoreApplication::translate("QObject",
                "The application failed to initialize.\n\n"
                "This is usually caused by:\n"
                "  • Missing or incompatible GPU drivers\n"
                "  • OpenGL 3.3 not supported by your GPU\n"
                "  • Missing Qt or FFmpeg libraries\n\n"
                "Check the log for details."));
        return -1;
    }
    
    core::Logger::info("Application initialized successfully");
    
    // Show main window
    mainApp.show();
    
    // Start event loop
    int result = app.exec();
    
    core::Logger::info("Application shutting down");
    mainApp.shutdown();
    
    return result;
}