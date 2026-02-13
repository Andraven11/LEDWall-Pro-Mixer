#include "dependency_page.h"

#include <QColor>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QScrollArea>

#include "core/dependency_manager.h"
#include "ui/theme.h"

namespace ui {

using Status   = core::DependencyInfo::Status;
using Category = core::DependencyInfo::Category;

// ══════════════════════════════════════════════════════════════════════════════
//  Helpers
// ══════════════════════════════════════════════════════════════════════════════

static QLabel* makeTitle(const QString& text, QWidget* parent = nullptr)
{
    auto* lbl = new QLabel(text, parent);
    lbl->setStyleSheet(QStringLiteral("font-size: 18px; font-weight: bold; color: %1;")
        .arg(Theme::TextPrimary));
    return lbl;
}

static QLabel* dimLabel(const QString& text, QWidget* parent = nullptr)
{
    auto* lbl = new QLabel(text, parent);
    lbl->setStyleSheet(QStringLiteral("color: %1; font-size: 12px;").arg(Theme::TextSecondary));
    return lbl;
}

static QLabel* valueLabel(const QString& text, QWidget* parent = nullptr)
{
    auto* lbl = new QLabel(text, parent);
    lbl->setStyleSheet(QStringLiteral("color: %1; font-size: 13px; font-weight: bold;")
        .arg(Theme::TextPrimary));
    return lbl;
}

static QGroupBox* makeGroup(const QString& title, QWidget* parent = nullptr)
{
    auto* box = new QGroupBox(title, parent);
    box->setStyleSheet(QStringLiteral(
        "QGroupBox {"
        "  border: 1px solid %1;"
        "  border-radius: 6px;"
        "  margin-top: 10px;"
        "  padding: 12px 8px 8px 8px;"
        "  font-weight: bold;"
        "  color: %2;"
        "}"
        "QGroupBox::title {"
        "  subcontrol-origin: margin;"
        "  left: 12px;"
        "  padding: 0 4px;"
        "}").arg(Theme::BorderMedium, Theme::TextPrimary));
    return box;
}

static QPushButton* makeButton(const QString& text, const QString& color, QWidget* parent = nullptr)
{
    auto* btn = new QPushButton(text, parent);
    btn->setCursor(Qt::PointingHandCursor);
    btn->setFixedHeight(30);
    btn->setStyleSheet(QStringLiteral(
        "QPushButton {"
        "  background-color: %1;"
        "  color: white;"
        "  border: none;"
        "  border-radius: 4px;"
        "  padding: 4px 16px;"
        "  font-weight: bold;"
        "  font-size: 12px;"
        "}"
        "QPushButton:hover { background-color: %2; }"
        "QPushButton:pressed { background-color: %3; }"
        "QPushButton:disabled { background-color: %4; color: %5; }"
    ).arg(color,
          QStringLiteral("#") + QString::number(QColor(color).lighter(120).rgb(), 16).right(6),
          QStringLiteral("#") + QString::number(QColor(color).darker(120).rgb(), 16).right(6),
          Theme::BgHover, Theme::TextDisabled));
    return btn;
}

// ══════════════════════════════════════════════════════════════════════════════
//  Construction
// ══════════════════════════════════════════════════════════════════════════════

DependencyPage::DependencyPage(QWidget* parent)
    : QWidget(parent)
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 12, 16, 12);
    root->setSpacing(12);

    // Title
    root->addWidget(makeTitle(tr("🔧  System Dependencies")));

    // Scroll area
    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setStyleSheet(QStringLiteral(
        "QScrollArea { background: transparent; }"
        "QScrollBar:vertical { width: 8px; background: %1; }"
        "QScrollBar::handle:vertical { background: %2; border-radius: 4px; }"
    ).arg(Theme::BgDark, Theme::BorderLight));

    auto* content = new QWidget(scroll);
    auto* contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->setSpacing(12);

    contentLayout->addWidget(createSummaryPanel());
    contentLayout->addWidget(createHeaderPanel());
    contentLayout->addWidget(createDependencyList());
    contentLayout->addStretch();

    scroll->setWidget(content);
    root->addWidget(scroll);

    applyStyle();
}

DependencyPage::~DependencyPage() = default;

// ══════════════════════════════════════════════════════════════════════════════
//  Manager wiring
// ══════════════════════════════════════════════════════════════════════════════

