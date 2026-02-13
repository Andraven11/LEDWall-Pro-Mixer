#include "core/dependency_manager.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QStandardPaths>

#ifdef Q_OS_WIN
#include <windows.h>
#include <tlhelp32.h>
#endif

#include "core/logger.h"

namespace core {

// ══════════════════════════════════════════════════════════════════════════════
//  Construction / destruction
// ══════════════════════════════════════════════════════════════════════════════

DependencyManager::DependencyManager(QObject* parent)
    : QObject(parent)
{
}

DependencyManager::~DependencyManager()
{
    shutdown();
}

// ══════════════════════════════════════════════════════════════════════════════
//  Initialization
// ══════════════════════════════════════════════════════════════════════════════

bool DependencyManager::initialize()
{
    if (m_initialized)
        return true;

    m_network = new QNetworkAccessManager(this);

    // Load local manifest from config/dependencies.json
    const QString manifestPath = QCoreApplication::applicationDirPath()
        + QStringLiteral("/../config/dependencies.json");

    // Also check relative to source tree (development mode)
    QString resolvedPath = manifestPath;
    if (!QFile::exists(resolvedPath)) {
        resolvedPath = QCoreApplication::applicationDirPath()
            + QStringLiteral("/../../config/dependencies.json");
    }
    if (!QFile::exists(resolvedPath)) {
        // Try current working directory
        resolvedPath = QStringLiteral("config/dependencies.json");
    }

    if (!loadManifest(resolvedPath)) {
        Logger::warn("Dependency manifest not found — dependency manager will be empty");
        // Not fatal — manager works with empty list
    }

    // Initial system scan
    scanAll();

    m_initialized = true;
    Logger::info(QStringLiteral("DependencyManager initialized: %1 dependencies (%2 installed, %3 missing)")
        .arg(totalCount())
        .arg(installedCount())
        .arg(missingCount()));
    return true;
}

void DependencyManager::shutdown()
{
    if (!m_initialized)
        return;

    // Cancel all active downloads — copy keys first to avoid iterator
    // invalidation (abort() synchronously emits finished(), whose lambda
    // calls m_activeDownloads.remove()).
    const auto pendingReplies = m_activeDownloads.keys();
    m_activeDownloads.clear();
    for (auto* reply : pendingReplies) {
        if (reply) {
            reply->blockSignals(true);
            reply->abort();
            reply->deleteLater();
        }
    }

    m_initialized = false;
    Logger::info("DependencyManager shutdown");
}

// ══════════════════════════════════════════════════════════════════════════════
//  Manifest loading
// ══════════════════════════════════════════════════════════════════════════════

bool DependencyManager::loadManifest(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        Logger::warn(QStringLiteral("Cannot open dependency manifest: %1").arg(path));
        return false;
    }

    QJsonParseError err;
    const auto doc = QJsonDocument::fromJson(file.readAll(), &err);
    file.close();

    if (err.error != QJsonParseError::NoError) {
        Logger::error(QStringLiteral("Dependency manifest parse error: %1").arg(err.errorString()));
        return false;
    }

    const auto root = doc.object();
    const auto deps = root.value(QStringLiteral("dependencies")).toArray();

    m_deps.clear();
    m_deps.reserve(deps.size());

    for (const auto& val : deps) {
        m_deps.append(parseEntry(val.toObject()));
    }

    Logger::info(QStringLiteral("Loaded %1 dependency definitions from manifest").arg(m_deps.size()));
    return true;
}

