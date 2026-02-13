#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  MultiViewPage — UI settings page for the multi-view output.
//
//  Allows the operator to:
//    • Select a layout preset (2×2, 3×3, 4×4, PGM-Large, PVW+PGM, Custom)
//    • Assign each cell to an input source, PVW, or PGM
//    • Configure tally border width/color
//    • Select the output monitor slot for the multi-view
//    • Enable/disable labels and audio meters per cell
//    • Auto-assign all inputs
//    • Toggle multi-view on/off
// ═══════════════════════════════════════════════════════════════════════════════

#include <QWidget>
#include <QPointer>

class QComboBox;
class QSpinBox;
class QCheckBox;
class QLabel;
class QPushButton;
class QGroupBox;
class QTableWidget;

namespace display {
class MultiViewRenderer;
class OutputWindowManager;
}

namespace video {
class InputManager;
}

namespace compositing {
class MixBus;
}

namespace ui {

class MultiViewPage : public QWidget {
    Q_OBJECT

public:
    explicit MultiViewPage(QWidget* parent = nullptr);
    ~MultiViewPage() override = default;

    /// Inject dependencies.
    void setMultiViewRenderer(display::MultiViewRenderer* renderer);
    void setOutputWindowManager(display::OutputWindowManager* owm);
    void setInputManager(video::InputManager* mgr);
    void setMixBus(compositing::MixBus* bus);

private slots:
    void onLayoutChanged(int comboIndex);
    void onOutputSlotChanged(int comboIndex);
    void onAutoAssignClicked();
    void onEnableToggled(bool checked);
    void onTallyBorderChanged(int value);
    void onCellAssignmentChanged(int row, int column);
    void refreshCellTable();

private:
    void buildUI();
    void populateSlotCombos();
    QStringList slotTypeOptions() const;

    display::MultiViewRenderer*   m_renderer = nullptr;
    display::OutputWindowManager* m_outputWindowMgr = nullptr;
    video::InputManager*          m_inputManager = nullptr;
    compositing::MixBus*          m_mixBus = nullptr;

    // Widgets
    QPointer<QCheckBox>    m_enableCheck;
    QPointer<QComboBox>    m_layoutCombo;
    QPointer<QComboBox>    m_outputSlotCombo;
    QPointer<QSpinBox>     m_tallyBorderSpin;
    QPointer<QPushButton>  m_autoAssignBtn;
    QPointer<QTableWidget> m_cellTable;
    QPointer<QLabel>       m_statusLabel;

    bool m_updatingTable = false;  ///< Prevent recursive update
};

} // namespace ui
