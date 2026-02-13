#include "ui/pages/ai_page.h"
#include "ai/ai_processor.h"
#include "ui/theme.h"
#include "core/logger.h"

#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QGroupBox>

namespace ui {

namespace {

QString modelTypeName(ai::AIModelType type) {
    switch (type) {
    case ai::AIModelType::Upscale:           return QStringLiteral("Upscale");
    case ai::AIModelType::Denoise:           return QStringLiteral("Denoise");
    case ai::AIModelType::BackgroundRemoval: return QStringLiteral("Background Removal");
    case ai::AIModelType::FaceEnhance:       return QStringLiteral("Face Enhance");
    case ai::AIModelType::SuperResolution:   return QStringLiteral("Super Resolution");
    case ai::AIModelType::StyleTransfer:     return QStringLiteral("Style Transfer");
    case ai::AIModelType::ColorMatch:        return QStringLiteral("Color Match");
    }
    return QStringLiteral("Unknown");
}

} // anonymous namespace

// ══════════════════════════════════════════════════════════════════════════════
//  AIPage
// ══════════════════════════════════════════════════════════════════════════════

AIPage::AIPage(QWidget* parent)
    : QWidget(parent)
{
    auto* root = new QHBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);
    root->setSpacing(8);

    // ── Left: Backend + Model list ──
    auto* leftPanel = new QWidget;
    auto* leftLayout = new QVBoxLayout(leftPanel);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftLayout->setSpacing(8);
    leftLayout->addWidget(createBackendPanel());
    leftLayout->addWidget(createModelListPanel(), 1);
    root->addWidget(leftPanel, 1);

    // ── Right: Parameters + Performance ──
    auto* rightPanel = new QWidget;
    auto* rightLayout = new QVBoxLayout(rightPanel);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(8);
    rightLayout->addWidget(createParameterPanel());
    rightLayout->addWidget(createPerformancePanel());
    rightLayout->addStretch();
    root->addWidget(rightPanel, 1);

    // ── Stats timer ──
    m_statsTimer = new QTimer(this);
    m_statsTimer->setInterval(500);
    connect(m_statsTimer, &QTimer::timeout, this, &AIPage::updatePerformanceStats);

    applyStyle();
}

AIPage::~AIPage() = default;

void AIPage::setAIProcessor(std::shared_ptr<ai::AIProcessor> processor) {
    m_processor = std::move(processor);

    if (m_processor) {
        refreshModelList();

        // Set backend combo to active backend
        m_backendCombo->setCurrentIndex(static_cast<int>(m_processor->activeBackend()));
        m_backendStatus->setText(
            QStringLiteral("Active: %1").arg(
                ai::AIProcessor::backendName(m_processor->activeBackend())));

        // Restore slider positions from processor
        m_denoiseSlider->setValue(static_cast<int>(m_processor->denoiseStrength() * 100));
        m_sharpenSlider->setValue(static_cast<int>(m_processor->sharpenAmount() * 100));
        m_contrastSlider->setValue(static_cast<int>(m_processor->contrastBoost() * 100));
        m_colorSlider->setValue(static_cast<int>(m_processor->colorEnhance() * 100));

        m_statsTimer->start();
    }
}

// ── Slots ─────────────────────────────────────────────────────────────────────

void AIPage::onBackendChanged(int index) {
    if (!m_processor) return;
    m_processor->setPreferredBackend(static_cast<ai::AIBackend>(index));
    m_backendStatus->setText(
        QStringLiteral("Active: %1").arg(
            ai::AIProcessor::backendName(m_processor->activeBackend())));
}

