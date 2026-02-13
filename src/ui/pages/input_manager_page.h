#pragma once

#include <QWidget>
#include <QPointer>
#include <QColor>

class QLabel;
class QTableWidget;
class QPushButton;
class QComboBox;

namespace video {
class InputManager;
class InputSource;
struct CaptureDeviceInfo;
struct CodecReport;
}

namespace ui {

/**
 * @brief Input management page — detailed table of all loaded inputs
 *        with codec management and capture device support.
 *
 * Features:
 * - Table of all active input sources (file + capture)
 * - "Add File" button for video files
 * - "Add Capture" button for USB/PCIe capture cards
 * - "Refresh Codecs" button for re-scanning FFmpeg codecs
 * - Codec status bar (total decoders, HW accel, FFmpeg version)
 * - Per-source actions: play/stop, remove, properties
 * - Real-time metrics display (fps, latency, dropped frames)
 */
class InputManagerPage : public QWidget {
    Q_OBJECT

public:
    explicit InputManagerPage(QWidget* parent = nullptr);
    ~InputManagerPage() override = default;

    /// Wire to the InputManager for real data
    void setInputManager(video::InputManager* mgr);

signals:
    void addFileRequested();
    void addCaptureRequested(const QString& deviceName);
    void addColorRequested(const QColor& color);
    void addTestPatternRequested(int pattern);
    void removeInputRequested(const QString& id);
    void sourceSelectedForPreview(const QString& id);
    void sourceSelectedForProgram(const QString& id);

public slots:
    void refreshTable();
    void updateCodecStatus();

private slots:
    void onAddFile();
    void onAddCapture();
    void onAddColor();
    void onAddTestPattern();
    void onUpdateCodecs();
    void onRemoveSelected();
    void onSourceAdded(const QString& id, const QString& name);
    void onSourceRemoved(const QString& id);
    void onTableSelectionChanged();

private:
    void buildUI();
    void populateRow(int row, video::InputSource* source);

    video::InputManager* m_inputManager = nullptr;

    QPointer<QTableWidget> m_table;
    QPointer<QPushButton>  m_addFileBtn;
    QPointer<QPushButton>  m_addCaptureBtn;
    QPointer<QPushButton>  m_updateCodecBtn;
    QPointer<QPushButton>  m_removeBtn;
    QPointer<QLabel>       m_codecStatusLabel;
    QPointer<QComboBox>    m_captureDeviceCombo;
};

} // namespace ui
