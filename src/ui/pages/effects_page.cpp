#include "ui/pages/effects_page.h"
#include "ui/theme.h"
#include "effects/effect.h"
#include "effects/lut_effect.h"
#include "compositing/layer.h"
#include "compositing/scene.h"
#include "compositing/mix_bus.h"
#include "core/logger.h"

#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QGridLayout>
#include <QSplitter>
#include <QMenu>
#include <QColorDialog>
#include <QFileDialog>
#include <QDoubleSpinBox>
#include <QSpinBox>

namespace ui {

EffectsPage::EffectsPage(QWidget* parent)
    : QWidget(parent)
{
    auto* mainLayout = new QHBoxLayout(this);
    mainLayout->setContentsMargins(8, 8, 8, 8);
    mainLayout->setSpacing(8);

    auto* splitter = new QSplitter(Qt::Horizontal, this);
    splitter->setStyleSheet(QStringLiteral(
        "QSplitter::handle { background-color: %1; width: 2px; }")
        .arg(Theme::BorderDark));

    // Left panel: layer selector + effect list
    auto* leftPanel = new QWidget(splitter);
    auto* leftLayout = new QVBoxLayout(leftPanel);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftLayout->setSpacing(8);
    leftLayout->addWidget(createLayerSelectorPanel());
    leftLayout->addWidget(createEffectListPanel(), 1);
    splitter->addWidget(leftPanel);

    // Right panel: parameters
    splitter->addWidget(createParameterPanel());

    splitter->setSizes({300, 500});
    mainLayout->addWidget(splitter);

    applyItemStyle();
}

EffectsPage::~EffectsPage() = default;

void EffectsPage::setMixBus(compositing::MixBus* mixBus) {
    m_mixBus = mixBus;
    refreshLayers();
}

// ── Panel creators ────────────────────────────────────────────────────────────

QWidget* EffectsPage::createLayerSelectorPanel() {
    auto* group = new QGroupBox(tr("Layer"), this);
    group->setStyleSheet(QStringLiteral(
        "QGroupBox { color: %1; border: 1px solid %2; border-radius: 4px; "
        "padding-top: 16px; margin-top: 4px; font-weight: bold; } "
        "QGroupBox::title { subcontrol-origin: margin; left: 8px; }")
        .arg(Theme::TextPrimary, Theme::BorderMedium));

    auto* layout = new QVBoxLayout(group);
    m_layerCombo = new QComboBox(group);
    m_layerCombo->setMinimumHeight(28);
    m_layerCombo->setStyleSheet(QStringLiteral(
        "QComboBox { background: %1; color: %2; border: 1px solid %3; "
        "border-radius: 3px; padding: 4px 8px; } "
        "QComboBox::drop-down { border: none; } "
        "QComboBox QAbstractItemView { background: %4; color: %2; }")
        .arg(Theme::BgCard, Theme::TextPrimary, Theme::BorderMedium, Theme::BgPanel));

    connect(m_layerCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &EffectsPage::onLayerSelected);

    layout->addWidget(m_layerCombo);
    return group;
}

QWidget* EffectsPage::createEffectListPanel() {
    auto* group = new QGroupBox(tr("Effect Chain"), this);
    group->setStyleSheet(QStringLiteral(
        "QGroupBox { color: %1; border: 1px solid %2; border-radius: 4px; "
        "padding-top: 16px; margin-top: 4px; font-weight: bold; } "
        "QGroupBox::title { subcontrol-origin: margin; left: 8px; }")
        .arg(Theme::TextPrimary, Theme::BorderMedium));

    auto* layout = new QVBoxLayout(group);

    // Effect list
    m_effectList = new QListWidget(group);
    m_effectList->setStyleSheet(QStringLiteral(
        "QListWidget { background: %1; color: %2; border: 1px solid %3; border-radius: 3px; } "
        "QListWidget::item { padding: 6px 8px; border-bottom: 1px solid %4; } "
        "QListWidget::item:selected { background: %5; color: %6; } "
        "QListWidget::item:hover { background: %7; }")
        .arg(Theme::BgDark, Theme::TextPrimary, Theme::BorderMedium,
             Theme::BorderDark, Theme::AccentBlue, Theme::TextPrimary, Theme::BgHover));

    connect(m_effectList, &QListWidget::currentRowChanged,
            this, &EffectsPage::onEffectSelected);

    layout->addWidget(m_effectList, 1);

    // Buttons bar
    auto* btnLayout = new QHBoxLayout();
    btnLayout->setSpacing(4);

    auto makeBtn = [this](const QString& text, const QString& tooltip) {
        auto* btn = new QPushButton(text, this);
        btn->setToolTip(tooltip);
        btn->setFixedHeight(28);
        btn->setStyleSheet(QStringLiteral(
            "QPushButton { background: %1; color: %2; border: 1px solid %3; "
            "border-radius: 3px; padding: 2px 10px; font-size: 12px; } "
            "QPushButton:hover { background: %4; } "
            "QPushButton:disabled { color: %5; }")
            .arg(Theme::BgCard, Theme::TextPrimary, Theme::BorderMedium,
                 Theme::BgHover, Theme::TextDisabled));
        return btn;
    };

    m_addEffectBtn    = makeBtn(tr("+ Add"),    tr("Add effect to chain"));
    m_removeEffectBtn = makeBtn(tr("- Remove"), tr("Remove selected effect"));
    m_moveUpBtn       = makeBtn(tr("▲ Up"),     tr("Move effect up"));
    m_moveDownBtn     = makeBtn(tr("▼ Down"),   tr("Move effect down"));

    m_removeEffectBtn->setEnabled(false);
    m_moveUpBtn->setEnabled(false);
    m_moveDownBtn->setEnabled(false);

    connect(m_addEffectBtn,    &QPushButton::clicked, this, &EffectsPage::onAddEffect);
    connect(m_removeEffectBtn, &QPushButton::clicked, this, &EffectsPage::onRemoveEffect);
    connect(m_moveUpBtn,       &QPushButton::clicked, this, &EffectsPage::onMoveEffectUp);
    connect(m_moveDownBtn,     &QPushButton::clicked, this, &EffectsPage::onMoveEffectDown);

    btnLayout->addWidget(m_addEffectBtn);
    btnLayout->addWidget(m_removeEffectBtn);
    btnLayout->addStretch();
    btnLayout->addWidget(m_moveUpBtn);
    btnLayout->addWidget(m_moveDownBtn);

    layout->addLayout(btnLayout);
    return group;
}

QWidget* EffectsPage::createParameterPanel() {
    auto* group = new QGroupBox(tr("Parameters"), this);
    group->setStyleSheet(QStringLiteral(
        "QGroupBox { color: %1; border: 1px solid %2; border-radius: 4px; "
        "padding-top: 16px; margin-top: 4px; font-weight: bold; } "
        "QGroupBox::title { subcontrol-origin: margin; left: 8px; }")
        .arg(Theme::TextPrimary, Theme::BorderMedium));

    auto* layout = new QVBoxLayout(group);

    // Info label
    m_effectInfoLabel = new QLabel(this);
    m_effectInfoLabel->setStyleSheet(QStringLiteral(
        "QLabel { color: %1; font-size: 13px; font-weight: bold; padding: 4px; }")
        .arg(Theme::AccentBlue));
    layout->addWidget(m_effectInfoLabel);

    // Scroll area for parameters
    m_paramScrollArea = new QScrollArea(group);
    m_paramScrollArea->setWidgetResizable(true);
    m_paramScrollArea->setFrameShape(QFrame::NoFrame);
    m_paramScrollArea->setStyleSheet(QStringLiteral(
        "QScrollArea { background: transparent; } "
        "QScrollBar:vertical { background: %1; width: 8px; border-radius: 4px; } "
        "QScrollBar::handle:vertical { background: %2; border-radius: 4px; min-height: 20px; } "
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }")
        .arg(Theme::BgDark, Theme::BgHover));

    m_paramContainer = new QWidget(m_paramScrollArea);
    m_paramLayout = new QVBoxLayout(m_paramContainer);
    m_paramLayout->setContentsMargins(4, 4, 4, 4);
    m_paramLayout->setSpacing(6);

    m_noEffectLabel = new QLabel(tr("Select an effect to edit parameters"), m_paramContainer);
    m_noEffectLabel->setAlignment(Qt::AlignCenter);
    m_noEffectLabel->setStyleSheet(QStringLiteral(
        "QLabel { color: %1; font-size: 12px; padding: 40px; }").arg(Theme::TextMuted));
    m_paramLayout->addWidget(m_noEffectLabel);
    m_paramLayout->addStretch();

    m_paramScrollArea->setWidget(m_paramContainer);
    layout->addWidget(m_paramScrollArea, 1);

    return group;
}

// ── Refresh ───────────────────────────────────────────────────────────────────

void EffectsPage::refreshLayers() {
    m_layerCombo->blockSignals(true);
    m_layerCombo->clear();
    m_layerCombo->addItem(tr("— Select Layer —"));

    if (m_mixBus) {
        // Get layers from program scene
        auto* scene = m_mixBus->programScene();
        if (scene) {
            const auto& layers = scene->layers();
            for (int i = 0; i < static_cast<int>(layers.size()); ++i) {
                const auto* layer = layers[i];
                m_layerCombo->addItem(
                    QStringLiteral("[%1] %2").arg(i + 1).arg(layer->name()),
                    layer->id());
            }
        }
    }

    m_layerCombo->blockSignals(false);
    m_selectedLayer = nullptr;
    m_currentChain = nullptr;
    refreshEffectChain();
}

void EffectsPage::refreshEffectChain() {
    m_effectList->clear();
    m_selectedEffect = nullptr;
    clearParamWidgets();

    if (!m_currentChain) {
        m_addEffectBtn->setEnabled(false);
        return;
    }

    m_addEffectBtn->setEnabled(true);

    for (int i = 0; i < m_currentChain->effectCount(); ++i) {
        auto* effect = m_currentChain->effectAt(i);
        auto* item = new QListWidgetItem(m_effectList);

        const QString label = QStringLiteral("%1%2")
            .arg(effect->isEnabled() ? "● " : "○ ")
            .arg(effect->name());
        item->setText(label);
        item->setData(Qt::UserRole, effect->id());

        if (!effect->isEnabled()) {
            item->setForeground(QColor(Theme::TextMuted));
        }
    }

    m_removeEffectBtn->setEnabled(false);
    m_moveUpBtn->setEnabled(false);
    m_moveDownBtn->setEnabled(false);
}

// ── Slots ─────────────────────────────────────────────────────────────────────

void EffectsPage::onLayerSelected(int index) {
    m_selectedLayer = nullptr;
    m_currentChain = nullptr;

    if (index <= 0 || !m_mixBus) {
        refreshEffectChain();
        return;
    }

    auto* scene = m_mixBus->programScene();
    if (!scene) return;

    const auto& layers = scene->layers();
    const int layerIdx = index - 1;
    if (layerIdx < 0 || layerIdx >= static_cast<int>(layers.size())) return;

    m_selectedLayer = layers[layerIdx];
    m_currentChain = m_selectedLayer->effectChain();
    refreshEffectChain();
}

void EffectsPage::onAddEffect() {
    if (!m_currentChain || !m_selectedLayer) return;

    auto* menu = new QMenu(this);
    menu->setStyleSheet(QStringLiteral(
        "QMenu { background: %1; color: %2; border: 1px solid %3; } "
        "QMenu::item { padding: 6px 20px; } "
        "QMenu::item:selected { background: %4; } "
        "QMenu::separator { height: 1px; background: %3; margin: 4px 8px; }")
        .arg(Theme::BgPanel, Theme::TextPrimary, Theme::BorderMedium, Theme::BgHover));

    const auto types = effects::EffectFactory::availableEffects();
    QString lastCategory;

    for (auto type : types) {
        const QString category = effects::EffectFactory::effectCategory(type);
        if (category != lastCategory) {
            if (!lastCategory.isEmpty()) menu->addSeparator();
            lastCategory = category;
        }

        const QString name = effects::EffectFactory::effectDisplayName(type);
        auto* action = menu->addAction(name);
        connect(action, &QAction::triggered, this, [this, type]() {
            auto effect = effects::EffectFactory::create(type);
            if (effect && m_currentChain) {
                connect(effect.get(), &effects::Effect::effectChanged,
                        this, &EffectsPage::refreshEffectChain);
                m_currentChain->addEffect(std::move(effect));
                refreshEffectChain();
                // Select the newly added effect
                m_effectList->setCurrentRow(m_effectList->count() - 1);
            }
        });
    }

    menu->exec(m_addEffectBtn->mapToGlobal(QPoint(0, m_addEffectBtn->height())));
    menu->deleteLater();
}

void EffectsPage::onRemoveEffect() {
    if (!m_currentChain) return;
    const int row = m_effectList->currentRow();
    if (row < 0) return;

    m_currentChain->removeEffect(row);
    refreshEffectChain();
}

void EffectsPage::onMoveEffectUp() {
    if (!m_currentChain) return;
    const int row = m_effectList->currentRow();
    if (row <= 0) return;

    m_currentChain->moveEffect(row, row - 1);
    refreshEffectChain();
    m_effectList->setCurrentRow(row - 1);
}

void EffectsPage::onMoveEffectDown() {
    if (!m_currentChain) return;
    const int row = m_effectList->currentRow();
    if (row < 0 || row >= m_effectList->count() - 1) return;

    m_currentChain->moveEffect(row, row + 1);
    refreshEffectChain();
    m_effectList->setCurrentRow(row + 1);
}

void EffectsPage::onEffectSelected(int row) {
    m_selectedEffect = nullptr;
    clearParamWidgets();

    const bool hasSelection = (row >= 0 && m_currentChain && row < m_currentChain->effectCount());
    m_removeEffectBtn->setEnabled(hasSelection);
    m_moveUpBtn->setEnabled(hasSelection && row > 0);
    m_moveDownBtn->setEnabled(hasSelection && m_currentChain &&
                              row < m_currentChain->effectCount() - 1);

    if (!hasSelection) return;

    m_selectedEffect = m_currentChain->effectAt(row);
    buildParamWidgets(m_selectedEffect);
}

void EffectsPage::onEffectEnabledToggled(int row) {
    if (!m_currentChain || row < 0 || row >= m_currentChain->effectCount()) return;
    auto* effect = m_currentChain->effectAt(row);
    effect->setEnabled(!effect->isEnabled());
    refreshEffectChain();
}

void EffectsPage::onParamValueChanged(const QString& paramName, const QVariant& value) {
    if (!m_selectedEffect) return;
    m_selectedEffect->setParam(paramName, value);
}

void EffectsPage::onLoadLUT() {
    if (!m_selectedEffect || m_selectedEffect->type() != effects::EffectType::LUT)
        return;

    auto* lutEffect = dynamic_cast<effects::LUTEffect*>(m_selectedEffect);
    if (!lutEffect) return;

    const QString file = QFileDialog::getOpenFileName(
        this, tr("Load LUT File"), {},
        tr("LUT Files (*.cube *.3dl);;All Files (*)"));

    if (!file.isEmpty()) {
        if (lutEffect->loadLUT(file)) {
            core::Logger::info(QStringLiteral("Loaded LUT: %1").arg(file));
            // Refresh param display
            buildParamWidgets(m_selectedEffect);
        }
    }
}

// ── Parameter widget builders ─────────────────────────────────────────────────

void EffectsPage::buildParamWidgets(effects::Effect* effect) {
    clearParamWidgets();

    if (!effect) {
        m_noEffectLabel->show();
        m_effectInfoLabel->clear();
        return;
    }

    m_noEffectLabel->hide();
    m_effectInfoLabel->setText(QStringLiteral("%1  —  %2")
        .arg(effect->name(), effects::effectTypeName(effect->type())));

    // Enable/disable toggle
    auto* enableCheck = new QCheckBox(tr("Enabled"), m_paramContainer);
    enableCheck->setChecked(effect->isEnabled());
    enableCheck->setStyleSheet(QStringLiteral(
        "QCheckBox { color: %1; font-size: 12px; spacing: 6px; }")
        .arg(Theme::TextPrimary));
    connect(enableCheck, &QCheckBox::toggled, this, [this, effect](bool checked) {
        effect->setEnabled(checked);
        refreshEffectChain();
    });
    m_paramLayout->addWidget(enableCheck);
    m_paramWidgets.push_back(enableCheck);

    // Reset button
    auto* resetBtn = new QPushButton(tr("Reset to Defaults"), m_paramContainer);
    resetBtn->setFixedHeight(24);
    resetBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background: %1; color: %2; border: 1px solid %3; "
        "border-radius: 3px; font-size: 11px; padding: 2px 8px; } "
        "QPushButton:hover { background: %4; }")
        .arg(Theme::BgCard, Theme::TextSecondary, Theme::BorderMedium, Theme::BgHover));
    connect(resetBtn, &QPushButton::clicked, this, [this, effect]() {
        effect->resetParams();
        buildParamWidgets(effect);
    });
    m_paramLayout->addWidget(resetBtn);
    m_paramWidgets.push_back(resetBtn);

    // LUT-specific: load button
    if (effect->type() == effects::EffectType::LUT) {
        auto* lutEffect = dynamic_cast<effects::LUTEffect*>(effect);
        if (lutEffect) {
            auto* loadLUTBtn = new QPushButton(tr("📂 Load LUT File..."), m_paramContainer);
            loadLUTBtn->setFixedHeight(32);
            loadLUTBtn->setStyleSheet(QStringLiteral(
                "QPushButton { background: %1; color: %2; border: 1px solid %3; "
                "border-radius: 4px; font-size: 12px; } "
                "QPushButton:hover { background: %4; }")
                .arg(Theme::BgCard, Theme::AccentBlue, Theme::AccentBlue, Theme::BgHover));
            connect(loadLUTBtn, &QPushButton::clicked, this, &EffectsPage::onLoadLUT);
            m_paramLayout->addWidget(loadLUTBtn);
            m_paramWidgets.push_back(loadLUTBtn);

            if (lutEffect->hasLUT()) {
                auto* lutInfo = new QLabel(
                    QStringLiteral("Loaded: %1 (%2³)")
                        .arg(QFileInfo(lutEffect->lutFilePath()).fileName())
                        .arg(lutEffect->lutData().size),
                    m_paramContainer);
                lutInfo->setStyleSheet(QStringLiteral(
                    "QLabel { color: %1; font-size: 11px; }").arg(Theme::AccentGreen));
                m_paramLayout->addWidget(lutInfo);
                m_paramWidgets.push_back(lutInfo);
            }
        }
    }

    // Separator
    auto* sep = new QFrame(m_paramContainer);
    sep->setFrameShape(QFrame::HLine);
    sep->setStyleSheet(QStringLiteral("QFrame { color: %1; }").arg(Theme::BorderMedium));
    m_paramLayout->addWidget(sep);
    m_paramWidgets.push_back(sep);

    // Build widgets per parameter
    QString currentGroup;
    const auto& params = effect->parameters();

    for (const auto& param : params) {
        // Group header
        if (!param.group.isEmpty() && param.group != currentGroup) {
            currentGroup = param.group;
            auto* groupLabel = new QLabel(param.group, m_paramContainer);
            groupLabel->setStyleSheet(QStringLiteral(
                "QLabel { color: %1; font-size: 11px; font-weight: bold; "
                "padding: 8px 0 2px 0; }").arg(Theme::AccentBlue));
            m_paramLayout->addWidget(groupLabel);
            m_paramWidgets.push_back(groupLabel);
        }

        QWidget* widget = nullptr;
        switch (param.type) {
        case effects::ParamType::Float:
            widget = createFloatSlider(param.name, param.displayName,
                                       param.value.toDouble(),
                                       param.minVal, param.maxVal, param.step,
                                       param.group);
            break;
        case effects::ParamType::Int:
            widget = createFloatSlider(param.name, param.displayName,
                                       param.value.toDouble(),
                                       param.minVal, param.maxVal, 1.0,
                                       param.group);
            break;
        case effects::ParamType::Bool:
            widget = createBoolCheckbox(param.name, param.displayName,
                                        param.value.toBool());
            break;
        case effects::ParamType::Color:
            widget = createColorButton(param.name, param.displayName,
                                       param.value.value<QColor>());
            break;
        case effects::ParamType::Enum:
            widget = createEnumCombo(param.name, param.displayName,
                                     param.value.toInt(), param.enumLabels);
            break;
        default:
            break;
        }
        if (widget) {
            m_paramLayout->addWidget(widget);
            m_paramWidgets.push_back(widget);
        }
    }

    m_paramLayout->addStretch();
}

