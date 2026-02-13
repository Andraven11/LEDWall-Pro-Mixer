#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  NDISettingsWidget — NDI configuration and status page
//
//  Shows NDI availability, discovered sources, and NDI output controls.
//  Lives in the sidebar as a settings sub-page.
// ═══════════════════════════════════════════════════════════════════════════════

#include <QWidget>
#include <QPointer>

class QLabel;
class QTableWidget;
class QPushButton;
class QCheckBox;

namespace video {
class NDIManager;
class InputManager;
class NDISender;
}

namespace ui {

class NDISettingsWidget : public QWidget {
    Q_OBJECT

public:
    explicit NDISettingsWidget(QWidget* parent = nullptr);
    ~NDISettingsWidget() override = default;

    /// Wire to the NDI subsystem
    void setNDIManager(video::NDIManager* mgr);
    void setInputManager(video::InputManager* inputMgr);
    void setNDIOutput(video::NDISender* output);

signals:
    /// Request to add an NDI source to InputManager
    void addNDISourceRequested(const QString& name, const QString& url);
    /// Request to toggle NDI output on/off
    void toggleNDIOutputRequested(bool enable);

public slots:
    void refreshSourceList();
    void updateStatus();

private slots:
    void onAddSourceClicked();
    void onToggleOutput(bool checked);
    void onDiscoveryUpdated();

private:
    void buildUI();

    video::NDIManager*  m_ndiManager  = nullptr;
    video::InputManager* m_inputManager = nullptr;
    video::NDISender*  m_ndiOutput   = nullptr;

    QPointer<QLabel>        m_statusLabel;
    QPointer<QLabel>        m_versionLabel;
    QPointer<QTableWidget>  m_sourceTable;
    QPointer<QPushButton>   m_addSourceBtn;
    QPointer<QPushButton>   m_refreshBtn;
    QPointer<QCheckBox>     m_enableOutputCheck;
    QPointer<QLabel>        m_outputStatusLabel;
};

} // namespace ui
