// ═══════════════════════════════════════════════════════════════════════════════
//  Unit Tests — KeyframeTrack (animation)
// ═══════════════════════════════════════════════════════════════════════════════
#include <gtest/gtest.h>

#include "animation/keyframe_animation.h"

#include <QCoreApplication>
#include <cmath>

namespace {

struct AppEnv {
    int    argc = 1;
    char   arg0[32] = "test";
    char*  argv[2]  = { arg0, nullptr };
    QCoreApplication app{argc, argv};
};
static AppEnv* sApp = nullptr;

class KeyframeTrackTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!QCoreApplication::instance()) sApp = new AppEnv();
    }
};

} // namespace

// ─── Basic operations ────────────────────────────────────────────────────────

TEST_F(KeyframeTrackTest, EmptyTrackReturnsDefault) {
    animation::KeyframeTrack track(animation::AnimProperty::PosX);
    EXPECT_TRUE(track.isEmpty());
    EXPECT_EQ(track.count(), 0);
    EXPECT_FLOAT_EQ(track.evaluate(0, 42.0f), 42.0f);
}

TEST_F(KeyframeTrackTest, SingleKeyframeReturnsValue) {
    animation::KeyframeTrack track(animation::AnimProperty::PosX);
    track.addKeyframe(0, 100.0f);
    EXPECT_EQ(track.count(), 1);
    EXPECT_FLOAT_EQ(track.evaluate(0, 0.0f), 100.0f);
    EXPECT_FLOAT_EQ(track.evaluate(1000, 0.0f), 100.0f);  // extend beyond
}

TEST_F(KeyframeTrackTest, LinearInterpolation) {
    animation::KeyframeTrack track(animation::AnimProperty::PosX);
    track.addKeyframe(0,    0.0f, animation::InterpMode::Linear);
    track.addKeyframe(1000, 100.0f, animation::InterpMode::Linear);

    // Midpoint
    float mid = track.evaluate(500, 0.0f);
    EXPECT_NEAR(mid, 50.0f, 0.5f);

    // Quarter
    float q = track.evaluate(250, 0.0f);
    EXPECT_NEAR(q, 25.0f, 0.5f);

    // Before first keyframe
    EXPECT_FLOAT_EQ(track.evaluate(-100, 0.0f), 0.0f);

    // After last keyframe
    EXPECT_FLOAT_EQ(track.evaluate(2000, 0.0f), 100.0f);
}

TEST_F(KeyframeTrackTest, HoldInterpolation) {
    animation::KeyframeTrack track(animation::AnimProperty::Opacity);
    track.addKeyframe(0,    1.0f, animation::InterpMode::Hold);
    track.addKeyframe(1000, 0.0f, animation::InterpMode::Hold);

    // Hold should keep the previous keyframe's value until exact next time
    EXPECT_FLOAT_EQ(track.evaluate(0,   0.0f), 1.0f);
    EXPECT_FLOAT_EQ(track.evaluate(500, 0.0f), 1.0f);  // still 1.0 (held)
    EXPECT_FLOAT_EQ(track.evaluate(1000, 0.0f), 0.0f);  // snaps at exact time
}

TEST_F(KeyframeTrackTest, EaseInSlowerStart) {
    animation::KeyframeTrack track(animation::AnimProperty::PosX);
    track.addKeyframe(0,    0.0f, animation::InterpMode::EaseIn);
    track.addKeyframe(1000, 100.0f);

    float q = track.evaluate(250, 0.0f);
    // EaseIn: at 25% time, value should be LESS than 25 (slow start)
    EXPECT_LT(q, 25.0f);
}

TEST_F(KeyframeTrackTest, EaseOutSlowerEnd) {
    animation::KeyframeTrack track(animation::AnimProperty::PosX);
    track.addKeyframe(0,    0.0f, animation::InterpMode::EaseOut);
    track.addKeyframe(1000, 100.0f);

    float q = track.evaluate(250, 0.0f);
    // EaseOut: at 25% time, value should be MORE than 25 (fast start)
    EXPECT_GT(q, 25.0f);
}

// ─── Add / Remove / Replace ──────────────────────────────────────────────────

