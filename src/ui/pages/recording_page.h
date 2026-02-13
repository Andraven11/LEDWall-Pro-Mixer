#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  RecordingPage — sidebar page for recording + streaming controls.
//
//  Features:
//    • Recording to file (MP4/MKV/MOV) with HW encoding
//    • Quality / codec / container selection
//    • Start / stop / pause controls
//    • Live stats (duration, file size, bitrate, FPS, dropped frames)
//    • Streaming to RTMP/SRT with platform presets
//    • Stream stats and reconnect indicators
// ═══════════════════════════════════════════════════════════════════════════════

#include <QWidget>
#include <QPointer>

class QLabel;
class QSpinBox;
class QComboBox;
class QCheckBox;
class QPushButton;
class QGroupBox;
class QLineEdit;
class QTimer;
class QProgressBar;

namespace recording {
class RecordingEngine;
class StreamOutput;
}

namespace ui {

class RecordingPage : public QWidget {
    Q_OBJECT

public:
    explicit RecordingPage(QWidget* parent = nullptr);
    ~RecordingPage() override = default;

    void setRecordingEngine(recording::RecordingEngine* engine);
    void setStreamOutput(recording::StreamOutput* stream);

signals:
    void configurationChanged();

private slots:
    // Recording
    void onStartRecording();
    void onStopRecording();
    void onPauseRecording();

    // Streaming
    void onStartStream();
    void onStopStream();
    void onPlatformChanged(int index);

    // Stats
    void onUpdateStats();

private:
    void buildUI();

    QWidget* buildRecordingSection();
    QWidget* buildStreamingSection();

    void updateRecordingButtons();
    void updateStreamButtons();

    // Engine references
    recording::RecordingEngine* m_recordingEngine = nullptr;
    recording::StreamOutput*    m_streamOutput    = nullptr;

    // ── Recording UI ─────────────────────────────────────────────
    QPointer<QLineEdit>   m_outputDirEdit;
    QPointer<QLineEdit>   m_filePrefixEdit;
    QPointer<QComboBox>   m_containerCombo;
    QPointer<QComboBox>   m_qualityCombo;
    QPointer<QComboBox>   m_videoCodecCombo;
    QPointer<QComboBox>   m_audioCodecCombo;
    QPointer<QSpinBox>    m_fpsSpin;

    QPointer<QPushButton> m_recordBtn;
    QPointer<QPushButton> m_pauseBtn;
    QPointer<QPushButton> m_stopRecordBtn;

    // Recording stats
    QPointer<QLabel>      m_recDuration;
    QPointer<QLabel>      m_recFileSize;
    QPointer<QLabel>      m_recBitrate;
    QPointer<QLabel>      m_recFPS;
    QPointer<QLabel>      m_recDropped;
    QPointer<QLabel>      m_recStatus;

    // ── Streaming UI ──────────────────────────────────────────
    QPointer<QComboBox>   m_platformCombo;
    QPointer<QLineEdit>   m_streamUrlEdit;
    QPointer<QLineEdit>   m_streamKeyEdit;
    QPointer<QSpinBox>    m_streamBitrateSpin;
    QPointer<QComboBox>   m_streamCodecCombo;
    QPointer<QCheckBox>   m_autoReconnectCheck;

    QPointer<QPushButton> m_goLiveBtn;
    QPointer<QPushButton> m_stopStreamBtn;

    // Stream stats
    QPointer<QLabel>      m_streamStatus;
    QPointer<QLabel>      m_streamUptime;
    QPointer<QLabel>      m_streamBitrate;
    QPointer<QLabel>      m_streamFPS;
    QPointer<QLabel>      m_streamDropped;

    // Timer
    QPointer<QTimer>      m_statsTimer;
};

} // namespace ui
