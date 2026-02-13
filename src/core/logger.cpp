#include "core/logger.h"

#include <QDateTime>
#include <QDebug>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QMutexLocker>
#include <QThread>

#include <atomic>

namespace core {

namespace {
QMutex& logMutex() {
    static QMutex mutex;
    return mutex;
}

/// Atomic so that shouldLog() can read without holding the log mutex.
std::atomic<Logger::Level>& globalLevel() {
    static std::atomic<Logger::Level> level{Logger::Level::Info};
    return level;
}

std::atomic<bool>& jsonFormatEnabled() {
    static std::atomic<bool> enabled{false};
    return enabled;
}

QString& logFilePath() {
    static QString path;
    return path;
}

QString levelToString(Logger::Level level) {
    switch (level) {
    case Logger::Level::Debug:
        return QStringLiteral("DEBUG");
    case Logger::Level::Info:
        return QStringLiteral("INFO");
    case Logger::Level::Warning:
        return QStringLiteral("WARN");
    case Logger::Level::Error:
        return QStringLiteral("ERROR");
    }
    return QStringLiteral("INFO");
}

bool shouldLog(Logger::Level level) {
    return static_cast<int>(level) >= static_cast<int>(globalLevel().load(std::memory_order_relaxed));
}

void writeToFile(const QString& line) {
    const auto& path = logFilePath();
    if (path.isEmpty()) return;

    QFile file(path);
    if (file.open(QIODevice::Append | QIODevice::Text)) {
        file.write(line.toUtf8());
        file.write("\n");
    }
}
} // namespace

void Logger::setLevel(Logger::Level level) {
    globalLevel().store(level, std::memory_order_relaxed);
}

void Logger::setJsonFormat(bool enabled) {
    jsonFormatEnabled().store(enabled, std::memory_order_relaxed);
}

void Logger::setLogFile(const QString& path) {
    QMutexLocker locker(&logMutex());
    logFilePath() = path;
}

void Logger::debug(const QString& message, const QString& subsystem) {
    log(Level::Debug, message, subsystem);
}

void Logger::info(const QString& message, const QString& subsystem) {
    log(Level::Info, message, subsystem);
}

void Logger::warn(const QString& message, const QString& subsystem) {
    log(Level::Warning, message, subsystem);
}

void Logger::error(const QString& message, const QString& subsystem) {
    log(Level::Error, message, subsystem);
}

void Logger::log(Logger::Level level, const QString& message, const QString& subsystem) {
    if (!shouldLog(level)) {
        return;
    }

    const auto timestamp = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
    const bool useJson = jsonFormatEnabled().load(std::memory_order_relaxed);

    QString formatted;
    if (useJson) {
        QJsonObject obj;
        obj[QStringLiteral("ts")]    = timestamp;
        obj[QStringLiteral("level")] = levelToString(level);
        obj[QStringLiteral("msg")]   = message;
        if (!subsystem.isEmpty()) {
            obj[QStringLiteral("sub")] = subsystem;
        }
        obj[QStringLiteral("thread")] =
            QString::number(reinterpret_cast<quintptr>(QThread::currentThreadId()));
        formatted = QString::fromUtf8(
            QJsonDocument(obj).toJson(QJsonDocument::Compact));
    } else {
        if (subsystem.isEmpty()) {
            formatted = QStringLiteral("[%1] [%2] %3")
                            .arg(timestamp, levelToString(level), message);
        } else {
            formatted = QStringLiteral("[%1] [%2] [%3] %4")
                            .arg(timestamp, levelToString(level), subsystem, message);
        }
    }

    QMutexLocker locker(&logMutex());

    // Write to log file if configured
    writeToFile(formatted);

    // Write to stderr via Qt
    switch (level) {
    case Level::Debug:
        qDebug().noquote() << formatted;
        break;
    case Level::Info:
        qInfo().noquote() << formatted;
        break;
    case Level::Warning:
        qWarning().noquote() << formatted;
        break;
    case Level::Error:
        qCritical().noquote() << formatted;
        break;
    }
}

} // namespace core