void DependencyPage::setDependencyManager(core::DependencyManager* manager)
{
    if (m_manager == manager) return;
    m_manager = manager;

    if (!m_manager) return;

    connect(m_manager, &core::DependencyManager::scanCompleted,
            this, &DependencyPage::onScanCompleted);

    connect(m_manager, &core::DependencyManager::dependencyStatusChanged,
            this, [this](const QString& id, core::DependencyInfo::Status s) {
                onStatusChanged(id, static_cast<int>(s));
            });

    connect(m_manager, &core::DependencyManager::downloadProgress,
            this, &DependencyPage::onDownloadProgress);

    connect(m_manager, &core::DependencyManager::installFinished,
            this, &DependencyPage::onInstallFinished);

    rebuildRows();
}

// ══════════════════════════════════════════════════════════════════════════════
//  Panel builders
// ══════════════════════════════════════════════════════════════════════════════

QWidget* DependencyPage::createSummaryPanel()
{
    auto* group = makeGroup(tr("Overview"), this);
    auto* grid  = new QGridLayout(group);
    grid->setSpacing(8);

    grid->addWidget(dimLabel(tr("Total")),     0, 0);
    m_totalLabel = valueLabel(QStringLiteral("—"));
    grid->addWidget(m_totalLabel, 0, 1);

    grid->addWidget(dimLabel(tr("Installed")), 1, 0);
    m_installedLabel = valueLabel(QStringLiteral("—"));
    m_installedLabel->setStyleSheet(m_installedLabel->styleSheet()
        + QStringLiteral(" color: %1;").arg(Theme::AccentGreen));
    grid->addWidget(m_installedLabel, 1, 1);

    grid->addWidget(dimLabel(tr("Missing")),   2, 0);
    m_missingLabel = valueLabel(QStringLiteral("—"));
    m_missingLabel->setStyleSheet(m_missingLabel->styleSheet()
        + QStringLiteral(" color: %1;").arg(Theme::AccentRed));
    grid->addWidget(m_missingLabel, 2, 1);

    grid->setColumnStretch(1, 1);
    return group;
}

QWidget* DependencyPage::createHeaderPanel()
{
    auto* w = new QWidget(this);
    auto* hbox = new QHBoxLayout(w);
    hbox->setContentsMargins(0, 0, 0, 0);
    hbox->setSpacing(8);

    m_refreshBtn = makeButton(tr("🔄  Rescan"), Theme::AccentBlue, w);
    m_refreshBtn->setToolTip(tr("Rescan system for installed dependencies"));
    connect(m_refreshBtn, &QPushButton::clicked, this, &DependencyPage::onRefreshClicked);

    m_installAllBtn = makeButton(tr("📦  Install All Missing"), Theme::AccentGreen, w);
    m_installAllBtn->setToolTip(tr("Download and install all missing components"));
    connect(m_installAllBtn, &QPushButton::clicked, this, &DependencyPage::onInstallAllClicked);

    hbox->addWidget(m_refreshBtn);
    hbox->addWidget(m_installAllBtn);
    hbox->addStretch();

    return w;
}

QWidget* DependencyPage::createDependencyList()
{
    auto* group = makeGroup(tr("Components"), this);
    m_listLayout = new QVBoxLayout(group);
    m_listLayout->setSpacing(4);
    return group;
}

// ══════════════════════════════════════════════════════════════════════════════
//  Row management
// ══════════════════════════════════════════════════════════════════════════════

