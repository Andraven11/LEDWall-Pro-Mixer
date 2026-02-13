// ═══════════════════════════════════════════════════════════════════════════════
//  Unit Tests — audio_types (pure math / data structures)
// ═══════════════════════════════════════════════════════════════════════════════
#include <gtest/gtest.h>

#include "audio/audio_types.h"

#include <cmath>

using namespace audio;

// ─── bytesPerSample ──────────────────────────────────────────────────────────

TEST(AudioTypes, BytesPerSampleInt16) {
    EXPECT_EQ(bytesPerSample(SampleFormat::Int16), 2);
}

TEST(AudioTypes, BytesPerSampleInt24) {
    EXPECT_EQ(bytesPerSample(SampleFormat::Int24), 3);
}

TEST(AudioTypes, BytesPerSampleInt32) {
    EXPECT_EQ(bytesPerSample(SampleFormat::Int32), 4);
}

TEST(AudioTypes, BytesPerSampleFloat32) {
    EXPECT_EQ(bytesPerSample(SampleFormat::Float32), 4);
}

TEST(AudioTypes, BytesPerSampleFloat64) {
    EXPECT_EQ(bytesPerSample(SampleFormat::Float64), 8);
}

TEST(AudioTypes, BytesPerSampleUnknownIsZero) {
    EXPECT_EQ(bytesPerSample(SampleFormat::Unknown), 0);
}

// ─── AudioFormat ─────────────────────────────────────────────────────────────

TEST(AudioFormat, BytesPerFrame) {
    AudioFormat fmt;
    fmt.sampleRate = 48000;
    fmt.channels   = 2;
    fmt.format     = SampleFormat::Float32;
    EXPECT_EQ(fmt.bytesPerFrame(), 8);  // 4 bytes * 2 channels
}

TEST(AudioFormat, BytesPerSecond) {
    AudioFormat fmt;
    fmt.sampleRate = 48000;
    fmt.channels   = 2;
    fmt.format     = SampleFormat::Float32;
    EXPECT_EQ(fmt.bytesPerSecond(), 48000 * 8);
}

TEST(AudioFormat, FramesToSeconds) {
    AudioFormat fmt;
    fmt.sampleRate = 48000;
    double dur = fmt.framesToSeconds(48000);
    EXPECT_DOUBLE_EQ(dur, 1.0);
}

TEST(AudioFormat, FramesToSecondsZeroSampleRate) {
    AudioFormat fmt;
    fmt.sampleRate = 0;
    EXPECT_DOUBLE_EQ(fmt.framesToSeconds(12345), 0.0);
}

TEST(AudioFormat, SecondsToFrames) {
    AudioFormat fmt;
    fmt.sampleRate = 48000;
    EXPECT_EQ(fmt.secondsToFrames(0.5), 24000);
}

TEST(AudioFormat, EqualityOperator) {
    AudioFormat a, b;
    EXPECT_EQ(a, b);
    b.sampleRate = 44100;
    EXPECT_NE(a, b);
}

// ─── linearToDb / dbToLinear ─────────────────────────────────────────────────

TEST(AudioConversions, UnityLinearIsZeroDb) {
    EXPECT_NEAR(linearToDb(1.0f), 0.0f, 0.01f);
}

TEST(AudioConversions, ZeroLinearReturnsSilence) {
    EXPECT_FLOAT_EQ(linearToDb(0.0f), kSilenceThresholdDb);
}

TEST(AudioConversions, NegativeLinearReturnsSilence) {
    EXPECT_FLOAT_EQ(linearToDb(-0.5f), kSilenceThresholdDb);
}

TEST(AudioConversions, DbToLinearUnity) {
    EXPECT_NEAR(dbToLinear(0.0f), 1.0f, 0.01f);
}

TEST(AudioConversions, DbToLinearSilence) {
    EXPECT_FLOAT_EQ(dbToLinear(kSilenceThresholdDb), 0.0f);
}

TEST(AudioConversions, RoundTrip) {
    float original = 0.5f;
    float db = linearToDb(original);
    float back = dbToLinear(db);
    EXPECT_NEAR(back, original, 0.001f);
}

TEST(AudioConversions, KnownValue6dbIsDoubleAmplitude) {
    // +6 dB ≈ 2× amplitude
    float lin = dbToLinear(6.0f);
    EXPECT_NEAR(lin, 2.0f, 0.05f);
}

TEST(AudioConversions, KnownValueMinus6dbIsHalfAmplitude) {
    float lin = dbToLinear(-6.0f);
    EXPECT_NEAR(lin, 0.5f, 0.03f);
}

// ─── clampSample ─────────────────────────────────────────────────────────────

TEST(AudioClamp, InRangeUnchanged) {
    EXPECT_FLOAT_EQ(clampSample(0.5f), 0.5f);
    EXPECT_FLOAT_EQ(clampSample(-0.5f), -0.5f);
    EXPECT_FLOAT_EQ(clampSample(0.0f), 0.0f);
}

TEST(AudioClamp, AboveOneClamped) {
    EXPECT_FLOAT_EQ(clampSample(1.5f), 1.0f);
    EXPECT_FLOAT_EQ(clampSample(999.0f), 1.0f);
}

TEST(AudioClamp, BelowNegOneClipped) {
    EXPECT_FLOAT_EQ(clampSample(-1.5f), -1.0f);
    EXPECT_FLOAT_EQ(clampSample(-100.0f), -1.0f);
}

// ─── equalPowerPan ───────────────────────────────────────────────────────────

TEST(AudioPan, CenterMinusThreeDb) {
    PanGains g = equalPowerPan(0.0f);
    // At center, both gains should be equal ≈ 0.707 (-3 dB)
    EXPECT_NEAR(g.left, g.right, 0.001f);
    EXPECT_NEAR(g.left, std::cos(3.14159265358979323846 / 4.0), 0.01f);
}

TEST(AudioPan, FullLeftNoRight) {
    PanGains g = equalPowerPan(-1.0f);
    EXPECT_NEAR(g.left, 1.0f, 0.01f);
    EXPECT_NEAR(g.right, 0.0f, 0.01f);
}

TEST(AudioPan, FullRightNoLeft) {
    PanGains g = equalPowerPan(1.0f);
    EXPECT_NEAR(g.left, 0.0f, 0.01f);
    EXPECT_NEAR(g.right, 1.0f, 0.01f);
}

TEST(AudioPan, ConstantPower) {
    // For any pan position, left² + right² ≈ 1.0
    for (float p = -1.0f; p <= 1.0f; p += 0.1f) {
        PanGains g = equalPowerPan(p);
        float power = g.left * g.left + g.right * g.right;
        EXPECT_NEAR(power, 1.0f, 0.01f) << "pan=" << p;
    }
}

// ─── Constants sanity ────────────────────────────────────────────────────────

TEST(AudioConstants, DefaultsAreSane) {
    EXPECT_EQ(kDefaultSampleRate, 48000);
    EXPECT_EQ(kDefaultChannels, 2);
    EXPECT_GT(kMaxChannels, kDefaultChannels);
    EXPECT_LT(kSilenceThresholdDb, -60.0f);
}
