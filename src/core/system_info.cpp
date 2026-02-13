#include "core/system_info.h"

#include <QOperatingSystemVersion>
#include <QSysInfo>

#include "core/logger.h"

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace core {

void SystemInfo::logSystemSummary() {
    const QString osVersion = QOperatingSystemVersion::current().name();
    const QString kernel = QSysInfo::kernelType() + " " + QSysInfo::kernelVersion();
    const QString cpuArch = QSysInfo::currentCpuArchitecture();
    const QString prettyName = QSysInfo::prettyProductName();

    Logger::info(QStringLiteral("Operating system: %1 (%2)").arg(prettyName, osVersion));
    Logger::info(QStringLiteral("Kernel: %1").arg(kernel));
    Logger::info(QStringLiteral("CPU architecture: %1").arg(cpuArch));

#ifdef Q_OS_WIN
    // ── CPU model ────────────────────────────────────────────────
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
                      0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        WCHAR cpuName[256] = {};
        DWORD size = sizeof(cpuName);
        if (RegQueryValueExW(hKey, L"ProcessorNameString", nullptr, nullptr,
                             reinterpret_cast<LPBYTE>(cpuName), &size) == ERROR_SUCCESS) {
            Logger::info(QStringLiteral("CPU: %1").arg(QString::fromWCharArray(cpuName).trimmed()));
        }
        RegCloseKey(hKey);
    }

    // ── CPU core count ───────────────────────────────────────────
    SYSTEM_INFO sysInfo{};
    GetSystemInfo(&sysInfo);
    Logger::info(QStringLiteral("CPU cores: %1 (logical)")
        .arg(sysInfo.dwNumberOfProcessors));

    // ── RAM ──────────────────────────────────────────────────────
    MEMORYSTATUSEX mem{};
    mem.dwLength = sizeof(mem);
    if (GlobalMemoryStatusEx(&mem)) {
        const int totalGB = static_cast<int>(mem.ullTotalPhys / (1024ULL * 1024 * 1024));
        const int availGB = static_cast<int>(mem.ullAvailPhys / (1024ULL * 1024 * 1024));
        Logger::info(QStringLiteral("RAM: %1 GB total, %2 GB available")
            .arg(totalGB).arg(availGB));
    }

    // ── GPU (via display adapter registry) ───────────────────────
    HKEY hAdapterKey = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
                      L"SYSTEM\\CurrentControlSet\\Control\\Class"
                      L"\\{4d36e968-e325-11ce-bfc1-08002be10318}\\0000",
                      0, KEY_READ, &hAdapterKey) == ERROR_SUCCESS) {
        WCHAR gpuName[256] = {};
        DWORD gpuSize = sizeof(gpuName);
        if (RegQueryValueExW(hAdapterKey, L"DriverDesc", nullptr, nullptr,
                             reinterpret_cast<LPBYTE>(gpuName), &gpuSize) == ERROR_SUCCESS) {
            Logger::info(QStringLiteral("GPU: %1").arg(QString::fromWCharArray(gpuName).trimmed()));
        }

        // VRAM (qwMemorySize is REG_QWORD — 8 bytes)
        quint64 vramBytes = 0;
        DWORD vramSize = sizeof(vramBytes);
        if (RegQueryValueExW(hAdapterKey, L"HardwareInformation.qwMemorySize", nullptr, nullptr,
                             reinterpret_cast<LPBYTE>(&vramBytes), &vramSize) == ERROR_SUCCESS) {
            Logger::info(QStringLiteral("GPU VRAM: %1 MB").arg(vramBytes / (1024ULL * 1024)));
        }

        RegCloseKey(hAdapterKey);
    }
#endif
}

} // namespace core
