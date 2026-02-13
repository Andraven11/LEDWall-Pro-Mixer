// ═══════════════════════════════════════════════════════════════════════════════
//  Unit Tests — ConfigManager
// ═══════════════════════════════════════════════════════════════════════════════
#include <gtest/gtest.h>

#include "core/config_manager.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QFile>

namespace {

// We need a QCoreApplication for Qt string handling in some code paths
struct AppEnv {
    int    argc = 1;
    char   arg0[32] = "test";
    char*  argv[2]  = { arg0, nullptr };
    QCoreApplication app{argc, argv};
};
static AppEnv* sApp = nullptr;

class ConfigManagerTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!QCoreApplication::instance()) {
            sApp = new AppEnv();
        }
    }
};

} // namespace

// ─── Basic get / set ─────────────────────────────────────────────────────────

TEST_F(ConfigManagerTest, SetAndGetValue) {
    core::ConfigManager cfg;
    cfg.setValue("video.fps", 60);
    EXPECT_EQ(cfg.value("video.fps").toInt(), 60);
}

TEST_F(ConfigManagerTest, DefaultValueReturnedWhenKeyMissing) {
    core::ConfigManager cfg;
    EXPECT_EQ(cfg.value("nonexistent", 42).toInt(), 42);
}

TEST_F(ConfigManagerTest, SetRootOverridesAll) {
    core::ConfigManager cfg;
    cfg.setValue("key", "old");
    QJsonObject newRoot;
    newRoot["key"] = "new";
    cfg.setRoot(newRoot);
    EXPECT_EQ(cfg.root()["key"].toString(), "new");
}

// ─── File I/O ────────────────────────────────────────────────────────────────

TEST_F(ConfigManagerTest, SaveAndLoadRoundTrip) {
    QTemporaryDir tmpDir;
    ASSERT_TRUE(tmpDir.isValid());
    const QString path = tmpDir.path() + "/test_config.json";

    // Save
    core::ConfigManager writer;
    writer.setValue("audio.sampleRate", 48000);
    writer.setValue("video.fps", 30);
    ASSERT_TRUE(writer.saveToFile(path));

    // Load into a fresh instance
    core::ConfigManager reader;
    ASSERT_TRUE(reader.loadFromFile(path));
    EXPECT_EQ(reader.value("audio.sampleRate").toInt(), 48000);
    EXPECT_EQ(reader.value("video.fps").toInt(), 30);
}

TEST_F(ConfigManagerTest, LoadFromNonexistentFileFails) {
    core::ConfigManager cfg;
    EXPECT_FALSE(cfg.loadFromFile("/nonexistent/path/x.json"));
}

TEST_F(ConfigManagerTest, LoadFromMalformedJsonFails) {
    QTemporaryDir tmpDir;
    ASSERT_TRUE(tmpDir.isValid());
    const QString path = tmpDir.path() + "/bad.json";

    QFile f(path);
    f.open(QIODevice::WriteOnly);
    f.write("{ not valid json !!! }");
    f.close();

    core::ConfigManager cfg;
    EXPECT_FALSE(cfg.loadFromFile(path));
}

// ─── Validation ──────────────────────────────────────────────────────────────

TEST_F(ConfigManagerTest, ValidateEmptyConfigHasErrors) {
    core::ConfigManager cfg;
    auto result = cfg.validate();
    // Empty config should have at least some warnings or errors about
    // missing required sections
    EXPECT_FALSE(result.errors.isEmpty() && result.warnings.isEmpty());
}

TEST_F(ConfigManagerTest, ValidateWithReasonableDefaults) {
    core::ConfigManager cfg;
    QJsonObject root;

    // Required: application section with version
    QJsonObject app;
    app["version"] = "2.3.0";
    root["application"] = app;

    QJsonObject video;
    video["fps"] = 60;
    video["width"] = 1920;
    video["height"] = 1080;
    root["video"] = video;

    QJsonObject audio;
    audio["sample_rate"] = 48000;
    audio["buffer_frames"] = 1024;
    root["audio"] = audio;

    cfg.setRoot(root);
    auto result = cfg.validate();
    // Should have no fatal errors with sensible values
    EXPECT_TRUE(result.errors.isEmpty());
}
