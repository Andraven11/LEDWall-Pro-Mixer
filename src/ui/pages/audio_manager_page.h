#pragma once

#include <QWidget>
#include <QPointer>

class QTableWidget;
class QLabel;

namespace ui {

/**
 * @brief Detailed audio management page — routing matrix,
 *        input/output configuration, per-channel EQ placeholders.
 */
class AudioManagerPage : public QWidget {
    Q_OBJECT

public:
    explicit AudioManagerPage(QWidget* parent = nullptr);
    ~AudioManagerPage() override = default;

signals:
    void routingChanged(int inputChannel, int outputChannel, bool enabled);

private:
    void buildUI();

    QPointer<QTableWidget> m_routingTable;
};

} // namespace ui