DependencyInfo DependencyManager::parseEntry(const QJsonObject& obj) const
{
    DependencyInfo dep;
    dep.id          = obj.value(QStringLiteral("id")).toString();
    dep.name        = obj.value(QStringLiteral("name")).toString();
    dep.minVersion  = obj.value(QStringLiteral("minVersion")).toString();
    dep.downloadUrl = obj.value(QStringLiteral("downloadUrl")).toString();
    dep.sha256        = obj.value(QStringLiteral("sha256")).toString();
    dep.checkTarget   = obj.value(QStringLiteral("checkTarget")).toString();
    dep.required      = obj.value(QStringLiteral("required")).toBool(false);
    dep.installAction = obj.value(QStringLiteral("installAction")).toString(QStringLiteral("run")).toLower();
    dep.extractPath   = obj.value(QStringLiteral("extractPath")).toString();
    dep.vendorFilter  = obj.value(QStringLiteral("vendorFilter")).toString();
    dep.description   = obj.value(QStringLiteral("description")).toString();
    dep.manualDownload = obj.value(QStringLiteral("manualDownload")).toBool(false);

    // Parse installer args
    const auto args = obj.value(QStringLiteral("installerArgs")).toArray();
    for (const auto& a : args) {
        dep.installerArgs.append(a.toString());
    }

    // Parse check type
    const QString ct = obj.value(QStringLiteral("checkType")).toString().toLower();
    if (ct == QLatin1String("dll"))           dep.checkType = DependencyInfo::CheckType::DLL;
    else if (ct == QLatin1String("registry")) dep.checkType = DependencyInfo::CheckType::Registry;
    else if (ct == QLatin1String("process"))  dep.checkType = DependencyInfo::CheckType::Process;
    else if (ct == QLatin1String("path"))     dep.checkType = DependencyInfo::CheckType::Path;
    else                                      dep.checkType = DependencyInfo::CheckType::Custom;

    // Parse category
    const QString cat = obj.value(QStringLiteral("category")).toString().toLower();
    if (cat == QLatin1String("network"))       dep.category = DependencyInfo::Category::Network;
    else if (cat == QLatin1String("video"))     dep.category = DependencyInfo::Category::Video;
    else if (cat == QLatin1String("codec"))     dep.category = DependencyInfo::Category::Codec;
    else if (cat == QLatin1String("gpu"))       dep.category = DependencyInfo::Category::GPU;
    else if (cat == QLatin1String("hardware"))  dep.category = DependencyInfo::Category::Hardware;
    else if (cat == QLatin1String("application")) dep.category = DependencyInfo::Category::Application;
    else                                       dep.category = DependencyInfo::Category::Utility;

    return dep;
}

// ══════════════════════════════════════════════════════════════════════════════
//  Query
// ══════════════════════════════════════════════════════════════════════════════

const QVector<DependencyInfo>& DependencyManager::dependencies() const
{
    return m_deps;
}

DependencyInfo DependencyManager::dependency(const QString& id) const
{
    const int idx = indexById(id);
    return (idx >= 0) ? m_deps.at(idx) : DependencyInfo{};
}

int DependencyManager::installedCount() const
{
    int count = 0;
    for (const auto& d : m_deps) {
        if (d.status == DependencyInfo::Status::Installed ||
            d.status == DependencyInfo::Status::UpdateAvailable) {
            ++count;
        }
    }
    return count;
}

int DependencyManager::missingCount() const
{
    int count = 0;
    for (const auto& d : m_deps) {
        if (d.status == DependencyInfo::Status::Missing) {
            ++count;
        }
    }
    return count;
}

int DependencyManager::totalCount() const
{
    return m_deps.size();
}

// ══════════════════════════════════════════════════════════════════════════════
//  System scan
// ══════════════════════════════════════════════════════════════════════════════

void DependencyManager::scanAll()
{
    for (int i = 0; i < m_deps.size(); ++i) {
        auto& dep = m_deps[i];
        dep.errorMessage.clear();

        switch (dep.checkType) {
        case DependencyInfo::CheckType::DLL:      detectDLL(dep);      break;
        case DependencyInfo::CheckType::Registry:  detectRegistry(dep); break;
        case DependencyInfo::CheckType::Process:   detectProcess(dep);  break;
        case DependencyInfo::CheckType::Path:      detectPath(dep);     break;
        case DependencyInfo::CheckType::Custom:
            dep.status = DependencyInfo::Status::Unknown;
            break;
        }

        emit dependencyStatusChanged(dep.id, dep.status);
    }

    emit scanCompleted();
}

// ── Detection: DLL probe ─────────────────────────────────────────────────────

