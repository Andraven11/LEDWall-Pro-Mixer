#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  MediaPool — Centralised media library for all project assets.
//
//  A MediaPool owns a collection of MediaItem descriptors.  Each item holds
//  metadata about a media file (video, image, audio) that can be used in the
//  project as an InputSource, a Stinger overlay, or a background plate.
//
//  MediaItems are **not** loaded into memory — only their filesystem path and
//  lightweight metadata (resolution, duration, codec, type) are stored.  The
//  actual decode happens lazily when the item is assigned to an InputSource.
//
//  Features:
//    • Add / remove by file path
//    • Auto-type detection (video, image, audio)
//    • FFmpeg probe for resolution, duration, fps, codec
//    • JSON persistence (project save/load)
//    • Search / filter by name or type
//    • Stinger candidates filter (video files — alpha flagged)
//
//  Thread-safety: NOT thread-safe.  All calls must happen on the UI thread.
// ═══════════════════════════════════════════════════════════════════════════════

#include <QObject>
#include <QString>
#include <QDateTime>
#include <QJsonObject>
#include <QJsonArray>

#include <vector>
#include <memory>

namespace core {

// ─────────────────────────────────────────────────────────────────────────────
//  MediaItem — describes one media asset
// ─────────────────────────────────────────────────────────────────────────────

struct MediaItem {
    /// Supported media categories.
    enum class Type {
        Video,
        Image,
        Audio,
        Unknown,
    };

    QString   id;                              ///< UUID (auto-generated)
    QString   filePath;                        ///< Absolute path on disk
    QString   name;                            ///< Display name (basename)
    Type      type      = Type::Unknown;

    // ── Video / Image metadata (set by probeMetadata) ────────────
    int       width     = 0;
    int       height    = 0;
    double    durationSec = 0.0;               ///< 0 for images
    double    fps       = 0.0;                 ///< 0 for images / audio
    QString   codec;
    int64_t   fileSize  = 0;                   ///< Bytes
    bool      hasAlpha  = false;               ///< True if RGBA / ProRes 4444, etc.

    QDateTime addedAt;                         ///< When the item was added

    // ── Serialization ────────────────────────────────────────────
    [[nodiscard]] QJsonObject toJson() const;
    static MediaItem fromJson(const QJsonObject& json);

    // ── Human-readable type name ─────────────────────────────────
    [[nodiscard]] static const char* typeName(Type t) noexcept;
};

// ─────────────────────────────────────────────────────────────────────────────
//  MediaPool — owns all project media items
// ─────────────────────────────────────────────────────────────────────────────

class MediaPool : public QObject {
    Q_OBJECT

public:
    explicit MediaPool(QObject* parent = nullptr);
    ~MediaPool() override = default;

    // ── Add / Remove ─────────────────────────────────────────────

    /// Import a file.  Auto-detects type, probes metadata, assigns a UUID.
    /// Returns pointer to the new item (owned by MediaPool) or nullptr on error.
    MediaItem* addMedia(const QString& filePath);

    /// Returns false if the id is not found.
    bool removeMedia(const QString& id);

    /// Remove all items.
    void clear();

    // ── Access ───────────────────────────────────────────────────

    /// Find by id. Returns nullptr if not found.
    [[nodiscard]] MediaItem* item(const QString& id) const;

    /// All items (optionally filtered by type; Unknown = all).
    [[nodiscard]] QList<MediaItem*> items(MediaItem::Type filter = MediaItem::Type::Unknown) const;

    /// Videos that could be used as stinger overlays.
    [[nodiscard]] QList<MediaItem*> stingerCandidates() const;

    /// Total item count.
    [[nodiscard]] int count() const { return static_cast<int>(m_items.size()); }

    /// Check if a file path is already in the pool.
    [[nodiscard]] bool containsPath(const QString& filePath) const;

    // ── Search ───────────────────────────────────────────────────

    /// Case-insensitive substring search on name.
    [[nodiscard]] QList<MediaItem*> search(const QString& query) const;

    // ── Serialization ────────────────────────────────────────────

    [[nodiscard]] QJsonObject toJson() const;
    void loadFromJson(const QJsonObject& json);

signals:
    void mediaAdded(const QString& id);
    void mediaRemoved(const QString& id);

private:
    /// Detect type from file extension.
    [[nodiscard]] static MediaItem::Type detectType(const QString& filePath);

    /// Fill width/height/duration/fps/codec via FFmpeg avformat_open_input.
    static void probeMetadata(MediaItem& item);

    std::vector<std::unique_ptr<MediaItem>> m_items;
};

} // namespace core
