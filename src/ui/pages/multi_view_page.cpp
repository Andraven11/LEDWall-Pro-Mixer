#include "ui/pages/multi_view_page.h"
#include "display/multi_view_renderer.h"
#include "display/output_window_manager.h"
#include "video/input_manager.h"
#include "video/input_source.h"
#include "compositing/mix_bus.h"
#include "core/logger.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QGroupBox>
#include <QComboBox>
#include <QSpinBox>
#include <QCheckBox>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QHeaderView>

namespace ui {

// ═══════════════════════════════════════════════════════════════════════════════
//  Construction
// ═══════════════════════════════════════════════════════════════════════════════

MultiViewPage::MultiViewPage(QWidget* parent)
    : QWidget(parent)
{
    buildUI();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Dependency injection
// ═══════════════════════════════════════════════════════════════════════════════

void MultiViewPage::setMultiViewRenderer(display::MultiViewRenderer* renderer)
{
    m_renderer = renderer;
    if (!m_renderer) return;

    // Sync UI with renderer state
    m_layoutCombo->setCurrentIndex(static_cast<int>(m_renderer->layout()));
    m_tallyBorderSpin->setValue(m_renderer->tallyBorderWidth());
    m_outputSlotCombo->setCurrentIndex(m_renderer->outputSlot() + 1);  // +1 for "Disabled"

    refreshCellTable();
}

void MultiViewPage::setOutputWindowManager(display::OutputWindowManager* owm)
{
    m_outputWindowMgr = owm;
    populateSlotCombos();
}

void MultiViewPage::setInputManager(video::InputManager* mgr)
{
    m_inputManager = mgr;
}

void MultiViewPage::setMixBus(compositing::MixBus* bus)
{
    m_mixBus = bus;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  UI construction
// ═══════════════════════════════════════════════════════════════════════════════

void MultiViewPage::buildUI()
{
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(12, 12, 12, 12);

    // ── Title ───────────────────────────────────────────────────
    auto* title = new QLabel(tr("<h2>🖥 Multi-View Output</h2>"));
    mainLayout->addWidget(title);

    auto* desc = new QLabel(tr(
        "Configure a multi-view grid showing multiple sources, Preview, and Program "
        "on a single output monitor. Tally borders indicate PGM (red) and PVW (green) status."));
    desc->setWordWrap(true);
    mainLayout->addWidget(desc);

    // ── General settings ─────────────────────────────────────────
    auto* settingsGroup = new QGroupBox(tr("Settings"));
    auto* settingsLayout = new QFormLayout(settingsGroup);

    // Enable/Disable
    m_enableCheck = new QCheckBox(tr("Enable Multi-View Output"));
    settingsLayout->addRow(m_enableCheck);

    // Layout preset
    m_layoutCombo = new QComboBox();
    m_layoutCombo->addItem(tr("2×2 Grid (4 cells)"));
    m_layoutCombo->addItem(tr("3×3 Grid (9 cells)"));
    m_layoutCombo->addItem(tr("4×4 Grid (16 cells)"));
    m_layoutCombo->addItem(tr("PGM Large + 5 Small"));
    m_layoutCombo->addItem(tr("PVW + PGM + 4 Inputs"));
    m_layoutCombo->addItem(tr("Custom"));
    m_layoutCombo->setCurrentIndex(1);  // Default: 3×3
    settingsLayout->addRow(tr("Layout:"), m_layoutCombo);

    // Output slot
    m_outputSlotCombo = new QComboBox();
    m_outputSlotCombo->addItem(tr("— Disabled —"));
    for (int i = 1; i <= 8; ++i)
        m_outputSlotCombo->addItem(tr("Output Slot %1").arg(i));
    settingsLayout->addRow(tr("Output Slot:"), m_outputSlotCombo);

    // Tally border width
    m_tallyBorderSpin = new QSpinBox();
    m_tallyBorderSpin->setRange(1, 20);
    m_tallyBorderSpin->setValue(4);
    m_tallyBorderSpin->setSuffix(tr(" px"));
    settingsLayout->addRow(tr("Tally Border:"), m_tallyBorderSpin);

    mainLayout->addWidget(settingsGroup);

    // ── Cell assignment table ────────────────────────────────────
    auto* cellGroup = new QGroupBox(tr("Cell Assignment"));
    auto* cellLayout = new QVBoxLayout(cellGroup);

    // Toolbar
    auto* toolBar = new QHBoxLayout();
    m_autoAssignBtn = new QPushButton(tr("Auto-Assign Sources"));
    toolBar->addWidget(m_autoAssignBtn);
    toolBar->addStretch();

    m_statusLabel = new QLabel(tr("Multi-View: Disabled"));
    toolBar->addWidget(m_statusLabel);
    cellLayout->addLayout(toolBar);

    // Table
    m_cellTable = new QTableWidget(0, 3);
    m_cellTable->setHorizontalHeaderLabels({tr("Cell"), tr("Type"), tr("Source / Label")});
    m_cellTable->horizontalHeader()->setStretchLastSection(true);
    m_cellTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_cellTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_cellTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    cellLayout->addWidget(m_cellTable);

    mainLayout->addWidget(cellGroup, 1);

    // ── Connections ──────────────────────────────────────────────
    connect(m_layoutCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &MultiViewPage::onLayoutChanged);
    connect(m_outputSlotCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &MultiViewPage::onOutputSlotChanged);
    connect(m_autoAssignBtn, &QPushButton::clicked,
            this, &MultiViewPage::onAutoAssignClicked);
    connect(m_enableCheck, &QCheckBox::toggled,
            this, &MultiViewPage::onEnableToggled);
    connect(m_tallyBorderSpin, QOverload<int>::of(&QSpinBox::valueChanged),
            this, &MultiViewPage::onTallyBorderChanged);
    // Cell assignment changes are handled by per-row QComboBox lambdas
    // in refreshCellTable(), not by QTableWidget::cellChanged.
}

void MultiViewPage::populateSlotCombos()
{
    // Already populated with fixed items — no dynamic changes needed for now
}

QStringList MultiViewPage::slotTypeOptions() const
{
    return {
        tr("Empty"),
        tr("Input Source"),
        tr("Preview"),
        tr("Program"),
        tr("Label")
    };
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Slots
// ═══════════════════════════════════════════════════════════════════════════════

void MultiViewPage::onLayoutChanged(int comboIndex)
{
    if (!m_renderer) return;
    m_renderer->setLayout(static_cast<display::MultiViewLayout>(comboIndex));
    refreshCellTable();
}

void MultiViewPage::onOutputSlotChanged(int comboIndex)
{
    if (!m_renderer) return;
    m_renderer->setOutputSlot(comboIndex - 1);  // -1 for "Disabled"

    if (comboIndex > 0) {
        m_statusLabel->setText(tr("Multi-View: Slot %1").arg(comboIndex));
    } else {
        m_statusLabel->setText(tr("Multi-View: Disabled"));
    }
}

void MultiViewPage::onAutoAssignClicked()
{
    if (!m_renderer) return;
    m_renderer->autoAssignSources();
    refreshCellTable();
    core::Logger::info("[MultiView] Auto-assigned sources to cells");
}

void MultiViewPage::onEnableToggled(bool checked)
{
    if (!m_renderer) return;

    m_renderer->setEnabled(checked);

    if (checked) {
        m_statusLabel->setText(tr("Multi-View: Enabled"));
        core::Logger::info("[MultiView] Enabled");
    } else {
        m_statusLabel->setText(tr("Multi-View: Disabled"));
        core::Logger::info("[MultiView] Disabled");
    }
}

void MultiViewPage::onTallyBorderChanged(int value)
{
    if (!m_renderer) return;
    m_renderer->setTallyBorderWidth(value);
}

void MultiViewPage::onCellAssignmentChanged(int row, int column)
{
    if (m_updatingTable || !m_renderer) return;

    if (column == 1) {
        // Type column changed (via combo box in cellWidget)
        auto* combo = qobject_cast<QComboBox*>(m_cellTable->cellWidget(row, 1));
        if (!combo) return;

        display::MultiViewSlot s = m_renderer->slot(row);
        const int idx = combo->currentIndex();
        switch (idx) {
        case 0: s.type = display::MultiViewSlotType::Empty;       break;
        case 1: s.type = display::MultiViewSlotType::InputSource; break;
        case 2: s.type = display::MultiViewSlotType::Preview;     break;
        case 3: s.type = display::MultiViewSlotType::Program;     break;
        case 4: s.type = display::MultiViewSlotType::Label;       break;
        default: break;
        }
        m_renderer->setSlot(row, s);
    } else if (column == 2) {
        // Source/Label column — update source ID or label
        auto* combo = qobject_cast<QComboBox*>(m_cellTable->cellWidget(row, 2));
        display::MultiViewSlot s = m_renderer->slot(row);
        if (combo && s.type == display::MultiViewSlotType::InputSource) {
            s.sourceId = combo->currentData().toString();
            s.label    = combo->currentText();
        }
        m_renderer->setSlot(row, s);
    }
}

void MultiViewPage::refreshCellTable()
{
    if (!m_renderer) return;

    m_updatingTable = true;

    const int cells = m_renderer->cellCount();
    m_cellTable->setRowCount(cells);

    const QStringList typeOptions = slotTypeOptions();

    // Collect source list for combo boxes
    QStringList sourceIds;
    QStringList sourceNames;
    if (m_inputManager) {
        sourceIds = m_inputManager->sourceIds();
        for (const auto& id : sourceIds) {
            auto* src = m_inputManager->source(id);
            sourceNames << (src ? src->name() : id);
        }
    }

    for (int i = 0; i < cells; ++i) {
        const auto s = m_renderer->slot(i);

        // Column 0: Cell index
        auto* cellItem = new QTableWidgetItem(tr("Cell %1").arg(i + 1));
        cellItem->setFlags(cellItem->flags() & ~Qt::ItemIsEditable);
        m_cellTable->setItem(i, 0, cellItem);

        // Column 1: Type combo
        auto* typeCombo = new QComboBox();
        typeCombo->addItems(typeOptions);
        switch (s.type) {
        case display::MultiViewSlotType::Empty:       typeCombo->setCurrentIndex(0); break;
        case display::MultiViewSlotType::InputSource: typeCombo->setCurrentIndex(1); break;
        case display::MultiViewSlotType::Preview:     typeCombo->setCurrentIndex(2); break;
        case display::MultiViewSlotType::Program:     typeCombo->setCurrentIndex(3); break;
        case display::MultiViewSlotType::Label:       typeCombo->setCurrentIndex(4); break;
        default: typeCombo->setCurrentIndex(0); break;
        }
        connect(typeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
                this, [this, i](int) { onCellAssignmentChanged(i, 1); });
        m_cellTable->setCellWidget(i, 1, typeCombo);

        // Column 2: Source selection or label
        if (s.type == display::MultiViewSlotType::InputSource) {
            auto* srcCombo = new QComboBox();
            for (int j = 0; j < sourceIds.size(); ++j)
                srcCombo->addItem(sourceNames[j], sourceIds[j]);
            // Select current
            const int curIdx = sourceIds.indexOf(s.sourceId);
            if (curIdx >= 0) srcCombo->setCurrentIndex(curIdx);
            connect(srcCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
                    this, [this, i](int) { onCellAssignmentChanged(i, 2); });
            m_cellTable->setCellWidget(i, 2, srcCombo);
        } else {
            auto* labelItem = new QTableWidgetItem(s.label);
            labelItem->setFlags(labelItem->flags() & ~Qt::ItemIsEditable);
            m_cellTable->setItem(i, 2, labelItem);
        }
    }

    m_updatingTable = false;
}

} // namespace ui
