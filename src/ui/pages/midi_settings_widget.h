#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  MIDISettingsWidget — MIDI controller configuration page
//
//  Allows the user to:
//   • Select and open/close MIDI input/output ports
//   • View and edit MIDI mappings (event → action)
//   • Use MIDI Learn to assign controls
//   • Load/save profiles (generic, Akai APC40, APC Mini)
//   • Monitor incoming MIDI messages in real time
// ═══════════════════════════════════════════════════════════════════════════════

#include <QWidget>
#include <QPointer>

class QLabel;
class QComboBox;
class QPushButton;
class QTableWidget;
class QGroupBox;
class QTextEdit;

namespace core {
class MIDIManager;
class MIDIMapping;
class MIDILedFeedback;
struct MIDIMessage;
}

namespace ui {

class MIDISettingsWidget : public QWidget {
    Q_OBJECT

public:
    explicit MIDISettingsWidget(QWidget* parent = nullptr);
    ~MIDISettingsWidget() override = default;

    /// Wire to the MIDI subsystem.
    void setMIDIManager(core::MIDIManager* mgr);
    void setMIDIMapping(core::MIDIMapping* mapping);
    void setMIDILedFeedback(core::MIDILedFeedback* feedback);

private slots:
    void onOpenInputClicked();
    void onCloseInputClicked();
    void onOpenOutputClicked();
    void onCloseOutputClicked();
    void onRefreshPortsClicked();

    void onProfileChanged(int index);
    void onLearnClicked();
    void onClearMappingsClicked();
    void onSaveMappingsClicked();

    void onPortsChanged();
    void onMappingsChanged();
    void onMIDIMessage(const core::MIDIMessage& msg);
    void onLearnCompleted(const QString& action, const QString& desc);
    void onLearnCancelled();
    void onDeleteMappingClicked();

private:
    void buildUI();
    void populatePortCombos();
    void refreshMappingTable();

    core::MIDIManager*     m_midiManager    = nullptr;
    core::MIDIMapping*     m_midiMapping    = nullptr;
    core::MIDILedFeedback* m_ledFeedback    = nullptr;

    // Port section
    QPointer<QComboBox>    m_inputPortCombo;
    QPointer<QComboBox>    m_outputPortCombo;
    QPointer<QPushButton>  m_openInputBtn;
    QPointer<QPushButton>  m_closeInputBtn;
    QPointer<QPushButton>  m_openOutputBtn;
    QPointer<QPushButton>  m_closeOutputBtn;
    QPointer<QPushButton>  m_refreshPortsBtn;
    QPointer<QLabel>       m_portStatusLabel;

    // Mapping section
    QPointer<QComboBox>    m_profileCombo;
    QPointer<QTableWidget> m_mappingTable;
    QPointer<QPushButton>  m_learnBtn;
    QPointer<QPushButton>  m_deleteMappingBtn;
    QPointer<QPushButton>  m_clearMappingsBtn;
    QPointer<QPushButton>  m_saveMappingsBtn;

    // Monitor
    QPointer<QTextEdit>    m_midiMonitor;
    int                    m_monitorLineCount = 0;
    static constexpr int   kMaxMonitorLines   = 200;
};

} // namespace ui
