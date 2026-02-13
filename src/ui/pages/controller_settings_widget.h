#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  ControllerSettingsWidget — HID controller configuration page
//
//  Allows the user to:
//   • View connected HID controllers (Stream Deck, X-Keys, ShuttlePRO)
//   • Configure button-to-action mappings per device
//   • Test LED feedback and LCD button rendering
//   • Load/save controller mapping profiles
//   • Monitor incoming HID events in real time
// ═══════════════════════════════════════════════════════════════════════════════

#include <QWidget>
#include <QPointer>

class QLabel;
class QComboBox;
class QPushButton;
class QTableWidget;
class QGroupBox;
class QTextEdit;
class QSpinBox;

namespace core {
class HIDControllerManager;
struct HIDDeviceInfo;
struct HIDControlEvent;
}

namespace ui {

class ControllerSettingsWidget : public QWidget {
    Q_OBJECT

public:
    explicit ControllerSettingsWidget(QWidget* parent = nullptr);
    ~ControllerSettingsWidget() override = default;

    /// Wire to the HID controller subsystem.
    void setHIDControllerManager(core::HIDControllerManager* mgr);

private slots:
    void onDevicesChanged();
    void onDeviceSelected(int index);
    void onControlEvent(const core::HIDControlEvent& event);
    void onAssignActionClicked();
    void onClearMappingClicked();
    void onClearAllMappingsClicked();
    void onLoadProfileClicked();
    void onSaveProfileClicked();
    void onBrightnessChanged(int value);
    void onTestLEDClicked();

private:
    void buildUI();
    void populateDeviceCombo();
    void refreshMappingTable();
    void appendMonitorLine(const QString& text);
    QString eventDescription(const core::HIDControlEvent& event) const;

    core::HIDControllerManager* m_hidManager = nullptr;

    // Device section
    QPointer<QComboBox>    m_deviceCombo;
    QPointer<QLabel>       m_deviceInfoLabel;
    QPointer<QLabel>       m_statusLabel;

    // Stream Deck controls
    QPointer<QGroupBox>    m_streamDeckGroup;
    QPointer<QSpinBox>     m_brightnessSpinBox;

    // Mapping section
    QPointer<QTableWidget> m_mappingTable;
    QPointer<QComboBox>    m_actionCombo;
    QPointer<QPushButton>  m_assignBtn;
    QPointer<QPushButton>  m_clearMappingBtn;
    QPointer<QPushButton>  m_clearAllBtn;
    QPointer<QPushButton>  m_loadProfileBtn;
    QPointer<QPushButton>  m_saveProfileBtn;

    // LED test
    QPointer<QPushButton>  m_testLEDBtn;

    // Monitor
    QPointer<QTextEdit>    m_eventMonitor;
    int                    m_monitorLineCount = 0;
    static constexpr int   kMaxMonitorLines   = 200;
};

} // namespace ui
