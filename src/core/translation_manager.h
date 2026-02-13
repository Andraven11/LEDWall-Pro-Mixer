#pragma once
// ═══════════════════════════════════════════════════════════════════════════════
//  TranslationManager — runtime i18n / language switching
//
//  Manages QTranslator instances for both the application's own translations
//  and the Qt base translations.  Supports runtime language switching via
//  setLanguage() which automatically installs / removes translators and
//  emits languageChanged() so all UI widgets can call retranslateUi().
//
//  Supported languages:
//    • English (en)  — source language, no .qm required
//    • Italian (it)  — translations/LEDWallProMixer_it.qm
//
//  Translation files (.ts → .qm) live in the `translations/` source folder
//  and are compiled by qt_add_translations() in CMakeLists.txt.
// ═══════════════════════════════════════════════════════════════════════════════

#include <QObject>
#include <QString>
#include <QStringList>
#include <QLocale>
#include <memory>

class QTranslator;
class QCoreApplication;

namespace core {

enum class Language : int {
    English = 0,  ///< Source language — no .qm loaded
    Italian = 1,  ///< translations/LEDWallProMixer_it.qm
};

class TranslationManager : public QObject {
    Q_OBJECT

public:
    explicit TranslationManager(QObject* parent = nullptr);
    ~TranslationManager() override;

    /// Initialise with the directory containing .qm files.
    /// Called once from main() after QApplication is constructed.
    /// If @p translationsDir is empty, defaults to app dir + "/translations".
    void initialize(const QString& translationsDir = {});

    /// Return the currently active language.
    Language currentLanguage() const { return m_currentLang; }

    /// Return the ISO 639-1 code for the active language (e.g. "en", "it").
    QString currentLanguageCode() const;

    /// Human-readable label for a language (e.g. "English", "Italiano").
    static QString languageDisplayName(Language lang);

    /// All available languages (always English + Italian for now).
    static QStringList availableLanguageCodes();

    /// Set active language.  Installs or removes translators and emits
    /// languageChanged().  Pass Language::English to revert to source strings.
    bool setLanguage(Language lang);

    /// Convenience overload accepting an ISO 639-1 code ("en", "it").
    bool setLanguage(const QString& langCode);

    /// Detect the best language from the system locale.
    static Language systemLanguage();

signals:
    /// Emitted after translators have been installed/removed.
    /// Connect to every top-level widget's retranslateUi() slot.
    void languageChanged(Language newLang);

private:
    void removeTranslators();

    Language m_currentLang{Language::English};
    QString  m_translationsDir;

    std::unique_ptr<QTranslator> m_appTranslator;
    std::unique_ptr<QTranslator> m_qtTranslator;
};

} // namespace core