void DependencyManager::detectDLL(DependencyInfo& dep)
{
#ifdef Q_OS_WIN
    const std::wstring wname = dep.checkTarget.toStdWString();
    HMODULE hMod = LoadLibraryExW(wname.c_str(), nullptr,
                                  LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    if (hMod) {
        FreeLibrary(hMod);
        dep.status = DependencyInfo::Status::Installed;
        dep.installedVersion = dep.minVersion; // Exact version needs API-specific queries
        Logger::debug(QStringLiteral("DLL found: %1").arg(dep.checkTarget));
    } else {
        dep.status = DependencyInfo::Status::Missing;
        Logger::debug(QStringLiteral("DLL missing: %1").arg(dep.checkTarget));
    }
#else
    Q_UNUSED(dep)
    dep.status = DependencyInfo::Status::Unknown;
#endif
}

// ── Detection: Registry ──────────────────────────────────────────────────────

void DependencyManager::detectRegistry(DependencyInfo& dep)
{
#ifdef Q_OS_WIN
    // checkTarget format: "HKLM\\SOFTWARE\\Vendor\\Product"
    const QString target = dep.checkTarget;
    HKEY rootKey = HKEY_LOCAL_MACHINE;

    QString subKey = target;
    if (subKey.startsWith(QLatin1String("HKLM\\"))) {
        rootKey = HKEY_LOCAL_MACHINE;
        subKey = subKey.mid(5);
    } else if (subKey.startsWith(QLatin1String("HKCU\\"))) {
        rootKey = HKEY_CURRENT_USER;
        subKey = subKey.mid(5);
    }

    HKEY hKey = nullptr;
    LONG result = RegOpenKeyExW(rootKey, subKey.toStdWString().c_str(),
                                0, KEY_READ | KEY_WOW64_64KEY, &hKey);
    if (result == ERROR_SUCCESS) {
        // Try to read "Version" or "DisplayVersion" value
        wchar_t versionBuf[256] = {};
        DWORD bufSize = sizeof(versionBuf);
        DWORD type = 0;

        if (RegQueryValueExW(hKey, L"Version", nullptr, &type,
                             reinterpret_cast<LPBYTE>(versionBuf), &bufSize) == ERROR_SUCCESS
            && (type == REG_SZ || type == REG_EXPAND_SZ)) {
            dep.installedVersion = QString::fromWCharArray(versionBuf);
        } else {
            // Reset bufSize — RegQueryValueExW may have modified it
            bufSize = sizeof(versionBuf);
            type = 0;
            if (RegQueryValueExW(hKey, L"DisplayVersion", nullptr, &type,
                                    reinterpret_cast<LPBYTE>(versionBuf), &bufSize) == ERROR_SUCCESS
                && (type == REG_SZ || type == REG_EXPAND_SZ)) {
                dep.installedVersion = QString::fromWCharArray(versionBuf);
            }
        }

        RegCloseKey(hKey);
        dep.status = DependencyInfo::Status::Installed;
        Logger::debug(QStringLiteral("Registry key found: %1").arg(target));
    } else {
        dep.status = DependencyInfo::Status::Missing;
        Logger::debug(QStringLiteral("Registry key missing: %1").arg(target));
    }
#else
    Q_UNUSED(dep)
    dep.status = DependencyInfo::Status::Unknown;
#endif
}

// ── Detection: Process ───────────────────────────────────────────────────────

void DependencyManager::detectProcess(DependencyInfo& dep)
{
#ifdef Q_OS_WIN
    const std::wstring processName = dep.checkTarget.toStdWString();
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) {
        dep.status = DependencyInfo::Status::Unknown;
        return;
    }

    PROCESSENTRY32W pe;
    pe.dwSize = sizeof(pe);
    bool found = false;

    if (Process32FirstW(snapshot, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, processName.c_str()) == 0) {
                found = true;
                break;
            }
        } while (Process32NextW(snapshot, &pe));
    }
    CloseHandle(snapshot);

    dep.status = found ? DependencyInfo::Status::Installed
                       : DependencyInfo::Status::Missing;
    Logger::debug(QStringLiteral("Process %1: %2")
        .arg(dep.checkTarget, found ? QStringLiteral("running") : QStringLiteral("not found")));