void DependencyPage::rebuildRows()
{
    // Clear row tracking (widgets are owned by the layout's parent)
    m_rows.clear();

    // Delete all existing row widgets from the list layout
    while (m_listLayout->count() > 0) {
        auto* item = m_listLayout->takeAt(0);
        delete item->widget();  // deletes rowWidget + all children
        delete item;
    }

    if (!m_manager) return;

    const auto& deps = m_manager->dependencies();

    for (int i = 0; i < deps.size(); ++i) {
        const auto& dep = deps[i];

        // Row container
        auto* rowWidget = new QWidget();
        rowWidget->setFixedHeight(48);
        rowWidget->setStyleSheet(QStringLiteral(
            "QWidget { background: %1; border-radius: 4px; }")
            .arg(Theme::BgCard));

        auto* rowLayout = new QHBoxLayout(rowWidget);
        rowLayout->setContentsMargins(12, 4, 12, 4);
        rowLayout->setSpacing(12);

        DependencyRow row;
        row.id = dep.id;

        // Status icon
        row.iconLabel = new QLabel(statusIcon(static_cast<int>(dep.status)));
        row.iconLabel->setFixedWidth(24);
        row.iconLabel->setAlignment(Qt::AlignCenter);
        rowLayout->addWidget(row.iconLabel);

        // Name + category
        auto* nameCol = new QWidget();
        auto* nameLayout = new QVBoxLayout(nameCol);
        nameLayout->setContentsMargins(0, 0, 0, 0);
        nameLayout->setSpacing(0);

        row.nameLabel = new QLabel(dep.name);
        row.nameLabel->setStyleSheet(QStringLiteral(
            "font-size: 13px; font-weight: bold; color: %1;").arg(Theme::TextPrimary));
        nameLayout->addWidget(row.nameLabel);

        auto* catLabel = dimLabel(categoryLabel(static_cast<int>(dep.category)));
        nameLayout->addWidget(catLabel);
        rowLayout->addWidget(nameCol, 2);

        // Version
        row.versionLabel = new QLabel(dep.installedVersion.isEmpty()
            ? QStringLiteral("—") : dep.installedVersion);
        row.versionLabel->setStyleSheet(QStringLiteral(
            "color: %1; font-size: 12px;").arg(Theme::TextSecondary));
        row.versionLabel->setFixedWidth(80);
        row.versionLabel->setAlignment(Qt::AlignCenter);
        rowLayout->addWidget(row.versionLabel);

        // Status text
        row.statusLabel = new QLabel();
        row.statusLabel->setFixedWidth(120);
        row.statusLabel->setAlignment(Qt::AlignCenter);
        rowLayout->addWidget(row.statusLabel);

        // Progress bar (hidden by default)
        row.progressBar = new QProgressBar();
        row.progressBar->setFixedSize(100, 16);
        row.progressBar->setRange(0, 100);
        row.progressBar->setValue(0);
        row.progressBar->setVisible(false);
        row.progressBar->setStyleSheet(QStringLiteral(
            "QProgressBar { background: %1; border: 1px solid %2; border-radius: 4px; text-align: center; font-size: 10px; color: %3; }"
            "QProgressBar::chunk { background: %4; border-radius: 3px; }"
        ).arg(Theme::BgDark, Theme::BorderMedium, Theme::TextPrimary, Theme::AccentBlue));
        rowLayout->addWidget(row.progressBar);

        // Action button
        row.actionBtn = makeButton(tr("Install"), Theme::AccentBlue);
        row.actionBtn->setToolTip(tr("Install or update this component"));
        row.actionBtn->setFixedWidth(90);
        const QString depId = dep.id;
        connect(row.actionBtn, &QPushButton::clicked, this,
            [this, depId]() {
                if (m_manager) m_manager->downloadAndInstall(depId);
            });
        rowLayout->addWidget(row.actionBtn);

        m_rows.append(row);
        m_listLayout->addWidget(rowWidget);

        updateRow(i);
    }

    // Update summary
    onScanCompleted();
}

void DependencyPage::updateRow(int index)
{
    if (index < 0 || index >= m_rows.size() || !m_manager) return;

    const auto& deps = m_manager->dependencies();
    if (index >= deps.size()) return;

    const auto& dep = deps[index];
    auto& row = m_rows[index];

    row.iconLabel->setText(statusIcon(static_cast<int>(dep.status)));
    row.versionLabel->setText(dep.installedVersion.isEmpty()
        ? QStringLiteral("—") : dep.installedVersion);

    const QString color = statusColor(static_cast<int>(dep.status));
    row.statusLabel->setText(statusText(static_cast<int>(dep.status)));
    row.statusLabel->setStyleSheet(QStringLiteral(
        "color: %1; font-size: 12px; font-weight: bold;").arg(color));

    // Show/hide progress bar vs action button based on status
    const bool downloading = (dep.status == Status::Downloading);
    const bool installing  = (dep.status == Status::Installing);
    const bool busy        = downloading || installing;
    const bool installed   = (dep.status == Status::Installed);

    row.progressBar->setVisible(downloading);
    row.progressBar->setValue(dep.downloadProgress);

    row.actionBtn->setEnabled(!busy && !installed);
    if (installed) {
        row.actionBtn->setText(tr("✓ OK"));
    } else if (busy) {
        row.actionBtn->setText(installing ? tr("Installing…") : tr("Downloading…"));
    } else if (dep.status == Status::UpdateAvailable) {
        row.actionBtn->setText(tr("Update"));
    } else {
        row.actionBtn->setText(tr("Install"));
    }
}

// ══════════════════════════════════════════════════════════════════════════════
//  Slots
// ══════════════════════════════════════════════════════════════════════════════

