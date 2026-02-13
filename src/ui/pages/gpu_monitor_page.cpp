#include "ui/pages/gpu_monitor_page.h"
#include "ui/theme.h"
#include "core/performance_monitor.h"
#include "core/logger.h"
#include "gpu/gpu_manager.h"

#include <QFileDialog>
#include <QHBoxLayout>
#include <QScrollArea>
#include <QDateTime>

namespace ui {

// ══════════════════════════════════════════════════════════════════════════════
//  Construction
// ══════════════════════════════════════════════════════════════════════════════

GPUMonitorPage::GPUMonitorPage(QWidget* parent) : QWidget(parent) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 12, 16, 12);
    root->setSpacing(12);

    // Title
    auto* title = new QLabel(tr("📊 GPU & Performance Monitor"));
    title->setStyleSheet(
        QStringLiteral("font-size: 18px; font-weight: bold; color: %1; padding-bottom: 4px;")
            .arg(Theme::TextPrimary));
    root->addWidget(title);

    // Scrollable content
    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setStyleSheet(QStringLiteral("QScrollArea { background: transparent; }"));

    auto* content = new QWidget;
    auto* contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->setSpacing(12);

    contentLayout->addWidget(createGPUInfoPanel());
    contentLayout->addWidget(createSystemMetricsPanel());
    contentLayout->addWidget(createAppMetricsPanel());
    contentLayout->addWidget(createAlertPanel());
    contentLayout->addStretch();

    scroll->setWidget(content);
    root->addWidget(scroll, 1);

    applyStyle();
}

GPUMonitorPage::~GPUMonitorPage() = default;

// ══════════════════════════════════════════════════════════════════════════════
//  Setters
// ══════════════════════════════════════════════════════════════════════════════

void GPUMonitorPage::setPerformanceMonitor(core::PerformanceMonitor* monitor) {
    if (m_monitor) {
        disconnect(m_monitor, nullptr, this, nullptr);
    }
    m_monitor = monitor;
    if (!m_monitor) return;

    connect(m_monitor, &core::PerformanceMonitor::systemMetricsUpdated,
            this, &GPUMonitorPage::onSystemMetrics);
    connect(m_monitor, &core::PerformanceMonitor::applicationMetricsUpdated,
            this, &GPUMonitorPage::onAppMetrics);
    connect(m_monitor, &core::PerformanceMonitor::alertRaised,
            this, &GPUMonitorPage::onAlertRaised);
}

void GPUMonitorPage::setGPUManager(std::shared_ptr<gpu::GPUManager> gpuMgr) {
    m_gpuManager = std::move(gpuMgr);
    if (!m_gpuManager || !m_gpuManager->isInitialized()) return;

    auto adapter = m_gpuManager->primaryAdapter();
    const auto& hints = m_gpuManager->performanceHints();

    m_gpuNameLabel->setText(adapter.name);
    m_gpuVendorLabel->setText(gpu::GPUManager::vendorName(adapter.vendor));
    m_gpuVRAMLabel->setText(QStringLiteral("%1 MB").arg(adapter.dedicatedVideoMemoryMB));

    // Tier string
    auto tierStr = [](gpu::GPUTier t) -> QString {
        switch (t) {
        case gpu::GPUTier::Low:    return QStringLiteral("Low");
        case gpu::GPUTier::Medium: return QStringLiteral("Medium");
        case gpu::GPUTier::High:   return QStringLiteral("High");
        case gpu::GPUTier::Ultra:  return QStringLiteral("Ultra");
        }
        return QStringLiteral("Unknown");
    };
    m_gpuTierLabel->setText(tierStr(hints.tier));

    // HW decode capabilities
    QStringList hwList;
    if (hints.supportsNVDEC)    hwList << QStringLiteral("NVDEC");
    if (hints.supportsAMF)     hwList << QStringLiteral("AMF");
    if (hints.supportsQSV)     hwList << QStringLiteral("QSV");
    if (hints.supportsD3D11VA) hwList << QStringLiteral("D3D11VA");
    m_hwDecodeLabel->setText(hwList.isEmpty() ? tr("None") : hwList.join(", "));
}

// ══════════════════════════════════════════════════════════════════════════════
//  Signal handlers
// ══════════════════════════════════════════════════════════════════════════════