#else
    Q_UNUSED(dep)
    dep.status = DependencyInfo::Status::Unknown;
#endif
}

// ── Detection: PATH scan ─────────────────────────────────────────────────────

void DependencyManager::detectPath(DependencyInfo& dep)
{
    const QString exe = dep.checkTarget;
    const QString resolved = QStandardPaths::findExecutable(exe);

    if (!resolved.isEmpty()) {
        dep.status = DependencyInfo::Status::Installed;
        dep.installedVersion = dep.minVersion;
        Logger::debug(QStringLiteral("Found in PATH: %1 → %2").arg(exe, resolved));
    } else {
        dep.status = DependencyInfo::Status::Missing;
        Logger::debug(QStringLiteral("Not found in PATH: %1").arg(exe));
    }
}

// ══════════════════════════════════════════════════════════════════════════════
//  Download
// ══════════════════════════════════════════════════════════════════════════════

void DependencyManager::download(const QString& id)
{
    const int idx = indexById(id);
    if (idx < 0) return;

    startDownload(idx);
}

void DependencyManager::startDownload(int index)
{
    auto& dep = m_deps[index];
    if (dep.downloadUrl.isEmpty()) {
        dep.errorMessage = QStringLiteral("No download URL configured");
        setStatus(index, DependencyInfo::Status::Error);
        emit errorOccurred(dep.id, dep.errorMessage);
        return;
    }

    if (dep.manualDownload) {
        dep.errorMessage = QStringLiteral("Manual download required — visit %1").arg(dep.downloadUrl);
        setStatus(index, DependencyInfo::Status::Error);
        emit errorOccurred(dep.id, dep.errorMessage);
        Logger::info(QStringLiteral("Skipping auto-download for %1 (landing page URL)").arg(dep.name));
        return;
    }

    setStatus(index, DependencyInfo::Status::Downloading);
    dep.downloadProgress = 0;

    QNetworkRequest req(QUrl(dep.downloadUrl));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setHeader(QNetworkRequest::UserAgentHeader,
                  QStringLiteral("LEDWallProMixer/%1").arg(QCoreApplication::applicationVersion()));
    req.setTransferTimeout(60000);  // 60-second download timeout (Qt 5.15+)

    QNetworkReply* reply = m_network->get(req);
    m_activeDownloads.insert(reply, index);

    connect(reply, &QNetworkReply::downloadProgress, this,
        [this, index](qint64 received, qint64 total) {
            onDownloadProgress(index, received, total);
        });

    connect(reply, &QNetworkReply::finished, this,
        [this, index, reply]() {
            onDownloadFinished(index, reply);
        });

    Logger::info(QStringLiteral("Downloading %1 from %2").arg(dep.name, dep.downloadUrl));
}

void DependencyManager::onDownloadProgress(int index, qint64 received, qint64 total)
{
    if (index < 0 || index >= m_deps.size()) return;

    const int pct = (total > 0) ? static_cast<int>(received * 100 / total) : 0;
    m_deps[index].downloadProgress = pct;
    emit downloadProgress(m_deps[index].id, pct);
}

