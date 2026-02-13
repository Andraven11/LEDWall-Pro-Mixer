#include "core/translation_manager.h"
#include "core/logger.h"

#include <QCoreApplication>
#include <QDir>
#include <QLibraryInfo>
#include <QTranslator>

namespace core {

// ─── Lifecycle ───────────────────────────────────────────────────────────────

TranslationManager::TranslationManager(QObject* parent)
    : QObject(parent) {
}

TranslationManager::~TranslationManager() {
    removeTranslators();
}

void TranslationManager::initialize(const QString& translationsDir) {
    if (translationsDir.isEmpty()) {
        m_translationsDir = QCoreApplication::applicationDirPath()
                            + QStringLiteral("/translations");
    } else {
        m_translationsDir = translationsDir;
    }

    Logger::info(QStringLiteral("TranslationManager: translations directory = %1")
                     .arg(m_translationsDir));

    // Apply system locale as default
    setLanguage(systemLanguage());
}

// ─── Language getters ────────────────────────────────────────────────────────

QString TranslationManager::currentLanguageCode() const {
    switch (m_currentLang) {
    case Language::Italian: return QStringLiteral("it");
    case Language::English:
    default:                return QStringLiteral("en");
    }
}

QString TranslationManager::languageDisplayName(Language lang) {
    switch (lang) {
    case Language::Italian: return QStringLiteral("Italiano");
    case Language::English:
    default:                return QStringLiteral("English");
    }
}

QStringList TranslationManager::availableLanguageCodes() {
    return {QStringLiteral("en"), QStringLiteral("it")};
}

Language TranslationManager::systemLanguage() {
    const QString sys = QLocale::system().name().left(2).toLower();
    if (sys == QLatin1String("it")) return Language::Italian;
    return Language::English;
}

// ─── Language switching ──────────────────────────────────────────────────────

bool TranslationManager::setLanguage(Language lang) {
    if (lang == m_currentLang) {
        return true;  // Already on this language
    }

    removeTranslators();

    if (lang == Language::English) {
        m_currentLang = Language::English;
        Logger::info(QStringLiteral("TranslationManager: switched to English (source language)"));
        emit languageChanged(m_currentLang);
        return true;
    }

    const QString code = [&]() -> QString {
        switch (lang) {
        case Language::Italian: return QStringLiteral("it");
        default:                return QStringLiteral("en");
        }
    }();

    // Load application translations  (LEDWallProMixer_it.qm)
    m_appTranslator = std::make_unique<QTranslator>();
    const QString appFile = QStringLiteral("LEDWallProMixer_%1").arg(code);

    if (m_appTranslator->load(appFile, m_translationsDir)) {
        QCoreApplication::installTranslator(m_appTranslator.get());
        Logger::info(QStringLiteral("TranslationManager: loaded %1/%2.qm")
                         .arg(m_translationsDir, appFile));
    } else {
        Logger::warn(QStringLiteral("TranslationManager: failed to load %1/%2.qm — "
                                    "using source strings for language '%3'")
                         .arg(m_translationsDir, appFile, code));
        m_appTranslator.reset();
    }

    // Load Qt base translations (qt_it.qm, qtbase_it.qm)
    m_qtTranslator = std::make_unique<QTranslator>();
    const QString qtDir = QLibraryInfo::path(QLibraryInfo::TranslationsPath);

    if (m_qtTranslator->load(QStringLiteral("qtbase_%1").arg(code), qtDir)) {
        QCoreApplication::installTranslator(m_qtTranslator.get());
    } else {
        m_qtTranslator.reset();
    }

    m_currentLang = lang;
    Logger::info(QStringLiteral("TranslationManager: active language = %1 (%2)")
                     .arg(code, languageDisplayName(lang)));
    emit languageChanged(m_currentLang);
    return true;
}

bool TranslationManager::setLanguage(const QString& langCode) {
    const QString lc = langCode.toLower().left(2);
    if (lc == QLatin1String("it")) return setLanguage(Language::Italian);
    return setLanguage(Language::English);
}

// ─── Helpers ─────────────────────────────────────────────────────────────────

void TranslationManager::removeTranslators() {
    if (m_appTranslator) {
        QCoreApplication::removeTranslator(m_appTranslator.get());
        m_appTranslator.reset();
    }
    if (m_qtTranslator) {
        QCoreApplication::removeTranslator(m_qtTranslator.get());
        m_qtTranslator.reset();
    }
}

} // namespace core