void GPUMonitorPage::onSystemMetrics(const core::SystemMetrics& m) {
    int cpuPct = static_cast<int>(m.cpuUsagePercent);
    m_cpuBar->setValue(cpuPct);
    m_cpuValue->setText(QStringLiteral("%1%").arg(cpuPct));
    updateBarColor(m_cpuBar, cpuPct);

    int ramPct = static_cast<int>(m.memoryUsagePercent);
    m_ramBar->setValue(ramPct);
    m_ramValue->setText(QStringLiteral("%1 / %2 MB (%3%)")
                            .arg(m.usedMemoryMB).arg(m.totalMemoryMB).arg(ramPct));
    updateBarColor(m_ramBar, ramPct);

    int vramPct = static_cast<int>(m.gpuVRAMPercent);
    m_vramBar->setValue(vramPct);
    m_vramValue->setText(QStringLiteral("%1 / %2 MB (%3%)")
                             .arg(m.gpuUsedVRAM_MB).arg(m.gpuTotalVRAM_MB).arg(vramPct));
    updateBarColor(m_vramBar, vramPct);

    m_processMemLabel->setText(QStringLiteral("Process: %1 MB").arg(m.processMemoryMB, 0, 'f', 1));
}

void GPUMonitorPage::onAppMetrics(const core::ApplicationMetrics& m) {
    m_fpsLabel->setText(QStringLiteral("%1").arg(m.currentFPS, 0, 'f', 1));
    m_avgFpsLabel->setText(QStringLiteral("Avg: %1").arg(m.averageFPS, 0, 'f', 1));
    m_droppedLabel->setText(QStringLiteral("%1 dropped / %2 total").arg(m.droppedFrames).arg(m.totalFramesProcessed));
    m_latencyLabel->setText(QStringLiteral("Video %1 ms | Render %2 ms | Total %3 ms")
                                .arg(m.videoLatencyMs, 0, 'f', 1)
                                .arg(m.renderLatencyMs, 0, 'f', 1)
                                .arg(m.totalLatencyMs, 0, 'f', 1));
    m_aiLatencyLabel->setText(QStringLiteral("AI: %1 ms @ %2 fps (%3 models)")
                                  .arg(m.aiLatencyMs, 0, 'f', 1)
                                  .arg(m.aiFPS, 0, 'f', 1)
                                  .arg(m.aiModelsLoaded));

    int score = static_cast<int>(m.performanceScore);
    m_scoreBar->setValue(score);
    m_scoreLabel->setText(QStringLiteral("%1 / 100").arg(score));

    // Score bar: high = good (green), low = bad (red) — inverted vs load bars
    const char* scoreColor = Theme::AccentGreen;
    if (score <= 30)      scoreColor = Theme::AccentRed;
    else if (score <= 50) scoreColor = Theme::AccentOrange;
    else if (score <= 70) scoreColor = Theme::AccentYellow;
    m_scoreBar->setStyleSheet(
        QStringLiteral(
            "QProgressBar { background: %1; border: 1px solid %2; border-radius: 4px; }"
            "QProgressBar::chunk { background: %3; border-radius: 3px; }")
            .arg(Theme::BgDark, Theme::BorderDark, scoreColor));
}

void GPUMonitorPage::onAlertRaised(const core::PerformanceAlert& a) {
    QString prefix;
    switch (a.severity) {
    case core::PerformanceAlert::Severity::Info:     prefix = QStringLiteral("ℹ️"); break;
    case core::PerformanceAlert::Severity::Warning:  prefix = QStringLiteral("⚠️"); break;
    case core::PerformanceAlert::Severity::Critical: prefix = QStringLiteral("🔴"); break;
    }

    QString timeStr = QDateTime::fromMSecsSinceEpoch(a.timestampMs).toString("HH:mm:ss");
    auto* item = new QListWidgetItem(QStringLiteral("[%1] %2 %3").arg(timeStr, prefix, a.message));

    // Color by severity
    switch (a.severity) {
    case core::PerformanceAlert::Severity::Info:
        item->setForeground(QColor(Theme::TextSecondary));
        break;
    case core::PerformanceAlert::Severity::Warning:
        item->setForeground(QColor(Theme::AccentYellow));
        break;
    case core::PerformanceAlert::Severity::Critical:
        item->setForeground(QColor(Theme::AccentRed));
        break;
    }

    m_alertList->insertItem(0, item);

    // Cap visible alerts
    while (m_alertList->count() > 50) {
        delete m_alertList->takeItem(m_alertList->count() - 1);
    }
}

void GPUMonitorPage::onExportCSV() {
    if (!m_monitor) return;
    QString path = QFileDialog::getSaveFileName(this, tr("Export Performance CSV"),
                                                 QString(), tr("CSV Files (*.csv)"));
    if (path.isEmpty()) return;
    if (m_monitor->exportToCSV(path))
        core::Logger::info(QStringLiteral("Performance data exported to %1").arg(path));
}

