#pragma once

#include <QWidget>
#include <QComboBox>
#include <QListWidget>
#include <QPushButton>
#include <QScrollArea>
#include <QLabel>
#include <QVBoxLayout>
#include <QSlider>
#include <QCheckBox>
#include <QGroupBox>
#include <QTimer>
#include <QProgressBar>

#include <memory>

namespace ai {
class AIProcessor;
}

namespace ui {

// ══════════════════════════════════════════════════════════════════════════════
//  AIPage — UI page for AI processing management
// ══════════════════════════════════════════════════════════════════════════════

class AIPage : public QWidget {
    Q_OBJECT

public:
    explicit AIPage(QWidget* parent = nullptr);
    ~AIPage() override;

    void setAIProcessor(std::shared_ptr<ai::AIProcessor> processor);

private slots:
    void onBackendChanged(int index);
    void onModelSelected(int row);
    void onLoadModelClicked();
    void onUnloadModelClicked();
    void onEnableModelToggled(bool checked);
    void onDenoiseStrengthChanged(int value);
    void onSharpenAmountChanged(int value);
    void onContrastBoostChanged(int value);
    void onColorEnhanceChanged(int value);
    void refreshModelList();
    void updatePerformanceStats();

private:
    QWidget* createBackendPanel();
    QWidget* createModelListPanel();
    QWidget* createParameterPanel();
    QWidget* createPerformancePanel();
    void     applyStyle();

    std::shared_ptr<ai::AIProcessor> m_processor;

    // Backend
    QComboBox*      m_backendCombo   = nullptr;
    QLabel*         m_backendStatus  = nullptr;

    // Model list
    QListWidget*    m_modelList      = nullptr;
    QPushButton*    m_loadBtn        = nullptr;
    QPushButton*    m_unloadBtn      = nullptr;
    QCheckBox*      m_enableCheck    = nullptr;
    QLabel*         m_modelInfoLabel = nullptr;

    // Parameters
    QSlider*        m_denoiseSlider  = nullptr;
    QSlider*        m_sharpenSlider  = nullptr;
    QSlider*        m_contrastSlider = nullptr;
    QSlider*        m_colorSlider    = nullptr;
    QLabel*         m_denoiseVal     = nullptr;
    QLabel*         m_sharpenVal     = nullptr;
    QLabel*         m_contrastVal    = nullptr;
    QLabel*         m_colorVal       = nullptr;

    // Performance
    QLabel*         m_avgLatency     = nullptr;
    QLabel*         m_lastFrame      = nullptr;
    QLabel*         m_fpsLabel       = nullptr;
    QLabel*         m_framesLabel    = nullptr;
    QLabel*         m_stateLabel     = nullptr;
    QProgressBar*   m_latencyBar     = nullptr;

    QTimer*         m_statsTimer     = nullptr;
};

} // namespace ui
