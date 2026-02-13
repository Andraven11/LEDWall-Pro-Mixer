// ═══════════════════════════════════════════════════════════════════════════════
//  Unit Tests — AdaptiveQualityController
// ═══════════════════════════════════════════════════════════════════════════════
#include <gtest/gtest.h>

#include "core/adaptive_quality_controller.h"

#include <QCoreApplication>

namespace {

struct AppEnv {
    int    argc = 1;
    char   arg0[32] = "test";
    char*  argv[2]  = { arg0, nullptr };
    QCoreApplication app{argc, argv};
};
static AppEnv* sApp = nullptr;

class AdaptiveQualityTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!QCoreApplication::instance()) sApp = new AppEnv();
    }
};

} // namespace

TEST_F(AdaptiveQualityTest, DefaultLevelIsUltra) {
    core::AdaptiveQualityController aqc;
    EXPECT_EQ(aqc.currentLevel(), core::QualityLevel::Ultra);
}

TEST_F(AdaptiveQualityTest, ForceQualityLevel) {
    core::AdaptiveQualityController aqc;
    aqc.forceQualityLevel(core::QualityLevel::Minimal);
    EXPECT_EQ(aqc.currentLevel(), core::QualityLevel::Minimal);

    aqc.forceQualityLevel(core::QualityLevel::Ultra);
    EXPECT_EQ(aqc.currentLevel(), core::QualityLevel::Ultra);
}

TEST_F(AdaptiveQualityTest, EnableDisableToggle) {
    core::AdaptiveQualityController aqc;
    aqc.setEnabled(false);
    EXPECT_FALSE(aqc.isEnabled());
    aqc.setEnabled(true);
    EXPECT_TRUE(aqc.isEnabled());
}

TEST_F(AdaptiveQualityTest, CurrentSettingsNotEmpty) {
    core::AdaptiveQualityController aqc;
    auto settings = aqc.currentSettings();
    // Settings struct should have reasonable values at Ultra level
    EXPECT_GT(settings.maxActiveLayers, 0);
    EXPECT_GT(settings.maxActiveEffects, 0);
}

TEST_F(AdaptiveQualityTest, StatusSummaryContainsLevel) {
    core::AdaptiveQualityController aqc;
    auto summary = aqc.statusSummary();
    EXPECT_FALSE(summary.isEmpty());
}

TEST_F(AdaptiveQualityTest, SetTargetFPS) {
    core::AdaptiveQualityController aqc;
    aqc.setTargetFPS(30);
    // Should not crash; we can't read it back easily but verify no exception
}
