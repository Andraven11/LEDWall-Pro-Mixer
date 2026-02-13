#include "ui/audio_mixer_widget.h"
#include "ui/theme.h"

#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QLabel>
#include <QSlider>
#include <QPushButton>
#include <QScrollArea>
#include <QSizePolicy>
#include <QSplitter>

namespace ui {

// ═══════════════════════════════════════════════════════════════════════════════
//  AudioChannelWidget
// ═══════════════════════════════════════════════════════════════════════════════

AudioChannelWidget::AudioChannelWidget(const QString& name, ChannelType type, QWidget* parent)
    : QWidget(parent)
    , m_name(name)
    , m_type(type) {
    setFixedWidth(Theme::AudioFaderWidth + 8);
    buildUI();
}

void AudioChannelWidget::buildUI() {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(2, 4, 2, 4);
    layout->setSpacing(2);
    layout->setAlignment(Qt::AlignHCenter);

    // ── Channel name ─────────────────────────────────────────────
    m_nameLabel = new QLabel(m_name, this);
    m_nameLabel->setAlignment(Qt::AlignCenter);
    m_nameLabel->setWordWrap(true);
    m_nameLabel->setStyleSheet(
        QStringLiteral("font-size: 9px; color: %1; font-weight: bold;").arg(Theme::TextSecondary));
    m_nameLabel->setFixedWidth(Theme::AudioFaderWidth);
    layout->addWidget(m_nameLabel);

    // ── Level meter placeholders ─────────────────────────────────
    auto* meterLayout = new QHBoxLayout();
    meterLayout->setSpacing(2);
    meterLayout->setAlignment(Qt::AlignCenter);

    m_levelLabelL = new QLabel(this);
    m_levelLabelL->setFixedSize(4, Theme::AudioFaderHeight);
    m_levelLabelL->setStyleSheet(
        QStringLiteral("background: qlineargradient(x1:0, y1:0, x2:0, y2:1, "
                        "stop:0 %1, stop:0.15 %2, stop:0.5 %3, stop:1.0 %3); "
                        "border-radius: 2px;")
            .arg(Theme::AudioRed, Theme::AudioYellow, Theme::AudioGreen));

    m_levelLabelR = new QLabel(this);
    m_levelLabelR->setFixedSize(4, Theme::AudioFaderHeight);
    m_levelLabelR->setStyleSheet(m_levelLabelL->styleSheet());

    // ── Fader ────────────────────────────────────────────────────
    m_fader = new QSlider(Qt::Vertical, this);
    m_fader->setRange(0, 100);
    m_fader->setValue(80);
    m_fader->setFixedHeight(Theme::AudioFaderHeight);
    m_fader->setFixedWidth(20);
    m_fader->setToolTip(tr("Adjust volume level"));

    connect(m_fader, &QSlider::valueChanged, this, [this](int val) {
        if (m_volumeLabel)
            m_volumeLabel->setText(QStringLiteral("%1").arg(val));
        emit volumeChanged(val);
    });

    meterLayout->addWidget(m_levelLabelL);
    meterLayout->addWidget(m_fader);
    meterLayout->addWidget(m_levelLabelR);

    layout->addLayout(meterLayout);

    // ── Volume value ─────────────────────────────────────────────
    m_volumeLabel = new QLabel(QStringLiteral("80"), this);
    m_volumeLabel->setAlignment(Qt::AlignCenter);
    m_volumeLabel->setStyleSheet(
        QStringLiteral("font-size: 10px; color: %1;").arg(Theme::TextMuted));
    layout->addWidget(m_volumeLabel);

    // ── Mute / Solo buttons ──────────────────────────────────────
    auto* btnLayout = new QHBoxLayout();
    btnLayout->setSpacing(2);

    m_muteBtn = new QPushButton(tr("M"), this);
    m_muteBtn->setFixedSize(18, 18);
    m_muteBtn->setCheckable(true);
    m_muteBtn->setToolTip(tr("Mute this audio channel"));
    m_muteBtn->setStyleSheet(
        QStringLiteral("QPushButton { background-color: %1; color: %2; border: none; "
                        "border-radius: 2px; font-size: 9px; font-weight: bold; } "
                        "QPushButton:checked { background-color: %3; color: white; }")
            .arg(Theme::BgCard, Theme::TextMuted, Theme::AccentRed));
    connect(m_muteBtn, &QPushButton::toggled, this, [this](bool checked) {
        m_muted = checked;
        emit muteToggled(checked);
    });
    btnLayout->addWidget(m_muteBtn);

    if (m_type == Input) {
        m_soloBtn = new QPushButton(tr("S"), this);
        m_soloBtn->setFixedSize(18, 18);
        m_soloBtn->setCheckable(true);
        m_soloBtn->setToolTip(tr("Toggle solo mode for this channel"));
        m_soloBtn->setStyleSheet(
            QStringLiteral("QPushButton { background-color: %1; color: %2; border: none; "
                            "border-radius: 2px; font-size: 9px; font-weight: bold; } "
                            "QPushButton:checked { background-color: %3; color: #1a1a1a; }")
                .arg(Theme::BgCard, Theme::TextMuted, Theme::AccentYellow));
        connect(m_soloBtn, &QPushButton::toggled, this, [this](bool checked) {
            m_solo = checked;
            emit soloToggled(checked);
        });
        btnLayout->addWidget(m_soloBtn);
    }

    layout->addLayout(btnLayout);
}

void AudioChannelWidget::setChannelName(const QString& name) {
    m_name = name;
    if (m_nameLabel) m_nameLabel->setText(name);
}

void AudioChannelWidget::setLevel(double dbLeft, double dbRight) {
    m_levelLeft = dbLeft;
    m_levelRight = dbRight;
    updateMeterDisplay();
}

void AudioChannelWidget::setVolume(int percent) {
    if (m_fader) m_fader->setValue(percent);
}

void AudioChannelWidget::setMuted(bool muted) {
    m_muted = muted;
    if (m_muteBtn) m_muteBtn->setChecked(muted);
}

void AudioChannelWidget::setSolo(bool solo) {
    m_solo = solo;
    if (m_soloBtn) m_soloBtn->setChecked(solo);
}

int AudioChannelWidget::volume() const {
    return m_fader ? m_fader->value() : 0;
}

void AudioChannelWidget::updateMeterDisplay() {
    // Map dB level to a 0..1 fill ratio for each meter bar.
    // Range: -60 dB (silence) to 0 dB (full scale).
    auto dbToFill = [](double db) -> double {
        if (db <= -60.0) return 0.0;
        if (db >= 0.0) return 1.0;
        return (db + 60.0) / 60.0; // linear mapping for visuals
    };

    auto makeGradient = [](double fill) -> QString {
        // The gradient goes top-to-bottom. The "active" portion is at the BOTTOM.
        // Top = red (>0dB), middle = yellow (-6..0 dB), bottom = green.
        // We clip the gradient to show only the "fill" portion lit up.
        double off = 1.0 - fill; // fraction that is "off" (dark)
        return QStringLiteral(
            "background: qlineargradient(x1:0, y1:0, x2:0, y2:1, "
            "stop:0 #2a2a2a, stop:%1 #2a2a2a, "     // dark area
            "stop:%2 %3, stop:%4 %5, stop:1.0 %6); " // lit area
            "border-radius: 2px;")
            .arg(QString::number(std::max(off - 0.01, 0.0), 'f', 3),
                 QString::number(off, 'f', 3),
                 fill > 0.85 ? QStringLiteral("#ff4444") : QStringLiteral("#ffaa00"), // red or yellow at onset
                 QString::number(std::min(off + 0.15, 1.0), 'f', 3),
                 fill > 0.7  ? QStringLiteral("#ffaa00") : QStringLiteral("#44cc44"), // yellow or green
                 QStringLiteral("#44cc44")); // green at bottom
    };

    double fillL = dbToFill(m_levelLeft);
    double fillR = dbToFill(m_levelRight);

    if (m_levelLabelL) m_levelLabelL->setStyleSheet(makeGradient(fillL));
    if (m_levelLabelR) m_levelLabelR->setStyleSheet(makeGradient(fillR));
}

void AudioChannelWidget::updateMuteStyle() {
    // Style is handled by stylesheet :checked pseudo-state
}

// ═══════════════════════════════════════════════════════════════════════════════
//  AudioMixerWidget
// ═══════════════════════════════════════════════════════════════════════════════

AudioMixerWidget::AudioMixerWidget(QWidget* parent)
    : QWidget(parent) {
    buildUI();
}

void AudioMixerWidget::buildUI() {
    auto* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    // ── Header ───────────────────────────────────────────────────
    auto* header = new QLabel(tr("AUDIO"), this);
    header->setObjectName(QStringLiteral("sectionTitle"));
    header->setAlignment(Qt::AlignCenter);
    header->setStyleSheet(
        QStringLiteral("font-size: 11px; font-weight: bold; color: %1; padding: 4px;")
            .arg(Theme::TextSecondary));
    mainLayout->addWidget(header);

    // ── Helper: horizontal divider with centered label ───────────
    auto makeSectionHeader = [](const QString& text, QWidget* parent) -> QWidget* {
        auto* row = new QWidget(parent);
        auto* rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(4, 4, 4, 2);
        rowLayout->setSpacing(6);

        auto* lineL = new QWidget(row);
        lineL->setFixedHeight(1);
        lineL->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        lineL->setStyleSheet(QStringLiteral("background-color: %1;").arg(Theme::BorderMedium));
        rowLayout->addWidget(lineL);

        auto* lbl = new QLabel(text, row);
        lbl->setStyleSheet(
            QStringLiteral("font-size: 9px; font-weight: bold; color: %1; background: transparent;")
                .arg(Theme::TextMuted));
        rowLayout->addWidget(lbl);

        auto* lineR = new QWidget(row);
        lineR->setFixedHeight(1);
        lineR->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        lineR->setStyleSheet(QStringLiteral("background-color: %1;").arg(Theme::BorderMedium));
        rowLayout->addWidget(lineR);

        return row;
    };

    // ═══════════════════════════════════════════════════════════════
    //  Vertical splitter: INPUT | OUTPUT | MASTER  (independently resizable)
    // ═══════════════════════════════════════════════════════════════
    auto* vSplitter = new QSplitter(Qt::Vertical, this);
    vSplitter->setChildrenCollapsible(false);
    vSplitter->setStyleSheet(
        QStringLiteral("QSplitter { background-color: %1; } "
                       "QSplitter::handle { background-color: %2; height: 3px; }")
            .arg(Theme::BgDark, Theme::BorderMedium));

    // ═══ INPUT section ═══════════════════════════════════════════
    auto* inputSection = new QWidget(vSplitter);
    auto* inputSectionLayout = new QVBoxLayout(inputSection);
    inputSectionLayout->setContentsMargins(0, 0, 0, 0);
    inputSectionLayout->setSpacing(0);
    inputSectionLayout->addWidget(makeSectionHeader(tr("INPUT"), inputSection));

    auto* inputScroll = new QScrollArea(inputSection);
    inputScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    inputScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    inputScroll->setWidgetResizable(true);
    inputScroll->setStyleSheet(
        QStringLiteral("QScrollArea { background-color: %1; border: none; }").arg(Theme::BgDark));

    m_inputContainer = new QWidget(inputScroll);
    m_inputLayout = new QVBoxLayout(m_inputContainer);
    m_inputLayout->setContentsMargins(4, 0, 4, 0);
    m_inputLayout->setSpacing(0);

    auto* inputChannelsWidget = new QWidget(m_inputContainer);
    auto* inputChannelsLayout = new QHBoxLayout(inputChannelsWidget);
    inputChannelsLayout->setContentsMargins(0, 0, 0, 0);
    inputChannelsLayout->setSpacing(2);
    m_inputLayout->addWidget(inputChannelsWidget);

    inputScroll->setWidget(m_inputContainer);
    inputSectionLayout->addWidget(inputScroll, 1);
    vSplitter->addWidget(inputSection);

    // ═══ OUTPUT section ══════════════════════════════════════════
    auto* outputSection = new QWidget(vSplitter);
    auto* outputSectionLayout = new QVBoxLayout(outputSection);
    outputSectionLayout->setContentsMargins(0, 0, 0, 0);
    outputSectionLayout->setSpacing(0);
    outputSectionLayout->addWidget(makeSectionHeader(tr("OUTPUT"), outputSection));

    auto* outputScroll = new QScrollArea(outputSection);
    outputScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    outputScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    outputScroll->setWidgetResizable(true);
    outputScroll->setStyleSheet(
        QStringLiteral("QScrollArea { background-color: %1; border: none; }").arg(Theme::BgDark));

    m_outputContainer = new QWidget(outputScroll);
    m_outputLayout = new QVBoxLayout(m_outputContainer);
    m_outputLayout->setContentsMargins(4, 0, 4, 0);
    m_outputLayout->setSpacing(0);

    auto* outputChannelsWidget = new QWidget(m_outputContainer);
    auto* outputChannelsLayout = new QHBoxLayout(outputChannelsWidget);
    outputChannelsLayout->setContentsMargins(0, 0, 0, 0);
    outputChannelsLayout->setSpacing(2);
    m_outputLayout->addWidget(outputChannelsWidget);

    outputScroll->setWidget(m_outputContainer);
    outputSectionLayout->addWidget(outputScroll, 1);
    vSplitter->addWidget(outputSection);

    // ═══ MASTER section ══════════════════════════════════════════
    auto* masterSection = new QWidget(vSplitter);
    auto* masterSectionLayout = new QVBoxLayout(masterSection);
    masterSectionLayout->setContentsMargins(0, 0, 0, 0);
    masterSectionLayout->setSpacing(0);
    masterSectionLayout->addWidget(makeSectionHeader(tr("MASTER"), masterSection));

    m_masterChannel = new AudioChannelWidget(tr("MASTER"), AudioChannelWidget::Master, masterSection);
    m_masterChannel->setVolume(100);
    masterSectionLayout->addWidget(m_masterChannel);
    masterSectionLayout->addStretch();
    vSplitter->addWidget(masterSection);

    // Stretch factors: INPUT=2, OUTPUT=2, MASTER=1
    vSplitter->setStretchFactor(0, 2);
    vSplitter->setStretchFactor(1, 2);
    vSplitter->setStretchFactor(2, 1);

    mainLayout->addWidget(vSplitter, 1);

    // ── Add default output channel ───────────────────────────────
    addOutputChannel(tr("Out 1"));
}

void AudioMixerWidget::addInputChannel(const QString& name) {
    auto* channel = new AudioChannelWidget(name, AudioChannelWidget::Input, m_inputContainer);
    m_inputChannels.append(channel);

    // Find the horizontal layout inside input container
    if (auto* widget = m_inputContainer->findChild<QWidget*>(QString(), Qt::FindDirectChildrenOnly)) {
        if (auto* layout = widget->layout()) {
            layout->addWidget(channel);
        }
    }
}

void AudioMixerWidget::addOutputChannel(const QString& name) {
    auto* channel = new AudioChannelWidget(name, AudioChannelWidget::Output, m_outputContainer);
    m_outputChannels.append(channel);

    if (auto* widget = m_outputContainer->findChild<QWidget*>(QString(), Qt::FindDirectChildrenOnly)) {
        if (auto* layout = widget->layout()) {
            layout->addWidget(channel);
        }
    }
}

void AudioMixerWidget::removeChannel(const QString& name) {
    for (int i = 0; i < m_inputChannels.size(); ++i) {
        if (m_inputChannels[i]->channelName() == name) {
            delete m_inputChannels[i];
            m_inputChannels.removeAt(i);
            return;
        }
    }
    for (int i = 0; i < m_outputChannels.size(); ++i) {
        if (m_outputChannels[i]->channelName() == name) {
            delete m_outputChannels[i];
            m_outputChannels.removeAt(i);
            return;
        }
    }
}

void AudioMixerWidget::setChannelLevel(const QString& name, double dbLeft, double dbRight) {
    for (auto* ch : m_inputChannels)  { if (ch->channelName() == name) { ch->setLevel(dbLeft, dbRight); return; } }
    for (auto* ch : m_outputChannels) { if (ch->channelName() == name) { ch->setLevel(dbLeft, dbRight); return; } }
    if (m_masterChannel && m_masterChannel->channelName() == name) {
        m_masterChannel->setLevel(dbLeft, dbRight);
    }
}

void AudioMixerWidget::clearChannels() {
    qDeleteAll(m_inputChannels);
    m_inputChannels.clear();
    qDeleteAll(m_outputChannels);
    m_outputChannels.clear();
}

} // namespace ui