void DependencyManager::onDownloadFinished(int index, QNetworkReply* reply)
{
    m_activeDownloads.remove(reply);
    reply->deleteLater();

    if (index < 0 || index >= m_deps.size()) return;

    auto& dep = m_deps[index];

    if (reply->error() != QNetworkReply::NoError) {
        dep.errorMessage = reply->errorString();
        setStatus(index, DependencyInfo::Status::Error);
        emit downloadFinished(dep.id, false, dep.errorMessage);
        Logger::error(QStringLiteral("Download failed for %1: %2").arg(dep.name, dep.errorMessage));
        return;
    }

    // Save to temp directory
    const QString dir = downloadDir();
    QDir().mkpath(dir);

    const QUrl url(dep.downloadUrl);
    const QString fileName = url.fileName();
    const QString filePath = dir + QStringLiteral("/") + fileName;

    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly)) {
        dep.errorMessage = QStringLiteral("Cannot write to %1").arg(filePath);
        setStatus(index, DependencyInfo::Status::Error);
        emit downloadFinished(dep.id, false, dep.errorMessage);
        return;
    }

    const QByteArray data = reply->readAll();
    if (data.isEmpty()) {
        dep.errorMessage = QStringLiteral("Download returned empty body");
        setStatus(index, DependencyInfo::Status::Error);
        file.close();
        QFile::remove(filePath);
        emit downloadFinished(dep.id, false, dep.errorMessage);
        return;
    }

    const qint64 written = file.write(data);
    file.close();

    if (written != data.size()) {
        dep.errorMessage = QStringLiteral("Disk write failed (wrote %1 of %2 bytes)").arg(written).arg(data.size());
        setStatus(index, DependencyInfo::Status::Error);
        QFile::remove(filePath);
        emit downloadFinished(dep.id, false, dep.errorMessage);
        return;
    }

    // Verify SHA-256 if provided
    if (!dep.sha256.isEmpty()) {
        if (!verifySHA256(filePath, dep.sha256)) {
            dep.errorMessage = QStringLiteral("SHA-256 verification failed");
            setStatus(index, DependencyInfo::Status::Error);
            QFile::remove(filePath);
            emit downloadFinished(dep.id, false, dep.errorMessage);
            Logger::error(QStringLiteral("SHA-256 mismatch for %1").arg(dep.name));
            return;
        }
        Logger::info(QStringLiteral("SHA-256 verified OK for %1").arg(dep.name));
    } else {
        Logger::warn(QStringLiteral("SHA-256 hash not available for %1 — skipping integrity check")
            .arg(dep.name));
    }

    dep.downloadProgress = 100;
    Logger::info(QStringLiteral("Download complete: %1 → %2").arg(dep.name, filePath));
    emit downloadFinished(dep.id, true, QString());
}

bool DependencyManager::verifySHA256(const QString& filePath, const QString& expected) const
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly))
        return false;

    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!hash.addData(&file))
        return false;

    const QString actual = QString::fromLatin1(hash.result().toHex());
    return (actual.compare(expected, Qt::CaseInsensitive) == 0);
}

QString DependencyManager::downloadDir() const
{
    return QStandardPaths::writableLocation(QStandardPaths::TempLocation)
        + QStringLiteral("/LEDWallProMixer/downloads");
}

// ══════════════════════════════════════════════════════════════════════════════
//  Install
// ══════════════════════════════════════════════════════════════════════════════

void DependencyManager::install(const QString& id)
{
    const int idx = indexById(id);
    if (idx < 0) return;

    const auto& dep = m_deps.at(idx);

    // Locate the downloaded installer
    const QUrl url(dep.downloadUrl);
    const QString fileName = url.fileName();
    const QString installerPath = downloadDir() + QStringLiteral("/") + fileName;

    if (!QFile::exists(installerPath)) {
        m_deps[idx].errorMessage = QStringLiteral("Installer not found: %1").arg(installerPath);
        setStatus(idx, DependencyInfo::Status::Error);
        emit installFinished(dep.id, false, m_deps[idx].errorMessage);
        return;
    }

    runInstaller(idx, installerPath);
}

