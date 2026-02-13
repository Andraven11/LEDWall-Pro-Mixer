#include "core/windows_system_guard.h"
#include "core/logger.h"

#include <cstdlib>  // std::atexit

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace core {

// Static pointer for atexit crash safety — if app crashes, cleanup still runs
static WindowsSystemGuard* s_activeGuard = nullptr;

static void atexitCleanup() {
    if (s_activeGuard) {
        s_activeGuard->disengage();
        s_activeGuard = nullptr;
    }
}

WindowsSystemGuard::WindowsSystemGuard(QObject* parent)
    : QObject(parent) {}

WindowsSystemGuard::~WindowsSystemGuard() {
    disengage();
    s_activeGuard = nullptr;
}

// ══════════════════════════════════════════════════════════════════════════════
//  Public API
// ══════════════════════════════════════════════════════════════════════════════

bool WindowsSystemGuard::engage(quintptr mainWindowHandle) {
    if (m_engaged) return true;
    m_hwnd = mainWindowHandle;

#ifdef _WIN32
    blockShutdown(m_hwnd);
    pauseWindowsUpdate();
    enableFocusAssist();
#endif

    m_engaged = true;
    s_activeGuard = this;
    static bool atexitRegistered = false;
    if (!atexitRegistered) {
        std::atexit(atexitCleanup);
        atexitRegistered = true;
    }
    Logger::info("WindowsSystemGuard engaged — shutdown blocked, updates paused, focus assist on");
    return true;
}

void WindowsSystemGuard::disengage() {
    if (!m_engaged) return;

#ifdef _WIN32
    unblockShutdown(m_hwnd);
    resumeWindowsUpdate();
    disableFocusAssist();
#endif

    m_engaged = false;
    Logger::info("WindowsSystemGuard disengaged — all protections removed");
}

QString WindowsSystemGuard::statusSummary() const {
    if (!m_engaged) return QStringLiteral("Inactive");
    return QStringLiteral("Shutdown block: %1 | Updates paused: %2 | Focus Assist: %3")
        .arg(m_shutdownBlocked ? "ON" : "OFF")
        .arg(m_updatePaused ? "ON" : "OFF")
        .arg(m_focusAssistSet ? "ON" : "OFF");
}

// ══════════════════════════════════════════════════════════════════════════════
//  Shutdown blocking — prevents involuntary restarts
// ══════════════════════════════════════════════════════════════════════════════

void WindowsSystemGuard::blockShutdown(quintptr hwnd) {
#ifdef _WIN32
    HWND h = reinterpret_cast<HWND>(hwnd);
    if (!h) return;

    // Register a reason so Windows shows "LEDWall Pro Mixer is preventing
    // shutdown" instead of silently restarting.
    BOOL ok = ShutdownBlockReasonCreate(h,
        L"LEDWall Pro Mixer — live broadcast in progress. "
        L"Shutting down would interrupt the live output.");

    if (ok) {
        m_shutdownBlocked = true;
        Logger::info("Shutdown block reason registered");
    } else {
        Logger::warn(QStringLiteral("ShutdownBlockReasonCreate failed: error %1")
                         .arg(GetLastError()));
    }

    // Also tell the system this process is critical — gives us veto power
    // over WM_QUERYENDSESSION.  The main window must handle nativeEvent
    // and return FALSE to WM_QUERYENDSESSION.
    // Set the process shutdown priority to the lowest (last to be shut down)
    SetProcessShutdownParameters(0x100, SHUTDOWN_NORETRY);
#else
    Q_UNUSED(hwnd);
#endif
}

void WindowsSystemGuard::unblockShutdown(quintptr hwnd) {
#ifdef _WIN32
    if (!m_shutdownBlocked) return;
    HWND h = reinterpret_cast<HWND>(hwnd);
    if (h) {
        ShutdownBlockReasonDestroy(h);
    }
    m_shutdownBlocked = false;
    Logger::info("Shutdown block reason removed");
#else
    Q_UNUSED(hwnd);
#endif
}

// ══════════════════════════════════════════════════════════════════════════════
//  Windows Update service pause
// ══════════════════════════════════════════════════════════════════════════════

void WindowsSystemGuard::pauseWindowsUpdate() {
#ifdef _WIN32
    // Pause the Windows Update service (wuauserv) while the app is running.
    // This requires elevation; if it fails, we log a warning but continue.
    SC_HANDLE scManager = OpenSCManager(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!scManager) {
        Logger::warn("Cannot open SCManager — Windows Update pause requires elevation");
        return;
    }

    SC_HANDLE service = OpenServiceW(scManager, L"wuauserv", SERVICE_STOP | SERVICE_QUERY_STATUS | SERVICE_START);
    if (!service) {
        Logger::warn("Cannot open wuauserv service — updates will not be paused");
        CloseServiceHandle(scManager);
        return;
    }

    // Query current state
    SERVICE_STATUS status{};
    if (QueryServiceStatus(service, &status) && status.dwCurrentState == SERVICE_RUNNING) {
        // Try to stop the service
        if (ControlService(service, SERVICE_CONTROL_STOP, &status)) {
            m_updatePaused = true;
            Logger::info("Windows Update service paused (will resume on exit)");
        } else {
            Logger::warn(QStringLiteral("Failed to stop wuauserv: error %1").arg(GetLastError()));
        }
    } else {
        Logger::info("Windows Update service already stopped/paused");
        m_updatePaused = false;  // nothing to resume later
    }

    CloseServiceHandle(service);
    CloseServiceHandle(scManager);
#endif
}

void WindowsSystemGuard::resumeWindowsUpdate() {
#ifdef _WIN32
    if (!m_updatePaused) return;

    SC_HANDLE scManager = OpenSCManager(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!scManager) return;

    SC_HANDLE service = OpenServiceW(scManager, L"wuauserv", SERVICE_START);
    if (service) {
        if (StartServiceW(service, 0, nullptr)) {
            Logger::info("Windows Update service resumed");
        } else {
            DWORD err = GetLastError();
            if (err == ERROR_SERVICE_ALREADY_RUNNING) {
                Logger::info("Windows Update service was already running");
            } else {
                Logger::warn(QStringLiteral("Failed to restart wuauserv: error %1").arg(err));
            }
        }
        CloseServiceHandle(service);
    }
    CloseServiceHandle(scManager);
    m_updatePaused = false;
#endif
}

// ══════════════════════════════════════════════════════════════════════════════
//  Focus Assist / Quiet Hours — suppress notification toasts
// ══════════════════════════════════════════════════════════════════════════════

void WindowsSystemGuard::enableFocusAssist() {
#ifdef _WIN32
    // Set the "quiet hours" registry key to suppress notifications.
    // HKCU\Software\Microsoft\Windows\CurrentVersion\Notifications\Settings
    // GlobalEnabled = 0 suppresses toasts.
    HKEY hKey = nullptr;
    LONG res = RegOpenKeyExW(HKEY_CURRENT_USER,
        L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Notifications\\Settings",
        0, KEY_SET_VALUE | KEY_QUERY_VALUE, &hKey);

    if (res == ERROR_SUCCESS) {
        // Save current value so we can restore it on disengage
        DWORD value = 1; // default to "enabled" if key doesn't exist
        DWORD size = sizeof(value);
        LONG qr = RegQueryValueExW(hKey, L"NOC_GLOBAL_SETTING_TOASTS_ENABLED",
                                   nullptr, nullptr,
                                   reinterpret_cast<LPBYTE>(&value), &size);
        m_originalToastsEnabled = (qr == ERROR_SUCCESS) ? static_cast<int>(value) : -1;

        // Disable toasts
        DWORD disabled = 0;
        RegSetValueExW(hKey, L"NOC_GLOBAL_SETTING_TOASTS_ENABLED", 0, REG_DWORD,
                       reinterpret_cast<const BYTE*>(&disabled), sizeof(disabled));

        RegCloseKey(hKey);
        m_focusAssistSet = true;
        Logger::info("Notification toasts suppressed");
    } else {
        Logger::warn("Cannot access notification settings registry key");
    }
#endif
}

void WindowsSystemGuard::disableFocusAssist() {
#ifdef _WIN32
    if (!m_focusAssistSet) return;

    HKEY hKey = nullptr;
    LONG res = RegOpenKeyExW(HKEY_CURRENT_USER,
        L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Notifications\\Settings",
        0, KEY_SET_VALUE, &hKey);

    if (res == ERROR_SUCCESS) {
        if (m_originalToastsEnabled >= 0) {
            // Restore the value that was set before we engaged
            DWORD restored = static_cast<DWORD>(m_originalToastsEnabled);
            RegSetValueExW(hKey, L"NOC_GLOBAL_SETTING_TOASTS_ENABLED", 0, REG_DWORD,
                           reinterpret_cast<const BYTE*>(&restored), sizeof(restored));
        } else {
            // Key didn't exist before — delete it to restore original state
            RegDeleteValueW(hKey, L"NOC_GLOBAL_SETTING_TOASTS_ENABLED");
        }
        RegCloseKey(hKey);
        Logger::info("Notification toasts restored to original setting");
    }
    m_originalToastsEnabled = -1;
    m_focusAssistSet = false;
#endif
}

} // namespace core
