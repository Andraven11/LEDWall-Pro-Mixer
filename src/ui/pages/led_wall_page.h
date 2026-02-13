#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  LEDWallPage — sidebar page for LED wall configuration.
//
//  Features:
//    • Visual panel layout preview
//    • Add/remove/configure panels
//    • Wall resolution (auto or manual)
//    • Bezel compensation per panel
//    • Color calibration per panel
//    • Preset layouts (3×1, 2×2, 4×1, custom)
//    • LED controller selection
//    • Save/load wall configurations
//    • Test pattern for alignment
// ═══════════════════════════════════════════════════════════════════════════════

#include <QWidget>
#include <QPointer>

class QLabel;
class QSpinBox;
class QComboBox;
class QCheckBox;
class QPushButton;
class QTableWidget;
class QGroupBox;
class QProgressBar;
class QTextEdit;

namespace display {
class LEDWallMapper;
class OutputRouter;
}

namespace ui {

class LEDWallPage : public QWidget {
    Q_OBJECT

public:
    explicit LEDWallPage(QWidget* parent = nullptr);
    ~LEDWallPage() override = default;

    /// Set the output router reference (provides LED wall mapper access).
    void setOutputRouter(display::OutputRouter* router);

    /// Refresh all UI from current mapper state.
    void refreshUI();

signals:
    void configurationChanged();

private slots:
    void onAddPanel();
    void onRemovePanel();
    void onPresetSelected(int index);
    void onWallResolutionChanged();
    void onLEDWallToggled(bool enabled);
    void onControllerTypeChanged(int index);
    void onControllerModelChanged(int index);
    void onSaveConfig();
    void onLoadConfig();
    void onResetCalibration();
    void onValidationWarning(const QString& message);
    void onCapacityChanged(double usage);

private:
    void buildUI();
    void refreshPanelTable();
    void updateWallPreview();
    void populateControllerModels(const QString& manufacturer);
    void updateControllerSpecsDisplay();
    void updateCapacityBar();
    void runValidation();

    display::OutputRouter* m_router = nullptr;

    // ── UI elements ──────────────────────────────────────────────
    QPointer<QCheckBox>    m_enableCheck;
    QPointer<QSpinBox>     m_wallWidthSpin;
    QPointer<QSpinBox>     m_wallHeightSpin;
    QPointer<QComboBox>    m_presetCombo;
    QPointer<QComboBox>    m_controllerCombo;
    QPointer<QComboBox>    m_modelCombo;            ///< Controller model (e.g. MCTRL4K)
    QPointer<QTableWidget> m_panelTable;
    QPointer<QWidget>      m_previewWidget;
    QPointer<QLabel>       m_statusLabel;
    QPointer<QLabel>       m_specsLabel;            ///< Controller specs summary
    QPointer<QProgressBar> m_capacityBar;           ///< Pixel capacity usage
    QPointer<QLabel>       m_capacityLabel;         ///< Capacity text (e.g. "1.2M / 2.3M")
    QPointer<QTextEdit>    m_validationLog;         ///< Validation warnings list
};

} // namespace ui
