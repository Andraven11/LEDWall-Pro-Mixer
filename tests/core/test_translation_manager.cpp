// ═══════════════════════════════════════════════════════════════════════════════
//  Unit Tests — TranslationManager
// ═══════════════════════════════════════════════════════════════════════════════
#include <gtest/gtest.h>

#include "core/translation_manager.h"

#include <QCoreApplication>

namespace {

struct AppEnv {
    int    argc = 1;
    char   arg0[32] = "test";
    char*  argv[2]  = { arg0, nullptr };
    QCoreApplication app{argc, argv};
};
static AppEnv* sApp = nullptr;

class TranslationManagerTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!QCoreApplication::instance()) sApp = new AppEnv();
    }
};

} // namespace

// ─── Static helpers (no .qm files needed) ────────────────────────────────────

TEST_F(TranslationManagerTest, LanguageDisplayNameEnglish) {
    EXPECT_EQ(core::TranslationManager::languageDisplayName(core::Language::English),
              QStringLiteral("English"));
}

TEST_F(TranslationManagerTest, LanguageDisplayNameItalian) {
    EXPECT_EQ(core::TranslationManager::languageDisplayName(core::Language::Italian),
              QStringLiteral("Italiano"));
}

TEST_F(TranslationManagerTest, AvailableLanguageCodes) {
    auto codes = core::TranslationManager::availableLanguageCodes();
    ASSERT_EQ(codes.size(), 2);
    EXPECT_EQ(codes[0], QStringLiteral("en"));
    EXPECT_EQ(codes[1], QStringLiteral("it"));
}

TEST_F(TranslationManagerTest, SystemLanguageReturnsValidEnum) {
    auto lang = core::TranslationManager::systemLanguage();
    EXPECT_TRUE(lang == core::Language::English || lang == core::Language::Italian);
}

// ─── Instance methods ────────────────────────────────────────────────────────

TEST_F(TranslationManagerTest, DefaultLanguageIsEnglish) {
    core::TranslationManager tm;
    EXPECT_EQ(tm.currentLanguage(), core::Language::English);
    EXPECT_EQ(tm.currentLanguageCode(), QStringLiteral("en"));
}

TEST_F(TranslationManagerTest, SetLanguageToEnglishSucceeds) {
    core::TranslationManager tm;
    bool ok = tm.setLanguage(core::Language::English);
    EXPECT_TRUE(ok);
    EXPECT_EQ(tm.currentLanguage(), core::Language::English);
}

TEST_F(TranslationManagerTest, SetLanguageByCodeString) {
    core::TranslationManager tm;
    // Setting to Italian without .qm files should still succeed (logs warning)
    bool ok = tm.setLanguage(QStringLiteral("it"));
    EXPECT_TRUE(ok);
    EXPECT_EQ(tm.currentLanguage(), core::Language::Italian);
}

TEST_F(TranslationManagerTest, SetLanguageToUnknownCodeDefaultsToEnglish) {
    core::TranslationManager tm;
    tm.setLanguage(QStringLiteral("fr"));  // not supported → English
    EXPECT_EQ(tm.currentLanguage(), core::Language::English);
}
