#include "core/project_manager.h"
#include "core/logger.h"
#include "video/input_manager.h"
#include "video/input_source.h"
#include "video/file_input_source.h"
#include "video/image_input_source.h"
#include "compositing/mix_bus.h"
#include "audio/audio_mixer.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QJsonDocument>
#include <QJsonArray>
#include <QSettings>
#include <QStandardPaths>

namespace core {

// ══════════════════════════════════════════════════════════════════════════════
//  ProjectManager
// ══════════════════════════════════════════════════════════════════════════════

ProjectManager::ProjectManager(QObject* parent)
    : QObject(parent)
    , m_autoSaveTimer(new QTimer(this))
{
    m_autoSaveTimer->setTimerType(Qt::CoarseTimer);
    m_autoSaveTimer->setInterval(kAutoSaveIntervalMs);
    connect(m_autoSaveTimer, &QTimer::timeout, this, &ProjectManager::onAutoSaveTick);
}

ProjectManager::~ProjectManager() {
    shutdown();
}

// ── Lifecycle ────────────────────────────────────────────────────────────────

bool ProjectManager::initialize() {
    if (m_initialized) return true;
    loadRecentFiles();
    m_initialized = true;
    Logger::info("ProjectManager initialised");

    if (m_autoSaveEnabled) {
        m_autoSaveTimer->start();
    }
    return true;
}

void ProjectManager::shutdown() {
    if (!m_initialized) return;
    m_autoSaveTimer->stop();
    saveRecentFiles();
    m_initialized = false;
    Logger::info("ProjectManager shut down");
}

// ── Subsystem references ─────────────────────────────────────────────────────

void ProjectManager::setInputManager(std::shared_ptr<video::InputManager> mgr) {
    m_inputManager = std::move(mgr);
}

void ProjectManager::setMixBus(compositing::MixBus* bus) {
    m_mixBus = bus;
}

void ProjectManager::setAudioMixer(audio::AudioMixer* mixer) {
    m_audioMixer = mixer;
}

// ── Project I/O ──────────────────────────────────────────────────────────────

bool ProjectManager::newProject() {
    m_currentPath.clear();
    m_modified = false;
    emit modifiedChanged(false);
    emit projectClosed();
    Logger::info("New project created");
    return true;
}

bool ProjectManager::openProject(const QString& filePath) {
    if (filePath.isEmpty()) return false;

    QJsonObject root = readFromFile(filePath);
    if (root.isEmpty()) {
        Logger::error(QStringLiteral("Failed to read project file: %1").arg(filePath));
        return false;
    }

    // Validate format
    int version = root.value("formatVersion").toInt(0);
    if (version < 1) {
        Logger::error(QStringLiteral("Unsupported project format version: %1").arg(version));
        return false;
    }

    if (!deserializeProject(root)) {
        Logger::error(QStringLiteral("Failed to deserialise project: %1").arg(filePath));
        return false;
    }

    m_currentPath = filePath;
    m_modified = false;
    addToRecentFiles(filePath);

    emit modifiedChanged(false);
    emit projectOpened(filePath);
    Logger::info(QStringLiteral("Project opened: %1").arg(filePath));
    return true;
}

bool ProjectManager::saveProject() {
    if (m_currentPath.isEmpty()) return false;
    return saveProjectAs(m_currentPath);
}

bool ProjectManager::saveProjectAs(const QString& filePath) {
    if (filePath.isEmpty()) return false;

    QJsonObject data = serializeProject();
    if (!writeToFile(filePath, data)) {
        Logger::error(QStringLiteral("Failed to save project: %1").arg(filePath));
        return false;
    }

    m_currentPath = filePath;
    m_modified = false;
    addToRecentFiles(filePath);

    emit modifiedChanged(false);
    emit projectSaved(filePath);
    Logger::info(QStringLiteral("Project saved: %1").arg(filePath));
    return true;
}

// ── Auto-save ────────────────────────────────────────────────────────────────

void ProjectManager::setAutoSaveEnabled(bool enabled) {
    m_autoSaveEnabled = enabled;
    if (enabled && m_initialized)
        m_autoSaveTimer->start();
    else
        m_autoSaveTimer->stop();
}

void ProjectManager::setAutoSaveInterval(int ms) {
    m_autoSaveTimer->setInterval(ms);
}

void ProjectManager::onAutoSaveTick() {
    if (!m_modified) return;

    QString path = m_currentPath.isEmpty() ? autoSavePath() : m_currentPath;
    QJsonObject data = serializeProject();
    if (writeToFile(path, data)) {
        Logger::debug(QStringLiteral("Auto-saved to %1").arg(path));
    }
}

QString ProjectManager::autoSavePath() const {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + "/autosave.lpm";
}

// ── Recent files ─────────────────────────────────────────────────────────────

QStringList ProjectManager::recentFiles() const {
    return m_recentFiles;
}

void ProjectManager::clearRecentFiles() {
    m_recentFiles.clear();
    saveRecentFiles();
    emit recentFilesChanged();
}

void ProjectManager::addToRecentFiles(const QString& path) {
    m_recentFiles.removeAll(path);
    m_recentFiles.prepend(path);
    while (m_recentFiles.size() > kMaxRecentFiles)
        m_recentFiles.removeLast();

    saveRecentFiles();
    emit recentFilesChanged();
}

void ProjectManager::loadRecentFiles() {
    QSettings settings;
    int count = settings.beginReadArray("recentProjects");
    m_recentFiles.clear();
    for (int i = 0; i < count && i < kMaxRecentFiles; ++i) {
        settings.setArrayIndex(i);
        QString path = settings.value("path").toString();
        if (QFile::exists(path))
            m_recentFiles.append(path);
    }
    settings.endArray();
}

void ProjectManager::saveRecentFiles() const {
    QSettings settings;
    settings.beginWriteArray("recentProjects", m_recentFiles.size());
    for (int i = 0; i < m_recentFiles.size(); ++i) {
        settings.setArrayIndex(i);
        settings.setValue("path", m_recentFiles.at(i));
    }
    settings.endArray();
}

// ── Query ────────────────────────────────────────────────────────────────────

QString ProjectManager::projectName() const {
    if (m_currentPath.isEmpty()) return QStringLiteral("Untitled");
    return QFileInfo(m_currentPath).completeBaseName();
}

void ProjectManager::markModified() {
    if (!m_modified) {
        m_modified = true;
        emit modifiedChanged(true);
    }
}

// ── Serialization ────────────────────────────────────────────────────────────

QJsonObject ProjectManager::serializeProject() const {
    QJsonObject root;
    root["formatVersion"] = kFormatVersion;
    root["appVersion"]    = QCoreApplication::applicationVersion();
    root["projectName"]   = projectName();

    // ── Input sources ──
    QJsonArray sources;
    if (m_inputManager) {
        const QStringList ids = m_inputManager->sourceIds();
        for (const QString& id : ids) {
            auto* src = m_inputManager->source(id);
            if (!src) continue;
            QJsonObject srcObj;
            srcObj["id"]   = src->id();
            srcObj["name"] = src->name();
            srcObj["type"] = static_cast<int>(src->type());

            // Extract file path from concrete source types
            QString path;
            if (auto* fileSrc = qobject_cast<video::FileInputSource*>(src))
                path = fileSrc->filePath();
            else if (auto* imgSrc = qobject_cast<video::ImageInputSource*>(src))
                path = imgSrc->filePath();
            srcObj["path"] = path;

            sources.append(srcObj);
        }
    }
    root["sources"] = sources;

    // ── Mix bus (scenes, layers, transitions) ──
    if (m_mixBus) {
        root["mixBus"] = m_mixBus->toJson();
    } else {
        root["mixBus"] = QJsonObject{};
    }

    // ── Audio mixer (channel levels, routing) ──
    if (m_audioMixer) {
        root["audio"] = m_audioMixer->toJson();
    } else {
        root["audio"] = QJsonObject{};
    }

    // ── Effects are serialized per-layer inside mixBus ──
    root["effects"]   = QJsonObject{};
    root["outputs"]   = QJsonObject{};
    root["ai"]        = QJsonObject{};

    return root;
}

bool ProjectManager::deserializeProject(const QJsonObject& root) {
    // ── Input sources ──
    if (m_inputManager) {
        // Remove existing sources
        const QStringList existingIds = m_inputManager->sourceIds();
        for (const QString& id : existingIds)
            m_inputManager->removeSource(id);

        QJsonArray sources = root.value("sources").toArray();
        for (const auto& val : sources) {
            QJsonObject srcObj = val.toObject();
            QString path = srcObj.value("path").toString();
            QString name = srcObj.value("name").toString();
            int typeInt  = srcObj.value("type").toInt(0);

            if (path.isEmpty()) continue;

            auto srcType = static_cast<video::InputSourceType>(typeInt);
            switch (srcType) {
                case video::InputSourceType::Image:
                    m_inputManager->addImageSource(path, name);
                    break;
                case video::InputSourceType::AudioFile:
                    m_inputManager->addAudioSource(path, name);
                    break;
                default:
                    m_inputManager->addFileSource(path, name);
                    break;
            }
        }
    }

    // ── Mix bus (scenes, layers, transitions) ──
    if (m_mixBus && root.contains("mixBus")) {
        const QJsonObject mbObj = root.value("mixBus").toObject();
        if (!mbObj.isEmpty()) {
            m_mixBus->fromJson(mbObj);
        }
    }

    // ── Audio mixer (channel levels, routing) ──
    if (m_audioMixer && root.contains("audio")) {
        const QJsonObject audioObj = root.value("audio").toObject();
        if (!audioObj.isEmpty()) {
            m_audioMixer->fromJson(audioObj);
        }
    }

    return true;
}

// ── File I/O helpers ─────────────────────────────────────────────────────────

bool ProjectManager::writeToFile(const QString& path, const QJsonObject& data) const {
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        Logger::error(QStringLiteral("Cannot write project file: %1").arg(path));
        return false;
    }
    QJsonDocument doc(data);
    const QByteArray jsonData = doc.toJson(QJsonDocument::Indented);
    if (file.write(jsonData) != jsonData.size()) {
        Logger::error(QStringLiteral("Project write failed (partial write): %1").arg(path));
        return false;
    }
    file.flush();
    return true;
}

QJsonObject ProjectManager::readFromFile(const QString& path) const {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        Logger::error(QStringLiteral("Cannot read project file: %1").arg(path));
        return {};
    }
    QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject()) {
        Logger::error(QStringLiteral("Invalid project file format: %1").arg(path));
        return {};
    }
    return doc.object();
}

} // namespace core
