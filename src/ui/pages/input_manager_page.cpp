#include "ui/pages/input_manager_page.h"
#include "ui/theme.h"
#include "video/input_manager.h"
#include "video/input_source.h"
#include "video/codec_manager.h"
#include "video/capture_device_manager.h"

#include <QComboBox>
#include <QColorDialog>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFileDialog>
#include <QMessageBox>
#include <QMenu>

namespace ui {

InputManagerPage::InputManagerPage(QWidget* parent)
    : QWidget(parent) {
    buildUI();
}

void InputManagerPage::setInputManager(video::InputManager* mgr) {
    m_inputManager = mgr;
    if (!mgr) return;

    connect(mgr, &video::InputManager::sourceAdded,
            this, &InputManagerPage::onSourceAdded);
    connect(mgr, &video::InputManager::sourceRemoved,
            this, &InputManagerPage::onSourceRemoved);
    connect(mgr, &video::InputManager::codecsUpdated,
            this, &InputManagerPage::updateCodecStatus);
    connect(mgr, &video::InputManager::captureDevicesChanged,
            this, [this]() {
                // Refresh the capture device combo
                if (!m_inputManager || !m_captureDeviceCombo) return;
                m_captureDeviceCombo->clear();
                m_captureDeviceCombo->addItem(tr("— Select device —"));
                auto devices = m_inputManager->availableCaptureDevices();
                for (const auto& dev : devices) {
                    m_captureDeviceCombo->addItem(
                        QStringLiteral("%1 [%2]").arg(dev.displayName, dev.interfaceType),
                        dev.displayName);
                }
            });

    // Initial UI state
    updateCodecStatus();
    refreshTable();

    // Populate capture device combo
    if (m_captureDeviceCombo) {
        m_captureDeviceCombo->clear();
        m_captureDeviceCombo->addItem(tr("— Select device —"));
        auto devices = mgr->availableCaptureDevices();
        for (const auto& dev : devices) {
            m_captureDeviceCombo->addItem(
                QStringLiteral("%1 [%2]").arg(dev.displayName, dev.interfaceType),
                dev.displayName);
        }
    }
}

void InputManagerPage::buildUI() {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(12);

    // ── Header ──────────────────────────────────────────────────
    auto* header = new QHBoxLayout();
    auto* title = new QLabel(tr("Input Manager"), this);
    title->setObjectName(QStringLiteral("sectionTitle"));
    title->setStyleSheet(
        QStringLiteral("font-size: 16px; font-weight: bold; color: %1; background: transparent;")
            .arg(Theme::TextPrimary));
    header->addWidget(title);
    header->addStretch();

    // Codec update button
    m_updateCodecBtn = new QPushButton(QStringLiteral("🔄 Refresh Codecs"), this);
    m_updateCodecBtn->setToolTip(tr("Re-scan all available FFmpeg codecs"));
    m_updateCodecBtn->setStyleSheet(
        QStringLiteral("QPushButton { background-color: %1; color: white; padding: 6px 14px; border-radius: 4px; }"
                        "QPushButton:hover { background-color: #FFA000; }")
            .arg(Theme::AccentOrange));
    connect(m_updateCodecBtn, &QPushButton::clicked, this, &InputManagerPage::onUpdateCodecs);
    header->addWidget(m_updateCodecBtn);

    layout->addLayout(header);

    // ── Codec status bar ────────────────────────────────────────
    m_codecStatusLabel = new QLabel(tr("Codec: waiting for initialization..."), this);
    m_codecStatusLabel->setStyleSheet(
        QStringLiteral("font-size: 11px; color: %1; padding: 4px 8px; "
                        "background-color: %2; border-radius: 3px;")
            .arg(Theme::TextSecondary, Theme::BgPanel));
    layout->addWidget(m_codecStatusLabel);

    // ── Action bar ──────────────────────────────────────────────
    auto* actionBar = new QHBoxLayout();

    m_addFileBtn = new QPushButton(QStringLiteral("📁 Add File"), this);
    m_addFileBtn->setStyleSheet(
        QStringLiteral("QPushButton { background-color: %1; color: white; padding: 6px 16px; border-radius: 4px; }"
                        "QPushButton:hover { background-color: #1976D2; }")
            .arg(Theme::AccentBlue));
    connect(m_addFileBtn, &QPushButton::clicked, this, &InputManagerPage::onAddFile);
    actionBar->addWidget(m_addFileBtn);

    // Capture device combo + add button
    m_captureDeviceCombo = new QComboBox(this);
    m_captureDeviceCombo->setMinimumWidth(220);
    m_captureDeviceCombo->addItem(tr("— Select device —"));
    m_captureDeviceCombo->setStyleSheet(
        QStringLiteral("QComboBox { padding: 4px 8px; background-color: %1; color: %2; "
                        "border: 1px solid %3; border-radius: 4px; }")
            .arg(Theme::BgPanel, Theme::TextPrimary, Theme::BorderDark));
    actionBar->addWidget(m_captureDeviceCombo);

    m_addCaptureBtn = new QPushButton(QStringLiteral("📹 Live Capture"), this);
    m_addCaptureBtn->setToolTip(tr("Add source from the selected capture card"));
    m_addCaptureBtn->setStyleSheet(
        QStringLiteral("QPushButton { background-color: #388E3C; color: white; padding: 6px 16px; border-radius: 4px; }"
                        "QPushButton:hover { background-color: #2E7D32; }"));
    connect(m_addCaptureBtn, &QPushButton::clicked, this, &InputManagerPage::onAddCapture);
    actionBar->addWidget(m_addCaptureBtn);

    // Color source button
    auto* addColorBtn = new QPushButton(QStringLiteral("🎨 Color"), this);
    addColorBtn->setToolTip(tr("Add solid color source"));
    addColorBtn->setStyleSheet(
        QStringLiteral("QPushButton { background-color: #7B1FA2; color: white; padding: 6px 14px; border-radius: 4px; }"
                        "QPushButton:hover { background-color: #6A1B9A; }"));
    connect(addColorBtn, &QPushButton::clicked, this, &InputManagerPage::onAddColor);
    actionBar->addWidget(addColorBtn);

    // Test pattern button (dropdown menu)
    auto* addPatternBtn = new QPushButton(QStringLiteral("🔲 Pattern"), this);
    addPatternBtn->setToolTip(tr("Add test pattern"));
    addPatternBtn->setStyleSheet(
        QStringLiteral("QPushButton { background-color: #455A64; color: white; padding: 6px 14px; border-radius: 4px; }"
                        "QPushButton:hover { background-color: #37474F; }"));
    auto* patternMenu = new QMenu(this);
    patternMenu->addAction(QStringLiteral("SMPTE Bars"), this, [this]() { onAddTestPattern(); });
    patternMenu->addAction(QStringLiteral("Color Bars"), this, [this]() { emit addTestPatternRequested(1); });
    patternMenu->addAction(QStringLiteral("Gradient"), this, [this]() { emit addTestPatternRequested(2); });
    patternMenu->addAction(QStringLiteral("Grid"), this, [this]() { emit addTestPatternRequested(3); });
    patternMenu->addAction(QStringLiteral("Checkerboard"), this, [this]() { emit addTestPatternRequested(4); });
    patternMenu->addAction(QStringLiteral("White"), this, [this]() { emit addTestPatternRequested(5); });
    addPatternBtn->setMenu(patternMenu);
    actionBar->addWidget(addPatternBtn);

    actionBar->addStretch();

    m_removeBtn = new QPushButton(QStringLiteral("🗑 Remove"), this);
    m_removeBtn->setEnabled(false);
    m_removeBtn->setStyleSheet(
        QStringLiteral("QPushButton { background-color: %1; color: white; padding: 6px 16px; border-radius: 4px; }"
                        "QPushButton:hover { background-color: #D32F2F; }")
            .arg(Theme::AccentRed));
    connect(m_removeBtn, &QPushButton::clicked, this, &InputManagerPage::onRemoveSelected);
    actionBar->addWidget(m_removeBtn);

    layout->addLayout(actionBar);

    // ── Table ──────────────────────────────────────────────────
    m_table = new QTableWidget(0, 8, this);
    m_table->setHorizontalHeaderLabels({
        tr("#"), tr("Name"), tr("Type"), tr("Codec"),
        tr("Resolution"), tr("FPS"), tr("Duration/Status"), tr("Latency")});
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->verticalHeader()->setVisible(false);
    m_table->setAlternatingRowColors(true);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setStyleSheet(
        QStringLiteral("QTableWidget { alternate-background-color: %1; gridline-color: %2; }")
            .arg(Theme::BgPanel, Theme::BorderDark));
    layout->addWidget(m_table, 1);

    // Column widths
    m_table->setColumnWidth(0, 40);   // #
    m_table->setColumnWidth(1, 180);  // Name
    m_table->setColumnWidth(2, 90);   // Type
    m_table->setColumnWidth(3, 100);  // Codec
    m_table->setColumnWidth(4, 110);  // Resolution
    m_table->setColumnWidth(5, 60);   // FPS
    m_table->setColumnWidth(6, 100);  // Duration/Status
    m_table->setColumnWidth(7, 80);   // Latency

    connect(m_table, &QTableWidget::itemSelectionChanged,
            this, &InputManagerPage::onTableSelectionChanged);
}

// ─────────────────────────────────────────────────────────────────────────────
// Slots
// ─────────────────────────────────────────────────────────────────────────────

void InputManagerPage::onAddFile() {
    emit addFileRequested();
}

void InputManagerPage::onAddCapture() {
    if (!m_captureDeviceCombo || m_captureDeviceCombo->currentIndex() <= 0) {
        // No device selected
        return;
    }
    QString deviceName = m_captureDeviceCombo->currentData().toString();
    if (!deviceName.isEmpty()) {
        emit addCaptureRequested(deviceName);
    }
}

void InputManagerPage::onAddColor() {
    QColor color = QColorDialog::getColor(Qt::green, this, tr("Choose source color"));
    if (color.isValid()) {
        emit addColorRequested(color);
    }
}

void InputManagerPage::onAddTestPattern() {
    // Default: SMPTE bars (pattern index 0)
    emit addTestPatternRequested(0);
}

void InputManagerPage::onUpdateCodecs() {
    if (!m_inputManager) return;

    m_updateCodecBtn->setEnabled(false);
    m_updateCodecBtn->setText(QStringLiteral("⏳ Scanning..."));

    m_inputManager->rescanCodecs();

    m_updateCodecBtn->setEnabled(true);
    m_updateCodecBtn->setText(QStringLiteral("🔄 Refresh Codecs"));
}

void InputManagerPage::onRemoveSelected() {
    if (!m_table || !m_inputManager) return;

    int row = m_table->currentRow();
    if (row < 0) return;

    auto* item = m_table->item(row, 0);
    if (!item) return;

    QString id = item->data(Qt::UserRole).toString();
    if (!id.isEmpty()) {
        emit removeInputRequested(id);
    }
}

void InputManagerPage::onSourceAdded(const QString& id, const QString& name) {
    Q_UNUSED(id);
    Q_UNUSED(name);
    refreshTable();
}

void InputManagerPage::onSourceRemoved(const QString& id) {
    Q_UNUSED(id);
    refreshTable();
}

void InputManagerPage::onTableSelectionChanged() {
    m_removeBtn->setEnabled(m_table && m_table->currentRow() >= 0);
}

// ─────────────────────────────────────────────────────────────────────────────
// Refresh
// ─────────────────────────────────────────────────────────────────────────────

void InputManagerPage::refreshTable() {
    if (!m_table || !m_inputManager) return;

    m_table->setRowCount(0);

    QStringList ids = m_inputManager->sourceIds();
    int row = 0;

    for (const auto& id : ids) {
        auto* src = m_inputManager->source(id);
        if (!src) continue;

        m_table->insertRow(row);
        populateRow(row, src);
        row++;
    }
}

void InputManagerPage::populateRow(int row, video::InputSource* source) {
    if (!source) return;

    // # (with source ID stored in UserRole)
    auto* numItem = new QTableWidgetItem(QString::number(row + 1));
    numItem->setData(Qt::UserRole, source->id());
    numItem->setTextAlignment(Qt::AlignCenter);
    m_table->setItem(row, 0, numItem);

    // Name
    m_table->setItem(row, 1, new QTableWidgetItem(source->name()));

    // Type
    QString typeStr;
    switch (source->type()) {
        case video::InputSourceType::VideoFile:     typeStr = QStringLiteral("📁 File"); break;
        case video::InputSourceType::CaptureDevice: typeStr = QStringLiteral("📹 Capture"); break;
        case video::InputSourceType::Image:         typeStr = QStringLiteral("🖼 Image"); break;
        case video::InputSourceType::TestPattern:   typeStr = QStringLiteral("🔲 Pattern"); break;
        case video::InputSourceType::Color:         typeStr = QStringLiteral("🎨 Color"); break;
        case video::InputSourceType::NDI:           typeStr = QStringLiteral("🌐 NDI"); break;
        case video::InputSourceType::AudioFile:     typeStr = QStringLiteral("🔊 Audio"); break;
        case video::InputSourceType::PDF:            typeStr = QStringLiteral("📄 PDF"); break;
    }
    m_table->setItem(row, 2, new QTableWidgetItem(typeStr));

    // Codec
    m_table->setItem(row, 3, new QTableWidgetItem(source->codecName()));

    // Resolution
    if (source->width() > 0 && source->height() > 0) {
        m_table->setItem(row, 4, new QTableWidgetItem(
            QStringLiteral("%1×%2").arg(source->width()).arg(source->height())));
    } else {
        m_table->setItem(row, 4, new QTableWidgetItem(QStringLiteral("—")));
    }

    // FPS
    if (source->fps() > 0) {
        m_table->setItem(row, 5, new QTableWidgetItem(
            QStringLiteral("%1").arg(source->fps(), 0, 'f', 1)));
    } else {
        m_table->setItem(row, 5, new QTableWidgetItem(QStringLiteral("—")));
    }

    // Duration / Status
    if (source->isLive()) {
        auto* item = new QTableWidgetItem(
            video::InputSource::stateToString(source->state()));
        if (source->state() == video::InputSourceState::Streaming) {
            item->setForeground(QColor(Theme::AccentGreen));
        } else if (source->state() == video::InputSourceState::Error) {
            item->setForeground(QColor(Theme::AccentRed));
        }
        m_table->setItem(row, 6, item);
    } else {
        double dur = source->durationSeconds();
        if (dur > 0) {
            int mins = static_cast<int>(dur) / 60;
            int secs = static_cast<int>(dur) % 60;
            m_table->setItem(row, 6, new QTableWidgetItem(
                QStringLiteral("%1:%2").arg(mins, 2, 10, QChar('0')).arg(secs, 2, 10, QChar('0'))));
        } else {
            m_table->setItem(row, 6, new QTableWidgetItem(QStringLiteral("—")));
        }
    }

    // Latency
    auto metrics = source->metrics();
    if (metrics.latencyMs > 0) {
        m_table->setItem(row, 7, new QTableWidgetItem(
            QStringLiteral("%1ms").arg(metrics.latencyMs, 0, 'f', 1)));
    } else {
        m_table->setItem(row, 7, new QTableWidgetItem(QStringLiteral("—")));
    }
}

void InputManagerPage::updateCodecStatus() {
    if (!m_codecStatusLabel || !m_inputManager || !m_inputManager->codecManager()) return;

    auto report = m_inputManager->codecManager()->report();
    m_codecStatusLabel->setText(
        QStringLiteral("🎬 FFmpeg %1 — %2 decoder video, %3 decoder audio, %4 HW-accelerated | "
                        "HW: %5")
            .arg(report.ffmpegVersion)
            .arg(report.totalVideoDecoders)
            .arg(report.totalAudioDecoders)
            .arg(report.hwAcceleratedDecoders)
            .arg(m_inputManager->codecManager()->availableHWAccelTypes().join(QStringLiteral(", "))));
}

} // namespace ui
