#include "ui/sidebar_widget.h"
#include "ui/theme.h"

#include <QButtonGroup>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace ui {

SidebarWidget::SidebarWidget(QWidget* parent)
    : QWidget(parent) {
    buildUI();
}

void SidebarWidget::buildUI() {
    setFixedWidth(140);
    setStyleSheet(
        QStringLiteral("SidebarWidget { background-color: %1; border-right: 1px solid %2; }")
            .arg(Theme::BgDarkest, Theme::BorderMedium));

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 8, 0, 8);
    layout->setSpacing(2);

    // Logo / brand area
    auto* logo = new QLabel(QStringLiteral("LEDWall Pro"), this);
    logo->setAlignment(Qt::AlignCenter);
    logo->setFixedHeight(36);
    logo->setStyleSheet(
        QStringLiteral("font-size: 12px; font-weight: bold; color: %1; background: transparent;")
            .arg(Theme::AccentBlue));
    layout->addWidget(logo);
    layout->addSpacing(8);

    m_btnLayout = new QVBoxLayout();
    m_btnLayout->setContentsMargins(0, 0, 0, 0);
    m_btnLayout->setSpacing(2);
    layout->addLayout(m_btnLayout);
    layout->addStretch();

    m_btnGroup = new QButtonGroup(this);
    m_btnGroup->setExclusive(true);
    connect(m_btnGroup, &QButtonGroup::idClicked, this, [this](int id) {
        m_currentPage = id;
        emit pageChanged(id);
    });
}

int SidebarWidget::addPage(const QString& icon, const QString& label) {
    int idx = m_buttons.size();

    auto* btn = new QPushButton(this);
    btn->setToolTip(label);
    btn->setCheckable(true);
    btn->setFixedSize(136, 36);
    btn->setText(QStringLiteral("%1  %2").arg(icon, label));

    btn->setStyleSheet(QStringLiteral(
        "QPushButton {"
        "  background: transparent; color: %1; font-size: 12px;"
        "  border: none; border-radius: 6px; padding: 4px 8px;"
        "  text-align: left;"
        "}"
        "QPushButton:hover { background-color: %2; color: %3; }"
        "QPushButton:checked {"
        "  background-color: %4; color: %5;"
        "  border-left: 3px solid %5;"
        "}")
        .arg(Theme::TextMuted, Theme::BgHover, Theme::TextPrimary,
             Theme::BgMedium, Theme::AccentBlue));

    if (idx == 0) btn->setChecked(true);

    m_btnGroup->addButton(btn, idx);
    m_btnLayout->addWidget(btn);
    m_buttons.append(btn);

    return idx;
}

void SidebarWidget::clearPages() {
    for (auto* btn : m_buttons) {
        m_btnGroup->removeButton(btn);
        m_btnLayout->removeWidget(btn);
        btn->deleteLater();
    }
    m_buttons.clear();
}

void SidebarWidget::setCurrentPage(int index) {
    if (index < 0 || index >= m_buttons.size()) return;
    m_currentPage = index;
    m_buttons[index]->setChecked(true);
}

} // namespace ui
