#pragma once

#include <QWidget>
#include <QPointer>
#include <QList>
#include <QString>

class QVBoxLayout;
class QPushButton;
class QStackedWidget;
class QButtonGroup;

namespace ui {

/**
 * @brief Vertical sidebar with icon+text buttons for page navigation.
 *
 * Each button maps to a page index in the parent's QStackedWidget.
 */
class SidebarWidget : public QWidget {
    Q_OBJECT

public:
    explicit SidebarWidget(QWidget* parent = nullptr);
    ~SidebarWidget() override = default;

    /// Add a navigation entry.  Returns the page index.
    int addPage(const QString& icon, const QString& label);

    /// Remove all navigation buttons (used before rebuilding for retranslation).
    void clearPages();

    /// Highlight the given page index.
    void setCurrentPage(int index);

    [[nodiscard]] int currentPage() const { return m_currentPage; }

signals:
    void pageChanged(int index);

private:
    void buildUI();

    QPointer<QVBoxLayout> m_btnLayout;
    QPointer<QButtonGroup> m_btnGroup;
    QList<QPushButton*> m_buttons;
    int m_currentPage = 0;
};

} // namespace ui
