// ═══════════════════════════════════════════════════════════════════════════════
//  ControllerSettingsWidget — HID controller configuration page
// ═══════════════════════════════════════════════════════════════════════════════

#include "ui/pages/controller_settings_widget.h"
#include "core/hid_controller_manager.h"
#include "core/stream_deck_provider.h"
#include "core/xkeys_provider.h"
#include "core/shuttle_provider.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGroupBox>
#include <QLabel>
#include <QComboBox>
#include <QPushButton>
#include <QTableWidget>
#include <QHeaderView>
#include <QTextEdit>
#include <QSpinBox>
#include <QFileDialog>
#include <QMessageBox>
#include <QTextCursor>

namespace ui {

// ═══════════════════════════════════════════════════════════════════════════════
//  Construction
// ═══════════════════════════════════════════════════════════════════════════════

ControllerSettingsWidget::ControllerSettingsWidget(QWidget* parent)
    : QWidget(parent)
{
    buildUI();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Wire to HID subsystem
// ═══════════════════════════════════════════════════════════════════════════════

void ControllerSettingsWidget::setHIDControllerManager(core::HIDControllerManager* mgr)
{
    m_hidManager = mgr;
    if (!mgr) return;

    connect(mgr, &core::HIDControllerManager::devicesChanged,
            this, &ControllerSettingsWidget::onDevicesChanged);
    connect(mgr, &core::HIDControllerManager::controlEvent,
            this, &ControllerSettingsWidget::onControlEvent);
    connect(mgr, &core::HIDControllerManager::statusChanged,
            this, [this](const QString& s) { m_statusLabel->setText(s); });

    populateDeviceCombo();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  UI construction
// ═══════════════════════════════════════════════════════════════════════════════

void ControllerSettingsWidget::buildUI()
{
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(12, 12, 12, 12);
    mainLayout->setSpacing(8);

    // ── Title ────────────────────────────────────────────────────
    auto* titleLabel = new QLabel(tr("🎮 HID Controller Settings"));
    titleLabel->setStyleSheet(QStringLiteral("font-size: 16px; font-weight: bold;"));
    mainLayout->addWidget(titleLabel);

    // ── Status ───────────────────────────────────────────────────
    m_statusLabel = new QLabel(tr("Not initialized"));
    m_statusLabel->setStyleSheet(QStringLiteral("color: #888;"));
    mainLayout->addWidget(m_statusLabel);

    // ── Device selection ─────────────────────────────────────────
    auto* deviceGroup = new QGroupBox(tr("Connected Devices"));
    auto* deviceLayout = new QHBoxLayout(deviceGroup);

    m_deviceCombo = new QComboBox;
    m_deviceCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(m_deviceCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &ControllerSettingsWidget::onDeviceSelected);
    deviceLayout->addWidget(m_deviceCombo);

    m_deviceInfoLabel = new QLabel;
    m_deviceInfoLabel->setStyleSheet(QStringLiteral("color: #aaa; font-style: italic;"));
    deviceLayout->addWidget(m_deviceInfoLabel);

    mainLayout->addWidget(deviceGroup);

    // ── Stream Deck controls ─────────────────────────────────────
    m_streamDeckGroup = new QGroupBox(tr("Stream Deck"));
    auto* sdLayout = new QHBoxLayout(m_streamDeckGroup);

    sdLayout->addWidget(new QLabel(tr("Brightness:")));
    m_brightnessSpinBox = new QSpinBox;
    m_brightnessSpinBox->setRange(0, 100);
    m_brightnessSpinBox->setValue(80);
    m_brightnessSpinBox->setSuffix(QStringLiteral("%"));
    connect(m_brightnessSpinBox, QOverload<int>::of(&QSpinBox::valueChanged),
            this, &ControllerSettingsWidget::onBrightnessChanged);
    sdLayout->addWidget(m_brightnessSpinBox);

    sdLayout->addStretch();
    m_streamDeckGroup->setVisible(false);
    mainLayout->addWidget(m_streamDeckGroup);

    // ── Mapping section ──────────────────────────────────────────
    auto* mappingGroup = new QGroupBox(tr("Button Mappings"));
    auto* mappingLayout = new QVBoxLayout(mappingGroup);

    m_mappingTable = new QTableWidget(0, 3);
    m_mappingTable->setHorizontalHeaderLabels({tr("Button"), tr("Action"), tr("Value")});
    m_mappingTable->horizontalHeader()->setStretchLastSection(true);
    m_mappingTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_mappingTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_mappingTable->setAlternatingRowColors(true);
    m_mappingTable->verticalHeader()->setVisible(false);
    mappingLayout->addWidget(m_mappingTable);

    // Mapping toolbar
    auto* mapToolbar = new QHBoxLayout;

    mapToolbar->addWidget(new QLabel(tr("Action:")));
    m_actionCombo = new QComboBox;
    m_actionCombo->addItems({
        tr("Cut"),       tr("Auto"),      tr("FTB"),
        tr("PGM 1"),     tr("PGM 2"),     tr("PGM 3"),     tr("PGM 4"),
        tr("PVW 1"),     tr("PVW 2"),     tr("PVW 3"),     tr("PVW 4"),
        tr("T-Bar"),     tr("Record"),    tr("Stream"),
        tr("Snapshot"),  tr("Next Scene"),tr("Prev Scene"),
        tr("Mute"),      tr("Volume +"),  tr("Volume -")
    });
    m_actionCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    mapToolbar->addWidget(m_actionCombo);

    m_assignBtn = new QPushButton(tr("Assign"));
    connect(m_assignBtn, &QPushButton::clicked,
            this, &ControllerSettingsWidget::onAssignActionClicked);
    mapToolbar->addWidget(m_assignBtn);

    m_clearMappingBtn = new QPushButton(tr("Clear"));
    connect(m_clearMappingBtn, &QPushButton::clicked,
            this, &ControllerSettingsWidget::onClearMappingClicked);
    mapToolbar->addWidget(m_clearMappingBtn);

    mappingLayout->addLayout(mapToolbar);

    // Profile buttons
    auto* profileBar = new QHBoxLayout;

    m_loadProfileBtn = new QPushButton(tr("Load Profile…"));
    connect(m_loadProfileBtn, &QPushButton::clicked,
            this, &ControllerSettingsWidget::onLoadProfileClicked);
    profileBar->addWidget(m_loadProfileBtn);

    m_saveProfileBtn = new QPushButton(tr("Save Profile…"));
    connect(m_saveProfileBtn, &QPushButton::clicked,
            this, &ControllerSettingsWidget::onSaveProfileClicked);
    profileBar->addWidget(m_saveProfileBtn);

    m_clearAllBtn = new QPushButton(tr("Clear All"));
    connect(m_clearAllBtn, &QPushButton::clicked,
            this, &ControllerSettingsWidget::onClearAllMappingsClicked);
    profileBar->addWidget(m_clearAllBtn);

    m_testLEDBtn = new QPushButton(tr("Test LED"));
    connect(m_testLEDBtn, &QPushButton::clicked,
            this, &ControllerSettingsWidget::onTestLEDClicked);
    profileBar->addWidget(m_testLEDBtn);

    profileBar->addStretch();
    mappingLayout->addLayout(profileBar);

    mainLayout->addWidget(mappingGroup);

    // ── Event monitor ────────────────────────────────────────────
    auto* monitorGroup = new QGroupBox(tr("Event Monitor"));
    auto* monitorLayout = new QVBoxLayout(monitorGroup);

    m_eventMonitor = new QTextEdit;
    m_eventMonitor->setReadOnly(true);
    m_eventMonitor->setMaximumHeight(150);
    m_eventMonitor->setStyleSheet(
        QStringLiteral("QTextEdit { background: #1a1a1a; color: #0f0; "
                        "font-family: 'Consolas', monospace; font-size: 11px; }"));
    monitorLayout->addWidget(m_eventMonitor);

    mainLayout->addWidget(monitorGroup);
    mainLayout->addStretch();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Slots
// ═══════════════════════════════════════════════════════════════════════════════

void ControllerSettingsWidget::onDevicesChanged()
{
    populateDeviceCombo();
}

void ControllerSettingsWidget::onDeviceSelected(int index)
{
    if (!m_hidManager || index < 0) {
        m_deviceInfoLabel->setText(QString());
        m_streamDeckGroup->setVisible(false);
        return;
    }

    const auto devices = m_hidManager->connectedDevices();
    if (index >= devices.size()) return;

    const auto& dev = devices[index];
    m_deviceInfoLabel->setText(
        QStringLiteral("VID: 0x%1  PID: 0x%2  S/N: %3")
            .arg(dev.vendorId, 4, 16, QLatin1Char('0'))
            .arg(dev.productId, 4, 16, QLatin1Char('0'))
            .arg(dev.serialNumber.isEmpty() ? tr("N/A") : dev.serialNumber));

    // Show Stream Deck controls if applicable
    const bool isStreamDeck =
        (dev.type == core::HIDDeviceType::StreamDeckOriginal ||
         dev.type == core::HIDDeviceType::StreamDeckMini ||
         dev.type == core::HIDDeviceType::StreamDeckXL ||
         dev.type == core::HIDDeviceType::StreamDeckMK2 ||
         dev.type == core::HIDDeviceType::StreamDeckPlus);
    m_streamDeckGroup->setVisible(isStreamDeck);

    refreshMappingTable();
}

void ControllerSettingsWidget::onControlEvent(const core::HIDControlEvent& event)
{
    appendMonitorLine(eventDescription(event));
}

void ControllerSettingsWidget::onAssignActionClicked()
{
    if (!m_hidManager) return;

    const int devIdx = m_deviceCombo->currentIndex();
    const auto devices = m_hidManager->connectedDevices();
    if (devIdx < 0 || devIdx >= static_cast<int>(devices.size())) return;

    const int row = m_mappingTable->currentRow();
    if (row < 0) {
        QMessageBox::information(this, tr("Assign Action"),
                                  tr("Select a button row in the table first."));
        return;
    }

    const auto& dev = devices[devIdx];
    const QString action = m_actionCombo->currentText();
    m_hidManager->mapButtonToAction(dev.type, row, action);
    refreshMappingTable();
}

void ControllerSettingsWidget::onClearMappingClicked()
{
    if (!m_hidManager) return;

    const int devIdx = m_deviceCombo->currentIndex();
    const auto devices = m_hidManager->connectedDevices();
    if (devIdx < 0 || devIdx >= static_cast<int>(devices.size())) return;

    const int row = m_mappingTable->currentRow();
    if (row < 0) return;

    const auto& dev = devices[devIdx];
    m_hidManager->mapButtonToAction(dev.type, row, QString());
    refreshMappingTable();
}

void ControllerSettingsWidget::onClearAllMappingsClicked()
{
    if (!m_hidManager) return;

    auto reply = QMessageBox::question(this, tr("Clear All"),
                                        tr("Clear all button mappings?"));
    if (reply != QMessageBox::Yes) return;

    const int devIdx = m_deviceCombo->currentIndex();
    const auto devices = m_hidManager->connectedDevices();
    if (devIdx < 0 || devIdx >= static_cast<int>(devices.size())) return;

    const auto& dev = devices[devIdx];
    const int rows = m_mappingTable->rowCount();
    for (int i = 0; i < rows; ++i)
        m_hidManager->mapButtonToAction(dev.type, i, QString());
    refreshMappingTable();
}

void ControllerSettingsWidget::onLoadProfileClicked()
{
    if (!m_hidManager) return;

    const QString file = QFileDialog::getOpenFileName(
        this, tr("Load Controller Profile"),
        QStringLiteral("config"), tr("JSON files (*.json)"));
    if (file.isEmpty()) return;

    if (m_hidManager->loadMappings(file))
        refreshMappingTable();
    else
        QMessageBox::warning(this, tr("Load Profile"), tr("Failed to load profile."));
}

void ControllerSettingsWidget::onSaveProfileClicked()
{
    if (!m_hidManager) return;

    const QString file = QFileDialog::getSaveFileName(
        this, tr("Save Controller Profile"),
        QStringLiteral("config/controller_mappings.json"),
        tr("JSON files (*.json)"));
    if (file.isEmpty()) return;

    if (!m_hidManager->saveMappings(file))
        QMessageBox::warning(this, tr("Save Profile"), tr("Failed to save profile."));
}

void ControllerSettingsWidget::onBrightnessChanged(int value)
{
    if (!m_hidManager || !m_hidManager->streamDeckProvider()) return;

    // Set brightness on the first Stream Deck device
    m_hidManager->streamDeckProvider()->setBrightness(0, value);
}

void ControllerSettingsWidget::onTestLEDClicked()
{
    if (!m_hidManager) return;

    bool anyTested = false;

    // Test X-Keys LEDs if available
    auto* xk = m_hidManager->xKeysProvider();
    if (xk && xk->hasDevices()) {
        xk->setAllBlueLEDs(0, true);
        appendMonitorLine(tr("✅ X-Keys: All blue LEDs ON"));
        anyTested = true;
    }

    // Test Stream Deck: clear all buttons
    auto* sd = m_hidManager->streamDeckProvider();
    if (sd && sd->hasDevices()) {
        sd->clearAllButtons(0);
        appendMonitorLine(tr("✅ Stream Deck: All buttons cleared"));
        anyTested = true;
    }

    if (!anyTested) {
        appendMonitorLine(tr("⚠ No devices connected for LED test"));
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Helpers
// ═══════════════════════════════════════════════════════════════════════════════

void ControllerSettingsWidget::populateDeviceCombo()
{
    m_deviceCombo->clear();

    if (!m_hidManager) {
        m_deviceCombo->addItem(tr("(No HID manager)"));
        return;
    }

    const auto devices = m_hidManager->connectedDevices();
    if (devices.isEmpty()) {
        m_deviceCombo->addItem(tr("(No devices detected)"));
        m_statusLabel->setText(tr("Polling… no HID controllers found"));
        return;
    }

    for (const auto& dev : devices) {
        m_deviceCombo->addItem(
            QStringLiteral("%1 [%2]")
                .arg(dev.displayName)
                .arg(dev.serialNumber.isEmpty() ? tr("no serial") : dev.serialNumber));
    }

    m_statusLabel->setText(
        QStringLiteral("%1 controller(s) connected")
            .arg(devices.size()));
}

void ControllerSettingsWidget::refreshMappingTable()
{
    m_mappingTable->setRowCount(0);

    if (!m_hidManager) return;

    const int devIdx = m_deviceCombo->currentIndex();
    const auto devices = m_hidManager->connectedDevices();
    if (devIdx < 0 || devIdx >= static_cast<int>(devices.size())) return;

    const auto& dev = devices[devIdx];

    // Determine number of buttons depending on device type
    int buttonCount = 0;
    switch (dev.type) {
    case core::HIDDeviceType::StreamDeckOriginal: buttonCount = 15; break;
    case core::HIDDeviceType::StreamDeckMini:     buttonCount = 6;  break;
    case core::HIDDeviceType::StreamDeckXL:       buttonCount = 32; break;
    case core::HIDDeviceType::StreamDeckMK2:      buttonCount = 15; break;
    case core::HIDDeviceType::StreamDeckPlus:     buttonCount = 8;  break;
    case core::HIDDeviceType::XKeys24:            buttonCount = 24; break;
    case core::HIDDeviceType::XKeys60:            buttonCount = 60; break;
    case core::HIDDeviceType::ShuttlePROv2:       buttonCount = 15; break;
    default: break;
    }

    m_mappingTable->setRowCount(buttonCount);
    for (int i = 0; i < buttonCount; ++i) {
        m_mappingTable->setItem(i, 0,
            new QTableWidgetItem(QStringLiteral("Button %1").arg(i + 1)));

        const QString action = m_hidManager->actionForButton(dev.type, i);
        m_mappingTable->setItem(i, 1,
            new QTableWidgetItem(action.isEmpty() ? tr("(none)") : action));

        m_mappingTable->setItem(i, 2, new QTableWidgetItem(QString()));
    }
}

void ControllerSettingsWidget::appendMonitorLine(const QString& text)
{
    if (!m_eventMonitor) return;

    m_eventMonitor->append(text);
    m_monitorLineCount++;

    if (m_monitorLineCount > kMaxMonitorLines) {
        QTextCursor cursor = m_eventMonitor->textCursor();
        cursor.movePosition(QTextCursor::Start);
        cursor.movePosition(QTextCursor::Down, QTextCursor::KeepAnchor, 1);
        cursor.removeSelectedText();
        cursor.deleteChar(); // remove the newline
        m_monitorLineCount--;
    }
}

QString ControllerSettingsWidget::eventDescription(
    const core::HIDControlEvent& event) const
{
    QString desc;

    // Device name
    switch (event.deviceType) {
    case core::HIDDeviceType::StreamDeckOriginal:
    case core::HIDDeviceType::StreamDeckMini:
    case core::HIDDeviceType::StreamDeckXL:
    case core::HIDDeviceType::StreamDeckMK2:
    case core::HIDDeviceType::StreamDeckPlus:
        desc = QStringLiteral("[StreamDeck] ");
        break;
    case core::HIDDeviceType::XKeys24:
    case core::HIDDeviceType::XKeys60:
        desc = QStringLiteral("[X-Keys] ");
        break;
    case core::HIDDeviceType::ShuttlePROv2:
        desc = QStringLiteral("[Shuttle] ");
        break;
    default:
        desc = QStringLiteral("[Unknown] ");
        break;
    }

    if (event.jogValue != 0) {
        desc += QStringLiteral("Jog: %1%2")
                    .arg(event.jogValue > 0 ? "+" : "")
                    .arg(event.jogValue);
    } else if (event.shuttleValue != 0) {
        desc += QStringLiteral("Shuttle: %1").arg(event.shuttleValue);
    } else if (event.encoderDelta != 0) {
        desc += QStringLiteral("Encoder %1: %2%3")
                    .arg(event.encoderIndex)
                    .arg(event.encoderDelta > 0 ? "+" : "")
                    .arg(event.encoderDelta);
    } else {
        desc += QStringLiteral("Btn %1 %2")
                    .arg(event.buttonIndex + 1)
                    .arg(event.pressed ? tr("PRESSED") : tr("released"));
    }

    return desc;
}

} // namespace ui