TEST_F(KeyframeTrackTest, AddKeyframeReplacesAtSameTime) {
    animation::KeyframeTrack track(animation::AnimProperty::PosX);
    track.addKeyframe(500, 10.0f);
    track.addKeyframe(500, 99.0f);  // replace
    EXPECT_EQ(track.count(), 1);
    EXPECT_FLOAT_EQ(track.evaluate(500, 0.0f), 99.0f);
}

TEST_F(KeyframeTrackTest, RemoveKeyframe) {
    animation::KeyframeTrack track(animation::AnimProperty::PosX);
    track.addKeyframe(0,    0.0f);
    track.addKeyframe(1000, 100.0f);
    EXPECT_EQ(track.count(), 2);

    EXPECT_TRUE(track.removeKeyframe(1000));
    EXPECT_EQ(track.count(), 1);

    EXPECT_FALSE(track.removeKeyframe(5000));  // not found
}

TEST_F(KeyframeTrackTest, ClearRemovesAll) {
    animation::KeyframeTrack track(animation::AnimProperty::Rotation);
    track.addKeyframe(0, 0.0f);
    track.addKeyframe(500, 180.0f);
    track.addKeyframe(1000, 360.0f);
    EXPECT_EQ(track.count(), 3);
    track.clear();
    EXPECT_TRUE(track.isEmpty());
}

// ─── Time range ──────────────────────────────────────────────────────────────

TEST_F(KeyframeTrackTest, StartAndEndTime) {
    animation::KeyframeTrack track(animation::AnimProperty::PosY);
    track.addKeyframe(200, 0.0f);
    track.addKeyframe(800, 50.0f);
    track.addKeyframe(500, 25.0f);

    EXPECT_EQ(track.startTime(), 200);
    EXPECT_EQ(track.endTime(), 800);
}

// ─── Multi-keyframe interpolation ────────────────────────────────────────────

TEST_F(KeyframeTrackTest, ThreeKeyframeLinearSegments) {
    animation::KeyframeTrack track(animation::AnimProperty::PosX);
    track.addKeyframe(0,    0.0f,   animation::InterpMode::Linear);
    track.addKeyframe(500,  100.0f, animation::InterpMode::Linear);
    track.addKeyframe(1000, 0.0f,   animation::InterpMode::Linear);

    EXPECT_NEAR(track.evaluate(250,  0.0f), 50.0f,  1.0f);
    EXPECT_NEAR(track.evaluate(500,  0.0f), 100.0f, 0.1f);
    EXPECT_NEAR(track.evaluate(750,  0.0f), 50.0f,  1.0f);
    EXPECT_NEAR(track.evaluate(1000, 0.0f), 0.0f,   0.1f);
}

// ─── JSON serialization ─────────────────────────────────────────────────────

TEST_F(KeyframeTrackTest, JsonRoundTrip) {
    animation::KeyframeTrack track(animation::AnimProperty::ScaleX);
    track.addKeyframe(0,    1.0f, animation::InterpMode::Linear);
    track.addKeyframe(500,  2.0f, animation::InterpMode::EaseInOut);
    track.addKeyframe(1000, 1.0f, animation::InterpMode::Hold);

    auto json = track.toJson();
    auto restored = animation::KeyframeTrack::fromJson(json);

    EXPECT_EQ(restored.property(), animation::AnimProperty::ScaleX);
    EXPECT_EQ(restored.count(), 3);
    EXPECT_FLOAT_EQ(restored.keyframes()[0].value, 1.0f);
    EXPECT_FLOAT_EQ(restored.keyframes()[1].value, 2.0f);
    EXPECT_FLOAT_EQ(restored.keyframes()[2].value, 1.0f);
}

// ─── Enum name helpers ───────────────────────────────────────────────────────

TEST_F(KeyframeTrackTest, PropertyNames) {
    EXPECT_STREQ(animation::animPropertyName(animation::AnimProperty::PosX),     "posX");
    EXPECT_STREQ(animation::animPropertyName(animation::AnimProperty::Opacity),  "opacity");
    EXPECT_STREQ(animation::animPropertyName(animation::AnimProperty::Rotation), "rotation");
}

TEST_F(KeyframeTrackTest, InterpModeNames) {
    EXPECT_STREQ(animation::interpModeName(animation::InterpMode::Linear),   "Linear");
    EXPECT_STREQ(animation::interpModeName(animation::InterpMode::EaseIn),   "EaseIn");
    EXPECT_STREQ(animation::interpModeName(animation::InterpMode::Hold),     "Hold");
}
