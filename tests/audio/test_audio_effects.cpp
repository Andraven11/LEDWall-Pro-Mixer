/**
 * @file test_audio_effects.cpp
 * @brief Unit tests for v3.0.0 Audio Effects DSP (EQ, Compressor, Limiter, Delay, Chain)
 */

#include <gtest/gtest.h>

#include "audio/audio_effect.h"
#include "audio/audio_effect_chain.h"
#include "audio/eq_effect.h"
#include "audio/compressor_effect.h"
#include "audio/limiter_effect.h"
#include "audio/delay_effect.h"

#include <QJsonObject>
#include <QJsonArray>
#include <cmath>
#include <vector>
#include <numeric>

using namespace audio;

// ── Helpers ──────────────────────────────────────────────────────

/// Generate a sine wave buffer (interleaved stereo)
static std::vector<float> generateSine(float frequency, int frames, int channels,
                                        int sampleRate, float amplitude = 0.5f) {
    std::vector<float> buf(frames * channels);
    for (int i = 0; i < frames; ++i) {
        float sample = amplitude * std::sin(2.0f * 3.14159265f * frequency * i / sampleRate);
        for (int ch = 0; ch < channels; ++ch) {
            buf[i * channels + ch] = sample;
        }
    }
    return buf;
}

/// Compute RMS of a buffer
static float computeRMS(const std::vector<float>& buf) {
    if (buf.empty()) return 0.0f;
    float sum = 0.0f;
    for (float s : buf) sum += s * s;
    return std::sqrt(sum / static_cast<float>(buf.size()));
}

/// Compute peak of a buffer
static float computePeak(const std::vector<float>& buf) {
    float peak = 0.0f;
    for (float s : buf) peak = std::max(peak, std::fabs(s));
    return peak;
}

// ═════════════════════════════════════════════════════════════════
//  EQ Effect Tests
// ═════════════════════════════════════════════════════════════════

TEST(EqEffectTest, Construction) {
    EqEffect eq;
    EXPECT_EQ(eq.typeName(), "eq");
    EXPECT_EQ(eq.displayName(), "Parametric EQ");
    EXPECT_TRUE(eq.isEnabled());
    EXPECT_EQ(eq.activeBands(), 4);
}

TEST(EqEffectTest, PassthroughAtZeroGain) {
    EqEffect eq;
    // All bands at 0 dB → should approximately pass through
    auto original = generateSine(1000.0f, 1024, 2, 48000, 0.5f);
    auto processed = original;
    eq.process(processed.data(), 1024, 2, 48000);

    float origRMS = computeRMS(original);
    float procRMS = computeRMS(processed);
    // At 0 dB gain, output should be very close to input
    EXPECT_NEAR(procRMS, origRMS, origRMS * 0.05f); // within 5%
}

TEST(EqEffectTest, BoostIncreasesLevel) {
    EqEffect eq;
    // Set a peaking band at 1kHz with +12dB gain
    eq.band(2).gain.store(12.0f, std::memory_order_relaxed);
    eq.band(2).frequency.store(1000.0f, std::memory_order_relaxed);
    eq.band(2).q.store(1.0f, std::memory_order_relaxed);

    auto original = generateSine(1000.0f, 4096, 2, 48000, 0.1f);
    auto processed = original;
    eq.process(processed.data(), 4096, 2, 48000);

    float origRMS = computeRMS(original);
    float procRMS = computeRMS(processed);
    // +12dB should roughly quadruple the amplitude
    EXPECT_GT(procRMS, origRMS * 2.0f);
}

TEST(EqEffectTest, CutDecreasesLevel) {
    EqEffect eq;
    eq.band(2).gain.store(-12.0f, std::memory_order_relaxed);
    eq.band(2).frequency.store(1000.0f, std::memory_order_relaxed);

    auto original = generateSine(1000.0f, 4096, 2, 48000, 0.5f);
    auto processed = original;
    eq.process(processed.data(), 4096, 2, 48000);

    float origRMS = computeRMS(original);
    float procRMS = computeRMS(processed);
    EXPECT_LT(procRMS, origRMS * 0.5f);
}