void AIPage::onModelSelected(int row) {
    if (!m_processor || row < 0) {
        m_modelInfoLabel->clear();
        m_loadBtn->setEnabled(false);
        m_unloadBtn->setEnabled(false);
        m_enableCheck->setEnabled(false);
        return;
    }

    const auto& models = m_processor->models();
    if (row >= static_cast<int>(models.size())) return;

    const auto& model = models[row];
    m_modelInfoLabel->setText(
        QStringLiteral("<b>%1</b><br>"
                       "<i>%2</i><br><br>"
                       "Type: %3<br>"
                       "Backend: %4<br>"
                       "Scale: %5×<br>"
                       "Est. latency: %6 ms")
            .arg(model.name,
                 model.description,
                 modelTypeName(model.type),
                 ai::AIProcessor::backendName(model.backend),
                 QString::number(model.scaleFactor),
                 QString::number(model.estimatedLatencyMs, 'f', 1)));

    m_loadBtn->setEnabled(!model.loaded);
    m_unloadBtn->setEnabled(model.loaded);
    m_enableCheck->setEnabled(model.loaded);
    m_enableCheck->setChecked(model.enabled);
}

void AIPage::onLoadModelClicked() {
    if (!m_processor) return;
    const int row = m_modelList->currentRow();
    if (row < 0) return;

    const auto& models = m_processor->models();
    if (row >= static_cast<int>(models.size())) return;

    m_processor->loadModel(models[row].id);
    refreshModelList();
    m_modelList->setCurrentRow(row);
    onModelSelected(row);
}

void AIPage::onUnloadModelClicked() {
    if (!m_processor) return;
    const int row = m_modelList->currentRow();
    if (row < 0) return;

    const auto& models = m_processor->models();
    if (row >= static_cast<int>(models.size())) return;

    m_processor->unloadModel(models[row].id);
    refreshModelList();
    m_modelList->setCurrentRow(row);
    onModelSelected(row);
}

void AIPage::onEnableModelToggled(bool checked) {
    if (!m_processor) return;
    const int row = m_modelList->currentRow();
    if (row < 0) return;

    const auto& models = m_processor->models();
    if (row >= static_cast<int>(models.size())) return;

    m_processor->enableModel(models[row].id, checked);
    refreshModelList();
}

void AIPage::onDenoiseStrengthChanged(int value) {
    const float v = value / 100.0f;
    m_denoiseVal->setText(QString::number(v, 'f', 2));
    if (m_processor) m_processor->setDenoiseStrength(v);
}

void AIPage::onSharpenAmountChanged(int value) {
    const float v = value / 100.0f;
    m_sharpenVal->setText(QString::number(v, 'f', 2));
    if (m_processor) m_processor->setSharpenAmount(v);
}

void AIPage::onContrastBoostChanged(int value) {
    const float v = value / 100.0f;
    m_contrastVal->setText(QString::number(v, 'f', 2));
    if (m_processor) m_processor->setContrastBoost(v);
}

void AIPage::onColorEnhanceChanged(int value) {
    const float v = value / 100.0f;
    m_colorVal->setText(QString::number(v, 'f', 2));
    if (m_processor) m_processor->setColorEnhance(v);
}

void AIPage::refreshModelList() {
    m_modelList->clear();
    if (!m_processor) return;

    for (const auto& model : m_processor->models()) {
        QString status;
        if (model.enabled)
            status = QStringLiteral("✅");
        else if (model.loaded)
            status = QStringLiteral("⬜");
        else
            status = QStringLiteral("❌");

        auto* item = new QListWidgetItem(
            QStringLiteral("%1  %2").arg(status, model.name));

        // Color based on state
        if (model.enabled) {
            item->setForeground(QColor(Theme::AccentGreen));
        } else if (model.loaded) {
            item->setForeground(QColor(Theme::TextPrimary));
        } else {
            item->setForeground(QColor(Theme::TextMuted));
        }

        m_modelList->addItem(item);
    }
}

void AIPage::updatePerformanceStats() {
    if (!m_processor) return;

    const auto stats = m_processor->performanceStats();
    m_avgLatency->setText(QStringLiteral("%1 ms").arg(stats.averageLatencyMs, 0, 'f', 1));
    m_lastFrame->setText(QStringLiteral("%1 ms").arg(stats.lastFrameTimeMs, 0, 'f', 1));
    m_fpsLabel->setText(QStringLiteral("%1 fps").arg(stats.fps, 0, 'f', 1));
    m_framesLabel->setText(QString::number(stats.framesProcessed));

    // Latency bar (target: < 16.6ms for 60fps)
    const int pct = qMin(100, static_cast<int>(stats.lastFrameTimeMs / 16.6f * 100));
    m_latencyBar->setValue(pct);

    QString stateText;
    switch (stats.state) {
    case ai::AIProcessingState::Idle:        stateText = QStringLiteral("Idle"); break;
    case ai::AIProcessingState::Loading:     stateText = QStringLiteral("Loading…"); break;
    case ai::AIProcessingState::Processing:  stateText = QStringLiteral("Processing"); break;
    case ai::AIProcessingState::Error:       stateText = QStringLiteral("Error"); break;
    }
    m_stateLabel->setText(stateText);
}

