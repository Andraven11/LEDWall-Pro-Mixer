#include "ui/performance_bar_widget.h"
#include "ui/theme.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QProgressBar>
#include <QTimer>

#include <algorithm>

#ifdef Q_OS_WIN
#include <windows.h>
#include <psapi.h>
#include <dxgi1_4.h>
#include <wrl/client.h>
#pragma comment(lib, "dxgi.lib")
#endif

namespace ui {

PerformanceBarWidget::PerformanceBarWidget(QWidget* parent)
    : QWidget(parent) {
    buildUI();

    // Auto-refresh every 2 seconds
    m_refreshTimer = new QTimer(this);
    connect(m_refreshTimer, &QTimer::timeout, this, &PerformanceBarWidget::refreshFromSystem);
    m_refreshTimer->start(2000);

    // Initial read
    QTimer::singleShot(100, this, &PerformanceBarWidget::refreshFromSystem);
}

void PerformanceBarWidget::buildUI() {
    setFixedHeight(30);
    setStyleSheet(
        QStringLiteral("PerformanceBarWidget { background-color: %1; border-bottom: 1px solid %2; }")
            .arg(Theme::BgDarkest, Theme::BorderDark));

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(12, 2, 12, 2);
    layout->setSpacing(12);

    auto labelStyle = QStringLiteral("color: %1; font-size: 10px; font-weight: bold; background: transparent;")
        .arg(Theme::TextSecondary);

    auto barStyle = QStringLiteral(
        "QProgressBar {"
        "  background-color: %1; border: 1px solid %2; border-radius: 3px;"
        "  max-height: 14px; min-width: 60px; text-align: center;"
        "  font-size: 9px; color: white;"
        "}"
        "QProgressBar::chunk { border-radius: 2px; }")
        .arg(Theme::BgMedium, Theme::BorderDark);

    // ── CPU ────────────────────────────────────────────────────
    m_cpuLabel = new QLabel(tr("CPU"), this);
    m_cpuLabel->setStyleSheet(labelStyle);
    layout->addWidget(m_cpuLabel);

    m_cpuBar = new QProgressBar(this);
    m_cpuBar->setRange(0, 100);
    m_cpuBar->setValue(0);
    m_cpuBar->setFormat(QStringLiteral("%p%"));
    m_cpuBar->setStyleSheet(barStyle);
    m_cpuBar->setFixedWidth(80);
    m_cpuBar->setToolTip(tr("Current CPU usage"));
    layout->addWidget(m_cpuBar);

    layout->addSpacing(4);

    // ── GPU ────────────────────────────────────────────────────
    m_gpuLabel = new QLabel(tr("GPU"), this);
    m_gpuLabel->setStyleSheet(labelStyle);
    layout->addWidget(m_gpuLabel);

    m_gpuBar = new QProgressBar(this);
    m_gpuBar->setRange(0, 100);
    m_gpuBar->setValue(0);
    m_gpuBar->setFormat(QStringLiteral("%p%"));
    m_gpuBar->setStyleSheet(barStyle);
    m_gpuBar->setFixedWidth(80);
    m_gpuBar->setToolTip(tr("Current GPU usage"));
    layout->addWidget(m_gpuBar);

    layout->addSpacing(4);

    // ── RAM label ──────────────────────────────────────────────
    m_ramLabel = new QLabel(tr("RAM: \u2014"), this);
    m_ramLabel->setStyleSheet(labelStyle);
    m_ramLabel->setToolTip(tr("System RAM usage"));
    layout->addWidget(m_ramLabel);

    layout->addSpacing(4);

    // ── VRAM label ─────────────────────────────────────────────
    m_vramLabel = new QLabel(tr("VRAM: \u2014"), this);
    m_vramLabel->setStyleSheet(labelStyle);
    m_vramLabel->setToolTip(tr("GPU Video RAM usage"));
    layout->addWidget(m_vramLabel);

    layout->addStretch();

    // ── GPU name ───────────────────────────────────────────────
    m_gpuNameLabel = new QLabel(tr("GPU: \u2014"), this);
    m_gpuNameLabel->setStyleSheet(
        QStringLiteral("color: %1; font-size: 10px; background: transparent;").arg(Theme::TextMuted));
    layout->addWidget(m_gpuNameLabel);

    layout->addSpacing(8);

    // ── FPS ────────────────────────────────────────────────────
    m_fpsLabel = new QLabel(tr("\u2014 FPS"), this);
    m_fpsLabel->setStyleSheet(
        QStringLiteral("color: %1; font-size: 11px; font-weight: bold; background: transparent;")
            .arg(Theme::AccentGreen));
    m_fpsLabel->setToolTip(tr("Current rendering frame rate"));
    layout->addWidget(m_fpsLabel);
}

void PerformanceBarWidget::setCpuUsage(int percent) {
    if (m_cpuBar) {
        m_cpuBar->setValue(percent);
        updateBarColor(m_cpuBar, percent);
    }
}

void PerformanceBarWidget::setGpuUsage(int percent) {
    if (m_gpuBar) {
        m_gpuBar->setValue(percent);
        updateBarColor(m_gpuBar, percent);
    }
}

void PerformanceBarWidget::setRamUsage(int usedMB, int totalMB) {
    if (m_ramLabel) {
        m_ramLabel->setText(tr("RAM: %1/%2 MB")
            .arg(usedMB).arg(totalMB));
    }
}

void PerformanceBarWidget::setVramUsage(int usedMB, int totalMB) {
    if (m_vramLabel) {
        if (totalMB > 0) {
            m_vramLabel->setText(tr("VRAM: %1/%2 MB")
                .arg(usedMB).arg(totalMB));
        }
    }
}

void PerformanceBarWidget::setFps(double fps) {
    if (m_fpsLabel) {
        m_fpsLabel->setText(tr("%1 FPS").arg(fps, 0, 'f', 1));

        const char* color = Theme::AccentGreen;
        if (fps < 24.0) color = Theme::AccentRed;
        else if (fps < 50.0) color = Theme::AccentYellow;

        m_fpsLabel->setStyleSheet(
            QStringLiteral("color: %1; font-size: 11px; font-weight: bold; background: transparent;").arg(color));
    }
}

void PerformanceBarWidget::setGpuName(const QString& name) {
    if (m_gpuNameLabel) {
        m_gpuNameLabel->setText(name);
    }
}

void PerformanceBarWidget::updateBarColor(QProgressBar* bar, int value) {
    if (!bar) return;

    const char* color = Theme::AccentGreen;
    if (value > 85) color = Theme::AccentRed;
    else if (value > 60) color = Theme::AccentYellow;

    bar->setStyleSheet(
        QStringLiteral(
            "QProgressBar {"
            "  background-color: %1; border: 1px solid %2; border-radius: 3px;"
            "  max-height: 14px; min-width: 60px; text-align: center;"
            "  font-size: 9px; color: white;"
            "}"
            "QProgressBar::chunk { background-color: %3; border-radius: 2px; }")
        .arg(Theme::BgMedium, Theme::BorderDark, color));
}

void PerformanceBarWidget::refreshFromSystem() {
#ifdef Q_OS_WIN
    // ── CPU: use GetSystemTimes ───────────────────────────────
    static FILETIME prevIdle{}, prevKernel{}, prevUser{};
    static bool firstCpuCall = true;
    FILETIME idleTime, kernelTime, userTime;
    if (GetSystemTimes(&idleTime, &kernelTime, &userTime)) {
        if (firstCpuCall) {
            // Record baseline on first call — don't display garbage
            prevIdle   = idleTime;
            prevKernel = kernelTime;
            prevUser   = userTime;
            firstCpuCall = false;
        } else {
            auto toU64 = [](const FILETIME& ft) -> uint64_t {
                return (static_cast<uint64_t>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
            };
            uint64_t idle   = toU64(idleTime)   - toU64(prevIdle);
            uint64_t kernel = toU64(kernelTime) - toU64(prevKernel);
            uint64_t user   = toU64(userTime)   - toU64(prevUser);
            uint64_t total  = kernel + user;
            int cpuPercent = total > 0 ? static_cast<int>((total - idle) * 100 / total) : 0;
            setCpuUsage(cpuPercent);

            prevIdle   = idleTime;
            prevKernel = kernelTime;
            prevUser   = userTime;
        }
    }

    // ── RAM ───────────────────────────────────────────────────
    MEMORYSTATUSEX mem{};
    mem.dwLength = sizeof(mem);
    if (GlobalMemoryStatusEx(&mem)) {
        int totalMB = static_cast<int>(mem.ullTotalPhys / (1024 * 1024));
        int usedMB  = totalMB - static_cast<int>(mem.ullAvailPhys / (1024 * 1024));
        setRamUsage(usedMB, totalMB);
    }

    // ── Process-level RAM (more relevant) ────────────────────
    PROCESS_MEMORY_COUNTERS pmc{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) {
        // We could show this separately
    }

    // ── GPU / VRAM via DXGI ──────────────────────────────────
    static bool gpuNameQueried = false;
    Microsoft::WRL::ComPtr<IDXGIFactory4> factory;
    if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) {
        Microsoft::WRL::ComPtr<IDXGIAdapter3> adapter3;
        {
            Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter1;
            if (SUCCEEDED(factory->EnumAdapters1(0, &adapter1))) {
                // Query GPU name once
                if (!gpuNameQueried) {
                    DXGI_ADAPTER_DESC1 desc{};
                    if (SUCCEEDED(adapter1->GetDesc1(&desc))) {
                        setGpuName(QString::fromWCharArray(desc.Description));
                        gpuNameQueried = true;
                    }
                }
                adapter1.As(&adapter3);
            }
        }

        if (adapter3) {
            // VRAM budget & usage via DXGI 1.4
            DXGI_QUERY_VIDEO_MEMORY_INFO vramInfo{};
            if (SUCCEEDED(adapter3->QueryVideoMemoryInfo(
                    0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &vramInfo))) {
                int usedMB  = static_cast<int>(vramInfo.CurrentUsage / (1024 * 1024));
                int budgetMB = static_cast<int>(vramInfo.Budget / (1024 * 1024));
                setVramUsage(usedMB, budgetMB);

                // Approximate GPU usage from VRAM pressure (simple heuristic)
                int gpuPercent = budgetMB > 0
                    ? static_cast<int>(vramInfo.CurrentUsage * 100 / vramInfo.Budget)
                    : 0;
                setGpuUsage((std::min)(gpuPercent, 100));
            }
        }
    }
#endif
}

} // namespace ui
