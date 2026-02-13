#pragma once

#include <QWidget>
#include <QLabel>
#include <QProgressBar>
#include <QListWidget>
#include <QPushButton>
#include <QGroupBox>
#include <QVBoxLayout>
#include <QGridLayout>

#include <memory>

namespace core {
class PerformanceMonitor;
struct SystemMetrics;
struct ApplicationMetrics;
struct PerformanceAlert;
}

namespace gpu {
class GPUManager;
}

namespace ui {

// ══════════════════════════════════════════════════════════════════════════════
//  GPUMonitorPage — Real-time GPU & system performance dashboard
// ══════════════════════════════════════════════════════════════════════════════

class GPUMonitorPage : public QWidget {
    Q_OBJECT

public:
    explicit GPUMonitorPage(QWidget* parent = nullptr);
    ~GPUMonitorPage() override;

    void setPerformanceMonitor(core::PerformanceMonitor* monitor);
    void setGPUManager(std::shared_ptr<gpu::GPUManager> gpuMgr);

private slots:
    void onSystemMetrics(const core::SystemMetrics& m);
    void onAppMetrics(const core::ApplicationMetrics& m);
    void onAlertRaised(const core::PerformanceAlert& a);
    void onExportCSV();
    void onClearAlerts();

private:
    QWidget* createGPUInfoPanel();
    QWidget* createSystemMetricsPanel();
    QWidget* createAppMetricsPanel();
    QWidget* createAlertPanel();
    void     applyStyle();
    void     updateBarColor(QProgressBar* bar, int value);

    core::PerformanceMonitor* m_monitor = nullptr;
    std::shared_ptr<gpu::GPUManager> m_gpuManager;

    // GPU info
    QLabel* m_gpuNameLabel    = nullptr;
    QLabel* m_gpuVendorLabel  = nullptr;
    QLabel* m_gpuVRAMLabel    = nullptr;
    QLabel* m_gpuTierLabel    = nullptr;
    QLabel* m_hwDecodeLabel   = nullptr;

    // System metrics
    QProgressBar* m_cpuBar    = nullptr;
    QProgressBar* m_ramBar    = nullptr;
    QProgressBar* m_vramBar   = nullptr;
    QLabel* m_cpuValue        = nullptr;
    QLabel* m_ramValue        = nullptr;
    QLabel* m_vramValue       = nullptr;
    QLabel* m_processMemLabel = nullptr;

    // App metrics
    QLabel* m_fpsLabel        = nullptr;
    QLabel* m_avgFpsLabel     = nullptr;
    QLabel* m_droppedLabel    = nullptr;
    QLabel* m_latencyLabel    = nullptr;
    QLabel* m_aiLatencyLabel  = nullptr;
    QLabel* m_scoreLabel      = nullptr;
    QProgressBar* m_scoreBar  = nullptr;

    // Alerts
    QListWidget* m_alertList  = nullptr;
    QPushButton* m_clearBtn   = nullptr;
    QPushButton* m_exportBtn  = nullptr;
};

} // namespace ui
