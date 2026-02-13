#include "ui/preview_program_widget.h"
#include "ui/video_viewport.h"
#include "ui/theme.h"
#include "display/output_device.h"
#include "display/output_window_manager.h"

#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QComboBox>
#include <QLineEdit>
#include <QMouseEvent>
#include <QResizeEvent>
#include <QSizePolicy>
#include <QIntValidator>
#include <QTimer>
#include <QEvent>

namespace ui {

// ═══════════════════════════════════════════════════════════════════════════════
//  MonitorWidget
// ═══════════════════════════════════════════════════════════════════════════════

MonitorWidget::MonitorWidget(Role role, QWidget* parent)
    : QWidget(parent)
    , m_role(role) {
    buildUI();
}

void MonitorWidget::buildUI() {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 2, 4, 2);
    layout->setSpacing(0);

    const char* activeColor = (m_role == Preview) ? Theme::PreviewBorder : Theme::ProgramBorder;

    // ── Styles ───────────────────────────────────────────────────
    const QString editableLineStyle = QStringLiteral(
        "QLineEdit {"
        "  background: %1; color: %2; border: 1px solid %3;"
        "  border-radius: 3px; padding: 1px 4px; font-size: 10px; font-weight: bold;"
        "}"
        "QLineEdit:focus {"
        "  background: %4; border: 1px solid %5;"
        "}")
        .arg(Theme::BgDark, Theme::TextPrimary, Theme::BorderDark,
             Theme::BgMedium, Theme::AccentBlue);

    const QString comboStyle = QStringLiteral(
        "QComboBox {"
        "  background: %1; color: %2; border: 1px solid %3;"
        "  border-radius: 3px; padding: 1px 3px; font-size: 9px;"
        "}"
        "QComboBox:focus, QComboBox:on {"
        "  background: %4; border: 1px solid %5;"
        "}"
        "QComboBox::drop-down { border: none; width: 14px; }"
        "QComboBox QAbstractItemView {"
        "  background: %4; color: %2; selection-background-color: %5;"
        "}")
        .arg(Theme::BgDark, Theme::TextPrimary, Theme::BorderDark,
             Theme::BgMedium, Theme::AccentBlue);

    // ── Row 1: [1][2]..[8]  [▼ Device ▼]  [Name]  [CONN]  W: H: Hz: [Apply] ──
    auto* outputRow = new QHBoxLayout();
    outputRow->setContentsMargins(0, 0, 0, 2);
    outputRow->setSpacing(2);

    // Slot buttons 1-8 (always visible)
    for (int i = 0; i < SlotCount; ++i) {
        auto* btn = new QPushButton(QString::number(i + 1), this);
        btn->setFixedSize(22, 20);
        btn->setCheckable(true);
        btn->setChecked(i == 0);
        btn->setStyleSheet(
            QStringLiteral(
                "QPushButton {"
                "  background: %1; color: %2; font-size: 10px; font-weight: bold;"
                "  border: 1px solid %3; border-radius: 3px; padding: 0;"
                "}"
                "QPushButton:hover { background: %4; }"
                "QPushButton:checked { background: %5; color: white; border-color: %5; }")
                .arg(Theme::BgDark, Theme::TextMuted, Theme::BorderDark,
                     Theme::BgHover, activeColor));
        connect(btn, &QPushButton::clicked, this, [this, i]() {
            onSlotButtonClicked(i);
        });
        m_slotButtons.append(btn);
        outputRow->addWidget(btn);
    }

    outputRow->addSpacing(4);

    // Output device dropdown (assigns a device to the active slot)
    m_outputCombo = new QComboBox(this);
    m_outputCombo->setMinimumWidth(120);
    m_outputCombo->setMaximumWidth(200);
    m_outputCombo->setFixedHeight(20);
    m_outputCombo->setStyleSheet(comboStyle);
    m_outputCombo->setToolTip(tr("Assign output to selected slot"));
    connect(m_outputCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &MonitorWidget::onOutputComboChanged);
    outputRow->addWidget(m_outputCombo);