void EffectsPage::clearParamWidgets() {
    for (auto* w : m_paramWidgets) {
        m_paramLayout->removeWidget(w);
        w->deleteLater();
    }
    m_paramWidgets.clear();

    if (m_noEffectLabel) {
        m_noEffectLabel->show();
    }
    if (m_effectInfoLabel) {
        m_effectInfoLabel->clear();
    }
}

QWidget* EffectsPage::createFloatSlider(const QString& name, const QString& display,
                                         double value, double minVal, double maxVal,
                                         double step, const QString& /*group*/) {
    auto* container = new QWidget(m_paramContainer);
    auto* layout = new QHBoxLayout(container);
    layout->setContentsMargins(0, 2, 0, 2);
    layout->setSpacing(8);

    auto* label = new QLabel(display, container);
    label->setFixedWidth(120);
    label->setStyleSheet(QStringLiteral(
        "QLabel { color: %1; font-size: 11px; }").arg(Theme::TextSecondary));
    layout->addWidget(label);

    auto* spinBox = new QDoubleSpinBox(container);
    spinBox->setRange(minVal, maxVal);
    spinBox->setSingleStep(step);
    spinBox->setValue(value);
    spinBox->setDecimals(step < 1.0 ? 2 : 0);
    spinBox->setFixedWidth(70);
    spinBox->setStyleSheet(QStringLiteral(
        "QDoubleSpinBox { background: %1; color: %2; border: 1px solid %3; "
        "border-radius: 2px; padding: 1px 4px; } "
        "QDoubleSpinBox::up-button, QDoubleSpinBox::down-button { width: 12px; }")
        .arg(Theme::BgCard, Theme::TextPrimary, Theme::BorderMedium));

    auto* slider = new QSlider(Qt::Horizontal, container);
    const int sliderRange = 1000;
    slider->setRange(0, sliderRange);
    const int sliderVal = static_cast<int>((value - minVal) / (maxVal - minVal) * sliderRange);
    slider->setValue(sliderVal);
    slider->setStyleSheet(QStringLiteral(
        "QSlider::groove:horizontal { background: %1; height: 4px; border-radius: 2px; } "
        "QSlider::handle:horizontal { background: %2; width: 12px; height: 12px; "
        "margin: -4px 0; border-radius: 6px; } "
        "QSlider::sub-page:horizontal { background: %3; border-radius: 2px; }")
        .arg(Theme::BgDark, Theme::AccentBlue, Theme::AccentBlue));

    layout->addWidget(slider, 1);
    layout->addWidget(spinBox);

    // Slider → spinbox → param
    connect(slider, &QSlider::valueChanged, container, [=](int v) {
        const double realVal = minVal + (maxVal - minVal) * v / static_cast<double>(sliderRange);
        spinBox->blockSignals(true);
        spinBox->setValue(realVal);
        spinBox->blockSignals(false);
        onParamValueChanged(name, realVal);
    });

    // Spinbox → slider → param
    connect(spinBox, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            container, [=](double v) {
        const int sv = static_cast<int>((v - minVal) / (maxVal - minVal) * sliderRange);
        slider->blockSignals(true);
        slider->setValue(sv);
        slider->blockSignals(false);
        onParamValueChanged(name, v);
    });

    return container;
}

