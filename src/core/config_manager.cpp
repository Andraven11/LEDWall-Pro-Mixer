#include "core/config_manager.h"

#include <QFile>
#include <QJsonDocument>

#include "core/logger.h"

namespace core {

// ═══════════════════════════════════════════════════════════════════════════════
//  File I/O
// ═══════════════════════════════════════════════════════════════════════════════

bool ConfigManager::loadFromFile(const QString& path) {
    QMutexLocker locker(&m_mutex);
    QFile file(path);
    if (!file.exists()) {
        Logger::warn(QStringLiteral("Configuration file not found: %1").arg(path));
        m_root = QJsonObject{};
        return false;
    }

    if (!file.open(QIODevice::ReadOnly)) {
        Logger::error(QStringLiteral("Unable to open configuration file: %1").arg(path));
        return false;
    }

    const auto data = file.readAll();
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(data, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        Logger::error(QStringLiteral("JSON parse error in %1 at offset %2: %3")
            .arg(path).arg(parseError.offset).arg(parseError.errorString()));
        m_root = QJsonObject{};
        return false;
    }

    if (!document.isObject()) {
        Logger::error(QStringLiteral("Invalid configuration format: %1").arg(path));
        m_root = QJsonObject{};
        return false;
    }

    m_root = document.object();
    return true;
}

bool ConfigManager::saveToFile(const QString& path) const {
    QMutexLocker locker(&m_mutex);
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        Logger::error(QStringLiteral("Unable to save configuration file: %1").arg(path));
        return false;
    }