    // Editable screen name
    m_outputNameEdit = new QLineEdit(this);
    m_outputNameEdit->setPlaceholderText(tr("Name..."));
    m_outputNameEdit->setStyleSheet(editableLineStyle);
    m_outputNameEdit->setFixedHeight(20);
    m_outputNameEdit->setMinimumWidth(70);
    m_outputNameEdit->setMaximumWidth(130);
    outputRow->addWidget(m_outputNameEdit);

    // Connection label (read-only badge: HDMI/DP/NDI/VIRT/AUTO)
    m_connectionLabel = new QLabel(QStringLiteral("—"), this);
    m_connectionLabel->setFixedHeight(20);
    m_connectionLabel->setMinimumWidth(30);
    m_connectionLabel->setAlignment(Qt::AlignCenter);
    m_connectionLabel->setStyleSheet(
        QStringLiteral("color: %1; font-size: 9px; font-weight: bold; "
                       "background: %2; border: 1px solid %3; border-radius: 3px; padding: 0 4px;")
            .arg(Theme::TextPrimary, Theme::BgDark, Theme::BorderDark));
    outputRow->addWidget(m_connectionLabel);

    // Width
    auto* wLabel = new QLabel(QStringLiteral("W:"), this);
    wLabel->setStyleSheet(QStringLiteral("color: %1; font-size: 9px; font-weight: bold;").arg(Theme::TextMuted));
    outputRow->addWidget(wLabel);

    m_widthEdit = new QLineEdit(this);
    m_widthEdit->setValidator(new QIntValidator(1, 9999, m_widthEdit));
    m_widthEdit->setText(QString::number(m_resWidth));
    m_widthEdit->setStyleSheet(editableLineStyle + QStringLiteral(" QLineEdit { min-width: 40px; max-width: 50px; }"));
    m_widthEdit->setFixedHeight(20);
    m_widthEdit->setAlignment(Qt::AlignRight);
    outputRow->addWidget(m_widthEdit);

    // Height
    auto* hLabel = new QLabel(QStringLiteral("H:"), this);
    hLabel->setStyleSheet(QStringLiteral("color: %1; font-size: 9px; font-weight: bold;").arg(Theme::TextMuted));
    outputRow->addWidget(hLabel);

    m_heightEdit = new QLineEdit(this);
    m_heightEdit->setValidator(new QIntValidator(1, 9999, m_heightEdit));
    m_heightEdit->setText(QString::number(m_resHeight));
    m_heightEdit->setStyleSheet(editableLineStyle + QStringLiteral(" QLineEdit { min-width: 40px; max-width: 50px; }"));
    m_heightEdit->setFixedHeight(20);
    m_heightEdit->setAlignment(Qt::AlignRight);
    outputRow->addWidget(m_heightEdit);

    // Hz dropdown
    auto* hzLabel = new QLabel(QStringLiteral("Hz:"), this);
    hzLabel->setStyleSheet(QStringLiteral("color: %1; font-size: 9px; font-weight: bold;").arg(Theme::TextMuted));
    outputRow->addWidget(hzLabel);

    m_hzCombo = new QComboBox(this);
    m_hzCombo->addItems({
        QStringLiteral("23"), QStringLiteral("24"), QStringLiteral("25"),
        QStringLiteral("29"), QStringLiteral("30"), QStringLiteral("50"),
        QStringLiteral("59"), QStringLiteral("60"),
        QStringLiteral("100"), QStringLiteral("120"),
        QStringLiteral("144"), QStringLiteral("240")
    });
    m_hzCombo->setCurrentText(QString::number(m_refreshHz));
    m_hzCombo->setStyleSheet(comboStyle + QStringLiteral(" QComboBox { min-width: 42px; }"));
    m_hzCombo->setFixedHeight(20);
    outputRow->addWidget(m_hzCombo);

    // Apply button
    m_applyBtn = new QPushButton(QStringLiteral("Apply"), this);
    m_applyBtn->setFixedSize(42, 20);
    m_applyBtn->setStyleSheet(
        QStringLiteral("QPushButton {"
                       "  background: %1; color: white; font-size: 9px; font-weight: bold;"
                       "  border: none; border-radius: 3px; padding: 0;"
                       "}"
                       "QPushButton:hover { background: %2; }"
                       "QPushButton:pressed { background: %3; }")
            .arg(Theme::AccentBlue, Theme::AccentGreen, Theme::AccentBlue));
    connect(m_applyBtn, &QPushButton::clicked, this, &MonitorWidget::applyOutputConfig);
    outputRow->addWidget(m_applyBtn);