QWidget* EffectsPage::createBoolCheckbox(const QString& name, const QString& display,
                                          bool value) {
    auto* check = new QCheckBox(display, m_paramContainer);
    check->setChecked(value);
    check->setStyleSheet(QStringLiteral(
        "QCheckBox { color: %1; font-size: 11px; spacing: 6px; padding: 2px 0; }")
        .arg(Theme::TextSecondary));

    connect(check, &QCheckBox::toggled, this, [this, name](bool checked) {
        onParamValueChanged(name, checked);
    });

    return check;
}

QWidget* EffectsPage::createColorButton(const QString& name, const QString& display,
                                         const QColor& color) {
    auto* container = new QWidget(m_paramContainer);
    auto* layout = new QHBoxLayout(container);
    layout->setContentsMargins(0, 2, 0, 2);
    layout->setSpacing(8);

    auto* label = new QLabel(display, container);
    label->setFixedWidth(120);
    label->setStyleSheet(QStringLiteral(
        "QLabel { color: %1; font-size: 11px; }").arg(Theme::TextSecondary));
    layout->addWidget(label);

    auto* btn = new QPushButton(container);
    btn->setFixedSize(60, 24);
    btn->setStyleSheet(QStringLiteral(
        "QPushButton { background: %1; border: 1px solid %2; border-radius: 3px; }")
        .arg(color.name(), Theme::BorderMedium));

    connect(btn, &QPushButton::clicked, this, [this, name, btn]() {
        if (!m_selectedEffect) return;
        const QColor currentColor = m_selectedEffect->getParam(name).value<QColor>();
        const QColor newColor = QColorDialog::getColor(currentColor, this, tr("Select Color"));
        if (newColor.isValid()) {
            btn->setStyleSheet(QStringLiteral(
                "QPushButton { background: %1; border: 1px solid %2; border-radius: 3px; }")
                .arg(newColor.name(), Theme::BorderMedium));
            onParamValueChanged(name, newColor);
        }
    });

    layout->addWidget(btn);
    layout->addStretch();

    return container;
}