void DependencyManager::runInstaller(int index, const QString& installerPath)
{
    auto& dep = m_deps[index];
    setStatus(index, DependencyInfo::Status::Installing);

    Logger::info(QStringLiteral("Installing %1 from %2").arg(dep.name, installerPath));

    // ── ZIP extraction path ──────────────────────────────────────
    if (dep.installAction == QLatin1String("extract")) {
        extractArchive(index, installerPath);
        return;
    }

    auto* process = new QProcess(this);
    const QString depId = dep.id;

    connect(process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
        this, [this, index, depId, process](int exitCode, QProcess::ExitStatus exitStatus) {
            process->deleteLater();

            if (index < 0 || index >= m_deps.size()) return;

            auto& d = m_deps[index];
            if (exitStatus == QProcess::NormalExit && exitCode == 0) {
                Logger::info(QStringLiteral("Installation succeeded: %1").arg(d.name));
                reDetect(index);
                emit dependencyStatusChanged(depId, d.status);
                emit installFinished(depId, true, QString());
            } else {
                d.errorMessage = QStringLiteral("Installer exited with code %1").arg(exitCode);
                setStatus(index, DependencyInfo::Status::Error);
                Logger::error(QStringLiteral("Installation failed for %1: exit code %2")
                    .arg(d.name).arg(exitCode));
                emit installFinished(depId, false, d.errorMessage);
            }
        });

    connect(process, &QProcess::errorOccurred,
        this, [this, index, depId, process](QProcess::ProcessError error) {
            Q_UNUSED(error)
            process->deleteLater();
            if (index < 0 || index >= m_deps.size()) return;

            auto& d = m_deps[index];
            d.errorMessage = QStringLiteral("Failed to start installer: %1").arg(process->errorString());
            setStatus(index, DependencyInfo::Status::Error);
            emit installFinished(depId, false, d.errorMessage);
        });

#ifdef Q_OS_WIN
    // QProcess starts the installer via cmd.exe — if the installer manifest
    // requires elevation, Windows will show a UAC prompt automatically.
    // For true programmatic elevation use ShellExecuteEx with "runas" verb (future).
    process->setProgram(QStringLiteral("cmd.exe"));
    QStringList cmdArgs;
    cmdArgs << QStringLiteral("/c") << installerPath;
    cmdArgs.append(dep.installerArgs);
    process->setArguments(cmdArgs);
#else
    process->setProgram(installerPath);
    process->setArguments(dep.installerArgs);
#endif

    process->start();
}

void DependencyManager::extractArchive(int index, const QString& archivePath)
{
    auto& dep = m_deps[index];
    const QString depId = dep.id;

    // Resolve extraction target directory relative to the application root
    QString targetDir;
    if (dep.extractPath.isEmpty()) {
        targetDir = QCoreApplication::applicationDirPath();
    } else {
        // Support both relative (from source root) and absolute paths
        QDir baseDir(QCoreApplication::applicationDirPath() + QStringLiteral("/../.."));
        targetDir = baseDir.absoluteFilePath(dep.extractPath);
    }
    QDir().mkpath(targetDir);

    Logger::info(QStringLiteral("Extracting %1 → %2").arg(dep.name, targetDir));

#ifdef Q_OS_WIN
    // Use PowerShell Expand-Archive for reliable ZIP extraction
    auto* process = new QProcess(this);

    connect(process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
        this, [this, index, depId, archivePath, process](int exitCode, QProcess::ExitStatus exitStatus) {
            process->deleteLater();

            if (index < 0 || index >= m_deps.size()) return;
            auto& d = m_deps[index];

            if (exitStatus == QProcess::NormalExit && exitCode == 0) {
                Logger::info(QStringLiteral("Extraction succeeded: %1").arg(d.name));
                reDetect(index);
                // Clean up downloaded archive
                QFile::remove(archivePath);
                emit dependencyStatusChanged(depId, d.status);
                emit installFinished(depId, true, QString());
            } else {
                const QString errOutput = process->readAllStandardError();
                d.errorMessage = QStringLiteral("Extraction failed (exit %1): %2").arg(exitCode).arg(errOutput.left(200));
                setStatus(index, DependencyInfo::Status::Error);
                Logger::error(QStringLiteral("Extraction failed for %1: exit code %2").arg(d.name).arg(exitCode));
                emit installFinished(depId, false, d.errorMessage);
            }
        });

    connect(process, &QProcess::errorOccurred,
        this, [this, index, depId, process](QProcess::ProcessError /*error*/) {
            process->deleteLater();
            if (index < 0 || index >= m_deps.size()) return;

            auto& d = m_deps[index];
            d.errorMessage = QStringLiteral("Failed to start extraction: %1").arg(process->errorString());
            setStatus(index, DependencyInfo::Status::Error);
            emit installFinished(depId, false, d.errorMessage);
        });

    process->setProgram(QStringLiteral("powershell.exe"));
    process->setArguments({
        QStringLiteral("-NoProfile"),
        QStringLiteral("-ExecutionPolicy"), QStringLiteral("Bypass"),
        QStringLiteral("-Command"),
        QStringLiteral("Expand-Archive -Path '%1' -DestinationPath '%2' -Force")
            .arg(QString(archivePath).replace(QLatin1Char('\''), QStringLiteral("''")),
                 QString(targetDir).replace(QLatin1Char('\''), QStringLiteral("''")))
    });
    process->start();
#else
    // Unix: use unzip (async, same pattern as Windows)
    auto* process = new QProcess(this);

    connect(process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
        this, [this, index, depId, archivePath, process](int exitCode, QProcess::ExitStatus exitStatus) {
            process->deleteLater();

            if (index < 0 || index >= m_deps.size()) return;
            auto& d = m_deps[index];

            if (exitStatus == QProcess::NormalExit && exitCode == 0) {
                Logger::info(QStringLiteral("Extraction succeeded: %1").arg(d.name));
                reDetect(index);
                QFile::remove(archivePath);
                emit dependencyStatusChanged(depId, d.status);
                emit installFinished(depId, true, QString());
            } else {
                d.errorMessage = QStringLiteral("unzip failed with code %1").arg(exitCode);
                setStatus(index, DependencyInfo::Status::Error);
                emit installFinished(depId, false, d.errorMessage);
            }
        });

    connect(process, &QProcess::errorOccurred,
        this, [this, index, depId, process](QProcess::ProcessError /*error*/) {
            process->deleteLater();
            if (index < 0 || index >= m_deps.size()) return;

            auto& d = m_deps[index];
            d.errorMessage = QStringLiteral("Failed to start unzip: %1").arg(process->errorString());
            setStatus(index, DependencyInfo::Status::Error);
            emit installFinished(depId, false, d.errorMessage);
        });

    process->setProgram(QStringLiteral("unzip"));
    process->setArguments({QStringLiteral("-o"), archivePath, QStringLiteral("-d"), targetDir});
    process->start();
#endif
}