void GPUMonitorPage::onClearAlerts() {
    m_alertList->clear();
    if (m_monitor) m_monitor->clearAlerts();
}

// ══════════════════════════════════════════════════════════════════════════════
//  Panel builders
// ══════════════════════════════════════════════════════════════════════════════

static QGroupBox* makeGroup(const QString& title) {
    auto* g = new QGroupBox(title);
    g->setStyleSheet(
        QStringLiteral(
            "QGroupBox { font-weight: bold; color: %1; border: 1px solid %2; "
            "border-radius: 6px; margin-top: 8px; padding-top: 16px; background: %3; }"
            "QGroupBox::title { subcontrol-origin: margin; left: 12px; padding: 0 6px; }")
            .arg(Theme::AccentBlue, Theme::BorderMedium, Theme::BgPanel));
    return g;
}

static QLabel* valueLabel(const QString& text = {}) {
    auto* lbl = new QLabel(text);
    lbl->setStyleSheet(QStringLiteral("color: %1; font-size: 13px;").arg(Theme::TextPrimary));
    return lbl;
}

static QLabel* dimLabel(const QString& text) {
    auto* lbl = new QLabel(text);
    lbl->setStyleSheet(QStringLiteral("color: %1; font-size: 12px;").arg(Theme::TextSecondary));
    return lbl;
}

static QProgressBar* createBar() {
    auto* bar = new QProgressBar;
    bar->setRange(0, 100);
    bar->setFixedHeight(18);
    bar->setTextVisible(false);
    bar->setStyleSheet(
        QStringLiteral(
            "QProgressBar { background: %1; border: 1px solid %2; border-radius: 4px; }"
            "QProgressBar::chunk { border-radius: 3px; }")
            .arg(Theme::BgDark, Theme::BorderDark));
    return bar;
}

QWidget* GPUMonitorPage::createGPUInfoPanel() {
    auto* group = makeGroup(tr("GPU Information"));
    auto* grid = new QGridLayout(group);
    grid->setContentsMargins(12, 8, 12, 8);
    grid->setHorizontalSpacing(16);
    grid->setVerticalSpacing(4);

    m_gpuNameLabel   = valueLabel(tr("—"));
    m_gpuVendorLabel = valueLabel(tr("—"));
    m_gpuVRAMLabel   = valueLabel(tr("—"));
    m_gpuTierLabel   = valueLabel(tr("—"));
    m_hwDecodeLabel  = valueLabel(tr("—"));

    int row = 0;
    grid->addWidget(dimLabel(tr("Name")),      row, 0); grid->addWidget(m_gpuNameLabel,   row++, 1);
    grid->addWidget(dimLabel(tr("Vendor")),     row, 0); grid->addWidget(m_gpuVendorLabel, row++, 1);
    grid->addWidget(dimLabel(tr("VRAM")),       row, 0); grid->addWidget(m_gpuVRAMLabel,   row++, 1);
    grid->addWidget(dimLabel(tr("Tier")),       row, 0); grid->addWidget(m_gpuTierLabel,   row++, 1);
    grid->addWidget(dimLabel(tr("HW Decode")),  row, 0); grid->addWidget(m_hwDecodeLabel,  row++, 1);

    grid->setColumnStretch(1, 1);
    return group;
}

QWidget* GPUMonitorPage::createSystemMetricsPanel() {
    auto* group = makeGroup(tr("System Metrics"));
    auto* grid = new QGridLayout(group);
    grid->setContentsMargins(12, 8, 12, 8);
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(6);

    m_cpuBar  = createBar();
    m_ramBar  = createBar();
    m_vramBar = createBar();
    m_cpuValue  = valueLabel("0%");
    m_ramValue  = valueLabel("— / — MB");
    m_vramValue = valueLabel("— / — MB");
    m_processMemLabel = valueLabel("Process: — MB");

    int row = 0;
    grid->addWidget(dimLabel(tr("CPU")),   row, 0); grid->addWidget(m_cpuBar,  row, 1); grid->addWidget(m_cpuValue,  row++, 2);
    grid->addWidget(dimLabel(tr("RAM")),   row, 0); grid->addWidget(m_ramBar,  row, 1); grid->addWidget(m_ramValue,  row++, 2);
    grid->addWidget(dimLabel(tr("VRAM")),  row, 0); grid->addWidget(m_vramBar, row, 1); grid->addWidget(m_vramValue, row++, 2);
    grid->addWidget(m_processMemLabel, row, 0, 1, 3);

    grid->setColumnStretch(1, 1);
    return group;
}

