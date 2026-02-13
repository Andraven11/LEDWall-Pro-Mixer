#pragma once

#include <QWidget>
#include <QPointer>
#include <QString>
#include <QList>

class QLabel;
class QSlider;
class QVBoxLayout;
class QPushButton;

namespace ui {

/**
 * @brief Single audio channel strip with fader, level meter, and controls.
 */
class AudioChannelWidget : public QWidget {
    Q_OBJECT

public:
    enum ChannelType { Input, Output, Master };

    explicit AudioChannelWidget(const QString& name, ChannelType type, QWidget* parent = nullptr);
    ~AudioChannelWidget() override = default;

    void setChannelName(const QString& name);
    void setLevel(double dbLeft, double dbRight);
    void setVolume(int percent);  // 0-100
    void setMuted(bool muted);
    void setSolo(bool solo);

    [[nodiscard]] int volume() const;
    [[nodiscard]] bool isMuted() const { return m_muted; }
    [[nodiscard]] bool isSolo() const { return m_solo; }
    [[nodiscard]] const QString& channelName() const { return m_name; }

signals:
    void volumeChanged(int percent);
    void muteToggled(bool muted);
    void soloToggled(bool solo);

private:
    void buildUI();
    void updateMeterDisplay();
    void updateMuteStyle();

    QString m_name;
    ChannelType m_type;
    bool m_muted = false;
    bool m_solo = false;
    double m_levelLeft = -60.0;
    double m_levelRight = -60.0;

    QPointer<QLabel> m_nameLabel;
    QPointer<QLabel> m_levelLabelL;
    QPointer<QLabel> m_levelLabelR;
    QPointer<QLabel> m_volumeLabel;
    QPointer<QSlider> m_fader;
    QPointer<QPushButton> m_muteBtn;
    QPointer<QPushButton> m_soloBtn;
};

/**
 * @brief Audio mixer panel with multiple channel strips.
 *
 * Shows input channels on the left, output channels on the right,
 * with a master fader at the far right.
 * Inspired by vMix's audio mixer panel.
 */
class AudioMixerWidget : public QWidget {
    Q_OBJECT

public:
    explicit AudioMixerWidget(QWidget* parent = nullptr);
    ~AudioMixerWidget() override = default;

    /// Add input/output channels
    void addInputChannel(const QString& name);
    void addOutputChannel(const QString& name);

    /// Remove channel by name
    void removeChannel(const QString& name);

    /// Update level meters (called frequently)
    void setChannelLevel(const QString& name, double dbLeft, double dbRight);

    /// Clear all channels
    void clearChannels();

    /// Access master
    [[nodiscard]] AudioChannelWidget* masterChannel() const { return m_masterChannel; }

private:
    void buildUI();

    QPointer<QWidget> m_inputContainer;
    QPointer<QWidget> m_outputContainer;
    QPointer<QVBoxLayout> m_inputLayout;
    QPointer<QVBoxLayout> m_outputLayout;

    QList<AudioChannelWidget*> m_inputChannels;
    QList<AudioChannelWidget*> m_outputChannels;
    QPointer<AudioChannelWidget> m_masterChannel;
};

} // namespace ui
