#include "ui/pages/output_manager_page.h"
#include "ui/theme.h"
#include "display/display_manager.h"
#include "display/output_window_manager.h"
#include "display/fullscreen_output_window.h"
#include "core/logger.h"

#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QComboBox>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFileDialog>
#include <QMessageBox>

namespace ui {

OutputManagerPage::OutputManagerPage(QWidget* parent)
    : QWidget(parent) {
    buildUI();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Manager setters
// ═══════════════════════════════════════════════════════════════════════════════

void OutputManagerPage::setDisplayManager(display::DisplayManager* mgr) {
    m_displayMgr = mgr;
    if (mgr) {
        connect(mgr, &display::DisplayManager::outputsChanged,
                this, &OutputManagerPage::refreshTable, Qt::UniqueConnection);
    }
    refreshTable();
}

void OutputManagerPage::setOutputWindowManager(display::OutputWindowManager* mgr) {
    m_outputWindowMgr = mgr;
    if (mgr) {
        connect(mgr, &display::OutputWindowManager::outputWindowStateChanged,
                this, [this](int slotIndex, bool /*opened*/) { updateRow(slotIndex); },
                Qt::UniqueConnection);
    }
    refreshTable();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Build UI
// ═══════════════════════════════════════════════════════════════════════════════

void OutputManagerPage::buildUI() {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(12);

    // ── Header ──────────────────────────────────────────────────
    auto* title = new QLabel(tr("Output Manager  (max 8 — physical + NDI)"), this);
    title->setStyleSheet(
        QStringLiteral("font-size: 16px; font-weight: bold; color: %1; background: transparent;")
            .arg(Theme::TextPrimary));
    layout->addWidget(title);

    // ── Global action bar ───────────────────────────────────────
    auto* actionsRow = new QHBoxLayout();
    actionsRow->setSpacing(8);

    auto makeActionBtn = [this](const QString& text, const char* color) -> QPushButton* {
        auto* btn = new QPushButton(text, this);
        btn->setFixedHeight(28);
        btn->setStyleSheet(
            QStringLiteral("QPushButton {"
                           "  background: %1; color: white; font-size: 11px; font-weight: bold;"
                           "  border: none; border-radius: 4px; padding: 4px 12px;"
                           "}"
                           "QPushButton:hover { opacity: 0.85; }"
                           "QPushButton:pressed { opacity: 0.7; }")
                .arg(color));
        return btn;
    };

    auto* identifyAllBtn = makeActionBtn(tr("🔍 Identify All"), Theme::AccentBlue);
    connect(identifyAllBtn, &QPushButton::clicked, this, &OutputManagerPage::onIdentifyAll);
    actionsRow->addWidget(identifyAllBtn);

    auto* closeAllBtn = makeActionBtn(tr("✕ Close All"), Theme::AccentRed);
    connect(closeAllBtn, &QPushButton::clicked, this, &OutputManagerPage::onCloseAll);
    actionsRow->addWidget(closeAllBtn);

    actionsRow->addStretch();

    auto* saveBtn = makeActionBtn(tr("💾 Save Config"), Theme::AccentGreen);
    connect(saveBtn, &QPushButton::clicked, this, &OutputManagerPage::onSaveConfig);
    actionsRow->addWidget(saveBtn);

    auto* loadBtn = makeActionBtn(tr("📂 Load Config"), Theme::AccentYellow);
    connect(loadBtn, &QPushButton::clicked, this, &OutputManagerPage::onLoadConfig);
    actionsRow->addWidget(loadBtn);

    layout->addLayout(actionsRow);

    // ── Table: 8 rows × 8 columns ──────────────────────────────
    // Columns: #, Name, Type, Resolution, Connection, Status, Test Pattern, Actions
    m_table = new QTableWidget(8, 8, this);
    m_table->setHorizontalHeaderLabels({
        tr("#"), tr("Name"), tr("Type"), tr("Resolution"),
        tr("Connection"), tr("Status"), tr("Test Pattern"), tr("Actions")});
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->verticalHeader()->setVisible(false);
    m_table->setAlternatingRowColors(true);
    m_table->setStyleSheet(
        QStringLiteral("QTableWidget { alternate-background-color: %1; gridline-color: %2; }"
                       "QTableWidget::item { padding: 2px 4px; }")
            .arg(Theme::BgPanel, Theme::BorderDark));

    m_table->setColumnWidth(0, 30);
    m_table->setColumnWidth(1, 150);
    m_table->setColumnWidth(2, 70);
    m_table->setColumnWidth(3, 110);
    m_table->setColumnWidth(4, 80);
    m_table->setColumnWidth(5, 90);
    m_table->setColumnWidth(6, 130);

    // Set up each row
    for (int i = 0; i < 8; ++i) {
        m_table->setRowHeight(i, 36);

        // # column
        auto setItem = [&](int col, const QString& text) {
            auto* item = new QTableWidgetItem(text);
            item->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled);
            m_table->setItem(i, col, item);
        };
        setItem(0, QString::number(i + 1));
        setItem(1, QStringLiteral("—"));
        setItem(2, QStringLiteral("—"));
        setItem(3, QStringLiteral("—"));
        setItem(4, QStringLiteral("—"));
        setItem(5, tr("Not assigned"));

        // Test Pattern combo (column 6)
        auto* patternCombo = new QComboBox(this);
        patternCombo->addItem(tr("None"),       0);
        patternCombo->addItem(tr("Color bars"), 1);
        patternCombo->addItem(tr("Grid"),       2);
        patternCombo->addItem(tr("Gradient"),   3);
        patternCombo->addItem(tr("Red"),        4);
        patternCombo->addItem(tr("Green"),      5);
        patternCombo->addItem(tr("Blue"),       6);
        patternCombo->addItem(tr("White"),      7);
        patternCombo->setFixedHeight(26);
        patternCombo->setStyleSheet(
            QStringLiteral("QComboBox { background: %1; color: %2; border: 1px solid %3;"
                           " border-radius: 3px; padding: 1px 4px; font-size: 10px; }"
                           "QComboBox::drop-down { border: none; width: 14px; }")
                .arg(Theme::BgDark, Theme::TextPrimary, Theme::BorderDark));

        const int slotIdx = i;
        connect(patternCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
                this, [this, slotIdx](int) { onTestPatternChanged(slotIdx); });

        m_patternCombos[static_cast<size_t>(i)] = patternCombo;
        m_table->setCellWidget(i, 6, patternCombo);

        // Actions column (7): Fullscreen toggle + Identify buttons
        auto* actionsWidget = new QWidget(this);
        auto* actionsLayout = new QHBoxLayout(actionsWidget);
        actionsLayout->setContentsMargins(2, 2, 2, 2);
        actionsLayout->setSpacing(4);

        auto* fsBtn = new QPushButton(tr("▶ Open"), this);
        fsBtn->setFixedSize(65, 24);
        fsBtn->setStyleSheet(
            QStringLiteral("QPushButton {"
                           "  background: %1; color: white; font-size: 9px; font-weight: bold;"
                           "  border: none; border-radius: 3px;"
                           "}"
                           "QPushButton:hover { background: %2; }")
                .arg(Theme::AccentGreen, Theme::AccentBlue));
        connect(fsBtn, &QPushButton::clicked, this, [this, slotIdx]() { onToggleFullscreen(slotIdx); });
        m_fullscreenBtns[static_cast<size_t>(i)] = fsBtn;
        actionsLayout->addWidget(fsBtn);

        auto* idBtn = new QPushButton(tr("🔍"), this);
        idBtn->setFixedSize(30, 24);
        idBtn->setToolTip(tr("Identify this output"));
        idBtn->setStyleSheet(
            QStringLiteral("QPushButton {"
                           "  background: %1; color: white; font-size: 12px;"
                           "  border: none; border-radius: 3px;"
                           "}"
                           "QPushButton:hover { background: %2; }")
                .arg(Theme::AccentBlue, Theme::AccentGreen));
        connect(idBtn, &QPushButton::clicked, this, [this, slotIdx]() { onIdentifySlot(slotIdx); });
        actionsLayout->addWidget(idBtn);

        actionsLayout->addStretch();
        m_table->setCellWidget(i, 7, actionsWidget);
    }

    layout->addWidget(m_table, 1);

    connect(m_table, &QTableWidget::cellDoubleClicked, this, [this](int row, int) {
        emit configureOutput(row);
    });

    // ── Status label ─────────────────────────────────────────────
    m_statusLabel = new QLabel(
        tr("Double click a row to configure. Use the buttons to open fullscreen output."), this);
    m_statusLabel->setStyleSheet(
        QStringLiteral("color: %1; font-size: 11px; background: transparent;").arg(Theme::TextMuted));
    m_statusLabel->setWordWrap(true);
    layout->addWidget(m_statusLabel);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Table refresh
// ═══════════════════════════════════════════════════════════════════════════════

void OutputManagerPage::refreshTable() {
    for (int i = 0; i < 8; ++i)
        updateRow(i);
}

void OutputManagerPage::updateRow(int row) {
    if (row < 0 || row >= 8 || !m_table) return;

    auto setCell = [&](int col, const QString& text) {
        auto* item = m_table->item(row, col);
        if (item)
            item->setText(text);
    };

    // Determine what's assigned to this slot
    QString outId;
    if (m_outputWindowMgr) {
        const auto& assignments = m_outputWindowMgr->slotAssignments();
        auto it = assignments.find(row);
        if (it != assignments.end())
            outId = it->second;
    }

    if (outId.isEmpty() || !m_displayMgr) {
        setCell(1, QStringLiteral("—"));
        setCell(2, QStringLiteral("—"));
        setCell(3, QStringLiteral("—"));
        setCell(4, QStringLiteral("—"));
        setCell(5, tr("Not assigned"));

        // Update fullscreen button
        if (m_fullscreenBtns[static_cast<size_t>(row)]) {
            m_fullscreenBtns[static_cast<size_t>(row)]->setText(tr("▶ Open"));
            m_fullscreenBtns[static_cast<size_t>(row)]->setEnabled(false);
        }
        return;
    }

    // Look up device info
    auto dev = m_displayMgr->outputById(outId);
    if (!dev) {
        setCell(1, tr("(disconnected)"));
        setCell(2, QStringLiteral("—"));
        setCell(3, QStringLiteral("—"));
        setCell(4, QStringLiteral("—"));
        setCell(5, tr("⚠ Disconnected"));
        return;
    }

    setCell(1, dev->name);
    setCell(2, display::outputTypeToString(dev->type));
    setCell(3, QStringLiteral("%1×%2").arg(dev->width).arg(dev->height));
    setCell(4, display::connectionKindToString(dev->connection));

    // Status depends on whether fullscreen window is open
    const bool fsActive = m_outputWindowMgr && m_outputWindowMgr->isSlotActive(row);
    setCell(5, fsActive ? tr("🟢 Active") : tr("Ready"));

    // Update fullscreen button
    if (m_fullscreenBtns[static_cast<size_t>(row)]) {
        QPushButton* btn = m_fullscreenBtns[static_cast<size_t>(row)].data();
        btn->setEnabled(true);
        if (fsActive) {
            btn->setText(tr("■ Close"));
            btn->setStyleSheet(
                QStringLiteral("QPushButton {"
                               "  background: %1; color: white; font-size: 9px; font-weight: bold;"
                               "  border: none; border-radius: 3px;"
                               "}"
                               "QPushButton:hover { background: %2; }")
                    .arg(Theme::AccentRed, Theme::AccentYellow));
        } else {
            btn->setText(tr("▶ Open"));
            btn->setStyleSheet(
                QStringLiteral("QPushButton {"
                               "  background: %1; color: white; font-size: 9px; font-weight: bold;"
                               "  border: none; border-radius: 3px;"
                               "}"
                               "QPushButton:hover { background: %2; }")
                    .arg(Theme::AccentGreen, Theme::AccentBlue));
        }
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Global actions
// ═══════════════════════════════════════════════════════════════════════════════

void OutputManagerPage::onIdentifyAll() {
    if (!m_outputWindowMgr) return;
    m_outputWindowMgr->identifyAll(3000);
    if (m_statusLabel)
        m_statusLabel->setText(tr("Identify sent to all active outputs"));
}

void OutputManagerPage::onCloseAll() {
    if (!m_outputWindowMgr) return;
    m_outputWindowMgr->closeAll();
    refreshTable();
    if (m_statusLabel)
        m_statusLabel->setText(tr("All fullscreen outputs closed"));
}

void OutputManagerPage::onSaveConfig() {
    if (!m_outputWindowMgr) return;
    const QString path = QFileDialog::getSaveFileName(
        this, tr("Save output configuration"), QString(),
        tr("JSON (*.json)"));
    if (path.isEmpty()) return;

    if (m_outputWindowMgr->saveSlotConfig(path)) {
        if (m_statusLabel)
            m_statusLabel->setText(tr("✓ Configuration saved to: %1").arg(path));
    } else {
        QMessageBox::warning(this, tr("Error"), tr("Unable to save configuration."));
    }
}

void OutputManagerPage::onLoadConfig() {
    if (!m_outputWindowMgr) return;
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Load output configuration"), QString(),
        tr("JSON (*.json)"));
    if (path.isEmpty()) return;

    if (m_outputWindowMgr->loadSlotConfig(path)) {
        refreshTable();
        if (m_statusLabel)
            m_statusLabel->setText(tr("✓ Configuration loaded from: %1").arg(path));
    } else {
        QMessageBox::warning(this, tr("Error"), tr("Unable to load configuration."));
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Per-slot actions
// ═══════════════════════════════════════════════════════════════════════════════

void OutputManagerPage::onTestPatternChanged(int slotIndex) {
    if (!m_outputWindowMgr) return;
    if (slotIndex < 0 || slotIndex >= 8) return;

    QComboBox* combo = m_patternCombos[static_cast<size_t>(slotIndex)].data();
    if (!combo) return;

    const int patternId = combo->currentData().toInt();
    m_outputWindowMgr->setTestPattern(slotIndex,
                                       static_cast<display::TestPattern>(patternId));
}

void OutputManagerPage::onToggleFullscreen(int slotIndex) {
    if (!m_outputWindowMgr) return;
    if (slotIndex < 0 || slotIndex >= 8) return;

    if (m_outputWindowMgr->isSlotActive(slotIndex)) {
        m_outputWindowMgr->closeOutput(slotIndex);
    } else {
        // Get the assigned output ID for this slot
        const auto& assignments = m_outputWindowMgr->slotAssignments();
        auto it = assignments.find(slotIndex);
        if (it == assignments.end() || it->second.isEmpty()) {
            if (m_statusLabel)
                m_statusLabel->setText(tr("⚠ Slot %1: no output assigned").arg(slotIndex + 1));
            return;
        }
        if (!m_outputWindowMgr->openOutput(slotIndex, it->second)) {
            if (m_statusLabel)
                m_statusLabel->setText(tr("⚠ Slot %1: unable to open fullscreen").arg(slotIndex + 1));
            return;
        }
    }
    updateRow(slotIndex);
}

void OutputManagerPage::onIdentifySlot(int slotIndex) {
    if (!m_outputWindowMgr) return;
    if (slotIndex < 0 || slotIndex >= 8) return;

    if (m_outputWindowMgr->isSlotActive(slotIndex)) {
        m_outputWindowMgr->identifySlot(slotIndex, 3000);
        if (m_statusLabel)
            m_statusLabel->setText(tr("Identify sent to output %1").arg(slotIndex + 1));
    } else {
        if (m_statusLabel)
            m_statusLabel->setText(tr("⚠ Output %1 not active — open fullscreen first").arg(slotIndex + 1));
    }
}

} // namespace ui