// ── Panel Builders ────────────────────────────────────────────────────────────

QWidget* AIPage::createBackendPanel() {
    auto* group = new QGroupBox(tr("AI Backend"));
    auto* layout = new QVBoxLayout(group);

    m_backendCombo = new QComboBox;
    const auto names = ai::AIProcessor::availableBackendNames();
    for (const auto& n : names)
        m_backendCombo->addItem(n);
    connect(m_backendCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &AIPage::onBackendChanged);
    layout->addWidget(m_backendCombo);

    m_backendStatus = new QLabel(tr("Not initialized"));
    m_backendStatus->setStyleSheet(
        QStringLiteral("color: %1; font-size: 11px;").arg(Theme::TextSecondary));
    layout->addWidget(m_backendStatus);

    return group;
}

QWidget* AIPage::createModelListPanel() {
    auto* group = new QGroupBox(tr("AI Models"));
    auto* layout = new QVBoxLayout(group);

    m_modelList = new QListWidget;
    m_modelList->setSelectionMode(QAbstractItemView::SingleSelection);
    connect(m_modelList, &QListWidget::currentRowChanged,
            this, &AIPage::onModelSelected);
    layout->addWidget(m_modelList, 1);

    // Buttons row
    auto* btnLayout = new QHBoxLayout;
    m_loadBtn = new QPushButton(tr("Load"));
    m_unloadBtn = new QPushButton(tr("Unload"));
    m_enableCheck = new QCheckBox(tr("Enabled"));
    m_loadBtn->setEnabled(false);
    m_unloadBtn->setEnabled(false);
    m_enableCheck->setEnabled(false);
    connect(m_loadBtn, &QPushButton::clicked, this, &AIPage::onLoadModelClicked);
    connect(m_unloadBtn, &QPushButton::clicked, this, &AIPage::onUnloadModelClicked);
    connect(m_enableCheck, &QCheckBox::toggled, this, &AIPage::onEnableModelToggled);
    btnLayout->addWidget(m_loadBtn);
    btnLayout->addWidget(m_unloadBtn);
    btnLayout->addWidget(m_enableCheck);
    btnLayout->addStretch();
    layout->addLayout(btnLayout);

    // Info label
    m_modelInfoLabel = new QLabel;
    m_modelInfoLabel->setWordWrap(true);
    m_modelInfoLabel->setStyleSheet(
        QStringLiteral("color: %1; font-size: 11px; padding: 6px;").arg(Theme::TextSecondary));
    layout->addWidget(m_modelInfoLabel);

    return group;
}

QWidget* AIPage::createParameterPanel() {
    auto* group = new QGroupBox(tr("Compute Shader Parameters"));
    auto* layout = new QVBoxLayout(group);

    auto addSliderRow = [&](const QString& label, QSlider*& slider, QLabel*& valLabel,
                            int initial, auto slot) {
        auto* row = new QHBoxLayout;
        row->addWidget(new QLabel(label));
        slider = new QSlider(Qt::Horizontal);
        slider->setRange(0, 100);
        slider->setValue(initial);
        row->addWidget(slider, 1);
        valLabel = new QLabel(QString::number(initial / 100.0, 'f', 2));
        valLabel->setFixedWidth(40);
        row->addWidget(valLabel);
        connect(slider, &QSlider::valueChanged, this, slot);
        layout->addLayout(row);
    };

    addSliderRow(tr("Denoise"),  m_denoiseSlider,  m_denoiseVal,  0,  &AIPage::onDenoiseStrengthChanged);
    addSliderRow(tr("Sharpen"),  m_sharpenSlider,  m_sharpenVal,  0,  &AIPage::onSharpenAmountChanged);
    addSliderRow(tr("Contrast"), m_contrastSlider, m_contrastVal, 0,  &AIPage::onContrastBoostChanged);
    addSliderRow(tr("Color"),    m_colorSlider,    m_colorVal,    0,  &AIPage::onColorEnhanceChanged);

    return group;
}

