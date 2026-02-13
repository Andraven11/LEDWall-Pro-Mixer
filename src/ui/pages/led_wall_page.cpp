#include "ui/pages/led_wall_page.h"
#include "ui/theme.h"
#include "display/output_router.h"
#include "display/led_wall_mapper.h"
#include "display/led_controller_profiles.h"
#include "core/logger.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QLabel>
#include <QSpinBox>
#include <QComboBox>
#include <QCheckBox>
#include <QPushButton>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QHeaderView>
#include <QGroupBox>
#include <QFileDialog>
#include <QMessageBox>
#include <QPainter>
#include <QProgressBar>
#include <QTextEdit>

namespace ui {

// ═══════════════════════════════════════════════════════════════════════════════
//  Wall Preview Widget — paints a mini-diagram of panel layout
// ═══════════════════════════════════════════════════════════════════════════════

class WallPreviewWidget : public QWidget {
public:
    explicit WallPreviewWidget(QWidget* parent = nullptr) : QWidget(parent) {
        setMinimumSize(300, 120);
        setMaximumHeight(200);
    }

    void setPanels(const std::vector<display::PanelConfig>& panels, int wallW, int wallH) {
        m_panels = panels;
        m_wallW  = wallW;
        m_wallH  = wallH;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);

        // Background
        p.fillRect(rect(), QColor(Theme::BgDarkest));

        if (m_wallW <= 0 || m_wallH <= 0) return;

        // Compute scale to fit wall into widget
        const int margin = 16;
        const int availW = width() - margin * 2;
        const int availH = height() - margin * 2;
        const double scaleX = static_cast<double>(availW) / m_wallW;
        const double scaleY = static_cast<double>(availH) / m_wallH;
        const double scale  = std::min(scaleX, scaleY);

        const int drawW = static_cast<int>(m_wallW * scale);
        const int drawH = static_cast<int>(m_wallH * scale);
        const int offX  = (width() - drawW) / 2;
        const int offY  = (height() - drawH) / 2;

        // Wall background
        p.setPen(QPen(QColor(Theme::BorderDark), 1));
        p.setBrush(QColor(40, 40, 40));
        p.drawRect(offX, offY, drawW, drawH);

        // Draw panels
        static const QColor panelColors[] = {
            QColor(33, 150, 243, 80),   // Blue
            QColor(76, 175, 80, 80),    // Green
            QColor(255, 193, 7, 80),    // Yellow
            QColor(244, 67, 54, 80),    // Red
            QColor(156, 39, 176, 80),   // Purple
            QColor(0, 188, 212, 80),    // Cyan
            QColor(255, 152, 0, 80),    // Orange
            QColor(139, 195, 74, 80)    // Light Green
        };

        for (size_t i = 0; i < m_panels.size(); ++i) {
            const auto& panel = m_panels[i];
            const int px = offX + static_cast<int>(panel.x * scale);
            const int py = offY + static_cast<int>(panel.y * scale);
            const int pw = static_cast<int>(panel.width * scale);
            const int ph = static_cast<int>(panel.height * scale);

            const QColor& fillColor = panelColors[i % 8];
            p.setPen(QPen(fillColor.lighter(200), 2));
            p.setBrush(fillColor);
            p.drawRect(px, py, pw, ph);

            // Panel label
            p.setPen(Qt::white);
            p.setFont(QFont(QStringLiteral("Arial"), 9, QFont::Bold));
            p.drawText(QRect(px, py, pw, ph), Qt::AlignCenter, panel.name);
        }

        // Wall resolution label
        p.setPen(QColor(Theme::TextPrimary));
        p.setFont(QFont(QStringLiteral("Arial"), 8));
        p.drawText(QRect(0, height() - 16, width(), 16), Qt::AlignCenter,
                   QStringLiteral("%1×%2").arg(m_wallW).arg(m_wallH));
    }

private:
    std::vector<display::PanelConfig> m_panels;
    int m_wallW = 0;
    int m_wallH = 0;
};

