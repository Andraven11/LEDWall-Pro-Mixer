#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  MacroPage — UI page for creating, editing, and managing macros.
//
//  Features:
//    • Macro list with add/remove/rename/duplicate
//    • Step editor — table with type, action, delay, comment per row
//    • Add step from available actions combo + custom text
//    • Drag-reorder steps
//    • Hotkey assignment
//    • Run / stop macro buttons with live step highlight
//    • Import / export macros to JSON file
//    • Enable/disable individual macros
// ═══════════════════════════════════════════════════════════════════════════════

#include <QWidget>
#include <QPointer>

class QListWidget;
class QTableWidget;
class QPushButton;
class QComboBox;
class QLineEdit;
class QLabel;
class QGroupBox;
class QKeySequenceEdit;

namespace core {
class MacroEngine;
}

namespace ui {

class MacroPage : public QWidget {
    Q_OBJECT

public:
    explicit MacroPage(QWidget* parent = nullptr);
    ~MacroPage() override = default;

    void setMacroEngine(core::MacroEngine* engine);

private slots:
    void onAddMacro();
    void onRemoveMacro();
    void onDuplicateMacro();
    void onMacroSelectionChanged();
    void onMacroRenamed(const QString& newName);

    void onAddStep();
    void onRemoveStep();
    void onMoveStepUp();
    void onMoveStepDown();
    void onStepChanged(int row, int column);

    void onRunMacro();
    void onStopMacro();

    void onHotkeyChanged(const QKeySequence& seq);

    void onImportMacros();
    void onExportMacros();

    // Engine callbacks
    void onMacroStarted(const QString& macroId);
    void onMacroStepExecuting(const QString& macroId, int stepIndex);
    void onMacroCompleted(const QString& macroId);
    void onMacroAborted(const QString& macroId);

private:
    void buildUI();
    void refreshMacroList();
    void refreshStepTable();
    QString selectedMacroId() const;

    core::MacroEngine* m_engine = nullptr;

    // Macro list
    QPointer<QListWidget>  m_macroList;
    QPointer<QPushButton>  m_addMacroBtn;
    QPointer<QPushButton>  m_removeMacroBtn;
    QPointer<QPushButton>  m_duplicateBtn;

    // Step editor
    QPointer<QTableWidget> m_stepTable;
    QPointer<QComboBox>    m_actionCombo;
    QPointer<QLineEdit>    m_actionEdit;
    QPointer<QPushButton>  m_addStepBtn;
    QPointer<QPushButton>  m_removeStepBtn;
    QPointer<QPushButton>  m_moveUpBtn;
    QPointer<QPushButton>  m_moveDownBtn;

    // Execution
    QPointer<QPushButton>  m_runBtn;
    QPointer<QPushButton>  m_stopBtn;
    QPointer<QLabel>       m_statusLabel;

    // Hotkey
    QPointer<QKeySequenceEdit> m_hotkeyEdit;

    // Import/Export
    QPointer<QPushButton>  m_importBtn;
    QPointer<QPushButton>  m_exportBtn;

    bool m_updatingTable = false;
};

} // namespace ui
