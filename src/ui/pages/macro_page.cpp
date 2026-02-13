#include "ui/pages/macro_page.h"
#include "core/macro_engine.h"
#include "core/logger.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QSplitter>
#include <QGroupBox>
#include <QListWidget>
#include <QTableWidget>
#include <QHeaderView>
#include <QPushButton>
#include <QComboBox>
#include <QLineEdit>
#include <QLabel>
#include <QKeySequenceEdit>
#include <QFileDialog>
#include <QInputDialog>
#include <QMessageBox>

namespace ui {

// ═══════════════════════════════════════════════════════════════════════════════
//  Construction
// ═══════════════════════════════════════════════════════════════════════════════

MacroPage::MacroPage(QWidget* parent)
    : QWidget(parent)
{
    buildUI();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Dependency injection
// ═══════════════════════════════════════════════════════════════════════════════

void MacroPage::setMacroEngine(core::MacroEngine* engine)
{
    m_engine = engine;
    if (!m_engine) return;

    // Wire engine signals
    connect(m_engine, &core::MacroEngine::macroAdded,   this, &MacroPage::refreshMacroList);
    connect(m_engine, &core::MacroEngine::macroRemoved, this, &MacroPage::refreshMacroList);
    connect(m_engine, &core::MacroEngine::macrosLoaded, this, &MacroPage::refreshMacroList);
    connect(m_engine, &core::MacroEngine::macroChanged, this, [this](const QString& id) {
        if (id == selectedMacroId()) refreshStepTable();
    });

    connect(m_engine, &core::MacroEngine::macroStarted,       this, &MacroPage::onMacroStarted);
    connect(m_engine, &core::MacroEngine::macroStepExecuting,  this, &MacroPage::onMacroStepExecuting);
    connect(m_engine, &core::MacroEngine::macroCompleted,      this, &MacroPage::onMacroCompleted);
    connect(m_engine, &core::MacroEngine::macroAborted,        this, &MacroPage::onMacroAborted);

    // Populate action combo
    m_actionCombo->clear();
    const QStringList actions = m_engine->availableActions();
    for (const auto& a : actions)
        m_actionCombo->addItem(a);

    refreshMacroList();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  UI construction
// ═══════════════════════════════════════════════════════════════════════════════

void MacroPage::buildUI()
{
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(12, 12, 12, 12);

    // ── Title ───────────────────────────────────────────────────
    auto* title = new QLabel(tr("<h2>Macro System</h2>"));
    mainLayout->addWidget(title);

    auto* desc = new QLabel(tr(
        "Create scripted sequences of actions — scene switches, transitions, "
        "recording controls, audio adjustments — triggered by hotkey, MIDI, "
        "or HID controller."));
    desc->setWordWrap(true);
    mainLayout->addWidget(desc);

    // ── Splitter: macro list | step editor ───────────────────────
    auto* splitter = new QSplitter(Qt::Horizontal);

    // ─── Left panel: Macro list ─────────────────────────────────
    auto* leftPanel = new QGroupBox(tr("Macros"));
    auto* leftLayout = new QVBoxLayout(leftPanel);

    m_macroList = new QListWidget();
    m_macroList->setMinimumWidth(200);
    leftLayout->addWidget(m_macroList);

    auto* macroButtons = new QHBoxLayout();
    m_addMacroBtn = new QPushButton(tr("+"));
    m_addMacroBtn->setToolTip(tr("Add Macro"));
    m_addMacroBtn->setMaximumWidth(40);
    m_removeMacroBtn = new QPushButton(tr("−"));
    m_removeMacroBtn->setToolTip(tr("Remove Macro"));
    m_removeMacroBtn->setMaximumWidth(40);
    m_duplicateBtn = new QPushButton(tr("⧉"));
    m_duplicateBtn->setToolTip(tr("Duplicate Macro"));
    m_duplicateBtn->setMaximumWidth(40);
    macroButtons->addWidget(m_addMacroBtn);
    macroButtons->addWidget(m_removeMacroBtn);
    macroButtons->addWidget(m_duplicateBtn);
    macroButtons->addStretch();
    leftLayout->addLayout(macroButtons);

    // Import/Export
    auto* ioLayout = new QHBoxLayout();
    m_importBtn = new QPushButton(tr("Import..."));
    m_exportBtn = new QPushButton(tr("Export..."));
    ioLayout->addWidget(m_importBtn);
    ioLayout->addWidget(m_exportBtn);
    leftLayout->addLayout(ioLayout);

    splitter->addWidget(leftPanel);

    // ─── Right panel: Step editor ───────────────────────────────
    auto* rightPanel = new QWidget();
    auto* rightLayout = new QVBoxLayout(rightPanel);
    rightLayout->setContentsMargins(0, 0, 0, 0);

    // Hotkey row
    auto* hotkeyGroup = new QGroupBox(tr("Hotkey & Execution"));
    auto* hotkeyLayout = new QHBoxLayout(hotkeyGroup);

    hotkeyLayout->addWidget(new QLabel(tr("Hotkey:")));
    m_hotkeyEdit = new QKeySequenceEdit();
    m_hotkeyEdit->setMaximumWidth(200);
    hotkeyLayout->addWidget(m_hotkeyEdit);

    m_runBtn = new QPushButton(tr("▶ Run"));
    m_runBtn->setStyleSheet(QStringLiteral("QPushButton { background-color: #2a7a2a; color: white; font-weight: bold; padding: 4px 12px; }"));
    m_stopBtn = new QPushButton(tr("■ Stop"));
    m_stopBtn->setStyleSheet(QStringLiteral("QPushButton { background-color: #7a2a2a; color: white; font-weight: bold; padding: 4px 12px; }"));
    m_stopBtn->setEnabled(false);
    hotkeyLayout->addWidget(m_runBtn);
    hotkeyLayout->addWidget(m_stopBtn);

    m_statusLabel = new QLabel(tr("Idle"));
    hotkeyLayout->addWidget(m_statusLabel);
    hotkeyLayout->addStretch();

    rightLayout->addWidget(hotkeyGroup);

    // Step table
    auto* stepGroup = new QGroupBox(tr("Steps"));
    auto* stepLayout = new QVBoxLayout(stepGroup);

    m_stepTable = new QTableWidget(0, 4);
    m_stepTable->setHorizontalHeaderLabels({tr("Type"), tr("Action / Value"), tr("Delay (ms)"), tr("Comment")});
    m_stepTable->horizontalHeader()->setStretchLastSection(true);
    m_stepTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_stepTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_stepTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_stepTable->setSelectionMode(QAbstractItemView::SingleSelection);
    stepLayout->addWidget(m_stepTable);

    // Add step row
    auto* addStepLayout = new QHBoxLayout();
    m_actionCombo = new QComboBox();
    m_actionCombo->setEditable(false);
    m_actionCombo->setMinimumWidth(200);
    addStepLayout->addWidget(m_actionCombo);

    m_actionEdit = new QLineEdit();
    m_actionEdit->setPlaceholderText(tr("Custom action or override..."));
    addStepLayout->addWidget(m_actionEdit);

    m_addStepBtn = new QPushButton(tr("+ Add Step"));
    addStepLayout->addWidget(m_addStepBtn);
    stepLayout->addLayout(addStepLayout);

    // Step reorder/remove buttons
    auto* stepButtons = new QHBoxLayout();
    m_removeStepBtn = new QPushButton(tr("Remove Step"));
    m_moveUpBtn     = new QPushButton(tr("↑ Up"));
    m_moveDownBtn   = new QPushButton(tr("↓ Down"));
    stepButtons->addWidget(m_removeStepBtn);
    stepButtons->addWidget(m_moveUpBtn);
    stepButtons->addWidget(m_moveDownBtn);
    stepButtons->addStretch();
    stepLayout->addLayout(stepButtons);

    rightLayout->addWidget(stepGroup, 1);
    splitter->addWidget(rightPanel);

    // Set splitter proportions
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 3);
    mainLayout->addWidget(splitter, 1);

    // ── Connections ──────────────────────────────────────────────
    connect(m_addMacroBtn,   &QPushButton::clicked, this, &MacroPage::onAddMacro);
    connect(m_removeMacroBtn,&QPushButton::clicked, this, &MacroPage::onRemoveMacro);
    connect(m_duplicateBtn,  &QPushButton::clicked, this, &MacroPage::onDuplicateMacro);
    connect(m_macroList, &QListWidget::currentRowChanged,
            this, [this](int) { onMacroSelectionChanged(); });

    connect(m_addStepBtn,    &QPushButton::clicked, this, &MacroPage::onAddStep);
    connect(m_removeStepBtn, &QPushButton::clicked, this, &MacroPage::onRemoveStep);
    connect(m_moveUpBtn,     &QPushButton::clicked, this, &MacroPage::onMoveStepUp);
    connect(m_moveDownBtn,   &QPushButton::clicked, this, &MacroPage::onMoveStepDown);

    connect(m_runBtn,  &QPushButton::clicked, this, &MacroPage::onRunMacro);
    connect(m_stopBtn, &QPushButton::clicked, this, &MacroPage::onStopMacro);

    connect(m_hotkeyEdit, &QKeySequenceEdit::keySequenceChanged,
            this, &MacroPage::onHotkeyChanged);

    connect(m_importBtn, &QPushButton::clicked, this, &MacroPage::onImportMacros);
    connect(m_exportBtn, &QPushButton::clicked, this, &MacroPage::onExportMacros);

    connect(m_stepTable, &QTableWidget::cellChanged,
            this, &MacroPage::onStepChanged);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Macro list management
// ═══════════════════════════════════════════════════════════════════════════════

void MacroPage::onAddMacro()
{
    if (!m_engine) return;
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("New Macro"),
                                                tr("Macro name:"),
                                                QLineEdit::Normal,
                                                tr("New Macro"), &ok);
    if (!ok || name.isEmpty()) return;
    const QString id = m_engine->addMacro(name);
    // Select the new macro
    refreshMacroList();
    for (int i = 0; i < m_macroList->count(); ++i) {
        if (m_macroList->item(i)->data(Qt::UserRole).toString() == id) {
            m_macroList->setCurrentRow(i);
            break;
        }
    }
}

void MacroPage::onRemoveMacro()
{
    if (!m_engine) return;
    const QString id = selectedMacroId();
    if (id.isEmpty()) return;

    const auto* m = m_engine->macro(id);
    if (!m) return;

    if (QMessageBox::question(this, tr("Remove Macro"),
            tr("Remove macro '%1'?").arg(m->name)) != QMessageBox::Yes)
        return;

    m_engine->removeMacro(id);
}

void MacroPage::onDuplicateMacro()
{
    if (!m_engine) return;
    const QString srcId = selectedMacroId();
    if (srcId.isEmpty()) return;

    const auto* src = m_engine->macro(srcId);
    if (!src) return;

    const QString newId = m_engine->addMacro(src->name + tr(" (copy)"));
    auto* newMacro = m_engine->macro(newId);
    if (newMacro) {
        newMacro->description = src->description;
        for (const auto& step : src->steps)
            m_engine->addStep(newId, step);
    }
}

void MacroPage::onMacroSelectionChanged()
{
    refreshStepTable();

    const QString id = selectedMacroId();
    if (id.isEmpty() || !m_engine) {
        m_hotkeyEdit->clear();
        return;
    }

    const auto* m = m_engine->macro(id);
    if (m && !m->hotkey.isEmpty())
        m_hotkeyEdit->setKeySequence(QKeySequence(m->hotkey));
    else
        m_hotkeyEdit->clear();
}

void MacroPage::onMacroRenamed(const QString& newName)
{
    if (!m_engine) return;
    const QString id = selectedMacroId();
    if (!id.isEmpty())
        m_engine->renameMacro(id, newName);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Step management
// ═══════════════════════════════════════════════════════════════════════════════

void MacroPage::onAddStep()
{
    if (!m_engine) return;
    const QString id = selectedMacroId();
    if (id.isEmpty()) return;

    // Use custom text if provided, else combo selection
    QString actionStr = m_actionEdit->text().trimmed();
    if (actionStr.isEmpty())
        actionStr = m_actionCombo->currentText();

    if (actionStr.isEmpty()) return;

    core::MacroStep step;
    if (actionStr.startsWith(QLatin1String("wait"))) {
        step.type = core::MacroStepType::Wait;
        // Parse wait:<ms>
        const QStringList parts = actionStr.split(QLatin1Char(':'));
        if (parts.size() >= 2) {
            bool ok = false;
            step.waitMs = parts[1].toInt(&ok);
            if (!ok) step.waitMs = 1000;
        } else {
            step.waitMs = 1000;
        }
    } else {
        step.type   = core::MacroStepType::Action;
        step.action = actionStr;
    }

    m_engine->addStep(id, step);
    m_actionEdit->clear();
}

void MacroPage::onRemoveStep()
{
    if (!m_engine) return;
    const QString id = selectedMacroId();
    if (id.isEmpty()) return;

    const int row = m_stepTable->currentRow();
    if (row < 0) return;

    m_engine->removeStep(id, row);
}

void MacroPage::onMoveStepUp()
{
    if (!m_engine) return;
    const QString id = selectedMacroId();
    if (id.isEmpty()) return;

    const int row = m_stepTable->currentRow();
    if (row <= 0) return;

    m_engine->moveStep(id, row, row - 1);
    m_stepTable->setCurrentCell(row - 1, 0);
}

void MacroPage::onMoveStepDown()
{
    if (!m_engine) return;
    const QString id = selectedMacroId();
    if (id.isEmpty()) return;

    const int row = m_stepTable->currentRow();
    if (row < 0 || row >= m_stepTable->rowCount() - 1) return;

    m_engine->moveStep(id, row, row + 1);
    m_stepTable->setCurrentCell(row + 1, 0);
}

void MacroPage::onStepChanged(int row, int column)
{
    if (m_updatingTable || !m_engine) return;

    const QString id = selectedMacroId();
    if (id.isEmpty()) return;

    const auto* m = m_engine->macro(id);
    if (!m || row < 0 || row >= m->steps.size()) return;

    core::MacroStep step = m->steps[row];

    switch (column) {
    case 1:  // Action
        step.action = m_stepTable->item(row, 1)->text();
        break;
    case 2:  // Delay
    {
        bool ok = false;
        const int ms = m_stepTable->item(row, 2)->text().toInt(&ok);
        if (ok) step.waitMs = ms;
        break;
    }
    case 3:  // Comment
        step.comment = m_stepTable->item(row, 3)->text();
        break;
    default:
        return;
    }

    m_engine->updateStep(id, row, step);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Execution
// ═══════════════════════════════════════════════════════════════════════════════

void MacroPage::onRunMacro()
{
    if (!m_engine) return;
    const QString id = selectedMacroId();
    if (id.isEmpty()) return;

    m_engine->runMacro(id);
}

void MacroPage::onStopMacro()
{
    if (!m_engine) return;
    m_engine->stopMacro();
}

void MacroPage::onHotkeyChanged(const QKeySequence& seq)
{
    if (!m_engine) return;
    const QString id = selectedMacroId();
    if (id.isEmpty()) return;

    if (seq.isEmpty())
        m_engine->clearHotkey(id);
    else
        m_engine->setHotkey(id, seq.toString());
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Import / Export
// ═══════════════════════════════════════════════════════════════════════════════

void MacroPage::onImportMacros()
{
    if (!m_engine) return;
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Import Macros"), {}, tr("JSON Files (*.json)"));
    if (path.isEmpty()) return;

    m_engine->loadFromFile(path);
    core::Logger::info(QStringLiteral("[MacroPage] Imported macros from %1").arg(path));
}

void MacroPage::onExportMacros()
{
    if (!m_engine) return;
    const QString path = QFileDialog::getSaveFileName(
        this, tr("Export Macros"), QStringLiteral("macros.json"),
        tr("JSON Files (*.json)"));
    if (path.isEmpty()) return;

    m_engine->saveToFile(path);
    core::Logger::info(QStringLiteral("[MacroPage] Exported macros to %1").arg(path));
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Engine callbacks
// ═══════════════════════════════════════════════════════════════════════════════

void MacroPage::onMacroStarted(const QString& macroId)
{
    Q_UNUSED(macroId)
    m_runBtn->setEnabled(false);
    m_stopBtn->setEnabled(true);
    m_statusLabel->setText(tr("Running..."));
    m_statusLabel->setStyleSheet(QStringLiteral("color: #44ff44; font-weight: bold;"));
}

void MacroPage::onMacroStepExecuting(const QString& macroId, int stepIndex)
{
    if (macroId != selectedMacroId()) return;
    m_statusLabel->setText(tr("Step %1 / %2")
                               .arg(stepIndex + 1)
                               .arg(m_stepTable->rowCount()));
    // Highlight current step
    m_stepTable->selectRow(stepIndex);
}

void MacroPage::onMacroCompleted(const QString& /*macroId*/)
{
    m_runBtn->setEnabled(true);
    m_stopBtn->setEnabled(false);
    m_statusLabel->setText(tr("Completed"));
    m_statusLabel->setStyleSheet(QStringLiteral("color: #aaaaaa;"));
}

void MacroPage::onMacroAborted(const QString& /*macroId*/)
{
    m_runBtn->setEnabled(true);
    m_stopBtn->setEnabled(false);
    m_statusLabel->setText(tr("Aborted"));
    m_statusLabel->setStyleSheet(QStringLiteral("color: #ffaa44;"));
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Refresh helpers
// ═══════════════════════════════════════════════════════════════════════════════

void MacroPage::refreshMacroList()
{
    if (!m_engine) return;

    const QString prevId = selectedMacroId();
    m_macroList->clear();

    const auto macros = m_engine->macros();
    int selectRow = -1;
    for (int i = 0; i < macros.size(); ++i) {
        const auto& m = macros[i];
        auto* item = new QListWidgetItem(m.name);
        item->setData(Qt::UserRole, m.id);
        if (!m.enabled)
            item->setForeground(Qt::gray);
        m_macroList->addItem(item);
        if (m.id == prevId) selectRow = i;
    }

    if (selectRow >= 0)
        m_macroList->setCurrentRow(selectRow);
    else if (m_macroList->count() > 0)
        m_macroList->setCurrentRow(0);
}

void MacroPage::refreshStepTable()
{
    m_updatingTable = true;

    const QString id = selectedMacroId();
    if (id.isEmpty() || !m_engine) {
        m_stepTable->setRowCount(0);
        m_updatingTable = false;
        return;
    }

    const auto* m = m_engine->macro(id);
    if (!m) {
        m_stepTable->setRowCount(0);
        m_updatingTable = false;
        return;
    }

    m_stepTable->setRowCount(m->steps.size());
    for (int i = 0; i < m->steps.size(); ++i) {
        const auto& s = m->steps[i];

        // Type (read-only)
        QString typeName;
        switch (s.type) {
        case core::MacroStepType::Action:  typeName = tr("Action");  break;
        case core::MacroStepType::Wait:    typeName = tr("Wait");    break;
        case core::MacroStepType::Comment: typeName = tr("Comment"); break;
        }
        auto* typeItem = new QTableWidgetItem(typeName);
        typeItem->setFlags(typeItem->flags() & ~Qt::ItemIsEditable);
        m_stepTable->setItem(i, 0, typeItem);

        // Action (editable)
        m_stepTable->setItem(i, 1, new QTableWidgetItem(s.action));

        // Delay
        m_stepTable->setItem(i, 2, new QTableWidgetItem(
            s.type == core::MacroStepType::Wait ? QString::number(s.waitMs) : QString()));

        // Comment
        m_stepTable->setItem(i, 3, new QTableWidgetItem(s.comment));
    }

    m_updatingTable = false;
}

QString MacroPage::selectedMacroId() const
{
    auto* item = m_macroList->currentItem();
    return item ? item->data(Qt::UserRole).toString() : QString();
}

} // namespace ui