// ═══════════════════════════════════════════════════════════════════════════════
//  LEDWallPage — construction
// ═══════════════════════════════════════════════════════════════════════════════

LEDWallPage::LEDWallPage(QWidget* parent)
    : QWidget(parent) {
    buildUI();
}

void LEDWallPage::setOutputRouter(display::OutputRouter* router) {
    m_router = router;
    if (router && router->ledWallMapper()) {
        auto* mapper = router->ledWallMapper();
        connect(mapper, &display::LEDWallMapper::layoutChanged,
                this, &LEDWallPage::refreshUI, Qt::UniqueConnection);
        connect(mapper, &display::LEDWallMapper::validationWarning,
                this, &LEDWallPage::onValidationWarning, Qt::UniqueConnection);
        connect(mapper, &display::LEDWallMapper::capacityChanged,
                this, &LEDWallPage::onCapacityChanged, Qt::UniqueConnection);
        connect(mapper, &display::LEDWallMapper::controllerModelChanged,
                this, [this](const QString&) { updateControllerSpecsDisplay(); updateCapacityBar(); },
                Qt::UniqueConnection);
    }
    refreshUI();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Build UI
// ═══════════════════════════════════════════════════════════════════════════════

void LEDWallPage::buildUI() {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(12);

    // ── Title ────────────────────────────────────────────────────
    auto* title = new QLabel(tr("LED Wall & Multi-Panel Configuration"), this);
    title->setStyleSheet(
        QStringLiteral("font-size: 16px; font-weight: bold; color: %1; background: transparent;")
            .arg(Theme::TextPrimary));
    layout->addWidget(title);

    // ── Enable + Controller row ──────────────────────────────────
    auto* topRow = new QHBoxLayout();
    topRow->setSpacing(12);

    m_enableCheck = new QCheckBox(tr("Enable LED Wall Mode"), this);
    m_enableCheck->setStyleSheet(
        QStringLiteral("QCheckBox { color: %1; font-size: 12px; }").arg(Theme::TextPrimary));
    connect(m_enableCheck, &QCheckBox::toggled, this, &LEDWallPage::onLEDWallToggled);
    topRow->addWidget(m_enableCheck);

    topRow->addStretch();

    auto* ctrlLabel = new QLabel(tr("Manufacturer:"), this);
    ctrlLabel->setStyleSheet(QStringLiteral("color: %1;").arg(Theme::TextPrimary));
    topRow->addWidget(ctrlLabel);

    m_controllerCombo = new QComboBox(this);
    m_controllerCombo->addItem(tr("GPU Output (None)"), 0);
    m_controllerCombo->addItem(tr("Novastar"), 1);
    m_controllerCombo->addItem(tr("Linsn"), 2);
    m_controllerCombo->addItem(tr("Colorlight"), 3);
    m_controllerCombo->addItem(tr("Brompton Tessera"), 4);
    m_controllerCombo->addItem(tr("dbstar"), 5);
    m_controllerCombo->addItem(tr("Custom"), 6);
    m_controllerCombo->setFixedWidth(160);
    m_controllerCombo->setStyleSheet(
        QStringLiteral("QComboBox { background: %1; color: %2; border: 1px solid %3;"
                       " border-radius: 3px; padding: 2px 6px; }"
                       "QComboBox::drop-down { border: none; width: 16px; }")
            .arg(Theme::BgDark, Theme::TextPrimary, Theme::BorderDark));
    connect(m_controllerCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &LEDWallPage::onControllerTypeChanged);
    topRow->addWidget(m_controllerCombo);

    auto* modelLabel = new QLabel(tr("Model:"), this);
    modelLabel->setStyleSheet(QStringLiteral("color: %1;").arg(Theme::TextPrimary));
    topRow->addWidget(modelLabel);

    m_modelCombo = new QComboBox(this);
    m_modelCombo->addItem(tr("— Select —"));
    m_modelCombo->setFixedWidth(180);
    m_modelCombo->setStyleSheet(
        QStringLiteral("QComboBox { background: %1; color: %2; border: 1px solid %3;"
                       " border-radius: 3px; padding: 2px 6px; }"
                       "QComboBox::drop-down { border: none; width: 16px; }")
            .arg(Theme::BgDark, Theme::TextPrimary, Theme::BorderDark));
    connect(m_modelCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &LEDWallPage::onControllerModelChanged);
    topRow->addWidget(m_modelCombo);

    layout->addLayout(topRow);

    // ── Controller Specs + Capacity ──────────────────────────────
    auto* specsGroup = new QGroupBox(tr("Controller Specifications"), this);
    specsGroup->setStyleSheet(
        QStringLiteral("QGroupBox { color: %1; border: 1px solid %2; border-radius: 4px;"
                       " margin-top: 8px; padding-top: 16px; }"
                       "QGroupBox::title { subcontrol-origin: margin; left: 12px; }")
            .arg(Theme::TextPrimary, Theme::BorderDark));

    auto* specsLayout = new QVBoxLayout(specsGroup);
    specsLayout->setSpacing(6);

    m_specsLabel = new QLabel(tr("No controller selected"), this);
    m_specsLabel->setStyleSheet(
        QStringLiteral("color: %1; font-size: 11px; background: transparent;").arg(Theme::TextPrimary));
    m_specsLabel->setWordWrap(true);
    specsLayout->addWidget(m_specsLabel);

    // Capacity bar
    auto* capRow = new QHBoxLayout();
    capRow->setSpacing(8);

    auto* capLabel = new QLabel(tr("Capacity:"), this);
    capLabel->setStyleSheet(QStringLiteral("color: %1; font-size: 11px;").arg(Theme::TextPrimary));
    capRow->addWidget(capLabel);

    m_capacityBar = new QProgressBar(this);
    m_capacityBar->setRange(0, 1000);
    m_capacityBar->setValue(0);
    m_capacityBar->setFixedHeight(16);
    m_capacityBar->setTextVisible(false);
    m_capacityBar->setStyleSheet(
        QStringLiteral("QProgressBar { background: %1; border: 1px solid %2; border-radius: 3px; }"
                       "QProgressBar::chunk { background: %3; border-radius: 2px; }")
            .arg(Theme::BgDarkest, Theme::BorderDark, Theme::AccentGreen));
    capRow->addWidget(m_capacityBar, 1);

    m_capacityLabel = new QLabel(QStringLiteral("—"), this);
    m_capacityLabel->setStyleSheet(
        QStringLiteral("color: %1; font-size: 11px;").arg(Theme::TextPrimary));
    m_capacityLabel->setFixedWidth(140);
    capRow->addWidget(m_capacityLabel);

    specsLayout->addLayout(capRow);

    layout->addWidget(specsGroup);

    // ── Wall Resolution + Presets ────────────────────────────────
    auto* resGroup = new QGroupBox(tr("Wall Resolution"), this);
    resGroup->setStyleSheet(
        QStringLiteral("QGroupBox { color: %1; border: 1px solid %2; border-radius: 4px;"
                       " margin-top: 8px; padding-top: 16px; }"
                       "QGroupBox::title { subcontrol-origin: margin; left: 12px; }")
            .arg(Theme::TextPrimary, Theme::BorderDark));

    auto* resLayout = new QHBoxLayout(resGroup);
    resLayout->setSpacing(8);

    auto* wLabel = new QLabel(tr("W:"), this);
    wLabel->setStyleSheet(QStringLiteral("color: %1;").arg(Theme::TextPrimary));
    resLayout->addWidget(wLabel);

    m_wallWidthSpin = new QSpinBox(this);
    m_wallWidthSpin->setRange(1, 32768);
    m_wallWidthSpin->setValue(5760);
    m_wallWidthSpin->setSuffix(QStringLiteral(" px"));
    m_wallWidthSpin->setFixedWidth(100);
    connect(m_wallWidthSpin, QOverload<int>::of(&QSpinBox::valueChanged),
            this, &LEDWallPage::onWallResolutionChanged);
    resLayout->addWidget(m_wallWidthSpin);

    auto* hLabel = new QLabel(tr("H:"), this);
    hLabel->setStyleSheet(QStringLiteral("color: %1;").arg(Theme::TextPrimary));
    resLayout->addWidget(hLabel);

    m_wallHeightSpin = new QSpinBox(this);
    m_wallHeightSpin->setRange(1, 32768);
    m_wallHeightSpin->setValue(1080);
    m_wallHeightSpin->setSuffix(QStringLiteral(" px"));
    m_wallHeightSpin->setFixedWidth(100);
    connect(m_wallHeightSpin, QOverload<int>::of(&QSpinBox::valueChanged),
            this, &LEDWallPage::onWallResolutionChanged);
    resLayout->addWidget(m_wallHeightSpin);

    resLayout->addStretch();

    auto* presetLabel = new QLabel(tr("Preset:"), this);
    presetLabel->setStyleSheet(QStringLiteral("color: %1;").arg(Theme::TextPrimary));
    resLayout->addWidget(presetLabel);

    m_presetCombo = new QComboBox(this);
    m_presetCombo->addItem(tr("— Custom —"), 0);
    m_presetCombo->addItem(tr("3×1 (5760×1080)"), 1);
    m_presetCombo->addItem(tr("2×2 (3840×2160)"), 2);
    m_presetCombo->addItem(tr("4×1 (7680×1080)"), 3);
    m_presetCombo->addItem(tr("2×1 (3840×1080)"), 4);
    m_presetCombo->addItem(tr("3×2 (5760×2160)"), 5);
    m_presetCombo->setFixedWidth(180);
    m_presetCombo->setStyleSheet(
        QStringLiteral("QComboBox { background: %1; color: %2; border: 1px solid %3;"
                       " border-radius: 3px; padding: 2px 6px; }"
                       "QComboBox::drop-down { border: none; width: 16px; }")
            .arg(Theme::BgDark, Theme::TextPrimary, Theme::BorderDark));
    connect(m_presetCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &LEDWallPage::onPresetSelected);
    resLayout->addWidget(m_presetCombo);

    layout->addWidget(resGroup);

    // ── Wall preview ─────────────────────────────────────────────
    m_previewWidget = new WallPreviewWidget(this);
    layout->addWidget(m_previewWidget);

    // ── Panel table ──────────────────────────────────────────────
    m_panelTable = new QTableWidget(0, 8, this);
    m_panelTable->setHorizontalHeaderLabels({
        tr("#"), tr("Name"), tr("Position"), tr("Size"),
        tr("Native"), tr("Rotation"), tr("Bezel (T/R/B/L)"), tr("Calibration")});
    m_panelTable->horizontalHeader()->setStretchLastSection(true);
    m_panelTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_panelTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_panelTable->verticalHeader()->setVisible(false);
    m_panelTable->setAlternatingRowColors(true);
    m_panelTable->setStyleSheet(
        QStringLiteral("QTableWidget { alternate-background-color: %1; gridline-color: %2; }"
                       "QTableWidget::item { padding: 2px 4px; }")
            .arg(Theme::BgPanel, Theme::BorderDark));

    m_panelTable->setColumnWidth(0, 30);
    m_panelTable->setColumnWidth(1, 100);
    m_panelTable->setColumnWidth(2, 100);
    m_panelTable->setColumnWidth(3, 100);
    m_panelTable->setColumnWidth(4, 100);
    m_panelTable->setColumnWidth(5, 70);
    m_panelTable->setColumnWidth(6, 120);

    layout->addWidget(m_panelTable, 1); // stretch

    // ── Panel action buttons ─────────────────────────────────────
    auto* panelActions = new QHBoxLayout();
    panelActions->setSpacing(8);

    auto makeBtn = [this](const QString& text, const char* color) -> QPushButton* {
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

    auto* addPanelBtn = makeBtn(tr("+ Add Panel"), Theme::AccentGreen);
    connect(addPanelBtn, &QPushButton::clicked, this, &LEDWallPage::onAddPanel);
    panelActions->addWidget(addPanelBtn);

    auto* removePanelBtn = makeBtn(tr("− Remove Panel"), Theme::AccentRed);
    connect(removePanelBtn, &QPushButton::clicked, this, &LEDWallPage::onRemovePanel);
    panelActions->addWidget(removePanelBtn);

    auto* resetCalBtn = makeBtn(tr("🔄 Reset Calibration"), Theme::AccentYellow);
    connect(resetCalBtn, &QPushButton::clicked, this, &LEDWallPage::onResetCalibration);
    panelActions->addWidget(resetCalBtn);

    panelActions->addStretch();

    auto* saveBtn = makeBtn(tr("💾 Save Layout"), Theme::AccentBlue);
    connect(saveBtn, &QPushButton::clicked, this, &LEDWallPage::onSaveConfig);
    panelActions->addWidget(saveBtn);

    auto* loadBtn = makeBtn(tr("📂 Load Layout"), Theme::AccentBlue);
    connect(loadBtn, &QPushButton::clicked, this, &LEDWallPage::onLoadConfig);
    panelActions->addWidget(loadBtn);

    layout->addLayout(panelActions);

    // ── Status ───────────────────────────────────────────────────
    m_statusLabel = new QLabel(tr("LED Wall: disabled"), this);
    m_statusLabel->setStyleSheet(
        QStringLiteral("color: %1; font-size: 10px;").arg(Theme::TextPrimary));
    layout->addWidget(m_statusLabel);

    // ── Validation log ───────────────────────────────────────────
    m_validationLog = new QTextEdit(this);
    m_validationLog->setReadOnly(true);
    m_validationLog->setMaximumHeight(80);
    m_validationLog->setPlaceholderText(tr("No validation warnings"));
    m_validationLog->setStyleSheet(
        QStringLiteral("QTextEdit { background: %1; color: %2; border: 1px solid %3;"
                       " border-radius: 3px; font-size: 10px; font-family: monospace; }")
            .arg(Theme::BgDarkest, Theme::AccentYellow, Theme::BorderDark));
    layout->addWidget(m_validationLog);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Refresh
// ═══════════════════════════════════════════════════════════════════════════════

void LEDWallPage::refreshUI() {
    if (!m_router || !m_router->ledWallMapper()) return;

    auto* mapper = m_router->ledWallMapper();
    const bool enabled = m_router->isLEDWallEnabled();

    m_enableCheck->blockSignals(true);
    m_enableCheck->setChecked(enabled);
    m_enableCheck->blockSignals(false);

    m_wallWidthSpin->blockSignals(true);
    m_wallWidthSpin->setValue(mapper->wallWidth());
    m_wallWidthSpin->blockSignals(false);

    m_wallHeightSpin->blockSignals(true);
    m_wallHeightSpin->setValue(mapper->wallHeight());
    m_wallHeightSpin->blockSignals(false);

    refreshPanelTable();
    updateWallPreview();
    updateControllerSpecsDisplay();
    updateCapacityBar();

    const int count = mapper->panelCount();
    m_statusLabel->setText(
        QStringLiteral("LED Wall: %1 — %2 panels — %3×%4 px")
            .arg(enabled ? tr("active") : tr("disabled"))
            .arg(count)
            .arg(mapper->wallWidth())
            .arg(mapper->wallHeight()));
}

void LEDWallPage::refreshPanelTable() {
    if (!m_router || !m_router->ledWallMapper()) return;

    const auto panels = m_router->ledWallMapper()->panels();
    m_panelTable->setRowCount(static_cast<int>(panels.size()));

    for (int row = 0; row < static_cast<int>(panels.size()); ++row) {
        const auto& p = panels[static_cast<size_t>(row)];
        m_panelTable->setRowHeight(row, 30);

        auto setItem = [&](int col, const QString& text) {
            auto* item = new QTableWidgetItem(text);
            item->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled);
            item->setData(Qt::UserRole, p.id);
            m_panelTable->setItem(row, col, item);
        };

        setItem(0, QString::number(p.id));
        setItem(1, p.name);
        setItem(2, QStringLiteral("%1, %2").arg(p.x).arg(p.y));
        setItem(3, QStringLiteral("%1×%2").arg(p.width).arg(p.height));
        setItem(4, QStringLiteral("%1×%2").arg(p.nativeWidth).arg(p.nativeHeight));
        setItem(5, QStringLiteral("%1°").arg(p.rotation, 0, 'f', 0));
        setItem(6, QStringLiteral("%1/%2/%3/%4")
                        .arg(p.bezel.top).arg(p.bezel.right)
                        .arg(p.bezel.bottom).arg(p.bezel.left));
        setItem(7, p.color.isNeutral() ? tr("Neutral") : tr("Custom"));
    }
}

void LEDWallPage::updateWallPreview() {
    if (!m_router || !m_router->ledWallMapper()) return;

    auto* preview = static_cast<WallPreviewWidget*>(m_previewWidget.data());
    if (!preview) return;

    auto* mapper = m_router->ledWallMapper();
    preview->setPanels(mapper->panels(), mapper->wallWidth(), mapper->wallHeight());
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Slots
// ═══════════════════════════════════════════════════════════════════════════════

void LEDWallPage::onAddPanel() {
    if (!m_router || !m_router->ledWallMapper()) return;

    auto* mapper = m_router->ledWallMapper();

    // Auto-position new panel next to the last one
    const auto panels = mapper->panels();
    int newX = 0;
    int newY = 0;
    if (!panels.empty()) {
        const auto& last = panels.back();
        newX = last.x + last.width;
        newY = last.y;
        // Wrap to next row if too wide
        if (newX + 1920 > 32768) {
            newX = 0;
            newY = last.y + last.height;
        }
    }

    display::PanelConfig panel;
    panel.x      = newX;
    panel.y      = newY;
    panel.width  = 1920;
    panel.height = 1080;
    panel.nativeWidth  = 1920;
    panel.nativeHeight = 1080;

    mapper->addPanel(panel);
    mapper->autoCalculateWallResolution();
}

void LEDWallPage::onRemovePanel() {
    if (!m_router || !m_router->ledWallMapper()) return;

    const int row = m_panelTable->currentRow();
    if (row < 0) return;

    auto* item = m_panelTable->item(row, 0);
    if (!item) return;

    const int panelId = item->data(Qt::UserRole).toInt();
    m_router->ledWallMapper()->removePanel(panelId);
    m_router->ledWallMapper()->autoCalculateWallResolution();
}

void LEDWallPage::onPresetSelected(int index) {
    if (!m_router || !m_router->ledWallMapper()) return;
    if (index <= 0) return; // "Custom" — do nothing

    auto* mapper = m_router->ledWallMapper();

    switch (index) {
    case 1: mapper->createPreset_3x1(1920, 1080); break;   // 3×1
    case 2: mapper->createPreset_2x2(1920, 1080); break;   // 2×2
    case 3: mapper->createPreset_4x1(1920, 1080); break;   // 4×1
    case 4: mapper->createPreset_Custom(2, 1, 1920, 1080); break; // 2×1
    case 5: mapper->createPreset_Custom(3, 2, 1920, 1080); break; // 3×2
    default: break;
    }

    // Reset combo to "Custom" after applying
    m_presetCombo->blockSignals(true);
    m_presetCombo->setCurrentIndex(0);
    m_presetCombo->blockSignals(false);
}

void LEDWallPage::onWallResolutionChanged() {
    if (!m_router || !m_router->ledWallMapper()) return;
    m_router->ledWallMapper()->setWallResolution(
        m_wallWidthSpin->value(), m_wallHeightSpin->value());
}

void LEDWallPage::onLEDWallToggled(bool enabled) {
    if (!m_router) return;
    m_router->setLEDWallEnabled(enabled);
    refreshUI();
}

void LEDWallPage::onControllerTypeChanged(int index) {
    if (!m_router || !m_router->ledWallMapper()) return;

    // Map combo indices to manufacturer strings for model population
    static const QString manufacturers[] = {
        QString(),                          // 0 = GPU Output (None)
        QStringLiteral("Novastar"),         // 1
        QStringLiteral("Linsn"),            // 2
        QStringLiteral("Colorlight"),       // 3
        QStringLiteral("Brompton"),         // 4
        QStringLiteral("dbstar"),           // 5
        QStringLiteral("Custom")            // 6
    };

    const int safeIdx = std::clamp(index, 0, 6);
    const auto& mfr = manufacturers[safeIdx];

    if (safeIdx == 0) {
        m_router->ledWallMapper()->setControllerType(display::LEDControllerType::None);
        m_router->ledWallMapper()->setControllerModel(QString());
    }

    populateControllerModels(mfr);
    updateControllerSpecsDisplay();
    updateCapacityBar();
}

void LEDWallPage::onControllerModelChanged(int index) {
    if (!m_router || !m_router->ledWallMapper() || index <= 0) return;

    const QString model = m_modelCombo->currentData().toString();
    if (!model.isEmpty()) {
        m_router->ledWallMapper()->setControllerModel(model);
    }
    updateControllerSpecsDisplay();
    updateCapacityBar();
    runValidation();
}

void LEDWallPage::onValidationWarning(const QString& message) {
    if (m_validationLog) {
        m_validationLog->append(QStringLiteral("⚠ %1").arg(message));
    }
}

void LEDWallPage::onCapacityChanged(double usage) {
    Q_UNUSED(usage);
    updateCapacityBar();
}

void LEDWallPage::populateControllerModels(const QString& manufacturer) {
    if (!m_modelCombo) return;

    m_modelCombo->blockSignals(true);
    m_modelCombo->clear();
    m_modelCombo->addItem(tr("— Select model —"));

    if (!manufacturer.isEmpty() && manufacturer != QStringLiteral("Custom")) {
        const auto controllers = display::LEDControllerDatabase::controllersByManufacturer(manufacturer);
        for (const auto& ctrl : controllers) {
            const QString label = QStringLiteral("%1 — %2 px, %3 ports")
                                      .arg(ctrl.model)
                                      .arg(ctrl.maxTotalPixels)
                                      .arg(ctrl.outputPortCount);
            m_modelCombo->addItem(label, ctrl.model);
        }
    }

    m_modelCombo->blockSignals(false);
}

void LEDWallPage::updateControllerSpecsDisplay() {
    if (!m_specsLabel || !m_router || !m_router->ledWallMapper()) return;

    const auto profile = m_router->ledWallMapper()->controllerProfile();
    if (!profile.has_value()) {
        m_specsLabel->setText(tr("No controller selected"));
        return;
    }

    const auto& p = *profile;

    // Build input types string
    QStringList inputTypes;
    for (const auto& inp : p.inputs) {
        static const char* inputNames[] = {
            "DVI-D", "HDMI 1.4", "HDMI 2.0", "DisplayPort", "SDI 3G",
            "SDI 12G", "HDBaseT", "USB", "Fiber", "Custom"
        };
        const int ti = static_cast<int>(inp.type);
        const char* nm = (ti >= 0 && ti <= 9) ? inputNames[ti] : "?";
        inputTypes.append(QStringLiteral("%1 (%2x%3@%4)")
                              .arg(nm).arg(inp.maxWidth).arg(inp.maxHeight).arg(inp.maxRefreshHz));
    }

    // Features list
    QStringList features;
    if (p.supportsCustomEDID) features.append(tr("Custom EDID"));
    if (p.supportsHDR10)      features.append(tr("HDR10"));
    if (p.supportsHLG)        features.append(tr("HLG"));
    if (p.supports3DLUT)      features.append(tr("3D LUT"));
    if (p.supportsPointByPointCalibration) features.append(tr("P2P Calibration"));
    if (p.supportsHotBackup)  features.append(tr("Hot Backup"));
    if (p.supportsPresetSwitch) features.append(tr("Preset Switch"));

    const QString text = QStringLiteral(
        "<b>%1</b> — %2<br>"
        "<b>Max capacity:</b> %3 px (%4 x %5)<br>"
        "<b>Inputs:</b> %6<br>"
        "<b>Output ports:</b> %7 | <b>Color depth:</b> %8 bit<br>"
        "<b>Features:</b> %9"
    ).arg(p.displayName(), p.description)
     .arg(p.maxTotalPixels).arg(p.maxWidthSingleOutput).arg(p.maxHeightSingleOutput)
     .arg(inputTypes.join(QStringLiteral(", ")))
     .arg(p.outputPortCount)
     .arg(static_cast<int>(p.colorDepth))
     .arg(features.isEmpty() ? tr("Basic") : features.join(QStringLiteral(", ")));

    m_specsLabel->setText(text);
}

void LEDWallPage::updateCapacityBar() {
    if (!m_capacityBar || !m_capacityLabel || !m_router || !m_router->ledWallMapper()) return;

    const auto* mapper = m_router->ledWallMapper();
    const double usage = mapper->capacityUsage();

    if (usage < 0.0) {
        m_capacityBar->setValue(0);
        m_capacityLabel->setText(QStringLiteral("—"));
        return;
    }

    const int barVal = std::clamp(static_cast<int>(usage * 1000), 0, 1000);
    m_capacityBar->setValue(barVal);

    // Color the bar based on usage
    const char* barColor = Theme::AccentGreen;
    if (usage > 1.0) barColor = Theme::AccentRed;
    else if (usage > 0.85) barColor = Theme::AccentYellow;
    m_capacityBar->setStyleSheet(
        QStringLiteral("QProgressBar { background: %1; border: 1px solid %2; border-radius: 3px; }"
                       "QProgressBar::chunk { background: %3; border-radius: 2px; }")
            .arg(Theme::BgDarkest, Theme::BorderDark, barColor));

    const int wallPx = mapper->totalPixelCount();
    const auto profile = mapper->controllerProfile();
    const int maxPx = profile.has_value() ? profile->maxTotalPixels : 0;
    const int percent = std::min(static_cast<int>(usage * 100), 999);

    m_capacityLabel->setText(QStringLiteral("%1 / %2 px (%3%)")
                                 .arg(wallPx).arg(maxPx).arg(percent));
}

void LEDWallPage::runValidation() {
    if (!m_validationLog || !m_router || !m_router->ledWallMapper()) return;

    m_validationLog->clear();
    const auto warnings = m_router->ledWallMapper()->validateLayout();

    if (warnings.isEmpty()) {
        m_validationLog->setPlaceholderText(tr("Validation OK — no warnings"));
    } else {
        for (const auto& w : warnings) {
            m_validationLog->append(QStringLiteral("⚠ %1").arg(w));
        }
    }
}

void LEDWallPage::onSaveConfig() {
    if (!m_router || !m_router->ledWallMapper()) return;

    const QString path = QFileDialog::getSaveFileName(
        this, tr("Save LED Wall Layout"), QString(), tr("JSON (*.json)"));
    if (path.isEmpty()) return;

    m_router->ledWallMapper()->saveToFile(path);
}

void LEDWallPage::onLoadConfig() {
    if (!m_router || !m_router->ledWallMapper()) return;

    const QString path = QFileDialog::getOpenFileName(
        this, tr("Load LED Wall Layout"), QString(), tr("JSON (*.json)"));
    if (path.isEmpty()) return;

    m_router->ledWallMapper()->loadFromFile(path);
}

void LEDWallPage::onResetCalibration() {
    if (!m_router || !m_router->ledWallMapper()) return;
    m_router->ledWallMapper()->resetAllCalibration();
    refreshPanelTable();
}

} // namespace ui