    QJsonDocument document(m_root);
    const QByteArray data = document.toJson(QJsonDocument::Indented);
    if (file.write(data) != data.size()) {
        Logger::error(QStringLiteral("Write error saving config to %1").arg(path));
        return false;
    }
    file.flush();
    return true;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Value access
// ═══════════════════════════════════════════════════════════════════════════════

QVariant ConfigManager::value(const QString& key, const QVariant& defaultValue) const {
    QMutexLocker locker(&m_mutex);
    const auto it = m_root.find(key);
    if (it == m_root.end()) {
        return defaultValue;
    }
    return it->toVariant();
}

void ConfigManager::setValue(const QString& key, const QVariant& value) {
    QMutexLocker locker(&m_mutex);
    m_root.insert(key, QJsonValue::fromVariant(value));
}

QJsonObject ConfigManager::root() const {
    QMutexLocker locker(&m_mutex);
    return m_root;
}

void ConfigManager::setRoot(const QJsonObject& root) {
    QMutexLocker locker(&m_mutex);
    m_root = root;
}

// ═══════════════════════════════════════════════════════════════════════════════
//  Validation
// ═══════════════════════════════════════════════════════════════════════════════

ConfigValidationResult ConfigManager::validate() const {
    QMutexLocker locker(&m_mutex);
    ConfigValidationResult result;

    // Known top-level sections
    static const QStringList knownSections = {
        QStringLiteral("application"),
        QStringLiteral("performance"),
        QStringLiteral("gpu"),
        QStringLiteral("ai"),
        QStringLiteral("video"),
        QStringLiteral("audio"),
        QStringLiteral("display"),
        QStringLiteral("network"),
        QStringLiteral("ui"),
        QStringLiteral("effects"),
        QStringLiteral("monitoring")
    };

    // Warn about unknown top-level keys
    for (auto it = m_root.begin(); it != m_root.end(); ++it) {
        if (!knownSections.contains(it.key())) {
            result.warnings << QStringLiteral("Unknown top-level key: '%1'").arg(it.key());
        }
    }

    // ── Required sections ────────────────────────────────────────
    if (!m_root.contains(QStringLiteral("application"))) {
        result.errors << QStringLiteral("Missing required section: 'application'");
        result.valid = false;
    }

    // ── application section ──────────────────────────────────────
    if (m_root.contains(QStringLiteral("application"))) {
        const auto app = m_root[QStringLiteral("application")].toObject();
        if (!app.contains(QStringLiteral("version"))) {
            result.errors << QStringLiteral("Missing 'application.version'");
            result.valid = false;
        }
        if (app.contains(QStringLiteral("log_level"))) {
            const auto logLevel = app[QStringLiteral("log_level")].toString().toUpper();
            static const QStringList validLevels = {
                QStringLiteral("DEBUG"), QStringLiteral("INFO"),
                QStringLiteral("WARN"), QStringLiteral("ERROR")
            };
            if (!validLevels.contains(logLevel)) {
                result.warnings << QStringLiteral(
                    "Invalid 'application.log_level': '%1' — expected DEBUG/INFO/WARN/ERROR")
                    .arg(logLevel);
            }
        }
    }

    // ── performance section ──────────────────────────────────────
    if (m_root.contains(QStringLiteral("performance"))) {
        const auto perf = m_root[QStringLiteral("performance")].toObject();
        if (perf.contains(QStringLiteral("target_fps"))) {
            const int fps = perf[QStringLiteral("target_fps")].toInt();
            if (fps < 1 || fps > 240) {
                result.warnings << QStringLiteral(
                    "'performance.target_fps' out of range: %1 — expected 1-240").arg(fps);
            }
        }
        if (perf.contains(QStringLiteral("max_latency_ms"))) {
            const int lat = perf[QStringLiteral("max_latency_ms")].toInt();
            if (lat < 1 || lat > 1000) {
                result.warnings << QStringLiteral(
                    "'performance.max_latency_ms' out of range: %1 — expected 1-1000").arg(lat);
            }
        }
    }

    // ── video section ────────────────────────────────────────────
    if (m_root.contains(QStringLiteral("video"))) {
        const auto vid = m_root[QStringLiteral("video")].toObject();
        if (vid.contains(QStringLiteral("max_input_sources"))) {
            const int maxSrc = vid[QStringLiteral("max_input_sources")].toInt();
            if (maxSrc < 1 || maxSrc > 64) {
                result.warnings << QStringLiteral(
                    "'video.max_input_sources' out of range: %1 — expected 1-64").arg(maxSrc);
            }
        }
        if (vid.contains(QStringLiteral("decoder_threads"))) {
            const int threads = vid[QStringLiteral("decoder_threads")].toInt();
            if (threads < 0 || threads > 32) {
                result.warnings << QStringLiteral(
                    "'video.decoder_threads' out of range: %1 — expected 0-32").arg(threads);
            }
        }
    }

    // ── audio section ────────────────────────────────────────────
    if (m_root.contains(QStringLiteral("audio"))) {
        const auto aud = m_root[QStringLiteral("audio")].toObject();
        if (aud.contains(QStringLiteral("sample_rate"))) {
            const int sr = aud[QStringLiteral("sample_rate")].toInt();
            static const QList<int> validRates = {22050, 44100, 48000, 96000, 192000};
            if (!validRates.contains(sr)) {
                result.warnings << QStringLiteral(
                    "'audio.sample_rate' unusual value: %1 — expected 44100/48000/96000").arg(sr);
            }
        }
        if (aud.contains(QStringLiteral("buffer_size"))) {
            const int buf = aud[QStringLiteral("buffer_size")].toInt();
            if (buf < 32 || buf > 8192) {
                result.warnings << QStringLiteral(
                    "'audio.buffer_size' out of range: %1 — expected 32-8192").arg(buf);
            }
        }
    }

    // ── monitoring thresholds ────────────────────────────────────
    if (m_root.contains(QStringLiteral("monitoring"))) {
        const auto mon = m_root[QStringLiteral("monitoring")].toObject();
        if (mon.contains(QStringLiteral("alert_thresholds"))) {
            const auto thresh = mon[QStringLiteral("alert_thresholds")].toObject();
            if (thresh.contains(QStringLiteral("gpu_temp_celsius"))) {
                const int temp = thresh[QStringLiteral("gpu_temp_celsius")].toInt();
                if (temp < 50 || temp > 100) {
                    result.warnings << QStringLiteral(
                        "'monitoring.alert_thresholds.gpu_temp_celsius' out of range: %1 — expected 50-100")
                        .arg(temp);
                }
            }
        }
    }

    return result;
}

bool ConfigManager::validateAndLog() const {
    const auto result = validate();

    for (const auto& warning : result.warnings) {
        Logger::warn(QStringLiteral("Config validation: %1").arg(warning));
    }
    for (const auto& error : result.errors) {
        Logger::error(QStringLiteral("Config validation: %1").arg(error));
    }

    if (!result.valid) {
        Logger::error(QStringLiteral("Configuration has %1 error(s) and %2 warning(s)")
            .arg(result.errors.size()).arg(result.warnings.size()));
    } else if (!result.warnings.isEmpty()) {
        Logger::warn(QStringLiteral("Configuration loaded with %1 warning(s)")
            .arg(result.warnings.size()));
    }

    return result.valid;
}

} // namespace core