    layout->addLayout(outputRow);

    // ── Role label + input indicator ─────────────────────────────
    auto* topBar = new QHBoxLayout();
    topBar->setContentsMargins(0, 2, 0, 0);
    topBar->setSpacing(4);

    m_roleLabel = new QLabel(this);
    if (m_role == Preview) {
        m_roleLabel->setText(QStringLiteral("PREVIEW"));
        m_roleLabel->setObjectName(QStringLiteral("previewLabel"));
    } else {
        m_roleLabel->setText(QStringLiteral("PROGRAM"));
        m_roleLabel->setObjectName(QStringLiteral("programLabel"));
    }
    topBar->addWidget(m_roleLabel);

    m_inputLabel = new QLabel(QStringLiteral("No input"), this);
    m_inputLabel->setStyleSheet(QStringLiteral("color: %1; font-size: 11px;").arg(Theme::TextSecondary));
    topBar->addWidget(m_inputLabel, 1);

    layout->addLayout(topBar);
    layout->addSpacing(2);

    // ── Viewport (aspect-ratio locked, no layout) ────────────────
    const char* borderColor = (m_role == Preview) ? Theme::PreviewBorder : Theme::ProgramBorder;
    m_viewportFrame = new QWidget(this);
    m_viewportFrame->setStyleSheet(
        QStringLiteral("background-color: #1a1a1a; border: 2px solid %1; border-radius: 4px;")
            .arg(borderColor));
    m_viewportFrame->installEventFilter(this);

    m_viewport = new VideoViewport(m_viewportFrame);
    m_viewport->setAttribute(Qt::WA_OpaquePaintEvent);

    layout->addWidget(m_viewportFrame, 1);

    // ── Status label ─────────────────────────────────────────────
    m_displayLabel = new QLabel(QStringLiteral("Slot 1 — no output assigned"), this);
    m_displayLabel->setStyleSheet(QStringLiteral("color: %1; font-size: 9px; padding: 2px 4px;").arg(Theme::TextMuted));
    layout->addWidget(m_displayLabel);

