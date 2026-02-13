// ═══════════════════════════════════════════════════════════════════════════════
//  Unit Tests — Logger
// ═══════════════════════════════════════════════════════════════════════════════
#include <gtest/gtest.h>

#include "core/logger.h"

#include <QCoreApplication>
#include <QTemporaryDir>
#include <QFile>
#include <QTextStream>
#include <QJsonDocument>
#include <QJsonObject>

namespace {

struct AppEnv {
    int    argc = 1;
    char   arg0[32] = "test";
    char*  argv[2]  = { arg0, nullptr };
    QCoreApplication app{argc, argv};
};
static AppEnv* sApp = nullptr;

class LoggerTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!QCoreApplication::instance()) sApp = new AppEnv();
        core::Logger::setLevel(core::Logger::Level::Debug);
        core::Logger::setJsonFormat(false);
    }
    void TearDown() override {
        core::Logger::setLogFile({});
        core::Logger::setJsonFormat(false);
    }
};

} // namespace

TEST_F(LoggerTest, SetLevelFilters) {
    core::Logger::setLevel(core::Logger::Level::Warning);
    // Debug and Info should be suppressed — verify no crash
    core::Logger::debug("suppressed debug message");
    core::Logger::info("suppressed info message");
    // Warn and error should pass through — no crash = pass
    core::Logger::warn("visible warning");
    core::Logger::error("visible error");
}

TEST_F(LoggerTest, LogToFile) {
    QTemporaryDir tmpDir;
    ASSERT_TRUE(tmpDir.isValid());
    const QString logPath = tmpDir.path() + "/test.log";

    core::Logger::setLogFile(logPath);
    core::Logger::info("test message for file");
    core::Logger::setLogFile({});  // flush & close

    QFile f(logPath);
    ASSERT_TRUE(f.open(QIODevice::ReadOnly | QIODevice::Text));
    const QString contents = QTextStream(&f).readAll();
    EXPECT_TRUE(contents.contains("test message for file"));
}

TEST_F(LoggerTest, JsonFormatProducesValidJson) {
    QTemporaryDir tmpDir;
    ASSERT_TRUE(tmpDir.isValid());
    const QString logPath = tmpDir.path() + "/json.log";

    core::Logger::setJsonFormat(true);
    core::Logger::setLogFile(logPath);
    core::Logger::info("json test", "TestSub");
    core::Logger::setLogFile({});
    core::Logger::setJsonFormat(false);

    QFile f(logPath);
    ASSERT_TRUE(f.open(QIODevice::ReadOnly | QIODevice::Text));
    const QString line = QTextStream(&f).readLine().trimmed();
    // Should be parseable JSON with known keys
    auto doc = QJsonDocument::fromJson(line.toUtf8());
    ASSERT_FALSE(doc.isNull());
    auto obj = doc.object();
    EXPECT_TRUE(obj.contains("msg"));
    EXPECT_TRUE(obj.contains("level"));
}
