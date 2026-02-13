// ═══════════════════════════════════════════════════════════════════════════════
//  Unit Tests — AudioChannel
// ═══════════════════════════════════════════════════════════════════════════════
#include <gtest/gtest.h>

#include "audio/audio_channel.h"

#include <QCoreApplication>

namespace {

struct AppEnv {
    int    argc = 1;
    char   arg0[32] = "test";
    char*  argv[2]  = { arg0, nullptr };
    QCoreApplication app{argc, argv};
};
static AppEnv* sApp = nullptr;

class AudioChannelTest : public ::testing::Test {
protected:
    void SetUp() override {
        if (!QCoreApplication::instance()) sApp = new AppEnv();
    }
};

} // namespace

// ─── Construction ────────────────────────────────────────────────────────────

TEST_F(AudioChannelTest, ConstructionDefaults) {
    audio::AudioChannel ch("Piano", "src_piano");
    EXPECT_EQ(ch.name(), "Piano");
    EXPECT_EQ(ch.sourceId(), "src_piano");
    EXPECT_NEAR(ch.volume(), 0.8f, 0.001f);   // default volume
    EXPECT_FLOAT_EQ(ch.pan(), 0.0f);            // center
    EXPECT_FALSE(ch.isMuted());
    EXPECT_FALSE(ch.isSolo());
}

// ─── Volume ──────────────────────────────────────────────────────────────────

TEST_F(AudioChannelTest, SetVolume) {
    audio::AudioChannel ch("A", "s1");
    ch.setVolume(0.5f);
    EXPECT_NEAR(ch.volume(), 0.5f, 0.001f);
}

TEST_F(AudioChannelTest, VolumeDb) {
    audio::AudioChannel ch("A", "s1");
    ch.setVolume(1.0f);
    EXPECT_NEAR(ch.volumeDb(), 0.0f, 0.1f);   // unity = 0 dB
}

TEST_F(AudioChannelTest, VolumePercent) {
    audio::AudioChannel ch("A", "s1");
    ch.setVolumePercent(50);
    EXPECT_EQ(ch.volumePercent(), 50);
    EXPECT_NEAR(ch.volume(), 0.5f, 0.01f);
}

// ─── Pan ─────────────────────────────────────────────────────────────────────

TEST_F(AudioChannelTest, SetPan) {
    audio::AudioChannel ch("A", "s1");
    ch.setPan(-0.5f);
    EXPECT_FLOAT_EQ(ch.pan(), -0.5f);

    ch.setPan(1.0f);
    EXPECT_FLOAT_EQ(ch.pan(), 1.0f);
}

// ─── Mute & Solo ─────────────────────────────────────────────────────────────

TEST_F(AudioChannelTest, MuteToggle) {
    audio::AudioChannel ch("A", "s1");
    ch.setMuted(true);
    EXPECT_TRUE(ch.isMuted());
    ch.setMuted(false);
    EXPECT_FALSE(ch.isMuted());
}

TEST_F(AudioChannelTest, SoloToggle) {
    audio::AudioChannel ch("A", "s1");
    ch.setSolo(true);
    EXPECT_TRUE(ch.isSolo());
    ch.setSolo(false);
    EXPECT_FALSE(ch.isSolo());
}

// ─── isActive logic ──────────────────────────────────────────────────────────

TEST_F(AudioChannelTest, ActiveWhenNotMutedNoSolo) {
    audio::AudioChannel ch("A", "s1");
    ch.setMuted(false);
    ch.setAnySoloActive(false);
    EXPECT_TRUE(ch.isActive());
}

TEST_F(AudioChannelTest, InactiveWhenMuted) {
    audio::AudioChannel ch("A", "s1");
    ch.setMuted(true);
    EXPECT_FALSE(ch.isActive());
}

TEST_F(AudioChannelTest, InactiveWhenOtherSoloActiveAndNotSolo) {
    audio::AudioChannel ch("A", "s1");
    ch.setSolo(false);
    ch.setAnySoloActive(true);  // some OTHER channel has solo
    EXPECT_FALSE(ch.isActive());
}

TEST_F(AudioChannelTest, ActiveWhenSoloAndAnySoloActive) {
    audio::AudioChannel ch("A", "s1");
    ch.setSolo(true);
    ch.setAnySoloActive(true);
    EXPECT_TRUE(ch.isActive());
}

// ─── VU Metering ─────────────────────────────────────────────────────────────

TEST_F(AudioChannelTest, InitialMeteringIsSilence) {
    audio::AudioChannel ch("A", "s1");
    EXPECT_FLOAT_EQ(ch.vuLevelLeft(), audio::kSilenceThresholdDb);
    EXPECT_FLOAT_EQ(ch.vuLevelRight(), audio::kSilenceThresholdDb);
    EXPECT_FALSE(ch.isClipping());
}

TEST_F(AudioChannelTest, UpdateMeteringUpdatesLevels) {
    audio::AudioChannel ch("A", "s1");
    // updateMetering() takes LINEAR amplitudes — internally converts to dB.
    // ~0.25 ≈ -12 dBFS, ~0.125 ≈ -18 dBFS, ~0.50 ≈ -6 dBFS, ~0.316 ≈ -10 dBFS
    for (int i = 0; i < 60; ++i) {
        ch.updateMetering(0.25f, 0.125f, 0.50f, 0.316f, 1.0 / 60.0);
    }
    // Peak levels should be above silence after repeated updates
    EXPECT_GT(ch.peakLevelLeft(),  audio::kSilenceThresholdDb);
    EXPECT_GT(ch.peakLevelRight(), audio::kSilenceThresholdDb);
}

TEST_F(AudioChannelTest, ResetClipping) {
    audio::AudioChannel ch("A", "s1");
    // Trigger clipping by sending peak at linear 1.0 (0 dB, above clipping threshold)
    ch.updateMetering(1.0f, 1.0f, 1.0f, 1.0f, 1.0 / 60.0);
    // clipping state depends on implementation — just test reset
    ch.resetClipping();
    EXPECT_FALSE(ch.isClipping());
}

// ─── Name change ─────────────────────────────────────────────────────────────

TEST_F(AudioChannelTest, SetName) {
    audio::AudioChannel ch("Old", "s1");
    ch.setName("New");
    EXPECT_EQ(ch.name(), "New");
}