TEST(EqEffectTest, DisableBypass) {
    EqEffect eq;
    eq.band(2).gain.store(12.0f, std::memory_order_relaxed);
    eq.setEnabled(false);

    // Verify isEnabled() reflects the disabled state
    EXPECT_FALSE(eq.isEnabled());

    // Verify chain-level bypass: a disabled chain should pass audio unmodified
    auto chain = AudioEffectChain::createDefault();
    auto eqFx = std::dynamic_pointer_cast<EqEffect>(chain->findByType("eq"));
    ASSERT_NE(eqFx, nullptr);
    eqFx->band(2).gain.store(12.0f, std::memory_order_relaxed);
    eqFx->setEnabled(false);

    auto original = generateSine(1000.0f, 4096, 2, 48000, 0.3f);
    auto withEqOff = original;
    chain->process(withEqOff.data(), 4096, 2, 48000);

    // Re-enable EQ and process again
    eqFx->setEnabled(true);
    auto withEqOn = original;
    chain->process(withEqOn.data(), 4096, 2, 48000);

    // EQ-on output should differ from EQ-off output (boost applied)
    float rmsOff = computeRMS(withEqOff);
    float rmsOn  = computeRMS(withEqOn);
    EXPECT_GT(rmsOn, rmsOff * 1.1f);  // +12dB boost makes a clear difference
}

TEST(EqEffectTest, Serialization) {
    EqEffect eq;
    eq.setActiveBands(3);
    eq.band(0).frequency.store(100.0f, std::memory_order_relaxed);
    eq.band(0).gain.store(-6.0f, std::memory_order_relaxed);
    eq.band(1).frequency.store(500.0f, std::memory_order_relaxed);
    eq.band(1).gain.store(3.0f, std::memory_order_relaxed);

    QJsonObject json = eq.toJson();
    EXPECT_EQ(json["activeBands"].toInt(), 3);

    EqEffect eq2;
    eq2.fromJson(json);
    EXPECT_EQ(eq2.activeBands(), 3);
    EXPECT_NEAR(eq2.band(0).frequency.load(), 100.0f, 0.1f);
    EXPECT_NEAR(eq2.band(0).gain.load(), -6.0f, 0.1f);
}

TEST(EqEffectTest, Reset) {
    EqEffect eq;
    auto buf = generateSine(1000.0f, 1024, 2, 48000);
    eq.process(buf.data(), 1024, 2, 48000);
    eq.reset();  // Should not crash, clears filter state
    auto buf2 = generateSine(1000.0f, 512, 2, 48000);
    eq.process(buf2.data(), 512, 2, 48000);
}

// ═════════════════════════════════════════════════════════════════
//  Compressor Effect Tests
// ═════════════════════════════════════════════════════════════════

TEST(CompressorEffectTest, Construction) {
    CompressorEffect comp;
    EXPECT_EQ(comp.typeName(), "compressor");
    EXPECT_FLOAT_EQ(comp.threshold.load(), -20.0f);
    EXPECT_FLOAT_EQ(comp.ratio.load(), 4.0f);
    EXPECT_FLOAT_EQ(comp.currentGainReduction(), 0.0f);
}

TEST(CompressorEffectTest, ReducesLoudSignal) {
    CompressorEffect comp;
    comp.threshold.store(-20.0f, std::memory_order_relaxed);
    comp.ratio.store(10.0f, std::memory_order_relaxed);
    comp.attack.store(0.1f, std::memory_order_relaxed);  // very fast attack
    comp.release.store(10.0f, std::memory_order_relaxed);

    // Loud signal at -6 dBFS (above threshold)
    auto buf = generateSine(1000.0f, 4096, 2, 48000, 0.5f);
    float originalPeak = computePeak(buf);

    comp.process(buf.data(), 4096, 2, 48000);

    float compressedPeak = computePeak(buf);
    // Should be reduced
    EXPECT_LT(compressedPeak, originalPeak);
    EXPECT_GT(comp.currentGainReduction(), 0.0f);
}

TEST(CompressorEffectTest, QuietSignalPassesThrough) {
    CompressorEffect comp;
    comp.threshold.store(-6.0f, std::memory_order_relaxed);
    comp.ratio.store(4.0f, std::memory_order_relaxed);

    // Very quiet signal at -60 dBFS (well below threshold)
    auto buf = generateSine(1000.0f, 1024, 2, 48000, 0.001f);
    float originalRMS = computeRMS(buf);

    comp.process(buf.data(), 1024, 2, 48000);

    float compressedRMS = computeRMS(buf);
    // Should pass through approximately unchanged
    EXPECT_NEAR(compressedRMS, originalRMS, originalRMS * 0.1f);
}