QWidget* EffectsPage::createEnumCombo(const QString& name, const QString& display,
                                       int value, const QStringList& labels) {
    auto* container = new QWidget(m_paramContainer);
    auto* layout = new QHBoxLayout(container);
    layout->setContentsMargins(0, 2, 0, 2);
    layout->setSpacing(8);

    auto* label = new QLabel(display, container);
    label->setFixedWidth(120);
    label->setStyleSheet(QStringLiteral(
        "QLabel { color: %1; font-size: 11px; }").arg(Theme::TextSecondary));
    layout->addWidget(label);

    auto* combo = new QComboBox(container);
    for (const auto& l : labels)
        combo->addItem(l);
    combo->setCurrentIndex(value);
    combo->setStyleSheet(QStringLiteral(
        "QComboBox { background: %1; color: %2; border: 1px solid %3; "
        "border-radius: 3px; padding: 2px 8px; } "
        "QComboBox::drop-down { border: none; } "
        "QComboBox QAbstractItemView { background: %4; color: %2; }")
        .arg(Theme::BgCard, Theme::TextPrimary, Theme::BorderMedium, Theme::BgPanel));

    connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this, name](int idx) {
        onParamValueChanged(name, idx);
    });

    layout->addWidget(combo, 1);
    return container;
}

void EffectsPage::applyItemStyle() {
    setStyleSheet(QStringLiteral(
        "EffectsPage { background-color: %1; }").arg(Theme::BgDark));
}

} // namespace ui
