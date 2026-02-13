#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  WindowsSystemGuard — broadcast-safe system protection for live production.
//
//  While the application is running:
//    1) Blocks involuntary Windows restarts (Windows Update, scheduled)
//       via ShutdownBlockReasonCreate + WM_QUERYENDSESSION interception
//    2) Temporarily pauses Windows Update service
//    3) Suppresses notification toasts (Focus Assist / DND)
//
//  All protections are fully reversible on shutdown.
// ═══════════════════════════════════════════════════════════════════════════════

#include <QObject>
#include <QString>

namespace core {

class WindowsSystemGuard : public QObject {
    Q_OBJECT

public:
    explicit WindowsSystemGuard(QObject* parent = nullptr);
    ~WindowsSystemGuard() override;

    /// Activate all protections. Call after MainWindow is shown.
    /// @param mainWindowHandle  native HWND of the main application window
    bool engage(quintptr mainWindowHandle);

    /// Remove all protections. Must be called before application exit.
    void disengage();

    /// Whether protections are currently active.
    [[nodiscard]] bool isEngaged() const noexcept { return m_engaged; }

    /// Human-readable status of all protection mechanisms.
    [[nodiscard]] QString statusSummary() const;

private:
    void blockShutdown(quintptr hwnd);
    void unblockShutdown(quintptr hwnd);
    void pauseWindowsUpdate();
    void resumeWindowsUpdate();
    void enableFocusAssist();
    void disableFocusAssist();

    quintptr m_hwnd            = 0;
    bool     m_engaged         = false;
    bool     m_shutdownBlocked = false;
    bool     m_updatePaused    = false;
    bool     m_focusAssistSet  = false;
    int      m_originalToastsEnabled = -1;  ///< -1 = key did not exist
};

} // namespace core