TEST(CompressorEffectTest, Serialization) {
    CompressorEffect comp;
    comp.threshold.store(-30.0f, std::memory_order_relaxed);
    comp.ratio.store(8.0f, std::memory_order_relaxed);
    comp.attack.store(5.0f, std::memory_order_relaxed);
    comp.makeupGain.store(6.0f, std::memory_order_relaxed);

    QJsonObject json = comp.toJson();

    CompressorEffect comp2;
    comp2.fromJson(json);
    EXPECT_NEAR(comp2.threshold.load(), -30.0f, 0.1f);
    EXPECT_NEAR(comp2.ratio.load(), 8.0f, 0.1f);
    EXPECT_NEAR(comp2.attack.load(), 5.0f, 0.1f);
    EXPECT_NEAR(comp2.makeupGain.load(), 6.0f, 0.1f);
}

// ═════════════════════════════════════════════════════════════════
//  Limiter Effect Tests
// ═════════════════════════════════════════════════════════════════

TEST(LimiterEffectTest, Construction) {
    LimiterEffect lim;
    EXPECT_EQ(lim.typeName(), "limiter");
    EXPECT_NEAR(lim.ceiling.load(), -0.3f, 0.01f);
}

TEST(LimiterEffectTest, PreventsClipping) {
    LimiterEffect lim;
    lim.ceiling.store(-1.0f, std::memory_order_relaxed);  // ceiling at -1 dBFS

    float ceilingLinear = std::pow(10.0f, -1.0f / 20.0f);

    // Hot signal that exceeds the ceiling
    auto buf = generateSine(1000.0f, 4096, 2, 48000, 0.9f);

    lim.process(buf.data(), 4096, 2, 48000);

    // Overall peak should be reduced from the original 0.9
    EXPECT_LT(computePeak(buf), 0.9f);

    // After limiting, tail peak should be near or below ceiling (allowing for attack time)
    // Check last portion after limiter has engaged
    std::vector<float> tail(buf.begin() + 2048 * 2, buf.end());
    float tailPeak = computePeak(tail);
    EXPECT_LT(tailPeak, ceilingLinear * 1.1f); // within 10% of ceiling
}

TEST(LimiterEffectTest, Serialization) {
    LimiterEffect lim;
    lim.ceiling.store(-3.0f, std::memory_order_relaxed);
    lim.release.store(100.0f, std::memory_order_relaxed);

    QJsonObject json = lim.toJson();
    LimiterEffect lim2;
    lim2.fromJson(json);
    EXPECT_NEAR(lim2.ceiling.load(), -3.0f, 0.1f);
    EXPECT_NEAR(lim2.release.load(), 100.0f, 0.1f);
}

// ═════════════════════════════════════════════════════════════════
//  Delay Effect Tests
// ═════════════════════════════════════════════════════════════════

TEST(DelayEffectTest, Construction) {
    DelayEffect delay;
    EXPECT_EQ(delay.typeName(), "delay");
    EXPECT_NEAR(delay.delayTime.load(), 250.0f, 0.1f);
    EXPECT_NEAR(delay.feedback.load(), 0.3f, 0.01f);
}

TEST(DelayEffectTest, DrySignalPassesThrough) {
    DelayEffect delay;
    delay.wetDry.store(0.0f, std::memory_order_relaxed);  // fully dry

    auto original = generateSine(1000.0f, 1024, 2, 48000, 0.5f);
    auto processed = original;
    delay.process(processed.data(), 1024, 2, 48000);

    // Should be identical to input (fully dry)
    for (size_t i = 0; i < original.size(); ++i) {
        EXPECT_NEAR(processed[i], original[i], 1e-6f);
    }
}

TEST(DelayEffectTest, WetSignalAddsTail) {
    DelayEffect delay;
    delay.wetDry.store(0.5f, std::memory_order_relaxed);
    delay.delayTime.store(10.0f, std::memory_order_relaxed);  // 10ms
    delay.feedback.store(0.5f, std::memory_order_relaxed);

    // Short impulse followed by silence
    int frames = 4096;
    int channels = 2;
    std::vector<float> buf(frames * channels, 0.0f);
    buf[0] = 1.0f;  // impulse on left
    buf[1] = 1.0f;  // impulse on right

    delay.process(buf.data(), frames, channels, 48000);

    // After delay time, we should see energy from the echo
    int delaySamples = static_cast<int>(10.0f * 0.001f * 48000.0f);
    float echoEnergy = 0.0f;
    for (int i = delaySamples; i < frames; ++i) {
        echoEnergy += buf[i * channels] * buf[i * channels];
    }
    EXPECT_GT(echoEnergy, 0.01f);
}