QWidget* GPUMonitorPage::createAppMetricsPanel() {
    auto* group = makeGroup(tr("Application Performance"));
    auto* grid = new QGridLayout(group);
    grid->setContentsMargins(12, 8, 12, 8);
    grid->setHorizontalSpacing(16);
    grid->setVerticalSpacing(4);

    m_fpsLabel       = valueLabel("0.0");
    m_fpsLabel->setStyleSheet(QStringLiteral("font-size: 22px; font-weight: bold; color: %1;").arg(Theme::AccentGreen));
    m_avgFpsLabel    = valueLabel("Avg: 0.0");
    m_droppedLabel   = valueLabel("0 dropped / 0 total");
    m_latencyLabel   = valueLabel("— ms");
    m_aiLatencyLabel = valueLabel("AI: — ms");
    m_scoreBar       = createBar();
    m_scoreLabel     = valueLabel("100 / 100");

    int row = 0;
    grid->addWidget(dimLabel(tr("FPS")),        row, 0); grid->addWidget(m_fpsLabel,       row, 1); grid->addWidget(m_avgFpsLabel, row++, 2);
    grid->addWidget(dimLabel(tr("Frames")),     row, 0); grid->addWidget(m_droppedLabel,   row++, 1, 1, 2);
    grid->addWidget(dimLabel(tr("Latency")),    row, 0); grid->addWidget(m_latencyLabel,   row++, 1, 1, 2);
    grid->addWidget(dimLabel(tr("AI")),         row, 0); grid->addWidget(m_aiLatencyLabel, row++, 1, 1, 2);
    grid->addWidget(dimLabel(tr("Score")),      row, 0); grid->addWidget(m_scoreBar,       row, 1); grid->addWidget(m_scoreLabel, row++, 2);

    grid->setColumnStretch(1, 1);
    return group;
}

QWidget* GPUMonitorPage::createAlertPanel() {
    auto* group = makeGroup(tr("Performance Alerts"));
    auto* lay = new QVBoxLayout(group);
    lay->setContentsMargins(12, 8, 12, 8);

    m_alertList = new QListWidget;
    m_alertList->setMinimumHeight(100);
    m_alertList->setStyleSheet(
        QStringLiteral(
            "QListWidget { background: %1; color: %2; border: 1px solid %3; border-radius: 4px; font-size: 12px; }"
            "QListWidget::item { padding: 3px 6px; }"
            "QListWidget::item:selected { background: %4; }")
            .arg(Theme::BgDark, Theme::TextPrimary, Theme::BorderDark, Theme::BgSelected));
    lay->addWidget(m_alertList, 1);

    auto* btnRow = new QHBoxLayout;
    btnRow->setSpacing(8);

    m_clearBtn = new QPushButton(tr("Clear Alerts"));
    m_clearBtn->setStyleSheet(
        QStringLiteral("QPushButton { background: %1; color: %2; border: 1px solid %3; border-radius: 4px; padding: 4px 12px; }"
                       "QPushButton:hover { background: %4; }")
            .arg(Theme::BgCard, Theme::TextPrimary, Theme::BorderMedium, Theme::BgHover));
    connect(m_clearBtn, &QPushButton::clicked, this, &GPUMonitorPage::onClearAlerts);
    btnRow->addWidget(m_clearBtn);

    m_exportBtn = new QPushButton(tr("Export CSV"));
    m_exportBtn->setStyleSheet(m_clearBtn->styleSheet());
    connect(m_exportBtn, &QPushButton::clicked, this, &GPUMonitorPage::onExportCSV);
    btnRow->addWidget(m_exportBtn);

    btnRow->addStretch();
    lay->addLayout(btnRow);

    return group;
}

// ══════════════════════════════════════════════════════════════════════════════
//  Style
// ══════════════════════════════════════════════════════════════════════════════

void GPUMonitorPage::applyStyle() {
    setStyleSheet(QStringLiteral("GPUMonitorPage { background: %1; }").arg(Theme::BgDark));
}

void GPUMonitorPage::updateBarColor(QProgressBar* bar, int value) {
    const char* color = Theme::AccentGreen;
    if (value >= 90)      color = Theme::AccentRed;
    else if (value >= 70) color = Theme::AccentYellow;
    else if (value >= 50) color = Theme::AccentOrange;

    bar->setStyleSheet(
        QStringLiteral(
            "QProgressBar { background: %1; border: 1px solid %2; border-radius: 4px; }"
            "QProgressBar::chunk { background: %3; border-radius: 3px; }")
            .arg(Theme::BgDark, Theme::BorderDark, color));
}

} // namespace ui