void DependencyManager::reDetect(int index)
{
    if (index < 0 || index >= m_deps.size()) return;

    auto& dep = m_deps[index];
    switch (dep.checkType) {
    case DependencyInfo::CheckType::DLL:      detectDLL(dep);      break;
    case DependencyInfo::CheckType::Registry:  detectRegistry(dep); break;
    case DependencyInfo::CheckType::Process:   detectProcess(dep);  break;
    case DependencyInfo::CheckType::Path:      detectPath(dep);     break;
    case DependencyInfo::CheckType::Custom:
        dep.status = DependencyInfo::Status::Installed;
        break;
    }
}

void DependencyManager::downloadAndInstall(const QString& id)
{
    const int idx = indexById(id);
    if (idx < 0) return;

    // Chain: download → on finish → install
    connect(this, &DependencyManager::downloadFinished, this,
        [this, id](const QString& finishedId, bool success, const QString& /*errorMsg*/) {
            if (finishedId == id && success) {
                install(id);
            }
        }, Qt::SingleShotConnection);

    download(id);
}

void DependencyManager::installAllMissing()
{
    for (const auto& dep : m_deps) {
        if (dep.status == DependencyInfo::Status::Missing) {
            downloadAndInstall(dep.id);
        }
    }
}

// ══════════════════════════════════════════════════════════════════════════════
//  Updates
// ══════════════════════════════════════════════════════════════════════════════

void DependencyManager::checkForUpdates()
{
    // Future: fetch remote manifest and compare versions
    Logger::info("Check for updates: not yet implemented (requires remote manifest server)");
    emit updateCheckCompleted(0);
}

void DependencyManager::selfUpdate()
{
    // Future: WinSparkle or Qt IFW integration
    Logger::info("Self-update: not yet implemented");
}

// ══════════════════════════════════════════════════════════════════════════════
//  Helpers
// ══════════════════════════════════════════════════════════════════════════════

int DependencyManager::indexById(const QString& id) const
{
    for (int i = 0; i < m_deps.size(); ++i) {
        if (m_deps[i].id == id)
            return i;
    }
    return -1;
}

void DependencyManager::setStatus(int index, DependencyInfo::Status status)
{
    if (index < 0 || index >= m_deps.size()) return;

    m_deps[index].status = status;
    emit dependencyStatusChanged(m_deps[index].id, status);
}

} // namespace core
