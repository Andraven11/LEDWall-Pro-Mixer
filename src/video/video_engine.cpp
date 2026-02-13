#include "video/video_engine.h"
#include "video/video_decoder.h"
#include "core/logger.h"

#include <QFileInfo>
#include <algorithm>

namespace video {

VideoEngine::VideoEngine(QObject* parent)
    : QObject(parent) {}

VideoEngine::~VideoEngine() {
    shutdown();
}

bool VideoEngine::initialize() {
    if (m_initialized) return true;

    core::Logger::info("Video engine initialized");
    m_initialized = true;
    return true;
}

void VideoEngine::shutdown() {
    if (!m_initialized) return;

    // Close all decoders
    for (auto& [id, decoder] : m_decoders) {
        decoder->close();
    }
    m_decoders.clear();
    m_sources.clear();

    m_initialized = false;
    core::Logger::info("Video engine shutdown complete");
}

QString VideoEngine::addFileSource(const QString& filePath, const QString& displayName) {
    if (!m_initialized) {
        core::Logger::error("VideoEngine: Cannot add source — not initialized");
        return {};
    }

    QFileInfo fi(filePath);
    if (!fi.exists() || !fi.isFile()) {
        core::Logger::error(QStringLiteral("VideoEngine: File not found — '%1'").arg(filePath));
        return {};
    }

    // Create decoder
    auto decoder = std::make_unique<VideoDecoder>(this);

    // Generate ID once — used for both error signal and source registration
    QString id = generateSourceId();

    connect(decoder.get(), &VideoDecoder::errorOccurred,
            this, [this, id](const QString& msg) {
                emit sourceError(id, msg);
            });

    if (!decoder->open(filePath)) {
        core::Logger::error(QStringLiteral("VideoEngine: Failed to open '%1'").arg(filePath));
        return {};
    }
    QString name = displayName.isEmpty() ? fi.fileName() : displayName;

    VideoSource src;
    src.id       = id;
    src.name     = name;
    src.filePath = fi.absoluteFilePath();
    src.active   = true;
    src.decoder  = decoder.get();

    m_decoders[id] = std::move(decoder);
    m_sources.push_back(std::move(src));

    core::Logger::info(QStringLiteral("Source added: '%1' [%2]").arg(name, id));
    emit sourceAdded(id);
    return id;
}

void VideoEngine::removeSource(const QString& id) {
    // Close decoder
    auto it = m_decoders.find(id);
    if (it != m_decoders.end()) {
        it->second->close();
        m_decoders.erase(it);
    }

    // Remove from source list
    auto srcIt = std::remove_if(m_sources.begin(), m_sources.end(),
        [&id](const VideoSource& s) { return s.id == id; });

    if (srcIt != m_sources.end()) {
        m_sources.erase(srcIt, m_sources.end());
        core::Logger::info(QStringLiteral("Source removed: %1").arg(id));
        emit sourceRemoved(id);
    }
}

VideoSource* VideoEngine::source(const QString& id) {
    for (auto& src : m_sources) {
        if (src.id == id) return &src;
    }
    return nullptr;
}

VideoDecoder* VideoEngine::decoder(const QString& sourceId) {
    auto it = m_decoders.find(sourceId);
    return (it != m_decoders.end()) ? it->second.get() : nullptr;
}

QString VideoEngine::generateSourceId() const {
    return QStringLiteral("src_%1").arg(m_nextId++);
}

} // namespace video
