#include "ui/pages/virtual_console_page.h"
#include "ui/theme.h"

#include <QCoreApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTextEdit>
#include <QVBoxLayout>
#include <QDateTime>

namespace ui {

VirtualConsolePage::VirtualConsolePage(QWidget* parent)
    : QWidget(parent) {
    buildUI();
}

void VirtualConsolePage::buildUI() {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(8);

    auto* title = new QLabel(tr("Virtual Console"), this);
    title->setStyleSheet(
        QStringLiteral("font-size: 16px; font-weight: bold; color: %1; background: transparent;")
            .arg(Theme::TextPrimary));
    layout->addWidget(title);

    // ── Log view ─────────────────────────────────────────────────
    m_logView = new QTextEdit(this);
    m_logView->setReadOnly(true);
    m_logView->setStyleSheet(
        QStringLiteral(
            "QTextEdit {"
            "  background-color: %1; color: %2;"
            "  font-family: 'Cascadia Code', 'Consolas', monospace;"
            "  font-size: 11px; padding: 8px;"
            "  border: 1px solid %3; border-radius: 4px;"
            "}")
        .arg(Theme::BgDarkest, Theme::AccentGreen, Theme::BorderMedium));
    layout->addWidget(m_logView, 1);

    // Insert welcome message
    appendMessage(tr("LEDWall Pro Mixer — System Console"));
    appendMessage(tr("Type 'help' for the list of commands."));

    // ── Command input ────────────────────────────────────────────
    auto* inputBar = new QHBoxLayout();
    inputBar->setSpacing(4);

    auto* prompt = new QLabel(QStringLiteral(">"), this);
    prompt->setFixedWidth(16);
    prompt->setStyleSheet(
        QStringLiteral("color: %1; font-family: 'Consolas', monospace; font-weight: bold; background: transparent;")
            .arg(Theme::AccentGreen));
    inputBar->addWidget(prompt);

    m_cmdInput = new QLineEdit(this);
    m_cmdInput->setPlaceholderText(tr("Enter command..."));
    m_cmdInput->setStyleSheet(
        QStringLiteral(
            "QLineEdit {"
            "  background-color: %1; color: %2;"
            "  font-family: 'Cascadia Code', 'Consolas', monospace;"
            "  font-size: 11px; padding: 4px 8px;"
            "  border: 1px solid %3; border-radius: 4px;"
            "}")
        .arg(Theme::BgDarkest, Theme::TextPrimary, Theme::BorderMedium));

    connect(m_cmdInput, &QLineEdit::returnPressed, this, [this]() {
        QString cmd = m_cmdInput->text().trimmed();
        if (cmd.isEmpty()) return;

        appendMessage(QStringLiteral("> %1").arg(cmd));

        if (cmd == QStringLiteral("help")) {
            appendMessage(tr("Available commands: help, clear, status, version"));
        } else if (cmd == QStringLiteral("clear")) {
            m_logView->clear();
        } else if (cmd == QStringLiteral("version")) {
            appendMessage(QStringLiteral("LEDWall Pro Mixer v%1")
                             .arg(QCoreApplication::applicationVersion()));
        } else if (cmd == QStringLiteral("status")) {
            appendMessage(tr("System operational. No errors."));
        } else {
            appendMessage(tr("Unknown command: '%1'").arg(cmd));
        }

        m_cmdInput->clear();
    });

    inputBar->addWidget(m_cmdInput, 1);
    layout->addLayout(inputBar);
}

void VirtualConsolePage::appendMessage(const QString& msg) {
    if (!m_logView) return;
    QString ts = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"));
    m_logView->append(QStringLiteral("[%1] %2").arg(ts, msg));
}

} // namespace ui
