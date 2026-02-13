#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  NDIManager — runtime NDI library loading, discovery, and lifecycle
//
//  Dynamically loads Processing.NDI.Lib.x64.dll via LoadLibrary/GetProcAddress.
//  If the DLL is absent (NDI Runtime not installed) the manager reports
//  "unavailable" and all NDI features are gracefully disabled — no crash.
//
//  Discovery runs on a background thread, polling every 2 s for new/lost
//  NDI sources on the local network. Results are delivered via Qt signals.
//
//  Thread safety: all public methods are safe from the UI thread.
//  The discovery thread only writes to m_discoveredSources under m_mutex.
//
//  Compile guard: HAVE_NDI (set by CMake when ENABLE_NDI=ON).
// ═══════════════════════════════════════════════════════════════════════════════

#include <QObject>
#include <QString>
#include <QStringList>
#include <QMutex>
#include <QThread>

#include <atomic>
#include <vector>
#include <memory>

// NDI type definitions (always available — purely declarations)
#include "ndi_sdk_types.h"

namespace video {

/// Describes an NDI source discovered on the network.
struct NDISourceInfo {
    QString name;         ///< "MACHINE-NAME (Source Name)"
    QString url;          ///< "ndi://ip:port/..."
    bool    isLocal{false};
};

// ═══════════════════════════════════════════════════════════════════════════════
//  NDIManager
// ═══════════════════════════════════════════════════════════════════════════════

class NDIManager : public QObject {
    Q_OBJECT

public:
    explicit NDIManager(QObject* parent = nullptr);
    ~NDIManager() override;

    /// Load the NDI DLL and call NDIlib_initialize().
    /// Returns true even if NDI is unavailable (non-fatal).
    bool initialize();

    /// Stop discovery, destroy NDI library, unload DLL.
    void shutdown();

    // ── Status ───────────────────────────────────────────────────
    [[nodiscard]] bool isInitialized() const noexcept { return m_initialized; }
    [[nodiscard]] bool isNDIAvailable() const noexcept { return m_ndiLoaded; }
    [[nodiscard]] QString ndiVersion() const;
    [[nodiscard]] QString statusSummary() const;

    // ── Discovery ────────────────────────────────────────────────
    /// Start background discovery thread (polls every ~2 s).
    void startDiscovery();

    /// Stop discovery thread.
    void stopDiscovery();

    /// Current list of discovered NDI sources (snapshot).
    [[nodiscard]] QList<NDISourceInfo> discoveredSources() const;

    /// Number of discovered sources.
    [[nodiscard]] int sourceCount() const;

    // ── Function pointers (null if DLL not loaded) ───────────────
    //    Exposed so NDIInputSource / NDIOutput can call them directly.
    NDIlib_recv_create_v3_t_fn        fn_recv_create   = nullptr;
    NDIlib_recv_destroy_t             fn_recv_destroy   = nullptr;
    NDIlib_recv_capture_v2_t          fn_recv_capture   = nullptr;
    NDIlib_recv_free_video_v2_t       fn_recv_free_video = nullptr;
    NDIlib_recv_free_audio_v3_t       fn_recv_free_audio = nullptr;
    NDIlib_recv_set_tally_t           fn_recv_set_tally  = nullptr;

    NDIlib_send_create_t_fn           fn_send_create    = nullptr;
    NDIlib_send_destroy_t             fn_send_destroy   = nullptr;
    NDIlib_send_send_video_v2_t       fn_send_video     = nullptr;
    NDIlib_send_send_audio_v3_t       fn_send_audio     = nullptr;

signals:
    void ndiSourceDiscovered(const QString& name, const QString& url);
    void ndiSourceLost(const QString& name);
    void discoveryUpdated();

private:
    bool loadLibrary();
    void unloadLibrary();
    void discoveryLoop();

    // DLL handle
#ifdef _WIN32
    void* m_hModule = nullptr;   // HMODULE
#else
    void* m_hModule = nullptr;   // dlopen handle
#endif

    // Core function pointers
    NDIlib_initialize_t              fn_initialize      = nullptr;
    NDIlib_destroy_t                 fn_destroy         = nullptr;
    NDIlib_version_t                 fn_version         = nullptr;

    // Find (discovery) function pointers
    NDIlib_find_create_v2_t_fn       fn_find_create     = nullptr;
    NDIlib_find_destroy_t            fn_find_destroy    = nullptr;
    NDIlib_find_wait_for_sources_t   fn_find_wait       = nullptr;
    NDIlib_find_get_current_sources_t fn_find_get_sources = nullptr;

    // Discovery state
    mutable QMutex              m_mutex;
    std::vector<NDISourceInfo>  m_discoveredSources;
    std::unique_ptr<QThread>    m_discoveryThread;
    std::atomic<bool>           m_discoveryRunning{false};

    bool m_initialized = false;
    bool m_ndiLoaded   = false;
};

} // namespace video
