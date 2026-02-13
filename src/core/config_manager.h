#pragma once

#include <QJsonObject>
#include <QMutex>
#include <QMutexLocker>
#include <QString>
#include <QStringList>
#include <QVariant>

namespace core {

/// Result of configuration validation
struct ConfigValidationResult {
    bool valid = true;                ///< True if all required keys are valid
    QStringList warnings;             ///< Non-fatal warnings (unknown keys, out-of-range values)
    QStringList errors;               ///< Fatal errors (missing required keys, wrong types)
};

class ConfigManager {
public:
    ConfigManager() = default;

    bool loadFromFile(const QString& path);
    bool saveToFile(const QString& path) const;

    QVariant value(const QString& key, const QVariant& defaultValue = {}) const;
    void setValue(const QString& key, const QVariant& value);

    QJsonObject root() const;
    void setRoot(const QJsonObject& root);

    /// Validate the current configuration against known schema rules.
    /// Returns validation result with any warnings or errors.
    [[nodiscard]] ConfigValidationResult validate() const;

    /// Validate and log warnings/errors via Logger. Returns true if valid.
    bool validateAndLog() const;

private:
    QJsonObject m_root;
    mutable QMutex m_mutex;
};

} // namespace core