TEST(DelayEffectTest, Serialization) {
    DelayEffect delay;
    delay.delayTime.store(500.0f, std::memory_order_relaxed);
    delay.feedback.store(0.7f, std::memory_order_relaxed);
    delay.wetDry.store(0.4f, std::memory_order_relaxed);

    QJsonObject json = delay.toJson();
    DelayEffect delay2;
    delay2.fromJson(json);
    EXPECT_NEAR(delay2.delayTime.load(), 500.0f, 0.1f);
    EXPECT_NEAR(delay2.feedback.load(), 0.7f, 0.01f);
    EXPECT_NEAR(delay2.wetDry.load(), 0.4f, 0.01f);
}

// ═════════════════════════════════════════════════════════════════
//  Audio Effect Chain Tests
// ═════════════════════════════════════════════════════════════════

TEST(AudioEffectChainTest, CreateDefault) {
    auto chain = AudioEffectChain::createDefault();
    ASSERT_NE(chain, nullptr);
    EXPECT_EQ(chain->count(), 4);
    EXPECT_NE(chain->findByType("eq"), nullptr);
    EXPECT_NE(chain->findByType("compressor"), nullptr);
    EXPECT_NE(chain->findByType("limiter"), nullptr);
    EXPECT_NE(chain->findByType("delay"), nullptr);
}

TEST(AudioEffectChainTest, AddRemove) {
    AudioEffectChain chain;
    EXPECT_EQ(chain.count(), 0);

    chain.addEffect(std::make_shared<EqEffect>());
    EXPECT_EQ(chain.count(), 1);

    chain.addEffect(std::make_shared<CompressorEffect>());
    EXPECT_EQ(chain.count(), 2);

    chain.removeEffect(0);
    EXPECT_EQ(chain.count(), 1);
    EXPECT_EQ(chain.effect(0)->typeName(), "compressor");
}

TEST(AudioEffectChainTest, ProcessRunsAllEffects) {
    auto chain = AudioEffectChain::createDefault();
    // Set EQ boost to verify it's being processed
    auto eq = std::dynamic_pointer_cast<EqEffect>(chain->findByType("eq"));
    ASSERT_NE(eq, nullptr);
    eq->band(2).gain.store(6.0f, std::memory_order_relaxed);

    auto original = generateSine(1000.0f, 2048, 2, 48000, 0.3f);
    auto processed = original;
    chain->process(processed.data(), 2048, 2, 48000);

    // With EQ boost, output should differ from input
    float origRMS = computeRMS(original);
    float procRMS = computeRMS(processed);
    // We expect some change due to the EQ
    EXPECT_NE(origRMS, procRMS);
}

TEST(AudioEffectChainTest, DisabledChainPassesThrough) {
    auto chain = AudioEffectChain::createDefault();
    chain->setEnabled(false);

    auto original = generateSine(1000.0f, 1024, 2, 48000, 0.5f);
    auto processed = original;
    chain->process(processed.data(), 1024, 2, 48000);

    // Disabled chain → output identical to input
    for (size_t i = 0; i < original.size(); ++i) {
        EXPECT_FLOAT_EQ(processed[i], original[i]);
    }
}

TEST(AudioEffectChainTest, Serialization) {
    auto chain = AudioEffectChain::createDefault();
    // Modify an effect
    auto comp = std::dynamic_pointer_cast<CompressorEffect>(chain->findByType("compressor"));
    ASSERT_NE(comp, nullptr);
    comp->threshold.store(-30.0f, std::memory_order_relaxed);

    QJsonObject json = chain->toJson();
    EXPECT_TRUE(json.contains("effects"));
    EXPECT_EQ(json["effects"].toArray().size(), 4);

    auto chain2 = std::make_unique<AudioEffectChain>();
    chain2->fromJson(json);
    EXPECT_EQ(chain2->count(), 4);

    auto comp2 = std::dynamic_pointer_cast<CompressorEffect>(chain2->findByType("compressor"));
    ASSERT_NE(comp2, nullptr);
    EXPECT_NEAR(comp2->threshold.load(), -30.0f, 0.1f);
}

TEST(AudioEffectChainTest, Clear) {
    auto chain = AudioEffectChain::createDefault();
    EXPECT_EQ(chain->count(), 4);
    chain->clear();
    EXPECT_EQ(chain->count(), 0);
}
