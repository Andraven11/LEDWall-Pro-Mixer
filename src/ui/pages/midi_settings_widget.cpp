// ═══════════════════════════════════════════════════════════════════════════════
//  MIDISettingsWidget — implementation
// ═══════════════════════════════════════════════════════════════════════════════
#include "ui/pages/midi_settings_widget.h"
#include "core/midi_manager.h"
#include "core/midi_mapping.h"
#include "core/midi_led_feedback.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGroupBox>
#include <QLabel>
#include <QComboBox>
#include <QPushButton>
#include <QTableWidget>
#include <QHeaderView>
#include <QTextEdit>
#include <QFileDialog>
#include <QInputDialog>
#include <QMessageBox>
#include <QTextCursor>
#include <QDateTime>

namespace ui {

// ─── Construction ───────────────────────────────────────────────────────────

MIDISettingsWidget::MIDISettingsWidget(QWidget* parent)
    : QWidget(parent)
{
    buildUI();
}

// ─── Wiring ─────────────────────────────────────────────────────────────────

void MIDISettingsWidget::setMIDIManager(core::MIDIManager* mgr)
{
    m_midiManager = mgr;
    if (mgr) {
        connect(mgr, &core::MIDIManager::portsChanged,
                this, &MIDISettingsWidget::onPortsChanged);
        connect(mgr, &core::MIDIManager::messageReceived,
                this, &MIDISettingsWidget::onMIDIMessage);
    }
    populatePortCombos();
}

void MIDISettingsWidget::setMIDIMapping(core::MIDIMapping* mapping)
{
    m_midiMapping = mapping;
    if (mapping) {
        connect(mapping, &core::MIDIMapping::mappingsChanged,
                this, &MIDISettingsWidget::onMappingsChanged);
        connect(mapping, &core::MIDIMapping::learnCompleted,
                this, &MIDISettingsWidget::onLearnCompleted);
        connect(mapping, &core::MIDIMapping::learnCancelled,
                this, &MIDISettingsWidget::onLearnCancelled);
    }
    refreshMappingTable();
}

void MIDISettingsWidget::setMIDILedFeedback(core::MIDILedFeedback* feedback)
{
    m_ledFeedback = feedback;
}

// ─── UI construction ────────────────────────────────────────────────────────

void MIDISettingsWidget::buildUI()
{
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(12, 12, 12, 12);
    mainLayout->setSpacing(12);

    // ── Header ──────────────────────────────────────────────────
    auto* headerLabel = new QLabel(tr("🎹 MIDI Controllers"), this);
    headerLabel->setStyleSheet(
        QStringLiteral("font-size: 16px; font-weight: bold; color: #E0E0E0;"));
    mainLayout->addWidget(headerLabel);

    // ── Port Selection ──────────────────────────────────────────
    auto* portGroup = new QGroupBox(tr("MIDI Ports"), this);
    auto* portLayout = new QVBoxLayout(portGroup);

    // Input port row
    {
        auto* row = new QHBoxLayout;
        row->addWidget(new QLabel(tr("Input:"), this));
        m_inputPortCombo = new QComboBox(this);
        m_inputPortCombo->setMinimumWidth(200);
        m_inputPortCombo->setToolTip(tr("Select MIDI input device"));
        row->addWidget(m_inputPortCombo, 1);
        m_openInputBtn = new QPushButton(tr("Open"), this);
        m_openInputBtn->setToolTip(tr("Open selected MIDI input port"));
        m_closeInputBtn = new QPushButton(tr("Close"), this);
        m_closeInputBtn->setToolTip(tr("Close current MIDI input port"));
        m_closeInputBtn->setEnabled(false);
        connect(m_openInputBtn, &QPushButton::clicked,
                this, &MIDISettingsWidget::onOpenInputClicked);
        connect(m_closeInputBtn, &QPushButton::clicked,
                this, &MIDISettingsWidget::onCloseInputClicked);
        row->addWidget(m_openInputBtn);
        row->addWidget(m_closeInputBtn);
        portLayout->addLayout(row);
    }

    // Output port row
    {
        auto* row = new QHBoxLayout;
        row->addWidget(new QLabel(tr("Output:"), this));
        m_outputPortCombo = new QComboBox(this);
        m_outputPortCombo->setMinimumWidth(200);
        m_outputPortCombo->setToolTip(tr("Select MIDI output device"));
        row->addWidget(m_outputPortCombo, 1);
        m_openOutputBtn = new QPushButton(tr("Open"), this);
        m_openOutputBtn->setToolTip(tr("Open selected MIDI output port"));
        m_closeOutputBtn = new QPushButton(tr("Close"), this);
        m_closeOutputBtn->setToolTip(tr("Close current MIDI output port"));
        m_closeOutputBtn->setEnabled(false);
        connect(m_openOutputBtn, &QPushButton::clicked,
                this, &MIDISettingsWidget::onOpenOutputClicked);
        connect(m_closeOutputBtn, &QPushButton::clicked,
                this, &MIDISettingsWidget::onCloseOutputClicked);
        row->addWidget(m_openOutputBtn);
        row->addWidget(m_closeOutputBtn);
        portLayout->addLayout(row);
    }

    // Refresh + status
    {
        auto* row = new QHBoxLayout;
        m_refreshPortsBtn = new QPushButton(tr("🔄 Refresh Ports"), this);
        m_refreshPortsBtn->setToolTip(tr("Rescan available MIDI ports"));
        connect(m_refreshPortsBtn, &QPushButton::clicked,
                this, &MIDISettingsWidget::onRefreshPortsClicked);
        row->addWidget(m_refreshPortsBtn);
        m_portStatusLabel = new QLabel(tr("No ports open"), this);
        m_portStatusLabel->setStyleSheet(QStringLiteral("color: #888888; font-size: 11px;"));
        row->addWidget(m_portStatusLabel, 1);
        portLayout->addLayout(row);
    }

    mainLayout->addWidget(portGroup);

    // ── Mapping / Profile ───────────────────────────────────────
    auto* mapGroup = new QGroupBox(tr("MIDI Mappings"), this);
    auto* mapLayout = new QVBoxLayout(mapGroup);

    // Profile selector
    {
        auto* row = new QHBoxLayout;
        row->addWidget(new QLabel(tr("Profile:"), this));
        m_profileCombo = new QComboBox(this);
        m_profileCombo->setToolTip(tr("Select a MIDI controller mapping profile"));
        m_profileCombo->addItem(tr("(none)"));
        m_profileCombo->addItem(tr("Generic"));
        m_profileCombo->addItem(tr("Akai APC40"));
        m_profileCombo->addItem(tr("Akai APC Mini"));
        connect(m_profileCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
                this, &MIDISettingsWidget::onProfileChanged);
        row->addWidget(m_profileCombo, 1);
        mapLayout->addLayout(row);
    }

    // Mapping table
    m_mappingTable = new QTableWidget(0, 3, this);
    m_mappingTable->setHorizontalHeaderLabels({
        tr("MIDI Event"),
        tr("Action"),
        tr("Label"),
    });
    m_mappingTable->horizontalHeader()->setStretchLastSection(true);
    m_mappingTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_mappingTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_mappingTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_mappingTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_mappingTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_mappingTable->setAlternatingRowColors(true);
    m_mappingTable->verticalHeader()->setVisible(false);
    m_mappingTable->setMinimumHeight(180);
    mapLayout->addWidget(m_mappingTable);

    // Mapping buttons
    {
        auto* row = new QHBoxLayout;
        m_learnBtn = new QPushButton(tr("🎓 MIDI Learn"), this);
        m_learnBtn->setToolTip(
            tr("Press then move a MIDI control to assign it to an action"));
        connect(m_learnBtn, &QPushButton::clicked,
                this, &MIDISettingsWidget::onLearnClicked);
        row->addWidget(m_learnBtn);

        m_deleteMappingBtn = new QPushButton(tr("🗑 Delete"), this);
        m_deleteMappingBtn->setToolTip(tr("Delete the selected MIDI mapping"));
        connect(m_deleteMappingBtn, &QPushButton::clicked,
                this, &MIDISettingsWidget::onDeleteMappingClicked);
        row->addWidget(m_deleteMappingBtn);

        m_clearMappingsBtn = new QPushButton(tr("Clear All"), this);
        m_clearMappingsBtn->setToolTip(tr("Remove all MIDI mappings"));
        connect(m_clearMappingsBtn, &QPushButton::clicked,
                this, &MIDISettingsWidget::onClearMappingsClicked);
        row->addWidget(m_clearMappingsBtn);

        m_saveMappingsBtn = new QPushButton(tr("💾 Save"), this);
        m_saveMappingsBtn->setToolTip(tr("Save current mappings to a file"));
        connect(m_saveMappingsBtn, &QPushButton::clicked,
                this, &MIDISettingsWidget::onSaveMappingsClicked);
        row->addWidget(m_saveMappingsBtn);

        row->addStretch();
        mapLayout->addLayout(row);
    }

    mainLayout->addWidget(mapGroup);

    // ── MIDI Monitor ────────────────────────────────────────────
    auto* monGroup = new QGroupBox(tr("MIDI Monitor"), this);
    auto* monLayout = new QVBoxLayout(monGroup);

    m_midiMonitor = new QTextEdit(this);
    m_midiMonitor->setReadOnly(true);
    m_midiMonitor->setMaximumHeight(120);
    m_midiMonitor->setStyleSheet(QStringLiteral(
        "background: #1E1E1E; color: #00FF00; font-family: Consolas, monospace; font-size: 11px;"));
    monLayout->addWidget(m_midiMonitor);

    mainLayout->addWidget(monGroup);

    mainLayout->addStretch();
}

// ─── Port slots ─────────────────────────────────────────────────────────────

void MIDISettingsWidget::onOpenInputClicked()
{
    if (!m_midiManager || !m_inputPortCombo) return;
    int idx = m_inputPortCombo->currentIndex();
    if (idx < 0) return;
    if (m_midiManager->openInputPort(idx)) {
        m_openInputBtn->setEnabled(false);
        m_closeInputBtn->setEnabled(true);
        m_portStatusLabel->setText(
            tr("Input open: %1").arg(m_inputPortCombo->currentText()));
    }
}

void MIDISettingsWidget::onCloseInputClicked()
{
    if (!m_midiManager) return;
    m_midiManager->closeInputPort();
    m_openInputBtn->setEnabled(true);
    m_closeInputBtn->setEnabled(false);
    m_portStatusLabel->setText(tr("Input closed"));
}

void MIDISettingsWidget::onOpenOutputClicked()
{
    if (!m_midiManager || !m_outputPortCombo) return;
    int idx = m_outputPortCombo->currentIndex();
    if (idx < 0) return;
    if (m_midiManager->openOutputPort(idx)) {
        m_openOutputBtn->setEnabled(false);
        m_closeOutputBtn->setEnabled(true);
        if (m_ledFeedback) m_ledFeedback->start();
    }
}

void MIDISettingsWidget::onCloseOutputClicked()
{
    if (!m_midiManager) return;
    if (m_ledFeedback) m_ledFeedback->stop();
    m_midiManager->closeOutputPort();
    m_openOutputBtn->setEnabled(true);
    m_closeOutputBtn->setEnabled(false);
}

void MIDISettingsWidget::onRefreshPortsClicked()
{
    if (m_midiManager) {
        m_midiManager->refreshPorts();
    }
    populatePortCombos();
}

void MIDISettingsWidget::populatePortCombos()
{
    if (!m_inputPortCombo || !m_outputPortCombo) return;

    m_inputPortCombo->clear();
    m_outputPortCombo->clear();

    if (!m_midiManager) return;

    for (const auto& p : m_midiManager->inputPorts()) {
        m_inputPortCombo->addItem(p.name);
    }
    for (const auto& p : m_midiManager->outputPorts()) {
        m_outputPortCombo->addItem(p.name);
    }
}

// ─── Mapping slots ──────────────────────────────────────────────────────────

void MIDISettingsWidget::onProfileChanged(int index)
{
    if (!m_midiMapping) return;
    static const QStringList profiles = {
        QString(),                      // 0 = (none)
        QStringLiteral("generic"),      // 1
        QStringLiteral("akai_apc40"),   // 2
        QStringLiteral("akai_apc_mini") // 3
    };
    if (index > 0 && index < static_cast<int>(profiles.size())) {
        m_midiMapping->loadBuiltInProfile(profiles[index]);
    }
}

void MIDISettingsWidget::onLearnClicked()
{
    if (!m_midiMapping) return;

    if (m_midiMapping->isLearning()) {
        m_midiMapping->cancelLearn();
        m_learnBtn->setText(tr("🎓 MIDI Learn"));
        return;
    }

    // Ask user which action to learn — display names are translatable,
    // while internal IDs remain fixed English strings for the mapping engine.
    struct ActionEntry { QString id; QString display; };
    const QList<ActionEntry> actionEntries = {
        { QStringLiteral("cut"),              tr("Cut") },
        { QStringLiteral("auto_transition"),  tr("Auto Transition") },
        { QStringLiteral("select_input"),     tr("Select Input") },
        { QStringLiteral("fader"),            tr("Fader") },
        { QStringLiteral("volume"),           tr("Volume") },
        { QStringLiteral("record_toggle"),    tr("Record Toggle") },
        { QStringLiteral("scene_recall"),     tr("Scene Recall") },
        { QStringLiteral("master_opacity"),   tr("Master Opacity") },
        { QStringLiteral("t_bar"),            tr("T-Bar") },
    };
    QStringList displayNames;
    for (const auto& a : actionEntries) displayNames << a.display;

    bool ok = false;
    QString chosen = QInputDialog::getItem(
        this, tr("MIDI Learn"),
        tr("Select action to assign:"),
        displayNames, 0, false, &ok);
    if (!ok || chosen.isEmpty()) return;

    // Map display name back to internal ID
    QString actionId;
    for (const auto& a : actionEntries) {
        if (a.display == chosen) { actionId = a.id; break; }
    }
    if (actionId.isEmpty()) return;

    // For actions that need a parameter (select_input, fader, volume, scene_recall),
    // ask for the index.
    int param = 0;
    if (actionId == QLatin1String("select_input") ||
        actionId == QLatin1String("fader") ||
        actionId == QLatin1String("volume") ||
        actionId == QLatin1String("scene_recall")) {
        param = QInputDialog::getInt(
            this, tr("MIDI Learn"),
            tr("Parameter index (0-based):"),
            0, 0, 63, 1, &ok);
        if (!ok) return;
    }

    core::MIDIActionBinding target;
    target.action    = actionId;
    target.parameter = param;
    target.label     = chosen;

    m_midiMapping->startLearn(target);
    m_learnBtn->setText(tr("⌛ Move a control..."));
}

void MIDISettingsWidget::onDeleteMappingClicked()
{
    if (!m_midiMapping || !m_mappingTable) return;
    int row = m_mappingTable->currentRow();
    if (row < 0) return;

    // Get the key from the table data
    auto mappings = m_midiMapping->allMappings();
    auto it = mappings.constBegin();
    for (int i = 0; i < row && it != mappings.constEnd(); ++i, ++it) {}
    if (it != mappings.constEnd()) {
        m_midiMapping->removeMapping(it.key());
    }
}

void MIDISettingsWidget::onClearMappingsClicked()
{
    if (!m_midiMapping) return;
    auto answer = QMessageBox::question(
        this, tr("Clear Mappings"),
        tr("Remove all MIDI mappings?"),
        QMessageBox::Yes | QMessageBox::No);
    if (answer == QMessageBox::Yes) {
        m_midiMapping->clearAllMappings();
    }
}

void MIDISettingsWidget::onSaveMappingsClicked()
{
    if (!m_midiMapping) return;
    QString path = QFileDialog::getSaveFileName(
        this, tr("Save MIDI Mapping"),
        QStringLiteral("midi_profile.json"),
        tr("JSON Files (*.json)"));
    if (path.isEmpty()) return;
    m_midiMapping->saveToFile(path);
}

// ─── Callbacks ──────────────────────────────────────────────────────────────

void MIDISettingsWidget::onPortsChanged()
{
    populatePortCombos();
}

void MIDISettingsWidget::onMappingsChanged()
{
    refreshMappingTable();
}

void MIDISettingsWidget::onMIDIMessage(const core::MIDIMessage& msg)
{
    if (!m_midiMonitor) return;

    // Append to monitor (capped at kMaxMonitorLines)
    QString line = QStringLiteral("[%1] %2")
        .arg(QDateTime::currentDateTime().toString(QStringLiteral("hh:mm:ss.zzz")))
        .arg(msg.toString());
    m_midiMonitor->append(line);

    m_monitorLineCount++;
    if (m_monitorLineCount > kMaxMonitorLines) {
        // Trim oldest half
        QTextCursor cursor = m_midiMonitor->textCursor();
        cursor.movePosition(QTextCursor::Start);
        cursor.movePosition(QTextCursor::Down, QTextCursor::KeepAnchor, kMaxMonitorLines / 2);
        cursor.removeSelectedText();
        m_monitorLineCount -= kMaxMonitorLines / 2;
    }
}

void MIDISettingsWidget::onLearnCompleted(const QString& action, const QString& desc)
{
    Q_UNUSED(action)
    Q_UNUSED(desc)
    m_learnBtn->setText(tr("🎓 MIDI Learn"));
    refreshMappingTable();
}

void MIDISettingsWidget::onLearnCancelled()
{
    m_learnBtn->setText(tr("🎓 MIDI Learn"));
}

// ─── Mapping table refresh ──────────────────────────────────────────────────

void MIDISettingsWidget::refreshMappingTable()
{
    if (!m_mappingTable) return;
    m_mappingTable->setRowCount(0);

    if (!m_midiMapping) return;

    const auto mappings = m_midiMapping->allMappings();
    m_mappingTable->setRowCount(mappings.size());

    int row = 0;
    for (auto it = mappings.constBegin(); it != mappings.constEnd(); ++it, ++row) {
        m_mappingTable->setItem(row, 0,
            new QTableWidgetItem(it.key().toString()));
        m_mappingTable->setItem(row, 1,
            new QTableWidgetItem(
                QStringLiteral("%1(%2)").arg(it.value().action).arg(it.value().parameter)));
        m_mappingTable->setItem(row, 2,
            new QTableWidgetItem(it.value().label));
    }
}

} // namespace ui
