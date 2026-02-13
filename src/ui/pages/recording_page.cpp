#include "ui/pages/recording_page.h"
#include "ui/theme.h"
#include "recording/recording_engine.h"
#include "recording/stream_output.h"

#include <QBoxLayout>
#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QTimer>

namespace ui {

// ═══════════════════════════════════════════════════════════════════════════════
//  Helper: styled group box
// ═══════════════════════════════════════════════════════════════════════════════
static QGroupBox* makeGroup(const QString& title, QWidget* parent) {
    auto* g = new QGroupBox(title, parent);
    g->setStyleSheet(QStringLiteral(
        "QGroupBox { font-weight: bold; color: %1; border: 1px solid %2; "
        "border-radius: 4px; margin-top: 10px; padding-top: 12px; } "
        "QGroupBox::title { subcontrol-origin: margin; left: 10px; padding: 0 4px; }")
                         .arg(Theme::TextPrimary, Theme::BorderMedium));
    return g;
}

static QLabel* makeStatLabel(const QString& text, QWidget* parent) {
    auto* l = new QLabel(text, parent);
    l->setStyleSheet(QStringLiteral("color: %1; font-size: 11px; background: transparent;")
                         .arg(Theme::TextSecondary));
    return l;
}

static QLabel* makeStatValue(const QString& text, QWidget* parent) {
    auto* l = new QLabel(text, parent);
    l->setStyleSheet(QStringLiteral("color: %1; font-size: 12px; font-weight: bold; background: transparent;")
                         .arg(Theme::TextPrimary));
    return l;
}

static QPushButton* makeButton(const QString& text, const char* bg, QWidget* parent) {
    auto* b = new QPushButton(text, parent);
    b->setMinimumHeight(32);
    b->setCursor(Qt::PointingHandCursor);
    b->setStyleSheet(QStringLiteral(
        "QPushButton { background: %1; color: white; border: none; border-radius: 4px; "
        "padding: 6px 16px; font-weight: bold; } "
        "QPushButton:hover { opacity: 0.85; } "
        "QPushButton:disabled { background: %2; color: %3; }")
                         .arg(bg, Theme::BgPanel, Theme::TextDisabled));
    return b;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Construction
// ═══════════════════════════════════════════════════════════════════════════════

RecordingPage::RecordingPage(QWidget* parent)
    : QWidget(parent) {
    buildUI();

    // Stats timer — refresh every 500ms
    m_statsTimer = new QTimer(this);
    m_statsTimer->setInterval(500);
    connect(m_statsTimer, &QTimer::timeout, this, &RecordingPage::onUpdateStats);
    m_statsTimer->start();
}

void RecordingPage::setRecordingEngine(recording::RecordingEngine* engine) {
    m_recordingEngine = engine;
}

void RecordingPage::setStreamOutput(recording::StreamOutput* stream) {
    m_streamOutput = stream;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Build UI
// ═══════════════════════════════════════════════════════════════════════════════

void RecordingPage::buildUI() {
    auto* outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);
    outerLayout->setSpacing(0);

    // Scroll area for long pages
    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setStyleSheet(QStringLiteral("QScrollArea { background: transparent; }"));

    auto* content = new QWidget(scroll);
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(12);

    // Title
    auto* title = new QLabel(tr("Recording & Streaming"), this);
    title->setStyleSheet(
        QStringLiteral("font-size: 16px; font-weight: bold; color: %1; background: transparent;")
            .arg(Theme::TextPrimary));
    layout->addWidget(title);

    // Recording section
    layout->addWidget(buildRecordingSection());

    // Streaming section
    layout->addWidget(buildStreamingSection());

    layout->addStretch();

    scroll->setWidget(content);
    outerLayout->addWidget(scroll);
}

QWidget* RecordingPage::buildRecordingSection() {
    auto* group = makeGroup(tr("🔴  Local Recording"), this);
    auto* layout = new QVBoxLayout(group);
    layout->setSpacing(8);

    // ── Settings row ──────────────────────────────────────────
    auto* settingsGrid = new QGridLayout();
    settingsGrid->setSpacing(6);

    int row = 0;

    // Output directory
    settingsGrid->addWidget(makeStatLabel(tr("Output folder:"), this), row, 0);
    m_outputDirEdit = new QLineEdit(this);
    m_outputDirEdit->setPlaceholderText(tr("~/Videos"));
    auto* browseBtn = new QPushButton(tr("..."), this);
    browseBtn->setFixedWidth(32);
    connect(browseBtn, &QPushButton::clicked, [this]() {
        const auto dir = QFileDialog::getExistingDirectory(this, tr("Select folder"));
        if (!dir.isEmpty()) m_outputDirEdit->setText(dir);
    });
    auto* dirRow = new QHBoxLayout();
    dirRow->addWidget(m_outputDirEdit, 1);
    dirRow->addWidget(browseBtn);
    settingsGrid->addLayout(dirRow, row, 1);
    row++;

    // File prefix
    settingsGrid->addWidget(makeStatLabel(tr("File prefix:"), this), row, 0);
    m_filePrefixEdit = new QLineEdit(QStringLiteral("recording"), this);
    settingsGrid->addWidget(m_filePrefixEdit, row, 1);
    row++;

    // Container format
    settingsGrid->addWidget(makeStatLabel(tr("Format:"), this), row, 0);
    m_containerCombo = new QComboBox(this);
    m_containerCombo->addItem(QStringLiteral("MP4"), 0);
    m_containerCombo->addItem(QStringLiteral("MKV"), 1);
    m_containerCombo->addItem(QStringLiteral("MOV"), 2);
    m_containerCombo->addItem(QStringLiteral("MPEG-TS"), 3);
    settingsGrid->addWidget(m_containerCombo, row, 1);
    row++;

    // Quality
    settingsGrid->addWidget(makeStatLabel(tr("Quality:"), this), row, 0);
    m_qualityCombo = new QComboBox(this);
    m_qualityCombo->addItem(tr("Low (720p)"), 0);
    m_qualityCombo->addItem(tr("Medium"), 1);
    m_qualityCombo->addItem(tr("High"), 2);
    m_qualityCombo->addItem(tr("Very High"), 3);
    m_qualityCombo->addItem(tr("Lossless"), 4);
    m_qualityCombo->setCurrentIndex(2); // High default
    settingsGrid->addWidget(m_qualityCombo, row, 1);
    row++;

    // Video Codec
    settingsGrid->addWidget(makeStatLabel(tr("Video Codec:"), this), row, 0);
    m_videoCodecCombo = new QComboBox(this);
    m_videoCodecCombo->addItem(QStringLiteral("H.264 (Software)"), 0);
    m_videoCodecCombo->addItem(QStringLiteral("H.264 (NVENC)"), 1);
    m_videoCodecCombo->addItem(QStringLiteral("H.264 (AMF)"), 2);
    m_videoCodecCombo->addItem(QStringLiteral("H.264 (QSV)"), 3);
    m_videoCodecCombo->addItem(QStringLiteral("H.265 (Software)"), 4);
    m_videoCodecCombo->addItem(QStringLiteral("H.265 (NVENC)"), 5);
    m_videoCodecCombo->addItem(QStringLiteral("H.265 (AMF)"), 6);
    m_videoCodecCombo->addItem(QStringLiteral("H.265 (QSV)"), 7);
    m_videoCodecCombo->addItem(QStringLiteral("VP9"), 8);
    m_videoCodecCombo->addItem(QStringLiteral("AV1"), 9);
    m_videoCodecCombo->addItem(QStringLiteral("ProRes"), 10);
    settingsGrid->addWidget(m_videoCodecCombo, row, 1);
    row++;

    // Audio Codec
    settingsGrid->addWidget(makeStatLabel(tr("Audio Codec:"), this), row, 0);
    m_audioCodecCombo = new QComboBox(this);
    m_audioCodecCombo->addItem(QStringLiteral("AAC"), 0);
    m_audioCodecCombo->addItem(QStringLiteral("Opus"), 1);
    m_audioCodecCombo->addItem(QStringLiteral("MP3"), 2);
    m_audioCodecCombo->addItem(QStringLiteral("PCM 16-bit"), 3);
    m_audioCodecCombo->addItem(QStringLiteral("PCM 24-bit"), 4);
    m_audioCodecCombo->addItem(QStringLiteral("FLAC"), 5);
    settingsGrid->addWidget(m_audioCodecCombo, row, 1);
    row++;

    // FPS
    settingsGrid->addWidget(makeStatLabel(tr("FPS:"), this), row, 0);
    m_fpsSpin = new QSpinBox(this);
    m_fpsSpin->setRange(15, 120);
    m_fpsSpin->setValue(30);
    m_fpsSpin->setSuffix(QStringLiteral(" fps"));
    settingsGrid->addWidget(m_fpsSpin, row, 1);

    layout->addLayout(settingsGrid);

    // ── Control buttons ──────────────────────────────────────
    auto* btnLayout = new QHBoxLayout();
    btnLayout->setSpacing(8);

    m_recordBtn = makeButton(tr("⏺  REC"), Theme::AccentRed, this);
    connect(m_recordBtn, &QPushButton::clicked, this, &RecordingPage::onStartRecording);
    btnLayout->addWidget(m_recordBtn);

    m_pauseBtn = makeButton(tr("⏸  Pause"), Theme::AccentYellow, this);
    m_pauseBtn->setEnabled(false);
    connect(m_pauseBtn, &QPushButton::clicked, this, &RecordingPage::onPauseRecording);
    btnLayout->addWidget(m_pauseBtn);

    m_stopRecordBtn = makeButton(tr("⏹  Stop"), Theme::BgPanel, this);
    m_stopRecordBtn->setEnabled(false);
    connect(m_stopRecordBtn, &QPushButton::clicked, this, &RecordingPage::onStopRecording);
    btnLayout->addWidget(m_stopRecordBtn);

    layout->addLayout(btnLayout);

    // ── Status ───────────────────────────────────────────────
    m_recStatus = new QLabel(tr("● Ready"), this);
    m_recStatus->setStyleSheet(
        QStringLiteral("color: %1; font-weight: bold; font-size: 13px; background: transparent;")
            .arg(Theme::TextSecondary));
    layout->addWidget(m_recStatus);

    // ── Stats grid ───────────────────────────────────────────
    auto* statsGrid = new QGridLayout();
    statsGrid->setSpacing(4);

    statsGrid->addWidget(makeStatLabel(tr("Duration:"), this), 0, 0);
    m_recDuration = makeStatValue(QStringLiteral("00:00:00"), this);
    statsGrid->addWidget(m_recDuration, 0, 1);

    statsGrid->addWidget(makeStatLabel(tr("Size:"), this), 0, 2);
    m_recFileSize = makeStatValue(QStringLiteral("0 MB"), this);
    statsGrid->addWidget(m_recFileSize, 0, 3);

    statsGrid->addWidget(makeStatLabel(tr("Bitrate:"), this), 1, 0);
    m_recBitrate = makeStatValue(QStringLiteral("0 kbps"), this);
    statsGrid->addWidget(m_recBitrate, 1, 1);

    statsGrid->addWidget(makeStatLabel(tr("FPS:"), this), 1, 2);
    m_recFPS = makeStatValue(QStringLiteral("0.0"), this);
    statsGrid->addWidget(m_recFPS, 1, 3);

    statsGrid->addWidget(makeStatLabel(tr("Dropped frames:"), this), 2, 0);
    m_recDropped = makeStatValue(QStringLiteral("0"), this);
    statsGrid->addWidget(m_recDropped, 2, 1);

    layout->addLayout(statsGrid);

    return group;
}

QWidget* RecordingPage::buildStreamingSection() {
    auto* group = makeGroup(tr("📡  Live Streaming"), this);
    auto* layout = new QVBoxLayout(group);
    layout->setSpacing(8);

    // ── Platform + URL settings ──────────────────────────────
    auto* settingsGrid = new QGridLayout();
    settingsGrid->setSpacing(6);

    int row = 0;

    // Platform preset
    settingsGrid->addWidget(makeStatLabel(tr("Platform:"), this), row, 0);
    m_platformCombo = new QComboBox(this);
    m_platformCombo->addItem(tr("Custom"), 0);
    m_platformCombo->addItem(QStringLiteral("YouTube"), 1);
    m_platformCombo->addItem(QStringLiteral("Twitch"), 2);
    m_platformCombo->addItem(QStringLiteral("Facebook"), 3);
    connect(m_platformCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &RecordingPage::onPlatformChanged);
    settingsGrid->addWidget(m_platformCombo, row, 1);
    row++;

    // Stream URL
    settingsGrid->addWidget(makeStatLabel(tr("URL Server:"), this), row, 0);
    m_streamUrlEdit = new QLineEdit(this);
    m_streamUrlEdit->setPlaceholderText(QStringLiteral("rtmp://..."));
    settingsGrid->addWidget(m_streamUrlEdit, row, 1);
    row++;

    // Stream Key
    settingsGrid->addWidget(makeStatLabel(tr("Stream Key:"), this), row, 0);
    m_streamKeyEdit = new QLineEdit(this);
    m_streamKeyEdit->setEchoMode(QLineEdit::Password);
    m_streamKeyEdit->setPlaceholderText(tr("Your streaming key"));
    settingsGrid->addWidget(m_streamKeyEdit, row, 1);
    row++;

    // Video bitrate
    settingsGrid->addWidget(makeStatLabel(tr("Video Bitrate:"), this), row, 0);
    m_streamBitrateSpin = new QSpinBox(this);
    m_streamBitrateSpin->setRange(500, 50000);
    m_streamBitrateSpin->setValue(6000);
    m_streamBitrateSpin->setSuffix(QStringLiteral(" kbps"));
    m_streamBitrateSpin->setSingleStep(500);
    settingsGrid->addWidget(m_streamBitrateSpin, row, 1);
    row++;

    // Video codec
    settingsGrid->addWidget(makeStatLabel(tr("Video Codec:"), this), row, 0);
    m_streamCodecCombo = new QComboBox(this);
    m_streamCodecCombo->addItem(QStringLiteral("H.264 (Software)"), 0);
    m_streamCodecCombo->addItem(QStringLiteral("H.264 (NVENC)"), 1);
    m_streamCodecCombo->addItem(QStringLiteral("H.264 (AMF)"), 2);
    m_streamCodecCombo->addItem(QStringLiteral("H.264 (QSV)"), 3);
    settingsGrid->addWidget(m_streamCodecCombo, row, 1);
    row++;

    // Auto reconnect
    m_autoReconnectCheck = new QCheckBox(tr("Auto reconnect"), this);
    m_autoReconnectCheck->setChecked(true);
    settingsGrid->addWidget(m_autoReconnectCheck, row, 0, 1, 2);

    layout->addLayout(settingsGrid);

    // ── Control buttons ──────────────────────────────────────
    auto* btnLayout = new QHBoxLayout();
    btnLayout->setSpacing(8);

    m_goLiveBtn = makeButton(tr("🔴  GO LIVE"), Theme::AccentRed, this);
    connect(m_goLiveBtn, &QPushButton::clicked, this, &RecordingPage::onStartStream);
    btnLayout->addWidget(m_goLiveBtn);

    m_stopStreamBtn = makeButton(tr("⏹  Stop Stream"), Theme::BgPanel, this);
    m_stopStreamBtn->setEnabled(false);
    connect(m_stopStreamBtn, &QPushButton::clicked, this, &RecordingPage::onStopStream);
    btnLayout->addWidget(m_stopStreamBtn);

    layout->addLayout(btnLayout);

    // ── Stream Status ────────────────────────────────────────
    m_streamStatus = new QLabel(tr("● Offline"), this);
    m_streamStatus->setStyleSheet(
        QStringLiteral("color: %1; font-weight: bold; font-size: 13px; background: transparent;")
            .arg(Theme::TextSecondary));
    layout->addWidget(m_streamStatus);

    // ── Stats grid ───────────────────────────────────────────
    auto* statsGrid = new QGridLayout();
    statsGrid->setSpacing(4);

    statsGrid->addWidget(makeStatLabel(tr("Uptime:"), this), 0, 0);
    m_streamUptime = makeStatValue(QStringLiteral("00:00:00"), this);
    statsGrid->addWidget(m_streamUptime, 0, 1);

    statsGrid->addWidget(makeStatLabel(tr("Bitrate:"), this), 0, 2);
    m_streamBitrate = makeStatValue(QStringLiteral("0 kbps"), this);
    statsGrid->addWidget(m_streamBitrate, 0, 3);

    statsGrid->addWidget(makeStatLabel(tr("FPS:"), this), 1, 0);
    m_streamFPS = makeStatValue(QStringLiteral("0.0"), this);
    statsGrid->addWidget(m_streamFPS, 1, 1);

    statsGrid->addWidget(makeStatLabel(tr("Dropped frames:"), this), 1, 2);
    m_streamDropped = makeStatValue(QStringLiteral("0"), this);
    statsGrid->addWidget(m_streamDropped, 1, 3);

    layout->addLayout(statsGrid);

    return group;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Recording slots
// ═══════════════════════════════════════════════════════════════════════════════

void RecordingPage::onStartRecording() {
    if (!m_recordingEngine) return;

    recording::RecordingConfig config;
    config.outputDir   = m_outputDirEdit->text();
    config.filePrefix  = m_filePrefixEdit->text();
    config.container   = static_cast<recording::ContainerFormat>(
        m_containerCombo->currentData().toInt());
    config.quality     = static_cast<recording::RecordingQuality>(
        m_qualityCombo->currentData().toInt());
    config.videoCodec  = static_cast<recording::VideoCodec>(
        m_videoCodecCombo->currentData().toInt());
    config.audioCodec  = static_cast<recording::AudioCodec>(
        m_audioCodecCombo->currentData().toInt());
    config.fps         = m_fpsSpin->value();

    // Use 0,0 to let engine use program output dimensions
    m_recordingEngine->startRecording(config, 0, 0);
    updateRecordingButtons();
}

void RecordingPage::onStopRecording() {
    if (!m_recordingEngine) return;
    m_recordingEngine->stopRecording();
    updateRecordingButtons();
}

void RecordingPage::onPauseRecording() {
    if (!m_recordingEngine) return;

    if (m_recordingEngine->state() == recording::RecordingEngine::State::Recording) {
        m_recordingEngine->pauseRecording();
        m_pauseBtn->setText(tr("▶  Resume"));
    } else if (m_recordingEngine->state() == recording::RecordingEngine::State::Paused) {
        m_recordingEngine->resumeRecording();
        m_pauseBtn->setText(tr("⏸  Pause"));
    }
    updateRecordingButtons();
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Streaming slots
// ═══════════════════════════════════════════════════════════════════════════════

void RecordingPage::onStartStream() {
    if (!m_streamOutput) return;

    recording::StreamConfig config;
    config.url          = m_streamUrlEdit->text();
    config.streamKey    = m_streamKeyEdit->text();
    config.platform     = static_cast<recording::StreamPlatform>(
        m_platformCombo->currentData().toInt());
    config.videoBitrate = m_streamBitrateSpin->value();
    config.videoCodec   = static_cast<recording::VideoCodec>(
        m_streamCodecCombo->currentData().toInt());
    config.autoReconnect = m_autoReconnectCheck->isChecked();

    m_streamOutput->startStream(config, 1920, 1080);
    updateStreamButtons();
}

void RecordingPage::onStopStream() {
    if (!m_streamOutput) return;
    m_streamOutput->stopStream();
    updateStreamButtons();
}

void RecordingPage::onPlatformChanged(int index) {
    const auto platform = static_cast<recording::StreamPlatform>(
        m_platformCombo->itemData(index).toInt());

    if (platform == recording::StreamPlatform::Custom) return;

    auto preset = recording::StreamConfig::platformPreset(platform);
    m_streamUrlEdit->setText(preset.url);
    m_streamBitrateSpin->setValue(preset.videoBitrate);
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Stats update
// ═══════════════════════════════════════════════════════════════════════════════

static QString formatDuration(double seconds) {
    int h = static_cast<int>(seconds) / 3600;
    int m = (static_cast<int>(seconds) % 3600) / 60;
    int s = static_cast<int>(seconds) % 60;
    return QStringLiteral("%1:%2:%3")
        .arg(h, 2, 10, QLatin1Char('0'))
        .arg(m, 2, 10, QLatin1Char('0'))
        .arg(s, 2, 10, QLatin1Char('0'));
}

static QString formatFileSize(int64_t bytes) {
    if (bytes < 1024LL * 1024)
        return QStringLiteral("%1 KB").arg(bytes / 1024);
    if (bytes < 1024LL * 1024 * 1024)
        return QStringLiteral("%1 MB").arg(bytes / (1024 * 1024));
    return QStringLiteral("%1 GB").arg(bytes / (1024.0 * 1024 * 1024), 0, 'f', 2);
}

void RecordingPage::onUpdateStats() {
    // ── Recording stats ──────────────────────────────────────
    if (m_recordingEngine) {
        const auto s = m_recordingEngine->stats();

        if (s.isRecording || s.isPaused) {
            m_recDuration->setText(formatDuration(s.durationSeconds));
            m_recFileSize->setText(formatFileSize(s.fileSize));
            m_recBitrate->setText(QStringLiteral("%1 kbps").arg(s.currentBitrate, 0, 'f', 0));
            m_recFPS->setText(QStringLiteral("%1").arg(s.avgFPS, 0, 'f', 1));
            m_recDropped->setText(QString::number(s.framesDropped));

            if (s.isPaused) {
                m_recStatus->setText(tr("⏸ Paused"));
                m_recStatus->setStyleSheet(
                    QStringLiteral("color: %1; font-weight: bold; font-size: 13px; background: transparent;")
                        .arg(Theme::AccentYellow));
            } else {
                m_recStatus->setText(tr("🔴 Recording in progress"));
                m_recStatus->setStyleSheet(
                    QStringLiteral("color: %1; font-weight: bold; font-size: 13px; background: transparent;")
                        .arg(Theme::AccentRed));
            }
        } else {
            m_recStatus->setText(tr("● Ready"));
            m_recStatus->setStyleSheet(
                QStringLiteral("color: %1; font-weight: bold; font-size: 13px; background: transparent;")
                    .arg(Theme::TextSecondary));
        }

        updateRecordingButtons();
    }

    // ── Stream stats ─────────────────────────────────────────
    if (m_streamOutput) {
        const auto s = m_streamOutput->stats();

        if (s.connected) {
            m_streamUptime->setText(formatDuration(s.uptimeSeconds));
            m_streamBitrate->setText(QStringLiteral("%1 kbps").arg(s.currentBitrateKbps, 0, 'f', 0));
            m_streamFPS->setText(QStringLiteral("%1").arg(s.avgFPS, 0, 'f', 1));
            m_streamDropped->setText(QString::number(s.framesDropped));

            m_streamStatus->setText(QStringLiteral("🔴 LIVE — %1").arg(s.statusText));
            m_streamStatus->setStyleSheet(
                QStringLiteral("color: %1; font-weight: bold; font-size: 13px; background: transparent;")
                    .arg(Theme::AccentRed));
        } else if (m_streamOutput->state() == recording::StreamOutput::State::Reconnecting) {
            m_streamStatus->setText(tr("🔄 Reconnecting..."));
            m_streamStatus->setStyleSheet(
                QStringLiteral("color: %1; font-weight: bold; font-size: 13px; background: transparent;")
                    .arg(Theme::AccentYellow));
        } else {
            m_streamStatus->setText(tr("● Offline"));
            m_streamStatus->setStyleSheet(
                QStringLiteral("color: %1; font-weight: bold; font-size: 13px; background: transparent;")
                    .arg(Theme::TextSecondary));
        }

        updateStreamButtons();
    }
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Button state helpers
// ═══════════════════════════════════════════════════════════════════════════════

void RecordingPage::updateRecordingButtons() {
    if (!m_recordingEngine) return;

    const auto st = m_recordingEngine->state();
    const bool recording = (st == recording::RecordingEngine::State::Recording);
    const bool paused    = (st == recording::RecordingEngine::State::Paused);

    m_recordBtn->setEnabled(!recording && !paused);
    m_pauseBtn->setEnabled(recording || paused);
    m_stopRecordBtn->setEnabled(recording || paused);

    // Disable settings while recording
    m_containerCombo->setEnabled(!recording && !paused);
    m_qualityCombo->setEnabled(!recording && !paused);
    m_videoCodecCombo->setEnabled(!recording && !paused);
    m_audioCodecCombo->setEnabled(!recording && !paused);
    m_fpsSpin->setEnabled(!recording && !paused);
}

void RecordingPage::updateStreamButtons() {
    if (!m_streamOutput) return;

    const bool live = m_streamOutput->isLive();
    const bool connecting = (m_streamOutput->state() == recording::StreamOutput::State::Connecting ||
                             m_streamOutput->state() == recording::StreamOutput::State::Reconnecting);

    m_goLiveBtn->setEnabled(!live && !connecting);
    m_stopStreamBtn->setEnabled(live || connecting);

    // Disable settings while streaming
    m_platformCombo->setEnabled(!live && !connecting);
    m_streamUrlEdit->setEnabled(!live && !connecting);
    m_streamKeyEdit->setEnabled(!live && !connecting);
    m_streamBitrateSpin->setEnabled(!live && !connecting);
    m_streamCodecCombo->setEnabled(!live && !connecting);
}

} // namespace ui
