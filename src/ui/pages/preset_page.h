#pragma once

#include <QWidget>
#include <QPointer>

class QListWidget;
class QPushButton;

namespace ui {

/**
 * @brief Preset management page — save/load/apply mixer presets.
 */
class PresetPage : public QWidget {
    Q_OBJECT

public:
    explicit PresetPage(QWidget* parent = nullptr);
    ~PresetPage() override = default;

signals:
    void presetLoaded(const QString& name);
    void presetSaved(const QString& name);

private:
    void buildUI();
    void refreshPresetList();
    QString presetsDir() const;

    QPointer<QListWidget> m_presetList;
};

} // namespace ui
