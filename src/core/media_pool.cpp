#include "core/media_pool.h"
#include "core/logger.h"

#include <QFileInfo>
#include <QUuid>
#include <QSet>

#ifdef HAVE_FFMPEG
extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
}
#endif

namespace core {

// ═══════════════════════════════════════════════════════════════════════════════
//  MediaItem
// ═══════════════════════════════════════════════════════════════════════════════

const char* MediaItem::typeName(Type t) noexcept {
    switch (t) {
    case Type::Video:   return "Video";
    case Type::Image:   return "Image";
    case Type::Audio:   return "Audio";
    case Type::Unknown: return "Unknown";
    }
    return "Unknown";
}

QJsonObject MediaItem::toJson() const {
    QJsonObject obj;
    obj["id"]          = id;
    obj["filePath"]    = filePath;
    obj["name"]        = name;
    obj["type"]        = static_cast<int>(type);
    obj["width"]       = width;
    obj["height"]      = height;
    obj["durationSec"] = durationSec;
    obj["fps"]         = fps;
    obj["codec"]       = codec;
    obj["fileSize"]    = static_cast<double>(fileSize);
    obj["hasAlpha"]    = hasAlpha;
    obj["addedAt"]     = addedAt.toString(Qt::ISODate);
    return obj;
}

MediaItem MediaItem::fromJson(const QJsonObject& json) {
    MediaItem item;
    item.id          = json.value("id").toString();
    item.filePath    = json.value("filePath").toString();
    item.name        = json.value("name").toString();
    item.type        = static_cast<Type>(json.value("type").toInt(3));
    item.width       = json.value("width").toInt(0);
    item.height      = json.value("height").toInt(0);
    item.durationSec = json.value("durationSec").toDouble(0);
    item.fps         = json.value("fps").toDouble(0);
    item.codec       = json.value("codec").toString();
    item.fileSize    = static_cast<int64_t>(json.value("fileSize").toDouble(0));
    item.hasAlpha    = json.value("hasAlpha").toBool(false);
    item.addedAt     = QDateTime::fromString(json.value("addedAt").toString(), Qt::ISODate);
    return item;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  MediaPool
// ═══════════════════════════════════════════════════════════════════════════════

MediaPool::MediaPool(QObject* parent)
    : QObject(parent) {}

MediaItem* MediaPool::addMedia(const QString& filePath) {
    QFileInfo fi(filePath);
    if (!fi.exists() || !fi.isFile()) {
        Logger::warn(QStringLiteral("MediaPool: file not found '%1'").arg(filePath));
        return nullptr;
    }

    // Avoid duplicates — single pass
    const QString absPath = fi.absoluteFilePath();
    for (auto& item : m_items) {
        if (item->filePath == absPath) {
            Logger::debug(QStringLiteral("MediaPool: '%1' already in pool").arg(fi.fileName()));
            return item.get();
        }
    }

    auto item = std::make_unique<MediaItem>();
    item->id       = QUuid::createUuid().toString(QUuid::WithoutBraces);
    item->filePath = fi.absoluteFilePath();
    item->name     = fi.completeBaseName();
    item->type     = detectType(filePath);
    item->fileSize = fi.size();
    item->addedAt  = QDateTime::currentDateTime();

    probeMetadata(*item);

    MediaItem* ptr = item.get();
    m_items.push_back(std::move(item));

    Logger::info(QStringLiteral("MediaPool: added '%1' (%2, %3×%4)")
                     .arg(ptr->name, MediaItem::typeName(ptr->type))
                     .arg(ptr->width).arg(ptr->height));

    emit mediaAdded(ptr->id);
    return ptr;
}

bool MediaPool::removeMedia(const QString& id) {
    auto it = std::find_if(m_items.begin(), m_items.end(),
                           [&id](const auto& i) { return i->id == id; });
    if (it == m_items.end()) return false;

    QString name = (*it)->name;
    m_items.erase(it);
    Logger::info(QStringLiteral("MediaPool: removed '%1'").arg(name));
    emit mediaRemoved(id);
    return true;
}

void MediaPool::clear() {
    while (!m_items.empty()) {
        QString id = m_items.back()->id;
        m_items.pop_back();
        emit mediaRemoved(id);
    }
}

MediaItem* MediaPool::item(const QString& id) const {
    for (const auto& i : m_items) {
        if (i->id == id) return i.get();
    }
    return nullptr;
}

QList<MediaItem*> MediaPool::items(MediaItem::Type filter) const {
    QList<MediaItem*> result;
    for (const auto& i : m_items) {
        if (filter == MediaItem::Type::Unknown || i->type == filter) {
            result.append(i.get());
        }
    }
    return result;
}

QList<MediaItem*> MediaPool::stingerCandidates() const {
    QList<MediaItem*> result;
    for (const auto& i : m_items) {
        if (i->type == MediaItem::Type::Video) {
            result.append(i.get());
        }
    }
    return result;
}

bool MediaPool::containsPath(const QString& filePath) const {
    const QString canonical = QFileInfo(filePath).absoluteFilePath();
    return std::any_of(m_items.begin(), m_items.end(),
                       [&canonical](const auto& i) { return i->filePath == canonical; });
}

QList<MediaItem*> MediaPool::search(const QString& query) const {
    QList<MediaItem*> result;
    if (query.isEmpty()) return items();

    for (const auto& i : m_items) {
        if (i->name.contains(query, Qt::CaseInsensitive) ||
            i->filePath.contains(query, Qt::CaseInsensitive)) {
            result.append(i.get());
        }
    }
    return result;
}

// ─────────────────────────────────────────────────────────────────────────────
//  Type detection by extension
// ─────────────────────────────────────────────────────────────────────────────

MediaItem::Type MediaPool::detectType(const QString& filePath) {
    static const QSet<QString> videoExts = {
        "mp4", "mov", "mkv", "avi", "ts", "webm", "flv", "wmv",
        "m4v", "mpg", "mpeg", "mxf", "3gp", "ogv",
    };
    static const QSet<QString> imageExts = {
        "png", "jpg", "jpeg", "bmp", "gif", "tiff", "tif",
        "webp", "tga", "ico", "svg", "exr", "hdr",
    };
    static const QSet<QString> audioExts = {
        "mp3", "wav", "aac", "flac", "ogg", "opus", "wma",
        "aiff", "m4a", "ac3", "dts",
    };

    const QString ext = QFileInfo(filePath).suffix().toLower();
    if (videoExts.contains(ext)) return MediaItem::Type::Video;
    if (imageExts.contains(ext)) return MediaItem::Type::Image;
    if (audioExts.contains(ext)) return MediaItem::Type::Audio;
    return MediaItem::Type::Unknown;
}

// ─────────────────────────────────────────────────────────────────────────────
//  FFmpeg probe
// ─────────────────────────────────────────────────────────────────────────────

void MediaPool::probeMetadata(MediaItem& item) {
#ifdef HAVE_FFMPEG
    AVFormatContext* fmtCtx = nullptr;
    QByteArray pathUtf8 = item.filePath.toUtf8();

    if (avformat_open_input(&fmtCtx, pathUtf8.constData(), nullptr, nullptr) < 0) {
        Logger::warn(QStringLiteral("MediaPool: cannot probe '%1'").arg(item.name));
        return;
    }

    if (avformat_find_stream_info(fmtCtx, nullptr) < 0) {
        avformat_close_input(&fmtCtx);
        return;
    }

    // Duration
    if (fmtCtx->duration > 0) {
        item.durationSec = static_cast<double>(fmtCtx->duration) / AV_TIME_BASE;
    }

    // Find best video stream
    int videoIdx = av_find_best_stream(fmtCtx, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    if (videoIdx >= 0) {
        auto* codecPar = fmtCtx->streams[videoIdx]->codecpar;
        item.width  = codecPar->width;
        item.height = codecPar->height;
        item.codec  = QString::fromUtf8(avcodec_get_name(codecPar->codec_id));

        // FPS
        AVRational fr = fmtCtx->streams[videoIdx]->avg_frame_rate;
        if (fr.den > 0) {
            item.fps = static_cast<double>(fr.num) / fr.den;
        }

        // Alpha detection — check pixel format
        auto fmt = static_cast<AVPixelFormat>(codecPar->format);
        switch (fmt) {
        case AV_PIX_FMT_RGBA:
        case AV_PIX_FMT_BGRA:
        case AV_PIX_FMT_ARGB:
        case AV_PIX_FMT_ABGR:
        case AV_PIX_FMT_YUVA420P:
        case AV_PIX_FMT_YUVA444P:
        case AV_PIX_FMT_PAL8:
            item.hasAlpha = true;
            break;
        default:
            // Also check codec (ProRes 4444 can have alpha even if format says yuv)
            if (codecPar->codec_id == AV_CODEC_ID_PRORES &&
                codecPar->codec_tag == MKTAG('a','p','4','h')) {
                item.hasAlpha = true;
            }
            break;
        }
    }

    // If type was Unknown and we found a video stream, rectify
    if (item.type == MediaItem::Type::Unknown && videoIdx >= 0) {
        item.type = (item.durationSec > 0.01)
                        ? MediaItem::Type::Video
                        : MediaItem::Type::Image;
    }

    // Check for audio-only
    if (item.type == MediaItem::Type::Unknown && videoIdx < 0) {
        int audioIdx = av_find_best_stream(fmtCtx, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
        if (audioIdx >= 0) {
            item.type = MediaItem::Type::Audio;
            auto* cp = fmtCtx->streams[audioIdx]->codecpar;
            item.codec = QString::fromUtf8(avcodec_get_name(cp->codec_id));
        }
    }

    avformat_close_input(&fmtCtx);
#else
    Q_UNUSED(item);
#endif
}

// ─────────────────────────────────────────────────────────────────────────────
//  Serialization
// ─────────────────────────────────────────────────────────────────────────────

QJsonObject MediaPool::toJson() const {
    QJsonObject obj;
    QJsonArray arr;
    for (const auto& i : m_items) {
        arr.append(i->toJson());
    }
    obj["items"]   = arr;
    obj["version"] = 1;
    return obj;
}

void MediaPool::loadFromJson(const QJsonObject& json) {
    clear();
    const auto arr = json.value("items").toArray();
    for (const auto& val : arr) {
        auto mi = MediaItem::fromJson(val.toObject());
        if (mi.id.isEmpty() || mi.filePath.isEmpty()) continue;

        // Re-probe if file still exists
        QFileInfo fi(mi.filePath);
        if (fi.exists()) {
            probeMetadata(mi);
        }

        auto item = std::make_unique<MediaItem>(std::move(mi));
        m_items.push_back(std::move(item));
    }

    if (!arr.isEmpty()) {
        Logger::info(QStringLiteral("MediaPool: loaded %1 item(s)").arg(m_items.size()));
        // Notify connected widgets about each loaded item
        for (const auto& item : m_items) {
            emit mediaAdded(item->id);
        }
    }
}

} // namespace core
