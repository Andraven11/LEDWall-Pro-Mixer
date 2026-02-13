// ═══════════════════════════════════════════════════════════════════════════════
//  NDIManager — implementation
// ═══════════════════════════════════════════════════════════════════════════════
#include "video/ndi_manager.h"
#include "core/logger.h"

#ifdef _WIN32
#include <windows.h>          // LoadLibraryA, GetProcAddress, FreeLibrary
#else
#include <dlfcn.h>
#endif

#include <QMutexLocker>
#include <QCoreApplication>
#include <QDir>

namespace video {

// ─── Helpers ────────────────────────────────────────────────────────────────

namespace {

/// Resolve a function pointer from the NDI DLL.
template <typename FuncPtr>
bool resolveFunc(void* module, const char* name, FuncPtr& out)
{
#ifdef _WIN32
    out = reinterpret_cast<FuncPtr>(
        GetProcAddress(static_cast<HMODULE>(module), name));
#else
    out = reinterpret_cast<FuncPtr>(dlsym(module, name));
#endif
    return out != nullptr;
}

/// Candidate DLL paths to probe.
QStringList ndiDllCandidates()
{
    QStringList paths;

    // 1. NDI Runtime registry path (standard install)
#ifdef _WIN32
    // The NDI runtime installer puts the DLL path in the registry.
    // We also try the well-known install location.
    const char* runtimeDir = qgetenv("NDI_RUNTIME_DIR_V6");
    if (runtimeDir && runtimeDir[0]) {
        paths << QDir(QString::fromLocal8Bit(runtimeDir))
                     .filePath(QStringLiteral("Processing.NDI.Lib.x64.dll"));
    }

    // Fallback: standard NDI Runtime 6 install location
    paths << QStringLiteral("C:/Program Files/NDI/NDI 6 Runtime/Processing.NDI.Lib.x64.dll");
#endif

    // 2. Adjacent to the application binary
    const QString appDir = QCoreApplication::applicationDirPath();
    paths << QDir(appDir).filePath(QStringLiteral("Processing.NDI.Lib.x64.dll"));

    // 3. third_party/ndi in the source tree (dev convenience)
    paths << QDir(appDir).filePath(QStringLiteral("../../third_party/ndi/Processing.NDI.Lib.x64.dll"));

    // 4. System PATH (bare name — LoadLibrary will search %PATH%)
    paths << QStringLiteral("Processing.NDI.Lib.x64.dll");

    return paths;
}

} // anonymous namespace

// ─── Construction / Destruction ─────────────────────────────────────────────

NDIManager::NDIManager(QObject* parent)
    : QObject(parent) {}

NDIManager::~NDIManager()
{
    shutdown();
}

// ─── Lifecycle ──────────────────────────────────────────────────────────────

bool NDIManager::initialize()
{
    if (m_initialized)
        return true;

#ifdef HAVE_NDI
    core::Logger::info("NDIManager: initializing NDI subsystem (dynamic loading)");

    if (!loadLibrary()) {
        core::Logger::info("NDIManager: NDI Runtime DLL not found — NDI features disabled");
        m_initialized = true;   // non-fatal
        return true;
    }

    // Call NDIlib_initialize()
    if (fn_initialize && !fn_initialize()) {
        core::Logger::warn("NDIManager: NDIlib_initialize() returned false — NDI disabled");
        unloadLibrary();
        m_initialized = true;
        return true;
    }

    m_ndiLoaded = true;

    if (fn_version) {
        const char* ver = fn_version();
        core::Logger::info(QStringLiteral("NDIManager: NDI SDK loaded — version %1")
            .arg(ver ? QString::fromUtf8(ver) : QStringLiteral("unknown")));
    }

    // Start discovery automatically
    startDiscovery();

    m_initialized = true;
    return true;

#else
    // Compiled without ENABLE_NDI — feature completely off
    core::Logger::info("NDIManager: compiled without NDI support (ENABLE_NDI=OFF)");
    m_initialized = true;
    return true;
#endif
}

void NDIManager::shutdown()
{
    if (!m_initialized)
        return;

    core::Logger::info("NDIManager: shutting down");

    stopDiscovery();

#ifdef HAVE_NDI
    if (m_ndiLoaded) {
        if (fn_destroy)
            fn_destroy();
        m_ndiLoaded = false;
    }

    unloadLibrary();
#endif

    {
        QMutexLocker lock(&m_mutex);
        m_discoveredSources.clear();
    }

    m_initialized = false;
}

// ─── Status ─────────────────────────────────────────────────────────────────

QString NDIManager::ndiVersion() const
{
#ifdef HAVE_NDI
    if (m_ndiLoaded && fn_version) {
        const char* v = fn_version();
        if (v) return QString::fromUtf8(v);
    }
#endif
    return QStringLiteral("N/A");
}

QString NDIManager::statusSummary() const
{
    if (!m_initialized)
        return QStringLiteral("NDIManager: not initialized");

    if (!m_ndiLoaded)
        return QStringLiteral("NDIManager: NDI Runtime not available — NDI features disabled");

    return QStringLiteral("NDIManager: active — NDI %1, %2 source(s) discovered")
        .arg(ndiVersion())
        .arg(sourceCount());
}

// ─── Discovery ──────────────────────────────────────────────────────────────

void NDIManager::startDiscovery()
{
#ifdef HAVE_NDI
    if (!m_ndiLoaded || m_discoveryRunning.load())
        return;

    if (!fn_find_create || !fn_find_wait || !fn_find_get_sources || !fn_find_destroy) {
        core::Logger::warn("NDIManager: discovery function pointers missing — cannot start discovery");
        return;
    }

    m_discoveryRunning.store(true);

    m_discoveryThread.reset(QThread::create([this]() {
        discoveryLoop();
    }));

    m_discoveryThread->start();
    core::Logger::info("NDIManager: discovery thread started");
#endif
}

void NDIManager::stopDiscovery()
{
    m_discoveryRunning.store(false);

    if (m_discoveryThread && m_discoveryThread->isRunning()) {
        // No event loop — thread exits when discoveryLoop() returns
        // after m_discoveryRunning goes false and fn_find_wait times out.
        if (!m_discoveryThread->wait(5000)) {
            core::Logger::warn("NDIManager: discovery thread did not stop in 5 s — terminating");
            m_discoveryThread->terminate();
            m_discoveryThread->wait(1000);
        }
    }
    m_discoveryThread.reset();
}

QList<NDISourceInfo> NDIManager::discoveredSources() const
{
    QMutexLocker lock(&m_mutex);
    QList<NDISourceInfo> result;
    result.reserve(static_cast<int>(m_discoveredSources.size()));
    for (const auto& s : m_discoveredSources)
        result.append(s);
    return result;
}

int NDIManager::sourceCount() const
{
    QMutexLocker lock(&m_mutex);
    return static_cast<int>(m_discoveredSources.size());
}

// ─── Discovery loop (runs on m_discoveryThread) ─────────────────────────────

void NDIManager::discoveryLoop()
{
#ifdef HAVE_NDI
    NDIlib_find_create_t findCreate;
    findCreate.show_local_sources = true;
    findCreate.p_groups           = nullptr;
    findCreate.p_extra_ips        = nullptr;

    NDIlib_find_instance_t finder = fn_find_create(&findCreate);
    if (!finder) {
        core::Logger::warn("NDIManager: failed to create NDI finder");
        m_discoveryRunning.store(false);
        return;
    }

    while (m_discoveryRunning.load()) {
        // Block up to 2 s for source changes
        fn_find_wait(finder, 2000);

        uint32_t numSources = 0;
        const NDIlib_source_t* sources = fn_find_get_sources(finder, &numSources);

        // Build new list
        std::vector<NDISourceInfo> newList;
        newList.reserve(numSources);

        for (uint32_t i = 0; i < numSources; ++i) {
            NDISourceInfo info;
            info.name = sources[i].p_ndi_name
                            ? QString::fromUtf8(sources[i].p_ndi_name) : QString();
            info.url  = sources[i].p_url_address
                            ? QString::fromUtf8(sources[i].p_url_address) : QString();
            newList.push_back(std::move(info));
        }

        // Diff against previous list
        QStringList addedNames, removedNames;
        {
            QMutexLocker lock(&m_mutex);

            // Find removed sources
            for (const auto& old : m_discoveredSources) {
                bool found = false;
                for (const auto& n : newList) {
                    if (n.name == old.name) { found = true; break; }
                }
                if (!found) removedNames << old.name;
            }

            // Find added sources
            for (const auto& n : newList) {
                bool found = false;
                for (const auto& old : m_discoveredSources) {
                    if (old.name == n.name) { found = true; break; }
                }
                if (!found) addedNames << n.name;
            }

            m_discoveredSources = std::move(newList);
        }

        // Emit signals (thread-safe via Qt::QueuedConnection if connected cross-thread)
        for (const auto& name : removedNames) {
            core::Logger::info(QStringLiteral("NDIManager: source lost — '%1'").arg(name));
            emit ndiSourceLost(name);
        }

        for (const auto& name : addedNames) {
            // Find the url for this name
            QString url;
            {
                QMutexLocker lock(&m_mutex);
                for (const auto& s : m_discoveredSources) {
                    if (s.name == name) { url = s.url; break; }
                }
            }
            core::Logger::info(QStringLiteral("NDIManager: source discovered — '%1' (%2)")
                .arg(name, url));
            emit ndiSourceDiscovered(name, url);
        }

        if (!addedNames.isEmpty() || !removedNames.isEmpty())
            emit discoveryUpdated();
    }

    fn_find_destroy(finder);
    core::Logger::info("NDIManager: discovery loop ended");
#endif
}

// ─── Dynamic library loading ────────────────────────────────────────────────

bool NDIManager::loadLibrary()
{
#ifdef HAVE_NDI
    const QStringList candidates = ndiDllCandidates();

    for (const auto& path : candidates) {
#ifdef _WIN32
        m_hModule = static_cast<void*>(
            LoadLibraryA(path.toLocal8Bit().constData()));
#else
        m_hModule = dlopen(path.toLocal8Bit().constData(), RTLD_NOW);
#endif
        if (m_hModule) {
            core::Logger::info(QStringLiteral("NDIManager: loaded NDI DLL from '%1'").arg(path));
            break;
        }
    }

    if (!m_hModule)
        return false;

    // Resolve all required function pointers
    bool ok = true;
    ok &= resolveFunc(m_hModule, "NDIlib_initialize",         fn_initialize);
    ok &= resolveFunc(m_hModule, "NDIlib_destroy",            fn_destroy);
    ok &= resolveFunc(m_hModule, "NDIlib_version",            fn_version);

    ok &= resolveFunc(m_hModule, "NDIlib_find_create_v2",     fn_find_create);
    ok &= resolveFunc(m_hModule, "NDIlib_find_destroy",       fn_find_destroy);
    ok &= resolveFunc(m_hModule, "NDIlib_find_wait_for_sources", fn_find_wait);
    ok &= resolveFunc(m_hModule, "NDIlib_find_get_current_sources", fn_find_get_sources);

    ok &= resolveFunc(m_hModule, "NDIlib_recv_create_v3",     fn_recv_create);
    ok &= resolveFunc(m_hModule, "NDIlib_recv_destroy",       fn_recv_destroy);
    ok &= resolveFunc(m_hModule, "NDIlib_recv_capture_v2",    fn_recv_capture);
    ok &= resolveFunc(m_hModule, "NDIlib_recv_free_video_v2", fn_recv_free_video);
    ok &= resolveFunc(m_hModule, "NDIlib_recv_free_audio_v3", fn_recv_free_audio);
    ok &= resolveFunc(m_hModule, "NDIlib_recv_set_tally",     fn_recv_set_tally);

    ok &= resolveFunc(m_hModule, "NDIlib_send_create",        fn_send_create);
    ok &= resolveFunc(m_hModule, "NDIlib_send_destroy",       fn_send_destroy);
    ok &= resolveFunc(m_hModule, "NDIlib_send_send_video_v2", fn_send_video);
    ok &= resolveFunc(m_hModule, "NDIlib_send_send_audio_v3", fn_send_audio);

    if (!ok) {
        core::Logger::warn("NDIManager: some NDI function symbols could not be resolved");
        // Continue anyway — partial functionality might work
    }

    return true;
#else
    return false;
#endif
}

void NDIManager::unloadLibrary()
{
#ifdef _WIN32
    if (m_hModule) {
        FreeLibrary(static_cast<HMODULE>(m_hModule));
        m_hModule = nullptr;
    }
#else
    if (m_hModule) {
        dlclose(m_hModule);
        m_hModule = nullptr;
    }
#endif

    // Zero all function pointers
    fn_initialize   = nullptr;
    fn_destroy      = nullptr;
    fn_version      = nullptr;

    fn_find_create  = nullptr;
    fn_find_destroy = nullptr;
    fn_find_wait    = nullptr;
    fn_find_get_sources = nullptr;

    fn_recv_create     = nullptr;
    fn_recv_destroy    = nullptr;
    fn_recv_capture    = nullptr;
    fn_recv_free_video = nullptr;
    fn_recv_free_audio = nullptr;
    fn_recv_set_tally  = nullptr;

    fn_send_create  = nullptr;
    fn_send_destroy = nullptr;
    fn_send_video   = nullptr;
    fn_send_audio   = nullptr;
}

} // namespace video
