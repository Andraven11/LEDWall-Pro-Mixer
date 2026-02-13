#include "ui/pages/audio_manager_page.h"
#include "ui/theme.h"
#include "core/logger.h"

#include <QGroupBox>
#include <QHeaderView>
#include <QLabel>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>
#include <QHBoxLayout>

namespace ui {

AudioManagerPage::AudioManagerPage(QWidget* parent)
    : QWidget(parent) {
    buildUI();
}

void AudioManagerPage::buildUI() {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(12);

    auto* title = new QLabel(tr("Audio Manager"), this);
    title->setStyleSheet(
        QStringLiteral("font-size: 16px; font-weight: bold; color: %1; background: transparent;")
            .arg(Theme::TextPrimary));
    layout->addWidget(title);

    // ── Audio routing matrix ─────────────────────────────────────
    auto* routingGroup = new QGroupBox(tr("Routing matrix"), this);
    auto* routingLayout = new QVBoxLayout(routingGroup);

    m_routingTable = new QTableWidget(8, 8, this);

    QStringList inputHeaders;
    QStringList outputHeaders;
    for (int i = 1; i <= 8; ++i) {
        inputHeaders << tr("In %1").arg(i);
        outputHeaders << tr("Out %1").arg(i);
    }
    m_routingTable->setHorizontalHeaderLabels(outputHeaders);
    m_routingTable->setVerticalHeaderLabels(inputHeaders);
    m_routingTable->setAlternatingRowColors(true);
    m_routingTable->setStyleSheet(
        QStringLiteral("QTableWidget { alternate-background-color: %1; gridline-color: %2; }")
            .arg(Theme::BgPanel, Theme::BorderDark));

    // Initialize with diagonal default routing
    for (int r = 0; r < 8; ++r) {
        for (int c = 0; c < 8; ++c) {
            auto* item = new QTableWidgetItem(r == c ? QStringLiteral("●") : QStringLiteral("○"));
            item->setTextAlignment(Qt::AlignCenter);
            item->setFlags(Qt::ItemIsSelectable | Qt::ItemIsEnabled);
            if (r == c) {
                item->setForeground(QColor(Theme::AccentGreen));
            } else {
                item->setForeground(QColor(Theme::TextMuted));
            }
            m_routingTable->setItem(r, c, item);
        }
    }

    // ── Click handler: toggle routing ────────────────────────────
    connect(m_routingTable, &QTableWidget::cellClicked, this,
            [this](int row, int col) {
                auto* item = m_routingTable->item(row, col);
                if (!item) return;

                const bool wasActive = (item->text() == QStringLiteral("●"));
                item->setText(wasActive ? QStringLiteral("○") : QStringLiteral("●"));
                item->setForeground(wasActive ? QColor(Theme::TextMuted)
                                              : QColor(Theme::AccentGreen));

                core::Logger::info(QStringLiteral("Audio routing In %1 → Out %2 %3")
                    .arg(row + 1).arg(col + 1)
                    .arg(wasActive ? QStringLiteral("disabled") : QStringLiteral("enabled")));

                emit routingChanged(row, col, !wasActive);
            });

    routingLayout->addWidget(m_routingTable);
    layout->addWidget(routingGroup, 1);

    // ── Info ──────────────────────────────────────────────────
    auto* info = new QLabel(
        tr("Click on a cell to enable/disable routing. "
           "● = active, ○ = disabled"), this);
    info->setStyleSheet(QStringLiteral("color: %1; font-size: 11px; background: transparent;").arg(Theme::TextMuted));
    info->setWordWrap(true);
    layout->addWidget(info);
}

} // namespace ui
