#pragma once

#include <QString>

namespace core {

class Logger {
public:
    enum class Level {
        Debug,
        Info,
        Warning,
        Error
    };

    static void setLevel(Level level);

    /// Enable / disable JSON structured logging (default: off — human-readable).
    static void setJsonFormat(bool enabled);

    /// Set an optional log file path (in addition to stderr).
    /// Pass an empty string to disable file output.
    static void setLogFile(const QString& path);

    static void debug(const QString& message, const QString& subsystem = {});
    static void info(const QString& message, const QString& subsystem = {});
    static void warn(const QString& message, const QString& subsystem = {});
    static void error(const QString& message, const QString& subsystem = {});

private:
    static void log(Level level, const QString& message, const QString& subsystem);
};

} // namespace core
