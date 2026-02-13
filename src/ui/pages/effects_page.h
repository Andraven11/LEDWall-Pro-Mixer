#pragma once

#include <QWidget>
#include <QComboBox>
#include <QListWidget>
#include <QPushButton>
#include <QStackedWidget>
#include <QScrollArea>
#include <QLabel>
#include <QVBoxLayout>
#include <QSlider>
#include <QCheckBox>
#include <QGroupBox>

#include <memory>
#include <vector>
#include <map>

namespace effects {
class Effect;
class EffectChain;
enum class EffectType : int;
}

namespace compositing {
class Layer;
class Scene;
class MixBus;
}

namespace ui {

// ══════════════════════════════════════════════════════════════════════════════
//  EffectsPage — UI page for managing effects on layers
// ══════════════════════════════════════════════════════════════════════════════

class EffectsPage : public QWidget {
    Q_OBJECT

public:
    explicit EffectsPage(QWidget* parent = nullptr);
    ~EffectsPage() override;

    void setMixBus(compositing::MixBus* mixBus);

public slots:
    void refreshLayers();
    void refreshEffectChain();

private slots:
    void onLayerSelected(int index);
    void onAddEffect();
    void onRemoveEffect();
    void onMoveEffectUp();
    void onMoveEffectDown();
    void onEffectSelected(int row);
    void onEffectEnabledToggled(int row);
    void onParamValueChanged(const QString& paramName, const QVariant& value);
    void onLoadLUT();

private:
    QWidget* createLayerSelectorPanel();
    QWidget* createEffectListPanel();
    QWidget* createParameterPanel();
    void buildParamWidgets(effects::Effect* effect);
    void clearParamWidgets();
    QWidget* createFloatSlider(const QString& name, const QString& display,
                               double value, double minVal, double maxVal, double step,
                               const QString& group);
    QWidget* createBoolCheckbox(const QString& name, const QString& display, bool value);
    QWidget* createColorButton(const QString& name, const QString& display, const QColor& color);
    QWidget* createEnumCombo(const QString& name, const QString& display,
                             int value, const QStringList& labels);
    void applyItemStyle();

    compositing::MixBus*          m_mixBus = nullptr;
    compositing::Layer*           m_selectedLayer = nullptr;
    effects::EffectChain*         m_currentChain = nullptr;
    effects::Effect*              m_selectedEffect = nullptr;

    // Widgets
    QComboBox*                    m_layerCombo = nullptr;
    QListWidget*                  m_effectList = nullptr;
    QPushButton*                  m_addEffectBtn = nullptr;
    QPushButton*                  m_removeEffectBtn = nullptr;
    QPushButton*                  m_moveUpBtn = nullptr;
    QPushButton*                  m_moveDownBtn = nullptr;
    QScrollArea*                  m_paramScrollArea = nullptr;
    QWidget*                      m_paramContainer = nullptr;
    QVBoxLayout*                  m_paramLayout = nullptr;
    QLabel*                       m_noEffectLabel = nullptr;
    QLabel*                       m_effectInfoLabel = nullptr;

    // Track param widgets for cleanup
    std::vector<QWidget*>         m_paramWidgets;
};

} // namespace ui
