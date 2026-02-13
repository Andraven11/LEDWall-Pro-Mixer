#pragma once

#include <QObject>
#include <QString>
#include <QVector>
#include <QJsonObject>
#include <QMap>

class QNetworkAccessManager;
class QNetworkReply;

namespace core {

// ══════════════════════════════════════════════════════════════════════════════
//  DependencyInfo — metadata for a single managed dependency
// ══════════════════════════════════════════════════════════════════════════════

struct DependencyInfo {
    enum class Status { Unknown, Installed, Missing, UpdateAvailable, Downloading, Installing, Error };
    enum class CheckType { DLL, Registry, Process, Path, Custom };
    enum class Category { Network, Video, Codec, GPU, Hardware, Utility, Application };

    QString   id;
    QString   name;
    QString   minVersion;
    QString   installedVersion;         ///< Detected version (empty if missing)
    QString   downloadUrl;
    QString   sha256;                   ///< Expected hash for download verification
    QStringList installerArgs;          ///< Silent-install command-line arguments
    QString   installAction;            ///< "run" (default) or "extract" for ZIP archives
    QString   extractPath;              ///< Relative path for extract action (from app root)
    QString   vendorFilter;             ///< Only show if detected GPU vendor matches (e.g., "NVIDIA")
    QString   description;              ///< Human-readable description for UI
    bool      manualDownload = false;   ///< True if URL is a landing page (skip auto-download)
    CheckType checkType  = CheckType::DLL;
    QString   checkTarget;              ///< DLL name, registry path, or process name
    Category  category   = Category::Utility;
    bool      required   = false;
    Status    status     = Status::Unknown;
    int       downloadProgress = 0;     ///< 0-100 during download
    QString   errorMessage;
};

// ══════════════════════════════════════════════════════════════════════════════
//  DependencyManager — detect, download, and install external dependencies
// ══════════════════════════════════════════════════════════════════════════════

class DependencyManager : public QObject {
    Q_OBJECT

public:
    explicit DependencyManager(QObject* parent = nullptr);
    ~DependencyManager() override;

    /// Load manifest from local JSON and scan system
    bool initialize();

    /// Shutdown, cancel pending downloads
    void shutdown();

    // ── Query ────────────────────────────────────────────────────
    const QVector<DependencyInfo>& dependencies() const;
    DependencyInfo dependency(const QString& id) const;
    int installedCount() const;
    int missingCount() const;
    int totalCount() const;

    // ── Actions ──────────────────────────────────────────────────
    /// Rescan system for all dependencies
    void scanAll();

    /// Download a single dependency installer
    void download(const QString& id);

    /// Install a previously downloaded dependency (may request UAC elevation)
    void install(const QString& id);

    /// Download + install in sequence
    void downloadAndInstall(const QString& id);

    /// Batch: download + install all missing
    void installAllMissing();

    /// Check remote manifest for updates
    void checkForUpdates();

    /// Self-update the application
    void selfUpdate();

signals:
    /// Emitted after scanAll() completes
    void scanCompleted();

    /// Emitted when a single dependency status changes
    void dependencyStatusChanged(const QString& id, DependencyInfo::Status status);

    /// Download progress for a dependency (0-100)
    void downloadProgress(const QString& id, int percent);

    /// Emitted when a download finishes (success or error)
    void downloadFinished(const QString& id, bool success, const QString& errorMsg);

    /// Emitted when an installation finishes
    void installFinished(const QString& id, bool success, const QString& errorMsg);

    /// Remote update manifest received
    void updateCheckCompleted(int updatesAvailable);

    /// Emitted on errors
    void errorOccurred(const QString& id, const QString& message);

private:
    bool loadManifest(const QString& path);
    DependencyInfo parseEntry(const QJsonObject& obj) const;

    // ── Detection methods (Windows) ──────────────────────────────
    void detectDLL(DependencyInfo& dep);
    void detectRegistry(DependencyInfo& dep);
    void detectProcess(DependencyInfo& dep);
    void detectPath(DependencyInfo& dep);

    // ── Download helpers ─────────────────────────────────────────
    void startDownload(int index);
    void onDownloadProgress(int index, qint64 received, qint64 total);
    void onDownloadFinished(int index, QNetworkReply* reply);
    bool verifySHA256(const QString& filePath, const QString& expected) const;
    QString downloadDir() const;

    // ── Install helpers ──────────────────────────────────────────
    void runInstaller(int index, const QString& installerPath);
    void extractArchive(int index, const QString& archivePath);
    void reDetect(int index);

    int indexById(const QString& id) const;
    void setStatus(int index, DependencyInfo::Status status);

    QVector<DependencyInfo>     m_deps;
    QNetworkAccessManager*      m_network = nullptr;
    QMap<QNetworkReply*, int>   m_activeDownloads;
    bool                        m_initialized = false;
};

} // namespace core