void DependencyPage::onScanCompleted()
{
    if (!m_manager) return;

    m_totalLabel->setText(QString::number(m_manager->totalCount()));
    m_installedLabel->setText(QString::number(m_manager->installedCount()));
    m_missingLabel->setText(QString::number(m_manager->missingCount()));

    m_installAllBtn->setEnabled(m_manager->missingCount() > 0);
}

void DependencyPage::onStatusChanged(const QString& id, int status)
{
    Q_UNUSED(status)
    for (int i = 0; i < m_rows.size(); ++i) {
        if (m_rows[i].id == id) {
            updateRow(i);
            break;
        }
    }
    onScanCompleted(); // refresh counters
}

void DependencyPage::onDownloadProgress(const QString& id, int percent)
{
    for (auto& row : m_rows) {
        if (row.id == id) {
            row.progressBar->setVisible(true);
            row.progressBar->setValue(percent);
            break;
        }
    }
}

void DependencyPage::onInstallFinished(const QString& id, bool success, const QString& errorMsg)
{
    if (!success) {
        QMessageBox::warning(this,
            tr("Installation Failed"),
            tr("Failed to install %1:\n%2").arg(id, errorMsg));
    }

    // The status update will come via onStatusChanged → updateRow
}

void DependencyPage::onRefreshClicked()
{
    if (m_manager) {
        // Block signals during scan to avoid N stale updateRow() calls
        // before the full rebuildRows() replaces everything
        const bool blocked = m_manager->blockSignals(true);
        m_manager->scanAll();
        m_manager->blockSignals(blocked);
        rebuildRows();
    }
}

void DependencyPage::onInstallAllClicked()
{
    if (!m_manager) return;

    const int missing = m_manager->missingCount();
    if (missing == 0) return;

    auto result = QMessageBox::question(this,
        tr("Install All Missing"),
        tr("Download and install %1 missing component(s)?\n\n"
                        "Some installers may require administrator privileges.").arg(missing),
        QMessageBox::Yes | QMessageBox::No);

    if (result == QMessageBox::Yes) {
        m_manager->installAllMissing();
    }
}

// ══════════════════════════════════════════════════════════════════════════════
//  Status helpers
// ══════════════════════════════════════════════════════════════════════════════

QString DependencyPage::statusIcon(int status)
{
    switch (static_cast<Status>(status)) {
    case Status::Installed:        return QStringLiteral("✅");
    case Status::Missing:          return QStringLiteral("❌");
    case Status::UpdateAvailable:  return QStringLiteral("⚠️");
    case Status::Downloading:      return QStringLiteral("⬇️");
    case Status::Installing:       return QStringLiteral("⏳");
    case Status::Error:            return QStringLiteral("🔴");
    default:                       return QStringLiteral("❓");
    }
}

QString DependencyPage::statusText(int status)
{
    switch (static_cast<Status>(status)) {
    case Status::Installed:        return tr("Installed");
    case Status::Missing:          return tr("Missing");
    case Status::UpdateAvailable:  return tr("Update Available");
    case Status::Downloading:      return tr("Downloading…");
    case Status::Installing:       return tr("Installing…");
    case Status::Error:            return tr("Error");
    default:                       return tr("Unknown");
    }
}

QString DependencyPage::statusColor(int status)
{
    switch (static_cast<Status>(status)) {
    case Status::Installed:        return QString::fromLatin1(Theme::AccentGreen);
    case Status::Missing:          return QString::fromLatin1(Theme::AccentRed);
    case Status::UpdateAvailable:  return QString::fromLatin1(Theme::AccentYellow);
    case Status::Downloading:      return QString::fromLatin1(Theme::AccentBlue);
    case Status::Installing:       return QString::fromLatin1(Theme::AccentOrange);
    case Status::Error:            return QString::fromLatin1(Theme::AccentRed);
    default:                       return QString::fromLatin1(Theme::TextSecondary);
    }
}

QString DependencyPage::categoryLabel(int category)
{
    switch (static_cast<Category>(category)) {
    case Category::Network:     return tr("Network");
    case Category::Video:       return tr("Video I/O");
    case Category::Codec:       return tr("Codec");
    case Category::GPU:         return tr("GPU");
    case Category::Hardware:    return tr("Hardware");
    case Category::Application: return tr("Application");
    default:                    return tr("Utility");
    }
}

// ══════════════════════════════════════════════════════════════════════════════
//  Style
// ══════════════════════════════════════════════════════════════════════════════

void DependencyPage::applyStyle()
{
    setStyleSheet(QStringLiteral("DependencyPage { background-color: %1; }")
        .arg(Theme::BgDark));
}

} // namespace ui
