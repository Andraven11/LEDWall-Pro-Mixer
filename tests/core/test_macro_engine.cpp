// ═══════════════════════════════════════════════════════════════════════════════
//  Unit Tests — MacroEngine
// ═══════════════════════════════════════════════════════════════════════════════
#include <gtest/gtest.h>

#include "core/macro_engine.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QTemporaryDir>

namespace {

struct AppEnv {
    int    argc = 1;
    char   arg0[32] = "test";
    char*  argv[2]  = { arg0, nullptr };
    QCoreApplication app{argc, argv};
};
static AppEnv* sApp = nullptr;

class MacroEngineTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!QCoreApplication::instance()) sApp = new AppEnv();
    }
};

} // namespace

// ─── MacroStep serialization ─────────────────────────────────────────────────

TEST_F(MacroEngineTest, MacroStepJsonRoundTrip) {
    core::MacroStep step;
    step.type    = core::MacroStepType::Action;
    step.action  = QStringLiteral("cut");
    step.comment = QStringLiteral("instant cut");

    auto json = step.toJson();
    auto restored = core::MacroStep::fromJson(json);

    EXPECT_EQ(restored.type,    core::MacroStepType::Action);
    EXPECT_EQ(restored.action,  QStringLiteral("cut"));
    EXPECT_EQ(restored.comment, QStringLiteral("instant cut"));
}

TEST_F(MacroEngineTest, MacroStepWaitRoundTrip) {
    core::MacroStep step;
    step.type   = core::MacroStepType::Wait;
    step.waitMs = 500;

    auto json = step.toJson();
    auto restored = core::MacroStep::fromJson(json);

    EXPECT_EQ(restored.type,   core::MacroStepType::Wait);
    EXPECT_EQ(restored.waitMs, 500);
}

// ─── Macro serialization ─────────────────────────────────────────────────────

TEST_F(MacroEngineTest, MacroJsonRoundTrip) {
    core::Macro macro;
    macro.id          = QStringLiteral("test-id-123");
    macro.name        = QStringLiteral("Show Opener");
    macro.description = QStringLiteral("automated opener");
    macro.hotkey      = QStringLiteral("Ctrl+F1");
    macro.enabled     = true;

    core::MacroStep s1;
    s1.type   = core::MacroStepType::Action;
    s1.action = QStringLiteral("cut");
    macro.steps.push_back(s1);

    core::MacroStep s2;
    s2.type   = core::MacroStepType::Wait;
    s2.waitMs = 1000;
    macro.steps.push_back(s2);

    auto json = macro.toJson();
    auto restored = core::Macro::fromJson(json);

    EXPECT_EQ(restored.name,    QStringLiteral("Show Opener"));
    EXPECT_EQ(restored.hotkey,  QStringLiteral("Ctrl+F1"));
    ASSERT_EQ(restored.steps.size(), 2);
    EXPECT_EQ(restored.steps[0].action, QStringLiteral("cut"));
    EXPECT_EQ(restored.steps[1].waitMs, 1000);
}

// ─── MacroEngine CRUD ────────────────────────────────────────────────────────

TEST_F(MacroEngineTest, AddAndRetrieveMacro) {
    core::MacroEngine engine;
    QString id = engine.addMacro("Test Macro");
    EXPECT_FALSE(id.isEmpty());
    EXPECT_EQ(engine.macroCount(), 1);

    auto* m = engine.macro(id);
    ASSERT_NE(m, nullptr);
    EXPECT_EQ(m->name, QStringLiteral("Test Macro"));
}

TEST_F(MacroEngineTest, RemoveMacro) {
    core::MacroEngine engine;
    QString id = engine.addMacro("Removable");
    EXPECT_TRUE(engine.removeMacro(id));
    EXPECT_EQ(engine.macroCount(), 0);
    EXPECT_FALSE(engine.removeMacro(id));  // already removed
}

TEST_F(MacroEngineTest, RenameMacro) {
    core::MacroEngine engine;
    QString id = engine.addMacro("Old");
    EXPECT_TRUE(engine.renameMacro(id, "New"));
    EXPECT_EQ(engine.macro(id)->name, QStringLiteral("New"));
}

// ─── Step editing ────────────────────────────────────────────────────────────

TEST_F(MacroEngineTest, AddAndRemoveSteps) {
    core::MacroEngine engine;
    QString id = engine.addMacro("Steps");

    core::MacroStep s;
    s.type   = core::MacroStepType::Action;
    s.action = QStringLiteral("cut");
    EXPECT_TRUE(engine.addStep(id, s));

    s.action = QStringLiteral("auto_transition");
    EXPECT_TRUE(engine.addStep(id, s));

    ASSERT_EQ(engine.macro(id)->steps.size(), 2);

    EXPECT_TRUE(engine.removeStep(id, 0));
    ASSERT_EQ(engine.macro(id)->steps.size(), 1);
    EXPECT_EQ(engine.macro(id)->steps[0].action, QStringLiteral("auto_transition"));
}

TEST_F(MacroEngineTest, MoveStep) {
    core::MacroEngine engine;
    QString id = engine.addMacro("Move");

    core::MacroStep s1;
    s1.type   = core::MacroStepType::Action;
    s1.action = QStringLiteral("A");
    engine.addStep(id, s1);

    core::MacroStep s2;
    s2.type   = core::MacroStepType::Action;
    s2.action = QStringLiteral("B");
    engine.addStep(id, s2);

    EXPECT_TRUE(engine.moveStep(id, 0, 1));
    EXPECT_EQ(engine.macro(id)->steps[0].action, QStringLiteral("B"));
    EXPECT_EQ(engine.macro(id)->steps[1].action, QStringLiteral("A"));
}

// ─── Hotkeys ─────────────────────────────────────────────────────────────────

TEST_F(MacroEngineTest, SetAndClearHotkey) {
    core::MacroEngine engine;
    QString id = engine.addMacro("Hotkey");
    EXPECT_TRUE(engine.setHotkey(id, "Ctrl+F5"));
    EXPECT_EQ(engine.macro(id)->hotkey, QStringLiteral("Ctrl+F5"));

    engine.clearHotkey(id);
    EXPECT_TRUE(engine.macro(id)->hotkey.isEmpty());
}

// ─── Engine-level serialization ──────────────────────────────────────────────

TEST_F(MacroEngineTest, EngineJsonRoundTrip) {
    core::MacroEngine engine;
    engine.addMacro("Macro A");
    engine.addMacro("Macro B");

    QJsonObject json = engine.toJson();

    core::MacroEngine engine2;
    EXPECT_TRUE(engine2.fromJson(json));
    EXPECT_EQ(engine2.macroCount(), 2);
}

TEST_F(MacroEngineTest, SaveAndLoadFile) {
    QTemporaryDir tmpDir;
    ASSERT_TRUE(tmpDir.isValid());
    const QString path = tmpDir.path() + "/macros.json";

    core::MacroEngine writer;
    writer.addMacro("FileTest");
    ASSERT_TRUE(writer.saveToFile(path));

    core::MacroEngine reader;
    ASSERT_TRUE(reader.loadFromFile(path));
    EXPECT_EQ(reader.macroCount(), 1);
}

// ─── Available actions ───────────────────────────────────────────────────────

TEST_F(MacroEngineTest, AvailableActionsNotEmpty) {
    core::MacroEngine engine;
    auto actions = engine.availableActions();
    EXPECT_FALSE(actions.isEmpty());
    EXPECT_TRUE(actions.contains("cut"));
}
