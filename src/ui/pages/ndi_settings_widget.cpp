// ═══════════════════════════════════════════════════════════════════════════════
//  NDISettingsWidget — implementation
// ═══════════════════════════════════════════════════════════════════════════════
#include "ui/pages/ndi_settings_widget.h"
#include "video/ndi_manager.h"
#include "video/input_manager.h"
#include "video/ndi_output.h"
#include "core/logger.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGroupBox>
#include <QLabel>
#include <QTableWidget>
#include <QHeaderView>
#include <QPushButton>
#include <QCheckBox>

namespace ui {

// ─── Construction ───────────────────────────────────────────────────────────

NDISettingsWidget::NDISettingsWidget(QWidget* parent)
    : QWidget(parent)
{
    buildUI();
}

// ─── Wiring ─────────────────────────────────────────────────────────────────

void NDISettingsWidget::setNDIManager(video::NDIManager* mgr)
{
    m_ndiManager = mgr;

    if (mgr) {
        connect(mgr, &video::NDIManager::discoveryUpdated,
                this, &NDISettingsWidget::onDiscoveryUpdated);
    }

    updateStatus();
    refreshSourceList();
}

void NDISettingsWidget::setInputManager(video::InputManager* inputMgr)
{
    m_inputManager = inputMgr;
}

void NDISettingsWidget::setNDIOutput(video::NDISender* output)
{
    m_ndiOutput = output;
    updateStatus();
}

// ─── UI Construction ────────────────────────────────────────────────────────

void NDISettingsWidget::buildUI()
{
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(12, 12, 12, 12);
    mainLayout->setSpacing(12);

    // ── Header ──────────────────────────────────────────────────
    auto* headerLabel = new QLabel(tr("📡 NDI Network I/O"), this);
    headerLabel->setStyleSheet(QStringLiteral(
        "font-size: 16px; font-weight: bold; color: #E0E0E0;"));
    mainLayout->addWidget(headerLabel);

    // ── Status group ────────────────────────────────────────────
    auto* statusGroup = new QGroupBox(tr("NDI Status"), this);
    auto* statusLayout = new QVBoxLayout(statusGroup);

    m_statusLabel = new QLabel(tr("Checking..."), this);
    m_statusLabel->setStyleSheet(QStringLiteral("color: #AAAAAA;"));
    statusLayout->addWidget(m_statusLabel);

    m_versionLabel = new QLabel(this);
    m_versionLabel->setStyleSheet(QStringLiteral("color: #888888; font-size: 11px;"));
    statusLayout->addWidget(m_versionLabel);

    mainLayout->addWidget(statusGroup);

    // ── Discovered sources group ────────────────────────────────
    auto* sourcesGroup = new QGroupBox(tr("NDI Sources on Network"), this);
    auto* sourcesLayout = new QVBoxLayout(sourcesGroup);

    m_sourceTable = new QTableWidget(0, 2, this);
    m_sourceTable->setHorizontalHeaderLabels({
        tr("Source Name"),
        tr("URL")
    });
    m_sourceTable->horizontalHeader()->setStretchLastSection(true);
    m_sourceTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_sourceTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_sourceTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_sourceTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_sourceTable->setAlternatingRowColors(true);
    m_sourceTable->verticalHeader()->setVisible(false);
    m_sourceTable->setMinimumHeight(150);
    sourcesLayout->addWidget(m_sourceTable);

    auto* btnRow = new QHBoxLayout;
    m_addSourceBtn = new QPushButton(tr("➕ Add as Input"), this);
    m_addSourceBtn->setToolTip(tr("Add the selected NDI source as a video input"));
    connect(m_addSourceBtn, &QPushButton::clicked, this, &NDISettingsWidget::onAddSourceClicked);
    btnRow->addWidget(m_addSourceBtn);

    m_refreshBtn = new QPushButton(tr("🔄 Refresh"), this);
    m_refreshBtn->setToolTip(tr("Manually refresh the NDI source list"));
    connect(m_refreshBtn, &QPushButton::clicked, this, &NDISettingsWidget::refreshSourceList);
    btnRow->addWidget(m_refreshBtn);

    btnRow->addStretch();
    sourcesLayout->addLayout(btnRow);

    mainLayout->addWidget(sourcesGroup);

    // ── NDI Output group ────────────────────────────────────────
    auto* outputGroup = new QGroupBox(tr("NDI Output (Program Feed)"), this);
    auto* outputLayout = new QVBoxLayout(outputGroup);

    m_enableOutputCheck = new QCheckBox(tr("Enable NDI Program Output"), this);
    m_enableOutputCheck->setToolTip(
        tr("Broadcast the program output as an NDI source visible on the network"));
    connect(m_enableOutputCheck, &QCheckBox::toggled,
            this, &NDISettingsWidget::onToggleOutput);
    outputLayout->addWidget(m_enableOutputCheck);

    m_outputStatusLabel = new QLabel(tr("Output: Inactive"), this);
    m_outputStatusLabel->setStyleSheet(QStringLiteral("color: #888888; font-size: 11px;"));
    outputLayout->addWidget(m_outputStatusLabel);

    mainLayout->addWidget(outputGroup);

    mainLayout->addStretch();
}

// ─── Public slots ───────────────────────────────────────────────────────────

void NDISettingsWidget::refreshSourceList()
{
    if (!m_sourceTable) return;

    m_sourceTable->setRowCount(0);

    if (!m_ndiManager || !m_ndiManager->isNDIAvailable()) {
        return;
    }

    const auto sources = m_ndiManager->discoveredSources();
    m_sourceTable->setRowCount(sources.size());

    for (qsizetype i = 0; i < sources.size(); ++i) {
        m_sourceTable->setItem(i, 0, new QTableWidgetItem(sources[i].name));
        m_sourceTable->setItem(i, 1, new QTableWidgetItem(sources[i].url));
    }
}

void NDISettingsWidget::updateStatus()
{
    if (!m_statusLabel) return;

    if (!m_ndiManager) {
        m_statusLabel->setText(tr("❌ NDIManager not connected"));
        m_statusLabel->setStyleSheet(QStringLiteral("color: #FF6666;"));
        if (m_versionLabel) m_versionLabel->setText({});
        return;
    }

    if (!m_ndiManager->isNDIAvailable()) {
        m_statusLabel->setText(tr("⚠️ NDI Runtime not installed — NDI features disabled"));
        m_statusLabel->setStyleSheet(QStringLiteral("color: #FFAA44;"));
        if (m_versionLabel)
            m_versionLabel->setText(
                tr("Install the free NDI Runtime from ndi.video to enable NDI support."));
    } else {
        const int count = m_ndiManager->sourceCount();
        m_statusLabel->setText(tr("✅ NDI Active — %1 source(s) discovered").arg(count));
        m_statusLabel->setStyleSheet(QStringLiteral("color: #66FF66;"));
        if (m_versionLabel)
            m_versionLabel->setText(tr("NDI SDK Version: %1")
                .arg(m_ndiManager->ndiVersion()));
    }

    // Output status
    if (m_outputStatusLabel) {
        if (m_ndiOutput && m_ndiOutput->isOutputActive()) {
            m_outputStatusLabel->setText(tr("Output: ✅ Active — '%1' visible on network")
                .arg(m_ndiOutput->sendName()));
            m_outputStatusLabel->setStyleSheet(QStringLiteral("color: #66FF66; font-size: 11px;"));
        } else {
            m_outputStatusLabel->setText(tr("Output: Inactive"));
            m_outputStatusLabel->setStyleSheet(QStringLiteral("color: #888888; font-size: 11px;"));
        }
    }
}

// ─── Private slots ──────────────────────────────────────────────────────────

void NDISettingsWidget::onAddSourceClicked()
{
    if (!m_sourceTable) return;

    int row = m_sourceTable->currentRow();
    if (row < 0) return;

    QString name = m_sourceTable->item(row, 0)->text();
    QString url  = m_sourceTable->item(row, 1)->text();

    emit addNDISourceRequested(name, url);
    core::Logger::info(QStringLiteral("NDISettingsWidget: user requested to add NDI source '%1'")
        .arg(name));
}

void NDISettingsWidget::onToggleOutput(bool checked)
{
    emit toggleNDIOutputRequested(checked);
}

void NDISettingsWidget::onDiscoveryUpdated()
{
    refreshSourceList();
    updateStatus();
}

} // namespace ui
