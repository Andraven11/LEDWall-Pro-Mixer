#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QJsonObject>

#include <memory>

namespace video {
class InputManager;
}

namespace compositing {
class MixBus;
}

namespace audio {
class AudioMixer;
}

namespace core {

// ══════════════════════════════════════════════════════════════════════════════
//  ProjectManager — .lpm project serialization, auto-save, recent files
// ══════════════════════════════════════════════════════════════════════════════

class ProjectManager : public QObject {
    Q_OBJECT

public:
    static constexpr int kFormatVersion   = 1;
    static constexpr int kMaxRecentFiles  = 10;
    static constexpr int kAutoSaveIntervalMs = 60'000; // 1 minute

    explicit ProjectManager(QObject* parent = nullptr);
    ~ProjectManager() override;

    // ── Lifecycle ──
    bool initialize();
    void shutdown();

    // ── Subsystem references ──
    void setInputManager(std::shared_ptr<video::InputManager> mgr);
    void setMixBus(compositing::MixBus* bus);
    void setAudioMixer(audio::AudioMixer* mixer);

    // ── Project I/O ──
    bool newProject();
    bool openProject(const QString& filePath);
    bool saveProject();
    bool saveProjectAs(const QString& filePath);

    // ── Auto-save ──
    void setAutoSaveEnabled(bool enabled);
    [[nodiscard]] bool isAutoSaveEnabled() const noexcept { return m_autoSaveEnabled; }
    void setAutoSaveInterval(int ms);

    // ── Recent files ──
    [[nodiscard]] QStringList recentFiles() const;
    void clearRecentFiles();

    // ── Query ──
    [[nodiscard]] QString currentProjectPath() const noexcept { return m_currentPath; }
    [[nodiscard]] bool    isModified() const noexcept { return m_modified; }
    [[nodiscard]] QString projectName() const;

    /// Mark the project as modified (call from subsystems on state change).
    void markModified();

signals:
    void projectOpened(const QString& path);
    void projectSaved(const QString& path);
    void projectClosed();
    void modifiedChanged(bool modified);
    void recentFilesChanged();

private slots:
    void onAutoSaveTick();

private:
    QJsonObject serializeProject() const;
    bool        deserializeProject(const QJsonObject& root);
    bool        writeToFile(const QString& path, const QJsonObject& data) const;
    QJsonObject readFromFile(const QString& path) const;
    void        addToRecentFiles(const QString& path);
    void        loadRecentFiles();
    void        saveRecentFiles() const;
    QString     autoSavePath() const;

    // Subsystem references
    std::shared_ptr<video::InputManager> m_inputManager;
    compositing::MixBus*  m_mixBus   = nullptr;
    audio::AudioMixer*    m_audioMixer = nullptr;

    // State
    QString     m_currentPath;
    bool        m_modified       = false;
    bool        m_autoSaveEnabled = true;
    QTimer*     m_autoSaveTimer  = nullptr;

    // Recent files
    QStringList m_recentFiles;
    bool        m_initialized    = false;
};

} // namespace core
