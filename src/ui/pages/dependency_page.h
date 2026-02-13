#pragma once

#include <QWidget>
#include <QLabel>
#include <QPushButton>
#include <QProgressBar>
#include <QVBoxLayout>
#include <QGridLayout>

namespace core {
class DependencyManager;
struct DependencyInfo;
}

namespace ui {

// ══════════════════════════════════════════════════════════════════════════════
//  DependencyPage — System dependency status & installer page
// ══════════════════════════════════════════════════════════════════════════════

class DependencyPage : public QWidget {
    Q_OBJECT

public:
    explicit DependencyPage(QWidget* parent = nullptr);
    ~DependencyPage() override;

    void setDependencyManager(core::DependencyManager* manager);

private slots:
    void onScanCompleted();
    void onStatusChanged(const QString& id, int status);
    void onDownloadProgress(const QString& id, int percent);
    void onInstallFinished(const QString& id, bool success, const QString& errorMsg);
    void onRefreshClicked();
    void onInstallAllClicked();

private:
    struct DependencyRow {
        QString   id;
        QLabel*   iconLabel    = nullptr;
        QLabel*   nameLabel    = nullptr;
        QLabel*   versionLabel = nullptr;
        QLabel*   statusLabel  = nullptr;
        QPushButton* actionBtn = nullptr;
        QProgressBar* progressBar = nullptr;
    };

    QWidget* createHeaderPanel();
    QWidget* createDependencyList();
    QWidget* createSummaryPanel();
    void     rebuildRows();
    void     updateRow(int index);
    void     applyStyle();

    static QString statusIcon(int status);
    static QString statusText(int status);
    static QString statusColor(int status);
    static QString categoryLabel(int category);

    core::DependencyManager* m_manager = nullptr;

    // Summary labels
    QLabel* m_installedLabel = nullptr;
    QLabel* m_missingLabel   = nullptr;
    QLabel* m_totalLabel     = nullptr;

    // Controls
    QPushButton* m_refreshBtn    = nullptr;
    QPushButton* m_installAllBtn = nullptr;

    // Dependency rows
    QVector<DependencyRow> m_rows;
    QVBoxLayout* m_listLayout = nullptr;
};

} // namespace ui
