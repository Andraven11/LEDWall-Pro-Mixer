#pragma once

#include <QWidget>
#include <QPointer>

class QTextEdit;
class QLineEdit;

namespace ui {

/**
 * @brief Virtual console page — live logging, command input,
 *        and system diagnostics.
 */
class VirtualConsolePage : public QWidget {
    Q_OBJECT

public:
    explicit VirtualConsolePage(QWidget* parent = nullptr);
    ~VirtualConsolePage() override = default;

    void appendMessage(const QString& msg);

private:
    void buildUI();

    QPointer<QTextEdit> m_logView;
    QPointer<QLineEdit> m_cmdInput;
};

} // namespace ui
