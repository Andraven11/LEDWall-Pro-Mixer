#pragma once

#include <atomic>
#include <memory>
#include <unordered_map>
#include <vector>
#include <QString>
#include <QObject>
#include <QHashFunctions>

#include "video/video_frame.h"

namespace video {

class VideoDecoder;

struct QStringHash {
    std::size_t operator()(const QString& key) const noexcept {
        return static_cast<std::size_t>(qHash(key));
    }
};

/// Represents a single video source (file / stream / capture device)
struct VideoSource {
    QString id;            ///< Unique identifier
    QString name;          ///< Display name
    QString filePath;      ///< Path to media file (empty for live sources)
    bool    active = false;

    VideoDecoder* decoder = nullptr;  ///< Owned by VideoEngine
};

/**
 * @brief High-level video engine managing sources, decoders, and compositors.
 *
 * Acts as the central coordinator for all video operations.
 * Sources can be added/removed at runtime; each source gets its own
 * VideoDecoder instance.
 */
class VideoEngine : public QObject {
    Q_OBJECT

public:
    explicit VideoEngine(QObject* parent = nullptr);
    ~VideoEngine() override;

    bool initialize();
    void shutdown();
    [[nodiscard]] bool isInitialized() const noexcept { return m_initialized; }

    // ── Source management ──────────────────────────────────────────
    /// Add a video file as a source. Returns the source ID, or empty on failure.
    QString addFileSource(const QString& filePath, const QString& displayName = {});

    /// Remove a source by ID.
    void removeSource(const QString& id);

    /// Get all sources (read-only).
    [[nodiscard]] const std::vector<VideoSource>& sources() const noexcept { return m_sources; }

    /// Find a source by ID. Returns nullptr if not found.
    [[nodiscard]] VideoSource* source(const QString& id);

    /// Get the decoder for a source.
    [[nodiscard]] VideoDecoder* decoder(const QString& sourceId);

    int sourceCount() const noexcept { return static_cast<int>(m_sources.size()); }

    // ── Legacy compositor API (kept for backwards compat) ─────────
    int compositorCount() const noexcept { return sourceCount(); }

signals:
    void sourceAdded(const QString& id);
    void sourceRemoved(const QString& id);
    void sourceError(const QString& id, const QString& message);

private:
    QString generateSourceId() const;

    std::vector<VideoSource> m_sources;
    std::unordered_map<QString, std::unique_ptr<VideoDecoder>, QStringHash> m_decoders;
    bool m_initialized = false;
    mutable std::atomic<int> m_nextId{1};
};

} // namespace video