    // Deferred initial layout
    QTimer::singleShot(0, this, &MonitorWidget::enforceViewportAspectRatio);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Slot management (1-8 buttons)
// ═══════════════════════════════════════════════════════════════════════════════

void MonitorWidget::onSlotButtonClicked(int slot) {
    if (slot < 0 || slot >= SlotCount) return;

    // Save current slot's fields before switching
    saveCurrentSlotFields();

    m_currentSlot = slot;
    updateSlotButtonStyles();
    populateFieldsFromSlot();

    emit slotChanged(slot);
}

void MonitorWidget::setCurrentSlot(int slot) {
    if (slot < 0 || slot >= SlotCount || slot == m_currentSlot) return;
    saveCurrentSlotFields();
    m_currentSlot = slot;
    updateSlotButtonStyles();
    populateFieldsFromSlot();
}

void MonitorWidget::updateSlotButtonStyles() {
    for (int i = 0; i < m_slotButtons.size(); ++i) {
        if (m_slotButtons[i])
            m_slotButtons[i]->setChecked(i == m_currentSlot);
    }
}

void MonitorWidget::saveCurrentSlotFields() {
    if (m_currentSlot < 0 || m_currentSlot >= SlotCount) return;
    auto& s = m_slots[static_cast<size_t>(m_currentSlot)];

    // Save the dropdown selection
    if (m_outputCombo && m_outputCombo->currentIndex() >= 0) {
        const QString comboData = m_outputCombo->currentData().toString();
        // Index 0 = "— None —" has empty data → clear the assignment
        s.assignedOutputId = comboData;
    }

    // Save resolution fields
    if (m_widthEdit) {
        bool ok = false;
        int v = m_widthEdit->text().toInt(&ok);
        if (ok && v > 0) s.width = v;
    }
    if (m_heightEdit) {
        bool ok = false;
        int v = m_heightEdit->text().toInt(&ok);
        if (ok && v > 0) s.height = v;
    }
    if (m_hzCombo) {
        int v = m_hzCombo->currentText().toInt();
        if (v > 0) s.refreshHz = v;
    }
    if (m_outputNameEdit)
        s.customName = m_outputNameEdit->text();
}

void MonitorWidget::populateFieldsFromSlot() {
    if (m_currentSlot < 0 || m_currentSlot >= SlotCount) return;
    const auto& s = m_slots[static_cast<size_t>(m_currentSlot)];

    // Set resolution state from slot
    m_resWidth  = s.width;
    m_resHeight = s.height;
    m_refreshHz = s.refreshHz;

    // Update dropdown selection (block signals to avoid re-entrant saves)
    if (m_outputCombo) {
        const bool blocked = m_outputCombo->blockSignals(true);
        int targetIdx = 0;  // default to "— None —"
        if (!s.assignedOutputId.isEmpty()) {
            for (int i = 0; i < m_outputCombo->count(); ++i) {
                if (m_outputCombo->itemData(i).toString() == s.assignedOutputId) {
                    targetIdx = i;
                    break;
                }
            }
            // If assigned ID not found in combo (disconnected), show "None"
            // but keep the slot's assignedOutputId so it reconnects on replug.
        }
        m_outputCombo->setCurrentIndex(targetIdx);
        m_outputCombo->blockSignals(blocked);
    }

    // Find the output device for badge / name
    const bool outputDisconnected = !s.assignedOutputId.isEmpty();
    const display::OutputDevice* dev = nullptr;
    for (const auto& d : m_availableOutputs) {
        if (d.id == s.assignedOutputId) { dev = &d; break; }
    }
    const bool isDisconnectedSlot = (outputDisconnected && dev == nullptr);

    // Populate name field
    if (m_outputNameEdit) {
        if (!s.customName.isEmpty())
            m_outputNameEdit->setText(s.customName);
        else if (dev)
            m_outputNameEdit->setText(dev->name);
        else
            m_outputNameEdit->setText(QStringLiteral("Slot %1").arg(m_currentSlot + 1));
    }

    // Connection badge
    if (m_connectionLabel && dev) {
        m_connectionLabel->setText(display::connectionKindToString(dev->connection));
        const char* badgeColor = Theme::TextMuted;
        switch (dev->type) {
        case display::OutputType::Physical: badgeColor = Theme::AccentGreen;  break;
        case display::OutputType::Virtual:  badgeColor = Theme::AccentYellow; break;
        case display::OutputType::NDI:      badgeColor = Theme::AccentBlue;   break;
        }
        m_connectionLabel->setStyleSheet(
            QStringLiteral("color: white; font-size: 9px; font-weight: bold; "
                           "background: %1; border: 1px solid %1; border-radius: 3px; padding: 0 4px;")
                .arg(badgeColor));
    } else if (m_connectionLabel) {
        m_connectionLabel->setText(isDisconnectedSlot ? QStringLiteral("OFF") : QStringLiteral("—"));
        const char* badgeBg = isDisconnectedSlot ? Theme::AccentRed : Theme::BgDark;
        m_connectionLabel->setStyleSheet(
            QStringLiteral("color: %1; font-size: 9px; font-weight: bold; "
                           "background: %2; border: 1px solid %3; border-radius: 3px; padding: 0 4px;")
                .arg(isDisconnectedSlot ? "white" : Theme::TextPrimary, badgeBg,
                     isDisconnectedSlot ? Theme::AccentRed : Theme::BorderDark));
    }

    // Resolution fields
    if (m_widthEdit)  m_widthEdit->setText(QString::number(s.width));
    if (m_heightEdit) m_heightEdit->setText(QString::number(s.height));
    if (m_hzCombo) {
        const QString hzStr = QString::number(s.refreshHz);
        int idx = m_hzCombo->findText(hzStr);
        if (idx >= 0) m_hzCombo->setCurrentIndex(idx);
        else m_hzCombo->setCurrentText(hzStr);
    }

    // Status label
    if (m_displayLabel) {
        if (dev) {
            m_displayLabel->setText(QStringLiteral("Slot %1 → %2 • %3×%4 %5Hz • %6")
                .arg(m_currentSlot + 1)
                .arg(dev->name)
                .arg(s.width).arg(s.height).arg(s.refreshHz)
                .arg(display::connectionKindToString(dev->connection)));
            m_displayLabel->setStyleSheet(
                QStringLiteral("color: %1; font-size: 9px; padding: 2px 4px;").arg(Theme::TextMuted));
        } else if (isDisconnectedSlot) {
            m_displayLabel->setText(QStringLiteral("Slot %1 — ⚠ output disconnected (awaiting reconnection…)")
                .arg(m_currentSlot + 1));
            m_displayLabel->setStyleSheet(
                QStringLiteral("color: %1; font-size: 9px; font-weight: bold; padding: 2px 4px;")
                    .arg(Theme::AccentYellow));
        } else {
            m_displayLabel->setText(QStringLiteral("Slot %1 — no output assigned").arg(m_currentSlot + 1));
            m_displayLabel->setStyleSheet(
                QStringLiteral("color: %1; font-size: 9px; padding: 2px 4px;").arg(Theme::TextMuted));
        }
    }

    enforceViewportAspectRatio();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Output device list management
// ═══════════════════════════════════════════════════════════════════════════════

void MonitorWidget::setAvailableOutputs(const std::vector<display::OutputDevice>& outputs) {
    if (!m_outputCombo) return;

    // Save current slot before rebuilding dropdown
    saveCurrentSlotFields();

    m_availableOutputs = outputs;

    // Rebuild dropdown (block signals during rebuild)
    const bool blocked = m_outputCombo->blockSignals(true);
    m_outputCombo->clear();

    // First entry: "None" to allow unassigning a slot
    m_outputCombo->addItem(QStringLiteral("— None —"), QString());

    for (const auto& dev : m_availableOutputs) {
        QString prefix;
        switch (dev.type) {
        case display::OutputType::Physical: prefix = QStringLiteral("🖥 "); break;
        case display::OutputType::Virtual:  prefix = QStringLiteral("🔲 "); break;
        case display::OutputType::NDI:      prefix = QStringLiteral("📡 "); break;
        }
        const QString label = QStringLiteral("%1%2 — %3×%4")
            .arg(prefix, dev.name)
            .arg(dev.width).arg(dev.height);
        m_outputCombo->addItem(label, dev.id);
    }

    m_outputCombo->blockSignals(blocked);

    // Auto-assign slot 0 to the first output if it has no assignment yet
    if (m_slots[0].assignedOutputId.isEmpty() && !m_availableOutputs.empty()) {
        m_slots[0].assignedOutputId = m_availableOutputs[0].id;
        m_slots[0].width     = m_availableOutputs[0].width;
        m_slots[0].height    = m_availableOutputs[0].height;
        m_slots[0].refreshHz = m_availableOutputs[0].refreshHz;
    }

    // Re-populate fields from current slot
    populateFieldsFromSlot();
}

void MonitorWidget::onOutputComboChanged(int comboIndex) {
    if (comboIndex < 0 || m_currentSlot < 0 || m_currentSlot >= SlotCount)
        return;

    auto& s = m_slots[static_cast<size_t>(m_currentSlot)];

    // Index 0 = "— None —" → unassign the slot
    if (comboIndex == 0) {
        s.assignedOutputId.clear();
        s.customName.clear();
        s.width     = 1920;
        s.height    = 1080;
        s.refreshHz = 60;

        // Update assignment tracking
        if (m_outputWindowMgr)
            m_outputWindowMgr->clearSlotAssignment(m_currentSlot);

        populateFieldsFromSlot();
        emit outputSelected(QString());
        emit slotConfigUpdated(m_currentSlot, QString(),
                               s.width, s.height, s.refreshHz, QString());
        return;
    }

    // Device entries start at index 1 (offset by "None")
    const int devIndex = comboIndex - 1;
    if (devIndex < 0 || devIndex >= static_cast<int>(m_availableOutputs.size()))
        return;

    const auto& dev = m_availableOutputs[static_cast<size_t>(devIndex)];

    // ── Duplicate detection ──────────────────────────────────────
    if (m_outputWindowMgr) {
        const int dupSlot = m_outputWindowMgr->findDuplicateSlot(m_currentSlot, dev.id);
        if (dupSlot >= 0) {
            // Show warning but allow the assignment (user may want to swap)
            if (m_displayLabel) {
                m_displayLabel->setText(QStringLiteral("⚠ '%1' already assigned to slot %2")
                                            .arg(dev.name).arg(dupSlot + 1));
                m_displayLabel->setStyleSheet(
                    QStringLiteral("color: %1; font-size: 9px; font-weight: bold; padding: 2px 4px;")
                        .arg(Theme::AccentYellow));
                QTimer::singleShot(3000, this, [this]() {
                    populateFieldsFromSlot();
                });
            }
        }
        m_outputWindowMgr->setSlotAssignment(m_currentSlot, dev.id);
    }

    // Assign this device to the active slot
    s.assignedOutputId = dev.id;
    s.width     = dev.width;
    s.height    = dev.height;
    s.refreshHz = dev.refreshHz;
    if (s.customName.isEmpty())
        s.customName = dev.name;

    // Refresh all fields from the updated slot
    populateFieldsFromSlot();

    emit outputSelected(dev.id);
    emit slotConfigUpdated(m_currentSlot, s.assignedOutputId,
                           s.width, s.height, s.refreshHz, s.customName);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Accessors
// ═══════════════════════════════════════════════════════════════════════════════

QString MonitorWidget::slotOutputId(int slot) const {
    if (slot < 0 || slot >= SlotCount) return {};
    return m_slots[static_cast<size_t>(slot)].assignedOutputId;
}

QString MonitorWidget::selectedOutputId() const {
    if (m_currentSlot < 0 || m_currentSlot >= SlotCount) return {};
    return m_slots[static_cast<size_t>(m_currentSlot)].assignedOutputId;
}

const display::OutputDevice* MonitorWidget::selectedOutput() const {
    const QString id = selectedOutputId();
    if (id.isEmpty()) return nullptr;
    for (const auto& d : m_availableOutputs) {
        if (d.id == id) return &d;
    }
    return nullptr;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Resolution management
// ═══════════════════════════════════════════════════════════════════════════════

void MonitorWidget::setResolution(int width, int height, int refreshHz) {
    m_resWidth  = width;
    m_resHeight = height;
    m_refreshHz = refreshHz;

    // Also update the active slot
    if (m_currentSlot >= 0 && m_currentSlot < SlotCount) {
        auto& s = m_slots[static_cast<size_t>(m_currentSlot)];
        s.width     = width;
        s.height    = height;
        s.refreshHz = refreshHz;
    }

    if (m_widthEdit)  m_widthEdit->setText(QString::number(width));
    if (m_heightEdit) m_heightEdit->setText(QString::number(height));
    if (m_hzCombo) {
        int idx = m_hzCombo->findText(QString::number(refreshHz));
        if (idx >= 0) m_hzCombo->setCurrentIndex(idx);
        else m_hzCombo->setCurrentText(QString::number(refreshHz));
    }

    enforceViewportAspectRatio();
}

void MonitorWidget::setDisplayName(const QString& name) {
    if (m_displayLabel) m_displayLabel->setText(name);
}

void MonitorWidget::setResolutionText(const QString& text) {
    if (m_displayLabel) m_displayLabel->setText(text);
}

void MonitorWidget::setInputLabel(const QString& inputName) {
    if (m_inputLabel) m_inputLabel->setText(inputName);
}

void MonitorWidget::setActive(bool active) {
    m_active = active;
    updateBorderStyle();
}

void MonitorWidget::updateBorderStyle() {
    Q_UNUSED(m_active);
}

void MonitorWidget::populateFieldsFromOutput(const display::OutputDevice& dev) {
    // Convenience — populate from a device directly (used externally)
    if (m_outputNameEdit) m_outputNameEdit->setText(dev.name);

    if (m_connectionLabel) {
        m_connectionLabel->setText(display::connectionKindToString(dev.connection));
        const char* badgeColor = Theme::TextMuted;
        switch (dev.type) {
        case display::OutputType::Physical: badgeColor = Theme::AccentGreen;  break;
        case display::OutputType::Virtual:  badgeColor = Theme::AccentYellow; break;
        case display::OutputType::NDI:      badgeColor = Theme::AccentBlue;   break;
        }
        m_connectionLabel->setStyleSheet(
            QStringLiteral("color: white; font-size: 9px; font-weight: bold; "
                           "background: %1; border: 1px solid %1; border-radius: 3px; padding: 0 4px;")
                .arg(badgeColor));
    }

    m_resWidth  = dev.width;
    m_resHeight = dev.height;
    m_refreshHz = dev.refreshHz;

    if (m_widthEdit)  m_widthEdit->setText(QString::number(dev.width));
    if (m_heightEdit) m_heightEdit->setText(QString::number(dev.height));
    if (m_hzCombo) {
        int idx = m_hzCombo->findText(QString::number(dev.refreshHz));
        if (idx >= 0) m_hzCombo->setCurrentIndex(idx);
        else m_hzCombo->setCurrentText(QString::number(dev.refreshHz));
    }

    if (m_displayLabel) {
        m_displayLabel->setText(QStringLiteral("%1×%2 %3Hz • %4 • %5")
            .arg(dev.width).arg(dev.height).arg(dev.refreshHz)
            .arg(display::connectionKindToString(dev.connection))
            .arg(display::outputTypeToString(dev.type)));
    }

    enforceViewportAspectRatio();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Apply button
// ═══════════════════════════════════════════════════════════════════════════════

void MonitorWidget::applyOutputConfig() {
    bool okW = false, okH = false;
    const int w  = m_widthEdit  ? m_widthEdit->text().toInt(&okW)  : 0;
    const int h  = m_heightEdit ? m_heightEdit->text().toInt(&okH) : 0;
    const int hz = m_hzCombo    ? m_hzCombo->currentText().toInt() : 60;

    if (!okW || !okH || w <= 0 || h <= 0) {
        if (m_displayLabel) {
            m_displayLabel->setText(QStringLiteral("⚠ Invalid resolution"));
            m_displayLabel->setStyleSheet(
                QStringLiteral("color: %1; font-size: 9px; font-weight: bold; padding: 2px 4px;")
                    .arg(Theme::AccentRed));
            QTimer::singleShot(2000, this, [this]() {
                if (m_displayLabel)
                    m_displayLabel->setStyleSheet(
                        QStringLiteral("color: %1; font-size: 9px; padding: 2px 4px;").arg(Theme::TextMuted));
            });
        }
        return;
    }

    // Apply to active slot
    m_resWidth  = w;
    m_resHeight = h;
    m_refreshHz = (hz > 0) ? hz : 60;

    // Apply gets combo index 0 with empty data — update to check currentData
    if (m_currentSlot >= 0 && m_currentSlot < SlotCount) {
        auto& s = m_slots[static_cast<size_t>(m_currentSlot)];
        s.width     = m_resWidth;
        s.height    = m_resHeight;
        s.refreshHz = m_refreshHz;
        if (m_outputNameEdit) s.customName = m_outputNameEdit->text();

        // Update the combo selection too
        if (m_outputCombo && m_outputCombo->currentIndex() >= 0)
            s.assignedOutputId = m_outputCombo->currentData().toString();
    }

    enforceViewportAspectRatio();

    // Status feedback
    if (m_displayLabel) {
        m_displayLabel->setText(QStringLiteral("✓ Slot %1 → %2×%3 %4Hz applied")
            .arg(m_currentSlot + 1).arg(m_resWidth).arg(m_resHeight).arg(m_refreshHz));
        m_displayLabel->setStyleSheet(
            QStringLiteral("color: %1; font-size: 9px; font-weight: bold; padding: 2px 4px;")
                .arg(Theme::AccentGreen));
        QTimer::singleShot(1500, this, [this]() {
            if (m_displayLabel)
                m_displayLabel->setStyleSheet(
                    QStringLiteral("color: %1; font-size: 9px; padding: 2px 4px;").arg(Theme::TextMuted));
        });
    }

    const QString outId = selectedOutputId();
    const QString outName = m_outputNameEdit ? m_outputNameEdit->text() : QString();

    // Don't propagate to DisplayManager if no output assigned
    if (outId.isEmpty()) {
        if (m_displayLabel) {
            m_displayLabel->setText(QStringLiteral("⚠ No output assigned to slot"));
            m_displayLabel->setStyleSheet(
                QStringLiteral("color: %1; font-size: 9px; font-weight: bold; padding: 2px 4px;")
                    .arg(Theme::AccentYellow));
            QTimer::singleShot(2000, this, [this]() {
                populateFieldsFromSlot(); // restore normal status
            });
        }
        return;
    }

    emit configApplied(outId, m_resWidth, m_resHeight, m_refreshHz, outName);

    if (m_currentSlot >= 0 && m_currentSlot < SlotCount) {
        const auto& s = m_slots[static_cast<size_t>(m_currentSlot)];
        emit slotConfigUpdated(m_currentSlot, s.assignedOutputId,
                               s.width, s.height, s.refreshHz, s.customName);
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Peer sync (PVW ↔ PGM share the same 8 slots)
// ═══════════════════════════════════════════════════════════════════════════════

void MonitorWidget::updateSlotFromPeer(int slot, const QString& outputId,
                                       int width, int height, int hz,
                                       const QString& name) {
    if (slot < 0 || slot >= SlotCount) return;

    auto& s = m_slots[static_cast<size_t>(slot)];
    s.assignedOutputId = outputId;
    s.width            = width;
    s.height           = height;
    s.refreshHz        = hz;
    s.customName       = name;

    // If the user is currently viewing this slot, refresh the UI fields
    if (slot == m_currentSlot)
        populateFieldsFromSlot();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Aspect-ratio enforcement
// ═══════════════════════════════════════════════════════════════════════════════

void MonitorWidget::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    enforceViewportAspectRatio();
}

bool MonitorWidget::eventFilter(QObject* obj, QEvent* event) {
    if (obj == m_viewportFrame && event->type() == QEvent::Resize) {
        enforceViewportAspectRatio();
    }
    return QWidget::eventFilter(obj, event);
}

void MonitorWidget::enforceViewportAspectRatio() {
    if (!m_viewport || !m_viewportFrame || m_resWidth <= 0 || m_resHeight <= 0)
        return;

    const double targetAR = static_cast<double>(m_resWidth) / m_resHeight;

    const int pad = 4;
    const int fw = m_viewportFrame->width()  - pad;
    const int fh = m_viewportFrame->height() - pad;
    if (fw < 4 || fh < 4) return;

    int vpW, vpH;
    const double frameAR = static_cast<double>(fw) / fh;

    if (frameAR > targetAR) {
        vpH = fh;
        vpW = qMax(1, static_cast<int>(fh * targetAR + 0.5));
    } else {
        vpW = fw;
        vpH = qMax(1, static_cast<int>(fw / targetAR + 0.5));
    }

    const int x = (m_viewportFrame->width()  - vpW) / 2;
    const int y = (m_viewportFrame->height() - vpH) / 2;

    m_viewport->setGeometry(x, y, vpW, vpH);
    m_viewport->update();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Mouse events
// ═══════════════════════════════════════════════════════════════════════════════

void MonitorWidget::mousePressEvent(QMouseEvent* event) {
    QWidget::mousePressEvent(event);
    emit clicked();
}

void MonitorWidget::mouseDoubleClickEvent(QMouseEvent* event) {
    QWidget::mouseDoubleClickEvent(event);
    emit doubleClicked();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  PreviewProgramWidget
// ═══════════════════════════════════════════════════════════════════════════════

PreviewProgramWidget::PreviewProgramWidget(QWidget* parent)
    : QWidget(parent) {
    buildUI();
}

void PreviewProgramWidget::buildUI() {
    m_preview = new MonitorWidget(MonitorWidget::Preview, this);
    m_program = new MonitorWidget(MonitorWidget::Program, this);
    // Note: children are reparented into the main window's splitter layout,
    // so this widget is only a logical container — no layout needed here.
}

} // namespace ui