QWidget* AIPage::createPerformancePanel() {
    auto* group = new QGroupBox(tr("AI Performance"));
    auto* layout = new QVBoxLayout(group);

    auto addInfoRow = [&](const QString& label, QLabel*& valueLabel) {
        auto* row = new QHBoxLayout;
        auto* lbl = new QLabel(label);
        lbl->setStyleSheet(QStringLiteral("color: %1;").arg(Theme::TextSecondary));
        row->addWidget(lbl);
        valueLabel = new QLabel(QStringLiteral("—"));
        valueLabel->setAlignment(Qt::AlignRight);
        row->addWidget(valueLabel);
        layout->addLayout(row);
    };

    addInfoRow(tr("State:"),          m_stateLabel);
    addInfoRow(tr("Avg Latency:"),    m_avgLatency);
    addInfoRow(tr("Last Frame:"),     m_lastFrame);
    addInfoRow(tr("AI FPS:"),         m_fpsLabel);
    addInfoRow(tr("Frames:"),         m_framesLabel);

    m_latencyBar = new QProgressBar;
    m_latencyBar->setRange(0, 100);
    m_latencyBar->setValue(0);
    m_latencyBar->setFormat(tr("Latency budget"));
    m_latencyBar->setFixedHeight(14);
    layout->addWidget(m_latencyBar);

    return group;
}

void AIPage::applyStyle() {
    setStyleSheet(QStringLiteral(
        "QGroupBox { "
        "  background: %1; "
        "  border: 1px solid %2; "
        "  border-radius: 6px; "
        "  margin-top: 12px; "
        "  padding-top: 16px; "
        "  color: %3; "
        "  font-weight: bold; "
        "} "
        "QGroupBox::title { "
        "  subcontrol-origin: margin; "
        "  left: 10px; "
        "  padding: 0 4px; "
        "} "
        "QListWidget { "
        "  background: %4; "
        "  border: 1px solid %2; "
        "  border-radius: 4px; "
        "  color: %3; "
        "} "
        "QListWidget::item { padding: 6px 8px; } "
        "QListWidget::item:selected { "
        "  background: %5; "
        "  color: %6; "
        "} "
        "QPushButton { "
        "  background: %7; "
        "  border: 1px solid %2; "
        "  border-radius: 4px; "
        "  padding: 4px 14px; "
        "  color: %3; "
        "} "
        "QPushButton:hover { background: %8; } "
        "QPushButton:disabled { color: %9; } "
        "QComboBox { "
        "  background: %7; "
        "  border: 1px solid %2; "
        "  border-radius: 4px; "
        "  padding: 4px 8px; "
        "  color: %3; "
        "} "
        "QSlider::groove:horizontal { "
        "  background: %4; "
        "  height: 4px; border-radius: 2px; "
        "} "
        "QSlider::handle:horizontal { "
        "  background: %6; "
        "  width: 14px; height: 14px; "
        "  margin: -5px 0; border-radius: 7px; "
        "} "
        "QProgressBar { "
        "  background: %4; "
        "  border: 1px solid %2; "
        "  border-radius: 3px; "
        "  text-align: center; "
        "  color: %3; font-size: 10px; "
        "} "
        "QProgressBar::chunk { "
        "  background: %6; "
        "  border-radius: 2px; "
        "} "
    ).arg(Theme::BgPanel,       // %1
          Theme::BorderMedium,  // %2
          Theme::TextPrimary,   // %3
          Theme::BgDark,        // %4
          Theme::BgSelected,    // %5
          Theme::AccentBlue,    // %6
          Theme::BgCard,        // %7
          Theme::BgHover,       // %8
          Theme::TextDisabled));// %9
}

} // namespace ui
